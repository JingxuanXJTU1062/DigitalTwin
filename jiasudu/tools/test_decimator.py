"""Run the actual ARM filter against an independent direct FIR reference.

Optional test dependency: pip install --target tools/.cache/test-deps unicorn
"""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools/.cache/test-deps'))
try:
    import unicorn
    from unicorn import arm_const
except ImportError:
    unicorn=None

HARNESS=r'''
#include "decimator.h"
#include <stddef.h>
void *memset(void *p,int v,size_t n) {
  unsigned char *q=p; while(n--) *q++=(unsigned char)v; return p;
}
volatile unsigned test_result;
static decimator_t s;
static int32_t rings[3][3][32], sums[3][3];
void _start(void) {
  uint32_t random=1234567;
  unsigned outputs=0;
  for(unsigned batch=0;batch<4;batch++) {
    decimator_reset(&s); memset(rings,0,sizeof(rings)); memset(sums,0,sizeof(sums));
    for(unsigned i=0;i<40000;i++) {
      int16_t x[3], y[3];
      random=1664525U*random+1013904223U;
      x[0]=(batch==0 ? 32767 : batch==1 ? -32768 : batch==2 ? (i==0 ? 30000 : 0) : (int16_t)(random>>16));
      x[1]=(i&1) ? 20000 : -20000;
      x[2]=(int16_t)((int)(i%5000)-2500);
      for(unsigned a=0;a<3;a++) {
        int32_t v=x[a];
        for(unsigned k=0;k<3;k++) {
          sums[a][k]+=v-rings[a][k][i%32];
          rings[a][k][i%32]=v; v=sums[a][k];
        }
      }
      int ready=decimator_push(&s,x,y);
      int expected=(i%32==31 && i>=127);
      if(ready!=expected) { test_result=1; goto done; }
      if(ready) {
        outputs++;
        for(unsigned a=0;a<3;a++)
          if(y[a] != sums[a][2]/32768) { test_result=2; goto done; }
      }
    }
  }
  test_result=outputs==4988 ? 0x600d : 3;
done:
  __asm volatile("bkpt #0");
  for(;;) {}
}
'''


class ActualArmFilter(unittest.TestCase):
    @unittest.skipIf(unicorn is None,'Install optional Unicorn test dependency')
    def test_fir_equivalence_wrap_extremes_and_reset(self):
        candidates=sorted(Path('C:/Users/13055/AppData/Local/stm32cube/bundles/gnu-tools-for-stm32').glob('*/bin/arm-none-eabi-gcc.exe'))
        self.assertTrue(candidates,'ARM compiler required')
        gcc=candidates[-1]; nm=gcc.with_name('arm-none-eabi-nm.exe')
        objcopy=gcc.with_name('arm-none-eabi-objcopy.exe')
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp); (p/'test.c').write_text(HARNESS,encoding='ascii')
            (p/'test.ld').write_text('ENTRY(_start)\nSECTIONS { . = 0x1000; .text : { *(.text*) *(.rodata*) } . = 0x20000000; .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } }',encoding='ascii')
            subprocess.run([str(gcc),'-mcpu=cortex-m3','-mthumb','-O2','-ffreestanding','-fno-builtin','-nostdlib','-I',str(ROOT/'App'),str(p/'test.c'),str(ROOT/'App/decimator.c'),'-T',str(p/'test.ld'),'-lgcc','-o',str(p/'test.elf')],check=True,capture_output=True)
            subprocess.run([str(objcopy),'-O','binary',str(p/'test.elf'),str(p/'test.bin')],check=True)
            symbols={}
            for line in subprocess.check_output([str(nm),str(p/'test.elf')],text=True).splitlines():
                parts=line.split()
                if len(parts)==3: symbols[parts[2]]=int(parts[0],16)
            uc=unicorn.Uc(unicorn.UC_ARCH_ARM,unicorn.UC_MODE_THUMB|unicorn.UC_MODE_MCLASS)
            uc.mem_map(0,0x10000); uc.mem_map(0x20000000,0x20000)
            uc.mem_write(0x1000,(p/'test.bin').read_bytes())
            uc.reg_write(arm_const.UC_ARM_REG_SP,0x2001fff0)
            uc.hook_add(unicorn.UC_HOOK_INTR,lambda machine,number,data: machine.emu_stop())
            uc.emu_start(symbols['_start']|1,0xffff,timeout=20000000,count=100000000)
            result=int.from_bytes(uc.mem_read(symbols['test_result'],4),'little')
            self.assertEqual(result,0x600d,f'ARM FIR reference comparison failed: {result}')


if __name__=='__main__': unittest.main()

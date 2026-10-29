"""Compile-time ARM checks against real integrity macros; no hardware emulation."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class IntegrityGuards(unittest.TestCase):
    def test_tag_single_bit_errors_and_status_captures(self):
        compiler = os.environ.get('ARM_GCC') or shutil.which('arm-none-eabi-gcc')
        if not compiler:
            candidates = sorted(Path('C:/Users/13055/AppData/Local/stm32cube/bundles/gnu-tools-for-stm32').glob(
                '*/bin/arm-none-eabi-gcc.exe'))
            self.assertTrue(candidates, 'Set ARM_GCC to the ARM GCC executable')
            compiler = str(candidates[-1])
        lines = ['#include "fifo_integrity.h"', '#include "transport_timing.h"',
                 '_Static_assert(TRANSPORT_TIMEOUT_MS(260,115200) == 43, "filtered frame timeout");',
                 '_Static_assert(TRANSPORT_TIMEOUT_MS(964,115200) == 104, "maximum frame timeout");',
                 '_Static_assert(TRANSPORT_TIMEOUT_MS(964,3000000) == 24, "legacy timeout");']
        # AN5444 specifies even parity over all eight bits. Exhaustive truth
        # table is independent of the compiler builtin used by firmware.
        for tag in range(256):
            expected = int(tag.bit_count() % 2 == 0)
            lines.append(f'_Static_assert(FIFO_TAG_PARITY_OK({tag}) == {expected}, "tag {tag}");')
        # Actual captured malformed replies must be rejected, while a valid
        # overrun flag must remain visible, not filtered away as noise.
        for raw, valid in [(0xfe7f, 0), (0xff7f, 0), (0xc07f, 1),
                           (0x807f, 1), (0x0080, 1), (0x0000, 1)]:
            lines.append(f'_Static_assert(FIFO_STATUS_RESERVED_OK({raw}) == {valid}, "status {raw}");')
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory)/'guards.c'
            source.write_text('\n'.join(lines), encoding='ascii')
            result = subprocess.run([compiler, '-std=gnu11', '-mcpu=cortex-m3', '-mthumb',
                '-Wall', '-Wextra', '-Werror', '-I', str(ROOT/'App'), '-c', str(source),
                '-o', str(Path(directory)/'guards.o')], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout+result.stderr)


if __name__ == '__main__':
    unittest.main()

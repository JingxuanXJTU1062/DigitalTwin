#include "protocol.h"
#include <string.h>
void put16(uint8_t *p, uint16_t x) { p[0]=(uint8_t)x; p[1]=(uint8_t)(x>>8); }
void put32(uint8_t *p, uint32_t x) { for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(x>>(i*8)); }
void put64(uint8_t *p, uint64_t x) { for (unsigned i=0;i<8;i++) p[i]=(uint8_t)(x>>(i*8)); }
uint32_t protocol_crc(const uint8_t *p, size_t n) {
  static const uint32_t lut[16]={0,0x1db71064,0x3b6e20c8,0x26d930ac,
    0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
    0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,
    0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
  uint32_t crc=0xffffffffU;
  while (n--) { crc^=*p++; crc=(crc>>4)^lut[crc&15]; crc=(crc>>4)^lut[crc&15]; }
  return crc^0xffffffffU;
}
uint16_t protocol_finish(uint8_t *p, uint8_t type, uint16_t bytes,
                        uint16_t count, uint32_t sequence, const stream_state_t *s, uint32_t tick) {
  memset(p,0,FRAME_HEADER); memcpy(p,"I3WB",4); p[4]=1; p[5]=type;
  put16(p+6,FRAME_HEADER); put16(p+8,bytes); put16(p+10,count);
  put32(p+12,sequence); put32(p+16,s->segment); put32(p+20,s->flags);
  put64(p+24,s->sample_seq); put64(p+32,s->entry_seq);
  put32(p+40,s->dropped_samples); put32(p+44,s->overruns);
  put32(p+48,s->spi_errors); put32(p+52,s->uart_errors); put32(p+56,tick);
  put32(p+FRAME_HEADER+bytes,protocol_crc(p,FRAME_HEADER+bytes));
  return (uint16_t)(FRAME_HEADER+bytes+4U);
}

#include "decimator.h"
#include <string.h>
void decimator_reset(decimator_t *s) { memset(s, 0, sizeof(*s)); }
int decimator_push(decimator_t *s, const int16_t input[3], int16_t output[3]) {
  for (unsigned a=0; a<3; ++a) {
    s->integrator[a][0] += (uint32_t)(int32_t)input[a];
    s->integrator[a][1] += s->integrator[a][0];
    s->integrator[a][2] += s->integrator[a][1];
  }
  if (++s->phase < 32U) return 0;
  s->phase=0;
  for (unsigned a=0; a<3; ++a) {
    uint32_t v=s->integrator[a][2];
    for (unsigned k=0; k<3; ++k) {
      uint32_t next=v-s->delay[a][k];
      s->delay[a][k]=v; v=next;
    }
    int64_t signed_value=(int64_t)v;
    if (v & 0x80000000U) signed_value -= 4294967296LL;
    output[a]=(int16_t)(signed_value/32768LL);
  }
  /* Discard startup outputs until the FIR has full input history. */
  if (s->warmup < 3U) { s->warmup++; return 0; }
  return 1;
}

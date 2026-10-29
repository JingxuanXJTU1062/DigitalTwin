#ifndef DECIMATOR_H
#define DECIMATOR_H
#include <stdint.h>
/* Third-order CIC, R=32, differential delay=1. Equivalent to three
 * cascaded 32-point moving averages, gain 32^3, FIR length 94.
 * Unsigned wrap is intentional; the final comb result fits signed 32 bits. */
typedef struct {
  uint32_t integrator[3][3], delay[3][3];
  unsigned phase, warmup;
} decimator_t;
void decimator_reset(decimator_t *s);
int decimator_push(decimator_t *s, const int16_t input[3], int16_t output[3]);
#endif

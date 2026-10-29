#ifndef TRANSPORT_TIMING_H
#define TRANSPORT_TIMING_H
#include <stdint.h>
/* 8N1: ten line bits/byte. Round up and allow foreground/IRQ jitter. */
#define TRANSPORT_TIMEOUT_MS(bytes, baud) \
  ((((uint32_t)(bytes)*10000U + (uint32_t)(baud)-1U)/(uint32_t)(baud)) + 20U)
#endif

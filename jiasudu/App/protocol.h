#ifndef PROTOCOL_H
#define PROTOCOL_H
#include "config.h"
#include <stddef.h>
#define FRAME_HEADER 64U
#define FRAME_MAX (FRAME_HEADER + APP_FIFO_BLOCK*7U + 4U)
enum { FRAME_METADATA=1, FRAME_FIFO=2, FRAME_STATUS=3, FRAME_FILTERED=4 };
enum { FLAG_GAP=1U, FLAG_FIFO_OVERRUN=2U, FLAG_QUEUE_DROP=4U,
       FLAG_SPI_ERROR=8U, FLAG_UART_ERROR=16U, FLAG_BAD_TAG=32U,
       FLAG_SENSOR_FAULT=64U, FLAG_FIFO_FULL=128U };
typedef struct {
  uint32_t segment, flags;
  uint64_t sample_seq, entry_seq;
  uint32_t dropped_samples, overruns, spi_errors, uart_errors;
} stream_state_t;
void put16(uint8_t *p, uint16_t x);
void put32(uint8_t *p, uint32_t x);
void put64(uint8_t *p, uint64_t x);
uint32_t protocol_crc(const uint8_t *p, size_t n);
uint16_t protocol_finish(uint8_t *frame, uint8_t type, uint16_t bytes,
                         uint16_t count, uint32_t sequence, const stream_state_t *s, uint32_t tick);
#endif

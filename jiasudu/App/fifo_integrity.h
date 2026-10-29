#ifndef FIFO_INTEGRITY_H
#define FIFO_INTEGRITY_H
#include <stdint.h>
/* AN5444 6.1.9: even parity covers all eight TAG bits. It does not
 * protect the six payload bytes and must not be described as a data CRC. */
#define FIFO_TAG_PARITY_OK(tag) (__builtin_parity((unsigned)(uint8_t)(tag)) == 0)
#define FIFO_STATUS_RESERVED_OK(raw) (((uint16_t)(raw) & 0x0400U) == 0U)
#endif

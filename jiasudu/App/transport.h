#ifndef TRANSPORT_H
#define TRANSPORT_H
#include "protocol.h"
uint8_t *transport_reserve(void);
void transport_commit(uint16_t length);
void transport_poll(void);
uint32_t transport_errors(void);
#endif

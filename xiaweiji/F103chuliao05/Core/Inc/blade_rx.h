#ifndef BLADE_RX_H
#define BLADE_RX_H

#include "blade_frame.h"

void BladeRx_Init(void);
uint8_t BladeRx_IRQHandler(void);
uint8_t BladeRx_CopyFrame(uint8_t out[BLADE_FRAME_SIZE]);

#endif

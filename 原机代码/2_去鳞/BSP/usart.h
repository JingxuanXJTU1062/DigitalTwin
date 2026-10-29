#ifndef __USART_H
#define __USART_H
#include "board.h"
#include "fifo.h"
void usart_SendCmd(__IO uint8_t *cmd, uint8_t len);
void usart_SendByte(uint16_t data);
uint8_t usart_ReadByte(uint8_t *byte, uint32_t *received_ms);
uint8_t usart_TakeRxError(void);
uint8_t usart2_SendFrame(const uint8_t *frame, uint8_t len);
#endif

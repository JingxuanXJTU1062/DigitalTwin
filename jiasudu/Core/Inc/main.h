#ifndef MAIN_H
#define MAIN_H
#include "stm32f1xx_hal.h"
extern SPI_HandleTypeDef hspi1;
extern UART_HandleTypeDef huart1;
extern DMA_HandleTypeDef hdma_spi1_rx, hdma_spi1_tx, hdma_usart1_tx;
void board_init(void);
void Error_Handler(void);
#endif

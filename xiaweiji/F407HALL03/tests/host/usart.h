#ifndef TEST_USART_H
#define TEST_USART_H
#include <stdint.h>
typedef struct { uint32_t SR, DR; } TestUsart;
extern TestUsart test_usart;
#define USART1 (&test_usart)
#define USART1_IRQn 1
#define USART_SR_RXNE 0x20U
#define USART_SR_ORE 8U
#define USART_SR_NE 4U
#define USART_SR_FE 2U
#define USART_SR_PE 1U
#define UART_IT_RXNE 1U
#define HAL_OK 0
extern int huart1;
#define __get_PRIMASK() 0U
#define __disable_irq() ((void)0)
#define __set_PRIMASK(value) ((void)(value))
#define __HAL_UART_CLEAR_OREFLAG(uart) ((void)(uart))
#define __HAL_UART_ENABLE_IT(uart,flag) ((void)(uart),(void)(flag))
uint32_t HAL_GetTick(void);
void HAL_NVIC_SetPriority(int irq, unsigned preemption, unsigned sub);
void HAL_NVIC_EnableIRQ(int irq);
int HAL_UART_Transmit(int *uart, const uint8_t *bytes, uint16_t size, uint32_t timeout);
#endif

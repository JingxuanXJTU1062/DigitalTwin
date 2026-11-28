#include "usart.h"
#include "motor_telemetry.h"

#include "motor_uart_rx.h"

static MotorUartRx s_rx;
volatile uint32_t g_motor_rx_error_count;

void USART1_IRQHandler(void)
{
    uint32_t sr = USART1->SR;
    uint8_t byte;
    if (sr & (USART_SR_RXNE | USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE | USART_SR_IDLE)) {
        byte = (uint8_t)USART1->DR;
        if (sr & (USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE)) {
            MotorUartRx_MarkError(&s_rx); ++g_motor_rx_error_count;
            return;
        }
        if (!(sr & USART_SR_RXNE)) return;
        if (!MotorUartRx_Push(&s_rx, byte, MotorTelemetry_Millis())) ++g_motor_rx_error_count;
    }
}

uint8_t usart_TakeRxError(void)
{
    uint8_t error;
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    error = MotorUartRx_TakeError(&s_rx);
    __set_PRIMASK(primask);
    return error;
}

uint8_t usart_ReadByte(uint8_t *byte, uint32_t *received_ms)
{
    return MotorUartRx_Pop(&s_rx, byte, received_ms);
}

void usart_SendByte(uint16_t data)
{
    uint32_t timeout = 100000U;
    while (!(USART1->SR & USART_FLAG_TXE)) if (--timeout == 0U) return;
    USART1->DR = data & 0xFFU;
}

void usart_SendCmd(__IO uint8_t *cmd, uint8_t len)
{
    uint8_t i;
    for (i = 0U; i < len; ++i) usart_SendByte(cmd[i]);
}

uint8_t usart2_SendFrame(const uint8_t *frame, uint8_t len)
{
    uint8_t i;
    uint32_t timeout;
    for (i = 0U; i < len; ++i) {
        timeout = 100000U;
        while (!(USART2->SR & USART_FLAG_TXE)) if (--timeout == 0U) return 0U;
        USART2->DR = frame[i];
    }
    return 1U;
}

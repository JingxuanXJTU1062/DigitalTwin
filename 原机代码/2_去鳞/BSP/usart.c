#include "usart.h"
#include "motor_telemetry.h"

#define MOTOR_RX_SIZE 128U
static volatile uint8_t s_rx[MOTOR_RX_SIZE];
static volatile uint32_t s_rx_tick[MOTOR_RX_SIZE];
static volatile uint16_t s_head, s_tail;
static volatile uint8_t s_rx_error;
volatile uint32_t g_motor_rx_error_count;

void USART1_IRQHandler(void)
{
    uint32_t sr = USART1->SR;
    uint8_t byte;
    uint16_t next;
    if (sr & (USART_SR_RXNE | USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE | USART_SR_IDLE)) {
        byte = (uint8_t)USART1->DR;
        if (sr & (USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE)) {
            s_rx_error = 1U; ++g_motor_rx_error_count;
            return;
        }
        if (!(sr & USART_SR_RXNE)) return;
        next = (uint16_t)((s_head + 1U) % MOTOR_RX_SIZE);
        if (next == s_tail) { s_rx_error = 1U; ++g_motor_rx_error_count; return; }
        s_rx[s_head] = byte;
        s_rx_tick[s_head] = MotorTelemetry_Millis();
        s_head = next;
    }
}

uint8_t usart_TakeRxError(void)
{
    uint8_t error;
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    error = s_rx_error;
    if (error) { s_tail = s_head; s_rx_error = 0U; }
    __set_PRIMASK(primask);
    return error;
}

uint8_t usart_ReadByte(uint8_t *byte, uint32_t *received_ms)
{
    uint16_t tail = s_tail;
    if (tail == s_head) return 0U;
    *byte = s_rx[tail]; *received_ms = s_rx_tick[tail];
    s_tail = (uint16_t)((tail + 1U) % MOTOR_RX_SIZE);
    return 1U;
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

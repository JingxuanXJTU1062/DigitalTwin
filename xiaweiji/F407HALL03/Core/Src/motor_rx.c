#include "motor_rx.h"
#include "motor_frame.h"
#include "usart.h"

#define MOTOR_RX_RING_SIZE 512U
static volatile uint8_t s_ring[MOTOR_RX_RING_SIZE];
static volatile uint32_t s_tick[MOTOR_RX_RING_SIZE];
static volatile uint16_t s_head, s_tail;
static volatile uint8_t s_fault;
static uint8_t s_frame[MOTOR_FRAME_SIZE];
static uint8_t s_used;
static uint32_t s_last_byte_tick, s_last_send;
static MotorCache s_cache;
volatile uint32_t g_motor_rx_count, g_motor_rx_errors, g_motor_forward_count;
volatile uint32_t g_motor_forward_errors;

void MotorRx_Init(void)
{
    s_head = s_tail = 0U; s_used = 0U; s_fault = 0U;
    memset(&s_cache, 0, sizeof(s_cache));
    HAL_NVIC_SetPriority(USART1_IRQn, 1U, 0U);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    __HAL_UART_ENABLE_IT(&huart1, UART_IT_RXNE);
}

void MotorRx_IRQHandler(void)
{
    uint32_t sr = USART1->SR;
    uint8_t byte;
    uint16_t next;
    if (!(sr & (USART_SR_RXNE | USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE))) return;
    byte = (uint8_t)USART1->DR;
    if (sr & (USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE)) {
        s_fault = 1U; ++g_motor_rx_errors; return;
    }
    if (!(sr & USART_SR_RXNE)) return;
    next = (uint16_t)((s_head + 1U) % MOTOR_RX_RING_SIZE);
    if (next == s_tail) { s_fault = 1U; ++g_motor_rx_errors; return; }
    s_ring[s_head] = byte; s_tick[s_head] = HAL_GetTick();
    s_head = next;
}

void MotorRx_Process(void)
{
    uint32_t primask;
    /* On a dropped byte, discard the incomplete stream before re-synchronizing. */
    primask = __get_PRIMASK();
    __disable_irq();
    if (s_fault) { s_tail = s_head; s_fault = 0U; s_used = 0U; }
    __set_PRIMASK(primask);
    while (s_tail != s_head) {
        uint16_t tail = s_tail;
        uint8_t byte = s_ring[tail];
        uint32_t tick = s_tick[tail];
        MotorSnapshot sample;
        s_tail = (uint16_t)((tail + 1U) % MOTOR_RX_RING_SIZE);
        if (s_used && (uint32_t)(tick - s_last_byte_tick) > 20U) s_used = 0U;
        s_last_byte_tick = tick;
        s_frame[s_used++] = byte;
        /* Sliding window handles corrupt/partial frames including AA55 in payload. */
        while (s_used && (s_frame[0] != 0xAAU ||
               (s_used >= 2U && s_frame[1] != 0x55U) ||
               (s_used >= 3U && s_frame[2] != MOTOR_MODULE_ID) ||
               (s_used >= 4U && s_frame[3] != MOTOR_PAYLOAD_SIZE))) {
            --s_used; memmove(s_frame, s_frame + 1, s_used);
        }
        if (s_used == MOTOR_FRAME_SIZE) {
            if (MotorFrame_Parse(s_frame, &sample)) {
                /* Timestamp the final byte at IRQ arrival, never at delayed parsing. */
                MotorCache_Store(&s_cache, &sample, tick);
                ++g_motor_rx_count; s_used = 0U;
            } else {
                ++g_motor_rx_errors;
                --s_used; memmove(s_frame, s_frame + 1, s_used);
            }
        }
    }
}

void MotorRx_SendIfDue(void)
{
    uint32_t now;
    MotorSnapshot sample;
    uint8_t frame[MOTOR_FRAME_SIZE];
    MotorRx_Process();
    now = HAL_GetTick();
    if (!s_cache.seen || (uint32_t)(now - s_last_send) < 100U) return;
    s_last_send = now;
    MotorCache_Get(&s_cache, now, &sample);
    /* bit7 is relay-derived: original board has stopped providing packets. */
    if ((uint32_t)(now - s_cache.received_ms) > MOTOR_TIMEOUT_MS) sample.flags |= 0x80U;
    MotorFrame_Build(frame, &sample);
    if (HAL_UART_Transmit(&huart1, frame, sizeof(frame), 20U) == HAL_OK) ++g_motor_forward_count;
    else ++g_motor_forward_errors;
}

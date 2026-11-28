#ifndef MOTOR_UART_RX_H
#define MOTOR_UART_RX_H

#include <stdint.h>

#define MOTOR_UART_RX_SIZE 128U

/* Zero-initialize. One interrupt producer and one consumer share the indices. */
typedef struct {
    volatile uint8_t bytes[MOTOR_UART_RX_SIZE];
    volatile uint32_t ticks[MOTOR_UART_RX_SIZE];
    volatile uint16_t head;
    volatile uint16_t tail;
    volatile uint8_t error;
} MotorUartRx;

static inline void MotorUartRx_MarkError(MotorUartRx *rx)
{
    rx->error = 1U;
}

static inline uint8_t MotorUartRx_Push(MotorUartRx *rx, uint8_t byte, uint32_t received_ms)
{
    uint16_t head = rx->head;
    uint16_t next = (uint16_t)((head + 1U) % MOTOR_UART_RX_SIZE);
    if (next == rx->tail) {
        MotorUartRx_MarkError(rx);
        return 0U;
    }
    rx->bytes[head] = byte;
    rx->ticks[head] = received_ms;
    rx->head = next;
    return 1U;
}

/* Consumer-side snapshot for bounding a single service pass. */
static inline uint16_t MotorUartRx_Count(const MotorUartRx *rx)
{
    return (uint16_t)((rx->head + MOTOR_UART_RX_SIZE - rx->tail) % MOTOR_UART_RX_SIZE);
}

static inline uint8_t MotorUartRx_Pop(MotorUartRx *rx, uint8_t *byte, uint32_t *received_ms)
{
    uint16_t tail = rx->tail;
    if (tail == rx->head) return 0U;
    *byte = rx->bytes[tail];
    *received_ms = rx->ticks[tail];
    rx->tail = (uint16_t)((tail + 1U) % MOTOR_UART_RX_SIZE);
    return 1U;
}

/* The caller excludes the producer during Flush and TakeError. */
static inline void MotorUartRx_Flush(MotorUartRx *rx)
{
    rx->tail = rx->head;
    rx->error = 0U;
}

static inline uint8_t MotorUartRx_TakeError(MotorUartRx *rx)
{
    if (!rx->error) return 0U;
    MotorUartRx_Flush(rx);
    return 1U;
}

#endif

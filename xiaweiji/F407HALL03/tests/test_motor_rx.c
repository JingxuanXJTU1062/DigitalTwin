#include <assert.h>
#include "usart.h"
#include "motor_rx.h"
#include "motor_frame.h"

TestUsart test_usart;
int huart1;
static uint32_t tick, sent;
static uint8_t last_frame[31];
uint32_t HAL_GetTick(void) { return tick; }
void HAL_NVIC_SetPriority(int a, unsigned b, unsigned c) { (void)a; (void)b; (void)c; }
void HAL_NVIC_EnableIRQ(int a) { (void)a; }
int HAL_UART_Transmit(int *uart, const uint8_t *bytes, uint16_t size, uint32_t timeout)
{
    (void)uart; (void)timeout;
    assert(size == 31); memcpy(last_frame, bytes, size); ++sent; return HAL_OK;
}
static void feed(const uint8_t *data, unsigned count)
{
    unsigned i;
    for (i = 0; i < count; ++i) {
        test_usart.SR = USART_SR_RXNE; test_usart.DR = data[i]; MotorRx_IRQHandler();
    }
}
int main(void)
{
    MotorSnapshot sample = {0}, result;
    uint8_t frame[31];
    unsigned i;
    MotorRx_Init(); tick = 100; MotorRx_SendIfDue(); assert(sent == 0);
    sample.valid = 0x1F; sample.rpm[0] = -2000; sample.sequence = 7; sample.age_ms[0] = 490;
    MotorFrame_Build(frame, &sample); feed(frame, sizeof(frame));
    tick = 111; MotorRx_SendIfDue();
    assert(sent == 1 && MotorFrame_Parse(last_frame, &result));
    assert(result.rpm[0] == -2000 && !(result.valid & 1) && result.age_ms[0] == 501);
    /* Parsing backlog does not reset the original receive timestamp. */
    tick = 200; sample.age_ms[0] = 0; MotorFrame_Build(frame, &sample); feed(frame, sizeof(frame));
    tick = 801; MotorRx_SendIfDue();
    assert(MotorFrame_Parse(last_frame, &result));
    assert(result.valid == 0 && result.age_ms[0] == 601 && (result.flags & 0x80));
    /* A truncated packet followed immediately by a good packet re-synchronizes. */
    tick = 900; feed(frame, 12); sample.sequence = 8; MotorFrame_Build(frame, &sample); feed(frame, sizeof(frame));
    MotorRx_Process(); tick = 1000; MotorRx_SendIfDue();
    assert(MotorFrame_Parse(last_frame, &result) && result.sequence == 8);
    /* Overflow discards partial stream; the next good packet recovers. */
    tick = 1100; for (i = 0; i < 20; ++i) feed(frame, sizeof(frame)); MotorRx_Process();
    tick = 1200; sample.sequence = 9; MotorFrame_Build(frame, &sample); feed(frame, sizeof(frame));
    MotorRx_SendIfDue();
    assert(MotorFrame_Parse(last_frame, &result) && result.sequence == 9);
    return 0;
}

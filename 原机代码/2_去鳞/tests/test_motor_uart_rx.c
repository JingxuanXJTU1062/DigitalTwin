#include <assert.h>
#include "motor_uart_rx.h"

int main(void)
{
    MotorUartRx rx = {0};
    uint32_t tick;
    uint8_t byte;
    unsigned i;
    for (i = 0; i < MOTOR_UART_RX_SIZE - 1U; ++i)
        assert(MotorUartRx_Push(&rx, (uint8_t)i, 1000U + i));
    assert(!MotorUartRx_TakeError(&rx));
    assert(MotorUartRx_Pop(&rx, &byte, &tick) && byte == 0 && tick == 1000U);
    assert(MotorUartRx_Push(&rx, 127U, 1127U));
    assert(MotorUartRx_Count(&rx) == MOTOR_UART_RX_SIZE - 1U);
    assert(!MotorUartRx_Push(&rx, 128U, 1128U));
    assert(MotorUartRx_TakeError(&rx));
    assert(!MotorUartRx_Pop(&rx, &byte, &tick));
    assert(MotorUartRx_Push(&rx, 1U, UINT32_MAX));
    assert(MotorUartRx_Pop(&rx, &byte, &tick) && byte == 1U && tick == UINT32_MAX);
    MotorUartRx_MarkError(&rx);
    MotorUartRx_Flush(&rx);
    assert(!MotorUartRx_TakeError(&rx));
    return 0;
}

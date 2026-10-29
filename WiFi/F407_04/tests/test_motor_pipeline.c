#include <assert.h>
#include "usart.h" /* HALL03 host UART boundary */
#include "motor_rx.h"
#include "motor_poll.h"
#include "usart_protocol.h"
#include "modbus_tcp_server.h"

TestUsart test_usart;
int huart1;
static uint32_t tick;
uint32_t HAL_GetTick(void) { return tick; }
void HAL_NVIC_SetPriority(int a, unsigned b, unsigned c) { (void)a; (void)b; (void)c; }
void HAL_NVIC_EnableIRQ(int a) { (void)a; }
int HAL_UART_Transmit(int *uart, const uint8_t *bytes, uint16_t size, uint32_t timeout)
{
    uint16_t i;
    (void)uart; (void)timeout;
    for (i = 0; i < size; ++i) Protocol_ParseByte(UART_IDX_USART2, bytes[i]);
    return HAL_OK;
}
int main(void)
{
    MotorPoll poll;
    MotorSnapshot sample;
    uint8_t frame[31], reply[6], response[260];
    uint8_t request[] = {0,1,0,0,0,6,1,4,0,0,0,43};
    uint8_t hall[] = {0xAA,0x55,4,12,0xE8,3,0xD0,7,10,0,20,0,30,0,0,0,0};
    static const uint16_t magnitude[5] = {300,2000,10000,20000,2000};
    uint16_t regs[43];
    unsigned motor, i;
    MotorPoll_Init(&poll, 0); MotorRx_Init(); ModbusTcp_Init(0);
    for (motor = 0; motor < 5; ++motor) {
        tick = motor * 40;
        assert(MotorPoll_Next(&poll, tick) == motor + 1);
        reply[0] = (uint8_t)(motor + 1); reply[1] = 0x35;
        reply[2] = (uint8_t)(motor == 2 || motor == 4);
        reply[3] = (uint8_t)(magnitude[motor] >> 8);
        reply[4] = (uint8_t)magnitude[motor]; reply[5] = 0x6B;
        for (i = 0; i < sizeof(reply); ++i) MotorPoll_Input(&poll, reply[i], tick + 2);
    }
    tick = 200; MotorPoll_Snapshot(&poll, tick, 3, 42, &sample); MotorFrame_Build(frame, &sample);
    for (i = 0; i < sizeof(frame); ++i) {
        test_usart.SR = USART_SR_RXNE; test_usart.DR = frame[i]; MotorRx_IRQHandler();
    }
    tick = 210; MotorRx_SendIfDue();
    for (i = 2; i < 16; ++i) hall[16] ^= hall[i];
    for (i = 0; i < sizeof(hall); ++i) Protocol_ParseByte(UART_IDX_USART2, hall[i]);
    tick = 220; Protocol_ProcessBuffer(UART_IDX_USART2);
    Protocol_BuildModbusInputRegisters(regs, 43, 1, 1);
    assert((regs[2] & 0x30) == 0x30 && regs[35] == 0x1F && regs[36] == 42);
    assert(regs[24] == 1000 && regs[28] == 30);
    assert(regs[30] == 300 && regs[32] == 55536 && regs[34] == 63536);
    assert(regs[38] == 218 && regs[42] == 58);
    ModbusTcp_SetInputRegisters(regs, 43);
    assert(ModbusTcp_ProcessAdu(request, sizeof(request), response, sizeof(response), tick) == 95);
    assert(response[8] == 86 && response[9 + 2*30] == 1 && response[10 + 2*30] == 0x2C);
    /* Source board disappears while HALL03 keeps sending and measuring. */
    tick = 800; MotorRx_SendIfDue();
    for (i = 0; i < sizeof(hall); ++i) Protocol_ParseByte(UART_IDX_USART2, hall[i]);
    Protocol_ProcessBuffer(UART_IDX_USART2);
    Protocol_BuildModbusInputRegisters(regs, 43, 2, 1);
    assert((regs[2] & 0x30) == 0x10 && regs[35] == 0 && (regs[37] & 0x80));
    return 0;
}

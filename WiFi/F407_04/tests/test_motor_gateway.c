#include <assert.h>
#include "usart_protocol.h"
#include "motor_frame.h"
#include "modbus_tcp_server.h"

static uint32_t tick;
uint32_t HAL_GetTick(void) { return tick; }

static void feed(uint8_t *data, unsigned size)
{
    unsigned i;
    for (i = 0; i < size; ++i) Protocol_ParseByte(UART_IDX_USART2, data[i]);
    Protocol_ProcessBuffer(UART_IDX_USART2);
}

int main(void)
{
    uint16_t regs[43];
    MotorSnapshot motor = {0};
    uint8_t frame[31];
    /* Original HALL03 frame with 1000/2000 mrad/s and 10/20/30 mm. */
    uint8_t hall[] = {0xAA,0x55,4,12,0xE8,3,0xD0,7,10,0,20,0,30,0,0,0,0};
    uint8_t req[] = {0,1,0,0,0,6,1,4,0,0,0,43};
    uint8_t resp[260];
    unsigned i;
    tick = 100;
    for (i = 2; i < 16; ++i) hall[16] ^= hall[i];
    feed(hall, sizeof(hall));
    motor.valid = 0x1F; motor.sequence = 9; motor.flags = 3;
    motor.rpm[0] = 300; motor.rpm[2] = -10000; motor.age_ms[0] = 490;
    MotorFrame_Build(frame, &motor);
    feed(frame, sizeof(frame));
    tick = 111;
    Protocol_BuildModbusInputRegisters(regs, 43, 1, 1);
    assert(regs[0] == 0x0101);
    assert(regs[24] == 1000 && regs[28] == 30);
    assert(regs[30] == 300 && regs[32] == 55536);
    assert(regs[35] == 0x1E && regs[38] == 501);
    assert((regs[2] & 0x30) == 0x30);
    /* Bad frames must not refresh data. */
    frame[30] ^= 1; feed(frame, sizeof(frame));
    tick = 601;
    Protocol_ExpireStaleData(tick, 500);
    Protocol_BuildModbusInputRegisters(regs, 43, 2, 1);
    assert(regs[35] == 0 && (regs[2] & 0x20) == 0);
    /* Delayed parsing must use IRQ arrival time rather than HAL_GetTick now. */
    motor.age_ms[0] = 0; MotorFrame_Build(frame, &motor);
    tick = 1000;
    for (i = 0; i < sizeof(frame); ++i) Protocol_ParseByte(UART_IDX_USART2, frame[i]);
    tick = 1601;
    Protocol_ProcessBuffer(UART_IDX_USART2);
    Protocol_BuildModbusInputRegisters(regs, 43, 3, 1);
    assert(regs[35] == 0 && regs[38] == 601);
    /* Original prefix remains available and a single FC04 reads through reg42. */
    ModbusTcp_Init(0);
    ModbusTcp_SetInputRegisters(regs, 43);
    assert(ModbusTcp_ProcessAdu(req, sizeof(req), resp, sizeof(resp), tick) == 95);
    assert(resp[8] == 86);
    /* Frames from another module's wire must not replace motor data. */
    tick = 1700;
    for (i = 0; i < sizeof(frame); ++i) Protocol_ParseByte(UART_IDX_UART4, frame[i]);
    Protocol_ProcessBuffer(UART_IDX_UART4);
    Protocol_BuildModbusInputRegisters(regs, 43, 4, 1);
    assert(regs[38] == 700);
    /* A truncated packet cannot swallow the next complete packet. */
    tick = 1800;
    for (i = 0; i < 12; ++i) Protocol_ParseByte(UART_IDX_USART2, frame[i]);
    motor.sequence = 10; MotorFrame_Build(frame, &motor);
    tick = 1801; feed(frame, sizeof(frame));
    Protocol_BuildModbusInputRegisters(regs, 43, 5, 1);
    assert(regs[36] == 10 && regs[35] == 0x1F);
    /* HALL03 can remain online while the original control board goes offline. */
    motor.flags = 0x80; motor.valid = 0; motor.sequence = 11;
    MotorFrame_Build(frame, &motor);
    tick = 1900; feed(frame, sizeof(frame));
    Protocol_BuildModbusInputRegisters(regs, 43, 6, 1);
    assert(regs[36] == 11 && (regs[2] & 0x20) == 0);
    return 0;
}

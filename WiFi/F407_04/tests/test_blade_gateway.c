#include <assert.h>
#include <string.h>
#include "usart_protocol.h"
#include "modbus_tcp_server.h"

static uint32_t tick;
uint32_t HAL_GetTick(void) { return tick; }

static const uint8_t blade[] = {0xAA, 0x55, 7, 8, 1, 1, 1, 0, 0x98, 0x3A, 20, 0, 0xB8};
static const uint8_t chuliao[] = {0xAA, 0x55, 5, 7, 0, 0, 0xBC, 1, 1, 0, 0, 0xBE};
static const uint8_t hall[] = {0xAA, 0x55, 3, 11, 0, 0, 0, 0, 0, 0, 31, 0, 32, 0, 0, 0x37};

static void queue_bytes(uint8_t uart, const uint8_t *bytes, unsigned length)
{
    unsigned i;
    for (i = 0; i < length; ++i) Protocol_ParseByte(uart, bytes[i]);
}

int main(void)
{
    uint16_t regs[47], legacy[43];
    uint8_t request[] = {0, 1, 0, 0, 0, 6, 1, 4, 0, 0, 0, 47};
    uint8_t response[260];

    tick = 100;
    queue_bytes(UART_IDX_UART5_HALL, chuliao, sizeof(chuliao));
    queue_bytes(UART_IDX_UART5_HALL, hall, sizeof(hall));
    queue_bytes(UART_IDX_UART5_HALL, blade, sizeof(blade));
    tick = 130;  /* The cached sample must include the time queued on UART5. */
    Protocol_ProcessBuffer(UART_IDX_UART5_HALL);
    Protocol_BuildModbusInputRegisters(regs, 47, 1, 1);
    assert(regs[43] == 15000 && regs[44] == 50 && regs[45] == 1 && regs[46] == 1);
    assert((regs[2] & 0x0A) == 0x0A && regs[13] == 444 && regs[21] == 31 && regs[22] == 32);
    Protocol_BuildModbusInputRegisters(legacy, 43, 1, 1);
    assert(memcmp(legacy, regs, sizeof(legacy)) == 0);

    ModbusTcp_Init(0);
    ModbusTcp_SetInputRegisters(regs, 47);
    assert(ModbusTcp_ProcessAdu(request, sizeof(request), response, sizeof(response), tick) == 103);
    assert(response[95] == 0x3A && response[96] == 0x98 && response[102] == 1);
    request[11] = 43;
    assert(ModbusTcp_ProcessAdu(request, sizeof(request), response, sizeof(response), tick) == 95);

    /* A partial blade frame must leave both sensors recoverable in the same stream. */
    tick = 550;
    queue_bytes(UART_IDX_UART5_HALL, blade, 6);
    queue_bytes(UART_IDX_UART5_HALL, chuliao, sizeof(chuliao));
    queue_bytes(UART_IDX_UART5_HALL, hall, sizeof(hall));
    Protocol_ProcessBuffer(UART_IDX_UART5_HALL);
    tick = 580;
    Protocol_BuildModbusInputRegisters(regs, 47, 2, 1);
    assert(regs[44] == 500 && regs[46] == 1);
    assert(g_chuliao_data.timestamp == 550 && g_rx_count_hall_vl6180x == 2);

    tick = 581;
    Protocol_BuildModbusInputRegisters(regs, 47, 3, 1);
    assert(regs[44] == 501 && regs[46] == 0);

    tick = 601;
    queue_bytes(UART_IDX_USART2, blade, sizeof(blade));
    Protocol_ProcessBuffer(UART_IDX_USART2);
    Protocol_BuildModbusInputRegisters(regs, 47, 4, 1);
    assert(regs[44] == 521 && regs[46] == 0x80);
    assert((regs[2] & 0x0A) == 0x0A);
    return 0;
}

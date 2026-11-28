#include <assert.h>
#include "stm32f1xx_hal.h"
#include "blade_poll.h"
#include "blade_rx.h"
#include "usart_protocol.h"

USART_TypeDef host_blade_uart;
static uint32_t tick;
uint32_t HAL_GetTick(void) { return tick; }

static void relay_input(const uint8_t *bytes, unsigned length)
{
    unsigned i;
    for (i = 0U; i < length; ++i) {
        USART2->SR = USART_SR_RXNE;
        USART2->DR = bytes[i];
        BladeRx_IRQHandler();
    }
}

static void gateway_input(const uint8_t *frame)
{
    unsigned i;
    for (i = 0U; i < BLADE_FRAME_SIZE; ++i) Protocol_ParseByte(UART_IDX_UART5_HALL, frame[i]);
    Protocol_ProcessBuffer(UART_IDX_UART5_HALL);
}

int main(void)
{
    uint16_t regs[47];
    uint8_t original[BLADE_FRAME_SIZE], relayed[BLADE_FRAME_SIZE];
    BladePoll poll = {0};
    BladeSnapshot sample;
    const uint8_t reply[] = {3, 0x35, 1, 0x3A, 0x98, 0x6B};
    unsigned i;

    BladeRx_Init();
    assert(!BladeRx_CopyFrame(relayed));
    BladePoll_Open(&poll, 10U);
    assert(BladePoll_StartQuery(&poll, 30U, 0U));
    BladePoll_QuerySent(&poll, 30U);
    for (i = 0U; i < sizeof(reply); ++i) BladePoll_Input(&poll, reply[i], 34U);
    BladePoll_Snapshot(&poll, 100U, 77U, &sample);
    BladeFrame_Build(original, &sample);

    tick = 110U;
    relay_input(original, 5U);
    relay_input(original, sizeof(original));
    tick = 140U;
    assert(BladeRx_CopyFrame(relayed));
    gateway_input(relayed);
    tick = 200U;
    Protocol_BuildModbusInputRegisters(regs, 47, 1, 1);
    assert(regs[43] == 50536U && regs[44] == 156U && regs[45] == 77U && regs[46] == 1U);

    tick = 611U;
    assert(BladeRx_CopyFrame(relayed));  /* The relay keeps producing an offline snapshot. */
    gateway_input(relayed);
    Protocol_BuildModbusInputRegisters(regs, 47, 2, 1);
    assert(regs[44] == 567U && regs[45] == 77U && regs[46] == 0x80U);

    tick = 650U;
    USART2->SR = USART_SR_ORE | USART_SR_RXNE;
    BladeRx_IRQHandler();
    sample.rpm = 0;
    sample.age_ms = 0U;
    sample.sequence = 78U;
    BladeFrame_Build(original, &sample);
    relay_input(original, sizeof(original));
    assert(BladeRx_CopyFrame(relayed));
    gateway_input(relayed);
    Protocol_BuildModbusInputRegisters(regs, 47, 3, 1);
    assert(regs[43] == 0U && regs[44] == 0U && regs[45] == 78U && regs[46] == 1U);

    /* Both relay and gateway keep an old source expired across one full clock period. */
    tick = 1200U;
    assert(BladeRx_CopyFrame(relayed) && relayed[5] == 0x80U);
    Protocol_BuildModbusInputRegisters(regs, 47, 4, 1);
    assert(regs[46] == 0x80U);
    tick = UINT32_MAX - 100U;
    assert(BladeRx_CopyFrame(relayed));
    Protocol_BuildModbusInputRegisters(regs, 47, 5, 1);
    tick = 651U;
    assert(BladeRx_CopyFrame(relayed) && relayed[5] == 0x80U);
    assert(relayed[10] == 0xFFU && relayed[11] == 0xFFU);
    Protocol_BuildModbusInputRegisters(regs, 47, 6, 1);
    assert(regs[44] == 0xFFFFU && regs[45] == 78U && regs[46] == 0x80U);

    relay_input(original, sizeof(original));
    assert(BladeRx_CopyFrame(relayed));
    gateway_input(relayed);
    Protocol_BuildModbusInputRegisters(regs, 47, 7, 1);
    assert(regs[43] == 0U && regs[44] == 0U && regs[46] == 1U);
    return 0;
}

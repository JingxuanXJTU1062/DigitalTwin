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

static void query_reply(BladePoll *poll, uint32_t start, uint8_t address, uint16_t rpm)
{
    uint8_t reply[] = {address, 0x35U, 0U, (uint8_t)(rpm >> 8), (uint8_t)rpm, 0x6BU};
    unsigned i;
    BladePoll_Open(poll, start);
    assert(BladePoll_StartQuery(poll, start + 20U, start) == address);
    if (address != 3U) {
        const uint8_t stray_blade[] = {3U, 0x35U, 0U, 0U, 99U, 0x6BU};
        for (i = 0U; i < sizeof(stray_blade); ++i)
            assert(!BladePoll_Input(poll, stray_blade[i], start + 22U));
    }
    for (i = 0U; i < sizeof(reply) - 1U; ++i)
        assert(!BladePoll_Input(poll, reply[i], start + 24U));
    assert(BladePoll_Input(poll, reply[i], start + 24U) == address);
    BladePoll_Close(poll);
}

static void publish(BladePoll *poll, uint32_t now, uint16_t sequence, uint16_t *regs)
{
    BladeSnapshot sample;
    uint8_t frame[BLADE_FRAME_SIZE];
    tick = now;
    BladePoll_Snapshot(poll, now, sequence, &sample);
    BladeFrame_Build(frame, &sample);
    relay_input(frame, sizeof(frame));
    assert(BladeRx_CopyFrame(frame));
    gateway_input(frame);
    Protocol_BuildModbusInputRegisters(regs, 47, sequence, 1);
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
    /* The first response belongs to a pump; FC04 must still report unknown blade age. */
    query_reply(&poll, UINT32_MAX - 99U, 2U, 1234U);
    publish(&poll, UINT32_MAX - 50U, 76U, regs);
    assert(regs[43] == 0U && regs[44] == 0xFFFFU && regs[46] == 0U);
    BladePoll_Open(&poll, 10U);
    assert(BladePoll_StartQuery(&poll, 30U, 0U) == 3U);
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
    /* Fresh pump replies must not renew an expired blade, even across both relay hops. */
    BladePoll_Close(&poll);
    query_reply(&poll, 700U, 1U, 2400U);
    query_reply(&poll, 800U, 2U, 3200U);
    publish(&poll, 850U, 79U, regs);
    assert(regs[43] == 50536U && regs[44] == 816U && regs[46] == 0U);

    query_reply(&poll, 900U, 3U, 0U);
    publish(&poll, 950U, 80U, regs);
    assert(regs[43] == 0U && regs[44] == 26U && regs[46] == 1U);
    return 0;
}

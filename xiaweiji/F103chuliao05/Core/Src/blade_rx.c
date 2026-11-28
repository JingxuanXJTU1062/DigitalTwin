#include "blade_rx.h"
#include "stm32f1xx_hal.h"
#include <string.h>

#define BLADE_RX_ERRORS (USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE)
#define BLADE_BYTE_TIMEOUT_MS 20U

static volatile BladeCache s_cache;
static uint8_t s_frame[BLADE_FRAME_SIZE];
static uint8_t s_used;
static uint32_t s_last_byte_ms;

void BladeRx_Init(void)
{
    s_used = 0U;
    s_cache.seen = 0U;
    (void)USART2->SR;
    (void)USART2->DR;
    USART2->CR1 |= USART_CR1_RXNEIE;
}

uint8_t BladeRx_IRQHandler(void)
{
    uint32_t status = USART2->SR;
    uint32_t now;
    uint8_t byte;
    if (!(status & (USART_SR_RXNE | BLADE_RX_ERRORS))) return 0U;
    byte = (uint8_t)USART2->DR;
    if (status & BLADE_RX_ERRORS) {
        s_used = 0U;
        return 1U;
    }

    now = HAL_GetTick();
    if (s_used && now - s_last_byte_ms > BLADE_BYTE_TIMEOUT_MS) s_used = 0U;
    s_last_byte_ms = now;
    s_frame[s_used++] = byte;

    while (s_used) {
        if (s_frame[0] == 0xAAU && (s_used < 2U || s_frame[1] == 0x55U) &&
            (s_used < 3U || s_frame[2] == BLADE_MODULE_ID) &&
            (s_used < 4U || s_frame[3] == BLADE_PAYLOAD_SIZE)) {
            BladeSnapshot sample;
            if (s_used < BLADE_FRAME_SIZE) return 1U;
            if (BladeFrame_Parse(s_frame, &sample)) {
                BladeCache_Store(&s_cache, &sample, now);
                s_used = 0U;
                return 1U;
            }
        }
        --s_used;
        memmove(s_frame, s_frame + 1, s_used);
    }
    return 1U;
}

uint8_t BladeRx_CopyFrame(uint8_t out[BLADE_FRAME_SIZE])
{
    BladeSnapshot sample;
    uint8_t seen;
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    seen = BladeCache_Snapshot(&s_cache, HAL_GetTick(), &sample);
    __set_PRIMASK(primask);

    if (!seen) return 0U;
    BladeFrame_Build(out, &sample);
    return 1U;
}

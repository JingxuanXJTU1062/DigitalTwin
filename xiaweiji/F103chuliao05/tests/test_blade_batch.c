#include <assert.h>
#include <string.h>
#include "blade_rx.h"
#include "hall_bridge.h"
#include "usart_protocol.h"

USART_TypeDef host_blade_uart;
UART_HandleTypeDef huart1;
volatile float g_hall1_omega;
volatile PressureSensor_TypeDef g_pressure;
static uint32_t tick;
static uint8_t transmitted[41];
static uint16_t transmitted_size;
static HAL_StatusTypeDef tx_result = HAL_OK;

uint32_t HAL_GetTick(void) { return tick; }

HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *uart, uint8_t *bytes, uint16_t length)
{
    (void)uart; (void)bytes; (void)length;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *uart, const uint8_t *bytes, uint16_t length)
{
    assert(uart == &huart1 && length <= sizeof(transmitted));
    memcpy(transmitted, bytes, length);
    transmitted_size = length;
    return tx_result;
}

int main(void)
{
    const uint8_t hall[] = {0xAA, 0x55, 3, 11, 0, 0, 0, 0, 0, 0, 31, 0, 32, 0, 0, 0x37};
    const uint8_t blade[] = {0xAA, 0x55, 7, 8, 1, 1, 1, 0, 0x98, 0x3A, 20, 0, 0xB8};
    unsigned i;

    Protocol_Init();
    HallBridge_Init(&huart1);
    BladeRx_Init();
    Protocol_SendFrame();
    assert(transmitted_size == 12U && transmitted[2] == 5U);
    Protocol_TxCpltCallback();

    tick = 50U;
    for (i = 0; i < sizeof(hall); ++i) HallBridge_PushByte(hall[i], tick);
    Protocol_SendFrame();
    assert(transmitted_size == 28U && memcmp(transmitted + 12, hall, sizeof(hall)) == 0);
    Protocol_TxCpltCallback();

    tick = 100U;
    for (i = 0; i < sizeof(blade); ++i) {
        USART2->SR = USART_SR_RXNE;
        USART2->DR = blade[i];
        BladeRx_IRQHandler();
    }
    Protocol_SendFrame();
    assert(transmitted_size == 41U && memcmp(transmitted + 28, blade, sizeof(blade)) == 0);
    Protocol_TxCpltCallback();

    tick = 150U;
    Protocol_SendFrame();
    assert(transmitted_size == 28U);
    Protocol_TxCpltCallback();

    tick = 200U;
    tx_result = HAL_BUSY;
    Protocol_SendFrame();
    tx_result = HAL_OK;
    Protocol_SendFrame();
    assert(transmitted_size == 41U && transmitted[38] == 120U);
    Protocol_TxCpltCallback();

    tick = 601U;
    Protocol_SendFrame();
    assert(transmitted_size == 25U && transmitted[14] == 7U && transmitted[17] == 0x80U);
    return 0;
}

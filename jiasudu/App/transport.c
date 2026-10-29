#include "transport.h"
#include "main.h"
#include "transport_timing.h"
static uint8_t slots[APP_QUEUE_SLOTS][FRAME_MAX];
static uint16_t lengths[APP_QUEUE_SLOTS];
/* Only foreground owns queue indices. ISR only publishes completion. */
static uint32_t head, tail, errors, started, timeout_ms;
static uint8_t active;
static volatile int completion;
uint8_t *transport_reserve(void) {
  return head-tail < APP_QUEUE_SLOTS ? slots[head%APP_QUEUE_SLOTS] : NULL;
}
void transport_commit(uint16_t length) { lengths[head%APP_QUEUE_SLOTS]=length; head++; }
uint32_t transport_errors(void) { return errors; }
void transport_poll(void) {
  if (active && completion) {
    if (completion < 0) { (void)HAL_UART_AbortTransmit(&huart1); errors++; }
    active=0; tail++; /* Error drops entire frame: receiver uses CRC + sequence. */
  }
  if (active && (uint32_t)(HAL_GetTick()-started)>timeout_ms) {
    (void)HAL_UART_AbortTransmit(&huart1); errors++; active=0; tail++;
  }
  if (!active && head != tail) {
    completion=0;
    timeout_ms=TRANSPORT_TIMEOUT_MS(lengths[tail%APP_QUEUE_SLOTS],APP_UART_BAUD);
    HAL_StatusTypeDef r=HAL_UART_Transmit_DMA(&huart1,slots[tail%APP_QUEUE_SLOTS],lengths[tail%APP_QUEUE_SLOTS]);
    if (r == HAL_OK) { active=1; started=HAL_GetTick(); }
    else { (void)HAL_UART_AbortTransmit(&huart1); errors++; tail++; }
  }
}
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { if (h==&huart1) completion=1; }
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h) { if (h==&huart1) completion=-1; }

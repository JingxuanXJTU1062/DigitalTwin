#include "main.h"
#include "config.h"
SPI_HandleTypeDef hspi1;
UART_HandleTypeDef huart1;
DMA_HandleTypeDef hdma_spi1_rx, hdma_spi1_tx, hdma_usart1_tx;
static void check(HAL_StatusTypeDef s) { if (s != HAL_OK) Error_Handler(); }
static void dma_init(DMA_HandleTypeDef *h, DMA_Channel_TypeDef *ch,
                     uint32_t direction, uint32_t priority) {
  h->Instance = ch;
  h->Init.Direction = direction;
  h->Init.PeriphInc = DMA_PINC_DISABLE;
  h->Init.MemInc = DMA_MINC_ENABLE;
  h->Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
  h->Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
  h->Init.Mode = DMA_NORMAL;
  h->Init.Priority = priority;
  check(HAL_DMA_Init(h));
}
void HAL_MspInit(void) {
  __HAL_RCC_AFIO_CLK_ENABLE(); __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_AFIO_REMAP_SWJ_NOJTAG(); /* PA13/14 SWD retained. */
}
void HAL_SPI_MspInit(SPI_HandleTypeDef *h) {
  if (h->Instance != SPI1) return;
  __HAL_RCC_SPI1_CLK_ENABLE();
  GPIO_InitTypeDef g = {0};
  g.Pin = GPIO_PIN_5 | GPIO_PIN_7; g.Mode = GPIO_MODE_AF_PP;
  g.Speed = GPIO_SPEED_FREQ_HIGH; HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_6; g.Mode = GPIO_MODE_INPUT; g.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &g);
  dma_init(&hdma_spi1_rx, DMA1_Channel2, DMA_PERIPH_TO_MEMORY, DMA_PRIORITY_VERY_HIGH);
  dma_init(&hdma_spi1_tx, DMA1_Channel3, DMA_MEMORY_TO_PERIPH, DMA_PRIORITY_HIGH);
  __HAL_LINKDMA(h, hdmarx, hdma_spi1_rx); __HAL_LINKDMA(h, hdmatx, hdma_spi1_tx);
}
void HAL_UART_MspInit(UART_HandleTypeDef *h) {
  if (h->Instance != USART1) return;
  __HAL_RCC_USART1_CLK_ENABLE();
  GPIO_InitTypeDef g = {0};
  g.Pin = GPIO_PIN_9; g.Mode = GPIO_MODE_AF_PP; g.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_10; g.Mode = GPIO_MODE_INPUT; g.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &g);
  dma_init(&hdma_usart1_tx, DMA1_Channel4, DMA_MEMORY_TO_PERIPH, DMA_PRIORITY_MEDIUM);
  __HAL_LINKDMA(h, hdmatx, hdma_usart1_tx);
}
void board_init(void) {
  HAL_Init();
  RCC_OscInitTypeDef o = {0}; RCC_ClkInitTypeDef c = {0};
  o.OscillatorType = RCC_OSCILLATORTYPE_HSE; o.HSEState = RCC_HSE_ON;
  o.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  o.PLL.PLLState = RCC_PLL_ON; o.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  o.PLL.PLLMUL = RCC_PLL_MUL9; check(HAL_RCC_OscConfig(&o));
  c.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  c.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; c.AHBCLKDivider = RCC_SYSCLK_DIV1;
  c.APB1CLKDivider = RCC_HCLK_DIV2; c.APB2CLKDivider = RCC_HCLK_DIV1;
  check(HAL_RCC_ClockConfig(&c, FLASH_LATENCY_2));
  __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_DMA1_CLK_ENABLE();
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
  GPIO_InitTypeDef g = {0};
  g.Pin = GPIO_PIN_4; g.Mode = GPIO_MODE_OUTPUT_PP; g.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &g);
  g.Pin = GPIO_PIN_13; g.Speed = GPIO_SPEED_FREQ_LOW; HAL_GPIO_Init(GPIOC, &g);
  g.Pin = GPIO_PIN_0; g.Mode = GPIO_MODE_IT_RISING; g.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &g);
  hspi1.Instance = SPI1; hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES; hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_HIGH; hspi1.Init.CLKPhase = SPI_PHASE_2EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT; hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_128;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB; hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE; hspi1.Init.CRCPolynomial = 10;
  check(HAL_SPI_Init(&hspi1));
  huart1.Instance = USART1; huart1.Init.BaudRate = APP_UART_BAUD;
  huart1.Init.WordLength = UART_WORDLENGTH_8B; huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE; huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE; huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  check(HAL_UART_Init(&huart1));
  HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1, 0); HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
  HAL_NVIC_SetPriority(DMA1_Channel3_IRQn, 1, 0); HAL_NVIC_EnableIRQ(DMA1_Channel3_IRQn);
  HAL_NVIC_SetPriority(EXTI0_IRQn, 2, 0); HAL_NVIC_EnableIRQ(EXTI0_IRQn);
  HAL_NVIC_SetPriority(DMA1_Channel4_IRQn, 3, 0); HAL_NVIC_EnableIRQ(DMA1_Channel4_IRQn);
  HAL_NVIC_SetPriority(USART1_IRQn, 3, 0); HAL_NVIC_EnableIRQ(USART1_IRQn);
}
void Error_Handler(void) {
  __disable_irq();
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);
  for (;;) { __NOP(); }
}

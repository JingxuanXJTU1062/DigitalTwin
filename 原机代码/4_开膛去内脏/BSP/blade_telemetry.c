#include "blade_telemetry.h"
#include "blade_poll.h"
#include "board.h"

#define BLADE_UART_ERRORS (USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE)

/* USART1 owns reply parsing. TIM4 and the main loop access the poll with IRQs masked. */
static BladePoll s_poll;
static volatile uint32_t s_millis;
static volatile uint32_t s_last_driver_rx;
static uint32_t s_last_report;
static uint16_t s_sequence;
static uint8_t s_query_index;
static uint8_t s_report_index;
static uint8_t s_report[BLADE_FRAME_SIZE];
static const uint8_t s_query[] = {BLADE_DRIVE_ADDRESS, BLADE_SPEED_COMMAND, BLADE_DRIVE_TAIL};

void BladeTelemetry_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef uart;
    RCC_ClocksTypeDef clocks;
    TIM_TimeBaseInitTypeDef timer;
    NVIC_InitTypeDef irq;
    uint32_t timer_hz;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3 | RCC_APB1Periph_TIM4, ENABLE);
    gpio.GPIO_Pin = GPIO_Pin_10;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOB, &gpio);
    USART_StructInit(&uart);
    uart.USART_BaudRate = 115200U;
    uart.USART_Mode = USART_Mode_Tx;
    USART_Init(USART3, &uart);
    USART_Cmd(USART3, ENABLE);

    irq.NVIC_IRQChannel = USART3_IRQn;
    irq.NVIC_IRQChannelCmd = ENABLE;
    irq.NVIC_IRQChannelPreemptionPriority = 2U;
    irq.NVIC_IRQChannelSubPriority = 0U;
    NVIC_Init(&irq);

    RCC_GetClocksFreq(&clocks);
    timer_hz = clocks.PCLK1_Frequency;
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != RCC_CFGR_PPRE1_DIV1) timer_hz *= 2U;
    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = (uint16_t)(timer_hz / 10000U - 1U);
    timer.TIM_Period = 9U;
    TIM_TimeBaseInit(TIM4, &timer);
    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    irq.NVIC_IRQChannel = TIM4_IRQn;
    irq.NVIC_IRQChannelPreemptionPriority = 1U;
    NVIC_Init(&irq);
    TIM_ITConfig(TIM4, TIM_IT_Update, ENABLE);
    TIM_Cmd(TIM4, ENABLE);
}

void BladeTelemetry_OpenIdleWindow(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    BladePoll_Open(&s_poll, s_millis);
    __set_PRIMASK(primask);
}

void BladeTelemetry_CloseIdleWindow(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    USART1->CR1 &= (uint16_t)~USART_CR1_TXEIE;
    BladePoll_Close(&s_poll);
    __set_PRIMASK(primask);
}

void BladeTelemetry_DriveUartIRQ(void)
{
    uint32_t status = USART1->SR;
    if (status & (USART_SR_RXNE | USART_SR_IDLE | BLADE_UART_ERRORS)) {
        uint8_t byte = (uint8_t)USART1->DR;
        if (status & BLADE_UART_ERRORS) {
            s_last_driver_rx = s_millis;
            s_poll.used = 0U;
        } else if (status & USART_SR_RXNE) {
            s_last_driver_rx = s_millis;
            BladePoll_Input(&s_poll, byte, s_last_driver_rx);
        }
    }

    if ((status & USART_SR_TXE) && (USART1->CR1 & USART_CR1_TXEIE)) {
        USART1->DR = s_query[s_query_index++];
        if (s_query_index == sizeof(s_query)) {
            USART1->CR1 &= (uint16_t)~USART_CR1_TXEIE;
            BladePoll_QuerySent(&s_poll, s_millis);
        }
    }
}

void TIM4_IRQHandler(void)
{
    uint32_t now, primask;
    uint8_t report_due;
    BladeSnapshot sample;
    if (TIM_GetITStatus(TIM4, TIM_IT_Update) == RESET) return;
    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    now = ++s_millis;

    report_due = (uint8_t)(now - s_last_report >= BLADE_REPORT_INTERVAL_MS &&
                           (USART3->SR & USART_SR_TC) && !(USART3->CR1 & USART_CR1_TXEIE));
    primask = __get_PRIMASK();
    __disable_irq();
    if (s_poll.idle_open &&
        (USART1->SR & (USART_SR_TC | USART_SR_RXNE | BLADE_UART_ERRORS)) == USART_SR_TC &&
        BladePoll_StartQuery(&s_poll, now, s_last_driver_rx)) {
        s_query_index = 0U;
        USART1->CR1 |= USART_CR1_TXEIE;
    }
    if (report_due) BladePoll_Snapshot(&s_poll, now, s_sequence++, &sample);
    __set_PRIMASK(primask);

    if (report_due) {
        s_last_report = now;
        BladeFrame_Build(s_report, &sample);
        s_report_index = 0U;
        USART3->CR1 |= USART_CR1_TXEIE;
    }
}

void USART3_IRQHandler(void)
{
    if ((USART3->SR & USART_SR_TXE) && (USART3->CR1 & USART_CR1_TXEIE)) {
        USART3->DR = s_report[s_report_index++];
        if (s_report_index == BLADE_FRAME_SIZE) USART3->CR1 &= (uint16_t)~USART_CR1_TXEIE;
    }
}

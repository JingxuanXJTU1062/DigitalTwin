#include "blade_telemetry.h"
#include "blade_poll.h"
#include "board.h"
#include "X_V5.h"
#include "motor_uart_rx.h"

#define BLADE_UART_ERRORS (USART_SR_ORE | USART_SR_NE | USART_SR_FE | USART_SR_PE)
/* 115200 8N1 delivers about 12 bytes/ms. Drain up to two ticks per idle service. */
#define BLADE_RX_SERVICE_LIMIT 24U

static BladePoll s_poll;
static volatile uint32_t s_millis;
static volatile uint32_t s_last_driver_rx;
/* As on the five-motor board, USART1 timestamps bytes; foreground consumes them. */
static MotorUartRx s_rx;
static uint32_t s_last_report;
static uint16_t s_sequence;
static uint8_t s_report_index;
static uint8_t s_report[BLADE_FRAME_SIZE];

volatile GuttingDriveFeedback g_gutting_drive[GUTTING_DRIVE_COUNT] = {
    {.age_ms = BLADE_AGE_UNKNOWN},
    {.age_ms = BLADE_AGE_UNKNOWN},
    {.age_ms = BLADE_AGE_UNKNOWN}
};
volatile uint32_t g_blade_query_count;
volatile uint32_t g_blade_rx_byte_count;
volatile uint32_t g_blade_rx_error_count;
volatile uint32_t g_blade_reply_count;
volatile int16_t g_blade_rpm_x10;
volatile uint8_t g_blade_valid;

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
    BladePoll_Close(&s_poll);
    __set_PRIMASK(primask);
}

void BladeTelemetry_DriveUartIRQ(void)
{
    uint32_t status = USART1->SR;
    uint8_t byte;
    if (!(status & (USART_SR_RXNE | USART_SR_IDLE | BLADE_UART_ERRORS))) return;
    byte = (uint8_t)USART1->DR;
    if (!(status & (USART_SR_RXNE | BLADE_UART_ERRORS))) return;

    s_last_driver_rx = s_millis;
    if (status & USART_SR_RXNE) ++g_blade_rx_byte_count;
    if (status & BLADE_UART_ERRORS) {
        MotorUartRx_MarkError(&s_rx);
        ++g_blade_rx_error_count;
        return;
    }
    if (!MotorUartRx_Push(&s_rx, byte, s_last_driver_rx)) ++g_blade_rx_error_count;
}

static void ProcessDriveRx(void)
{
    /* Bound each pass even if bytes continue arriving. TIM4 also snapshots s_poll. */
    uint16_t remaining = MotorUartRx_Count(&s_rx);
    uint32_t primask = __get_PRIMASK();
    if (remaining > BLADE_RX_SERVICE_LIMIT) remaining = BLADE_RX_SERVICE_LIMIT;
    for (;;) {
        uint8_t byte, address;
        uint32_t tick;
        __disable_irq();
        if (MotorUartRx_TakeError(&s_rx)) {
            BladePoll_Pause(&s_poll, s_millis);
            __set_PRIMASK(primask);
            return;
        }
        if (!remaining || !MotorUartRx_Pop(&s_rx, &byte, &tick)) {
            __set_PRIMASK(primask);
            return;
        }
        address = BladePoll_Input(&s_poll, byte, tick);
        if (address) {
            ++g_gutting_drive[address - 1U].reply_count;
            if (address == BLADE_DRIVE_ADDRESS) ++g_blade_reply_count;
        }
        --remaining;
        __set_PRIMASK(primask);
    }
}

void BladeTelemetry_ServiceIdle(void)
{
    uint8_t address = 0U;
    uint32_t now, primask;
    ProcessDriveRx();
    primask = __get_PRIMASK();
    __disable_irq();
    now = s_millis;
    if (MotorUartRx_Count(&s_rx) == 0U &&
        (USART1->SR & (USART_SR_TC | USART_SR_RXNE | BLADE_UART_ERRORS)) == USART_SR_TC) {
        address = BladePoll_StartQuery(&s_poll, now, s_last_driver_rx);
    }
    __set_PRIMASK(primask);
    if (address) {
        X_V5_Read_Sys_Params(address, X_S_VEL);
        ++g_gutting_drive[address - 1U].query_count;
        if (address == BLADE_DRIVE_ADDRESS) ++g_blade_query_count;
    }
}

void TIM4_IRQHandler(void)
{
    uint32_t now;
    BladeSnapshot sample;
    if (TIM_GetITStatus(TIM4, TIM_IT_Update) == RESET) return;
    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    now = ++s_millis;

    if (now - s_last_report >= BLADE_REPORT_INTERVAL_MS) {
        uint8_t i;
        BladePoll_Snapshot(&s_poll, now, s_sequence, &sample);
        for (i = 0U; i < GUTTING_DRIVE_COUNT; ++i) {
            g_gutting_drive[i].rpm_x10 = s_poll.motor.rpm[i];
            g_gutting_drive[i].age_ms = s_poll.sample_age_ms[i];
            g_gutting_drive[i].valid = s_poll.sample_age_ms[i] <= BLADE_TIMEOUT_MS;
        }
        g_blade_rpm_x10 = sample.rpm;
        g_blade_valid = sample.status & BLADE_STATUS_VALID;
        if (!(USART3->SR & USART_SR_TC) || (USART3->CR1 & USART_CR1_TXEIE)) return;
        s_last_report = now;
        ++s_sequence;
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

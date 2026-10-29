#include "board.h"
#include "usart.h"
#include "X_V5.h"
#include "motor_poll.h"
#include "motor_telemetry.h"

static volatile uint32_t s_millis;
static MotorPoll s_poll;
static uint32_t s_last_send;
static uint16_t s_sequence;
volatile uint32_t g_motor_tx_count;
volatile uint32_t g_motor_tx_errors;

void TIM4_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM4, TIM_IT_Update) != RESET) {
        TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
        ++s_millis;
    }
}

void MotorTelemetry_Init(void)
{
    TIM_TimeBaseInitTypeDef timer;
    NVIC_InitTypeDef irq;
    RCC_ClocksTypeDef clocks;
    uint32_t timer_clock;
    RCC_GetClocksFreq(&clocks);
    timer_clock = clocks.PCLK1_Frequency;
    if (clocks.PCLK1_Frequency != clocks.HCLK_Frequency) timer_clock *= 2U;
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);
    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = (uint16_t)(timer_clock / 1000000U - 1U);
    timer.TIM_Period = 999U;
    TIM_TimeBaseInit(TIM4, &timer);
    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    irq.NVIC_IRQChannel = TIM4_IRQn;
    irq.NVIC_IRQChannelPreemptionPriority = 1U;
    irq.NVIC_IRQChannelSubPriority = 0U;
    irq.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&irq);
    TIM_ITConfig(TIM4, TIM_IT_Update, ENABLE);
    TIM_Cmd(TIM4, ENABLE);
    MotorPoll_Init(&s_poll, s_millis);
}

uint32_t MotorTelemetry_Millis(void) { return s_millis; }

void MotorTelemetry_ProcessRx(void)
{
    uint8_t byte;
    uint32_t received_ms;
    if (usart_TakeRxError()) MotorPoll_Pause(&s_poll, s_millis);
    while (usart_ReadByte(&byte, &received_ms)) MotorPoll_Input(&s_poll, byte, received_ms);
}

void MotorTelemetry_ControlSent(void) { MotorPoll_Pause(&s_poll, s_millis); }

uint8_t MotorTelemetry_BusReady(void)
{
    return (USART1->SR & USART_FLAG_TC) &&
        (!s_poll.pending || (uint32_t)(s_millis - s_poll.last_query_ms) > MOTOR_REPLY_TIMEOUT_MS);
}

void MotorTelemetry_Task(uint8_t flags, uint8_t allow_query)
{
    uint32_t now = s_millis;
    uint8_t address;
    MotorSnapshot sample;
    uint8_t frame[MOTOR_FRAME_SIZE];
    if (allow_query) {
        address = MotorPoll_Next(&s_poll, now);
        if (address) X_V5_Read_Sys_Params(address, X_S_VEL);
    }
    if ((uint32_t)(now - s_last_send) < 100U) return;
    s_last_send = now;
    MotorPoll_Snapshot(&s_poll, now, flags, s_sequence++, &sample);
    MotorFrame_Build(frame, &sample);
    if (usart2_SendFrame(frame, MOTOR_FRAME_SIZE)) ++g_motor_tx_count;
    else ++g_motor_tx_errors;
}

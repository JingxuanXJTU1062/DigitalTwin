#include "board.h"
#include "X_V5.h"
#include "Motor.h"
#include "ttp223.h"
#include "motor_frame.h"
#include "motor_telemetry.h"

enum { DESCALE_STOPPED, DESCALE_STARTING, DESCALE_RUNNING, DESCALE_STOPPING };
static uint8_t s_state, s_phase, s_stop_sent;
static uint32_t s_step_tick;
static const uint16_t s_speed[5] = {300U, 2000U, 10000U, 20000U, 2000U};
static const uint8_t s_direction[5] = {0U, 0U, 1U, 0U, 1U};

/* One command at a time; retain the existing 200/20/10 ms motion intervals. */
static void Descale_Update(uint8_t requested, uint32_t now)
{
    uint32_t wait;
    if (!requested && (s_state == DESCALE_STARTING || s_state == DESCALE_RUNNING ||
                        (s_state == DESCALE_STOPPED && !s_stop_sent))) {
        Motor1_SetSpeed(0); Motor2_SetSpeed(0);
        s_state = DESCALE_STOPPING; s_phase = 0U; s_step_tick = now - 20U;
    }
    if (requested && s_state == DESCALE_STOPPED) {
        s_stop_sent = 0U; s_state = DESCALE_STARTING; s_phase = 0U; s_step_tick = now - 200U;
    }
    if (s_state == DESCALE_STOPPING) {
        if ((uint32_t)(now - s_step_tick) < 20U) return;
        if (!MotorTelemetry_BusReady()) return;
        s_step_tick = now;
        if (s_phase < 5U) {
            X_V5_Stop_Now((uint8_t)(s_phase + 1U), 0);
            MotorTelemetry_ControlSent(); ++s_phase;
        } else { s_state = DESCALE_STOPPED; s_stop_sent = 1U; }
    } else if (s_state == DESCALE_STARTING) {
        wait = s_phase == 6U ? 10U : 200U;
        if ((uint32_t)(now - s_step_tick) < wait) return;
        if (s_phase < 5U && !MotorTelemetry_BusReady()) return;
        s_step_tick = now;
        if (s_phase < 5U) {
            X_V5_Vel_Control((uint8_t)(s_phase + 1U), s_direction[s_phase], 65535U, s_speed[s_phase], 0);
            MotorTelemetry_ControlSent();
        } else if (s_phase == 5U) Motor1_SetSpeed(20);
        else { Motor2_SetSpeed(-20); s_state = DESCALE_RUNNING; }
        ++s_phase;
    }
}

int main(void)
{
    uint8_t enabled = 0U, ready = 0U;
    uint32_t enable_tick = 0U;
    board_init(); Motor_Init(); TTP223_Init(); MotorTelemetry_Init();
    while (1) {
        uint32_t now = MotorTelemetry_Millis();
        uint8_t requested = TTP223_ReadState() ? 1U : 0U;
        uint8_t flags = requested ? MOTOR_FLAG_REQUESTED : 0U;
        MotorTelemetry_ProcessRx();
        /* Original startup: 3 s settling, then 5 enables spaced 100 ms apart. */
        if (!ready && now >= 3000U) {
            if (enabled < 5U && (enabled == 0U || (uint32_t)(now - enable_tick) >= 100U)) {
                X_V5_En_Control((uint8_t)(++enabled), 1, 0);
                MotorTelemetry_ControlSent(); enable_tick = now;
            } else if (enabled == 5U && (uint32_t)(now - enable_tick) >= 100U) ready = 1U;
        }
        if (ready) Descale_Update(requested, now);
        if (s_state == DESCALE_RUNNING) flags |= MOTOR_FLAG_RUNNING;
        if (!ready || s_state == DESCALE_STARTING || s_state == DESCALE_STOPPING) flags |= MOTOR_FLAG_TRANSITION;
        MotorTelemetry_Task(flags, (uint8_t)(ready && s_state != DESCALE_STOPPING));
    }
}

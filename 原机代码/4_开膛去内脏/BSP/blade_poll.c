#include "blade_poll.h"

#define BLADE_IDLE_WINDOW_MS 100U
#define BLADE_BUS_GUARD_MS 20U
#define BLADE_QUERY_TX_BUDGET_MS 2U

void BladePoll_Open(BladePoll *poll, uint32_t now)
{
    poll->idle_started_ms = now;
    poll->idle_open = 1U;
    poll->queried = 0U;
}

void BladePoll_Close(BladePoll *poll)
{
    poll->idle_open = 0U;
    poll->motor.pending = 0U;
    poll->motor.used = 0U;
}

uint8_t BladePoll_StartQuery(BladePoll *poll, uint32_t now, uint32_t last_bus_rx)
{
    uint8_t address;
    uint32_t elapsed = now - poll->idle_started_ms;
    /* Keep a full guard before returning control to the existing senders. */
    const uint32_t latest_start = BLADE_IDLE_WINDOW_MS - BLADE_QUERY_TX_BUDGET_MS
                                  - MOTOR_REPLY_TIMEOUT_MS - BLADE_BUS_GUARD_MS;
    if (!poll->idle_open || poll->queried || elapsed < BLADE_BUS_GUARD_MS ||
        elapsed > latest_start || now - last_bus_rx < BLADE_BUS_GUARD_MS) {
        return 0U;
    }
    /* Poll diagnostic feedback in the order 2, 3 (blade), 1. */
    if (!poll->motor.has_query) poll->motor.next_address = 2U;
    else if (poll->motor.next_address > GUTTING_DRIVE_COUNT) poll->motor.next_address = 1U;
    address = MotorPoll_Next(&poll->motor, now);
    if (address) poll->queried = 1U;
    return address;
}

void BladePoll_Pause(BladePoll *poll, uint32_t now)
{
    MotorPoll_Pause(&poll->motor, now);
}

uint8_t BladePoll_Input(BladePoll *poll, uint8_t byte, uint32_t received_ms)
{
    uint8_t address = poll->motor.pending;
    if (!address) return 0U;
    MotorPoll_Input(&poll->motor, byte, received_ms);
    if (poll->motor.pending) return 0U;
    poll->age_updated_ms[address - 1U] = received_ms;
    poll->sample_age_ms[address - 1U] = 0U;
    return address;
}

void BladePoll_Snapshot(BladePoll *poll, uint32_t now, uint16_t sequence,
                        BladeSnapshot *sample)
{
    uint8_t i;
    for (i = 0U; i < GUTTING_DRIVE_COUNT; ++i) {
        if (poll->motor.seen & (1U << i)) {
            poll->sample_age_ms[i] = BladeAge_Add(poll->sample_age_ms[i], now - poll->age_updated_ms[i]);
            poll->age_updated_ms[i] = now;
        } else {
            poll->sample_age_ms[i] = BLADE_AGE_UNKNOWN;
        }
    }
    sample->sequence = sequence;
    sample->rpm = poll->motor.rpm[BLADE_DRIVE_ADDRESS - 1U];
    sample->age_ms = poll->sample_age_ms[BLADE_DRIVE_ADDRESS - 1U];
    sample->status = sample->age_ms <= BLADE_TIMEOUT_MS ? BLADE_STATUS_VALID : 0U;
}

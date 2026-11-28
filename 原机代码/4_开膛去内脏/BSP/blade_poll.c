#include "blade_poll.h"
#include <string.h>

#define BLADE_IDLE_WINDOW_MS 100U
#define BLADE_REPLY_TIMEOUT_MS 20U
#define BLADE_BUS_GUARD_MS 20U
#define BLADE_QUERY_TX_BUDGET_MS 2U
#define BLADE_MAX_MAGNITUDE 30000U

void BladePoll_Open(BladePoll *poll, uint32_t now)
{
    poll->idle_started_ms = now;
    poll->idle_open = 1U;
    poll->queried = 0U;
}

void BladePoll_Close(BladePoll *poll)
{
    poll->idle_open = 0U;
    poll->pending = 0U;
    poll->used = 0U;
}

uint8_t BladePoll_StartQuery(BladePoll *poll, uint32_t now, uint32_t last_bus_rx)
{
    uint32_t elapsed = now - poll->idle_started_ms;
    /* Keep a full guard before returning control to the existing senders. */
    const uint32_t latest_start = BLADE_IDLE_WINDOW_MS - BLADE_QUERY_TX_BUDGET_MS
                                  - BLADE_REPLY_TIMEOUT_MS - BLADE_BUS_GUARD_MS;
    if (!poll->idle_open || poll->queried || elapsed < BLADE_BUS_GUARD_MS ||
        elapsed > latest_start || now - last_bus_rx < BLADE_BUS_GUARD_MS) {
        return 0U;
    }
    poll->queried = 1U;
    return 1U;
}

void BladePoll_QuerySent(BladePoll *poll, uint32_t now)
{
    poll->query_sent_ms = now;
    poll->pending = 1U;
    poll->used = 0U;
}

void BladePoll_Input(BladePoll *poll, uint8_t byte, uint32_t received_ms)
{
    uint16_t magnitude;
    const uint8_t *reply = poll->response;
    if (!poll->pending || received_ms - poll->query_sent_ms > BLADE_REPLY_TIMEOUT_MS) return;
    poll->response[poll->used++] = byte;
    if (poll->used < sizeof(poll->response)) return;

    magnitude = (uint16_t)(((uint16_t)reply[3] << 8) | reply[4]);
    if (reply[0] != BLADE_DRIVE_ADDRESS || reply[1] != BLADE_SPEED_COMMAND || reply[2] > 1U ||
        magnitude > BLADE_MAX_MAGNITUDE || reply[5] != BLADE_DRIVE_TAIL) {
        --poll->used;
        memmove(poll->response, poll->response + 1, poll->used);
        return;
    }
    poll->rpm = reply[2] ? -(int16_t)magnitude : (int16_t)magnitude;
    poll->age_updated_ms = received_ms;
    poll->sample_age_ms = 0U;
    poll->seen = 1U;
    poll->pending = 0U;
    poll->used = 0U;
}

void BladePoll_Snapshot(BladePoll *poll, uint32_t now, uint16_t sequence,
                        BladeSnapshot *sample)
{
    if (poll->seen) {
        poll->sample_age_ms = BladeAge_Add(poll->sample_age_ms, now - poll->age_updated_ms);
        poll->age_updated_ms = now;
    }
    sample->sequence = sequence;
    sample->rpm = poll->rpm;
    sample->age_ms = poll->seen ? poll->sample_age_ms : BLADE_AGE_UNKNOWN;
    sample->status = sample->age_ms <= BLADE_TIMEOUT_MS ? BLADE_STATUS_VALID : 0U;
}

#include "motor_poll.h"

void MotorPoll_Init(MotorPoll *p, uint32_t now)
{
    memset(p, 0, sizeof(*p));
    p->next_address = 1U;
    p->last_query_ms = now;
}

void MotorPoll_Pause(MotorPoll *p, uint32_t now)
{
    p->pending = 0U; p->used = 0U;
    p->quiet = 1U; p->quiet_ms = now;
}

uint8_t MotorPoll_Next(MotorPoll *p, uint32_t now)
{
    uint8_t address;
    if (p->pending && (uint32_t)(now - p->last_query_ms) > MOTOR_REPLY_TIMEOUT_MS)
        p->pending = 0U;
    if (p->quiet && (uint32_t)(now - p->quiet_ms) < MOTOR_REPLY_TIMEOUT_MS) return 0U;
    if (p->has_query && (uint32_t)(now - p->last_query_ms) < MOTOR_QUERY_SLOT_MS) return 0U;
    p->quiet = 0U;
    address = p->next_address;
    p->next_address = address == MOTOR_COUNT ? 1U : (uint8_t)(address + 1U);
    p->pending = address; p->used = 0U; p->last_query_ms = now; p->has_query = 1U;
    return address;
}

void MotorPoll_Input(MotorPoll *p, uint8_t byte, uint32_t received_ms)
{
    uint16_t magnitude;
    uint8_t index;
    if (!p->pending || (uint32_t)(received_ms - p->last_query_ms) > MOTOR_REPLY_TIMEOUT_MS) return;
    if (p->used == sizeof(p->window)) {
        memmove(p->window, p->window + 1, sizeof(p->window) - 1U);
        p->used--;
    }
    p->window[p->used++] = byte;
    if (p->used != sizeof(p->window) || p->window[0] != p->pending ||
        p->window[1] != 0x35U || p->window[2] > 1U || p->window[5] != 0x6BU) return;
    /* X firmware: address, 35, sign(0/1), magnitude big-endian (0.1 RPM), 6B. */
    magnitude = (uint16_t)(((uint16_t)p->window[3] << 8) | p->window[4]);
    if (magnitude > 30000U) return;
    index = (uint8_t)(p->pending - 1U);
    p->rpm[index] = p->window[2] ? (int16_t)-(int32_t)magnitude : (int16_t)magnitude;
    p->updated_ms[index] = received_ms;
    p->seen |= (uint8_t)(1U << index);
    p->pending = 0U; p->used = 0U;
}

void MotorPoll_Snapshot(const MotorPoll *p, uint32_t now, uint8_t flags,
                        uint16_t sequence, MotorSnapshot *out)
{
    uint8_t i;
    memset(out, 0, sizeof(*out));
    out->flags = flags; out->sequence = sequence;
    for (i = 0; i < MOTOR_COUNT; ++i) {
        uint32_t age = (uint32_t)(now - p->updated_ms[i]);
        out->rpm[i] = p->rpm[i];
        out->age_ms[i] = !(p->seen & (1U << i)) || age >= MOTOR_AGE_UNKNOWN ?
            MOTOR_AGE_UNKNOWN : (uint16_t)age;
        if ((p->seen & (1U << i)) && age <= MOTOR_TIMEOUT_MS) out->valid |= (uint8_t)(1U << i);
    }
}

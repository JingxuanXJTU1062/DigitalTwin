#ifndef MOTOR_FRAME_H
#define MOTOR_FRAME_H

#include <stdint.h>
#include <string.h>

/* Identical, self-contained wire contract in the three firmware projects. */
#define MOTOR_COUNT 5U
#define MOTOR_MODULE_ID 0x06U
#define MOTOR_PAYLOAD_SIZE 26U
#define MOTOR_FRAME_SIZE 31U
#define MOTOR_FRAME_VERSION 1U
#define MOTOR_TIMEOUT_MS 500U
#define MOTOR_AGE_UNKNOWN 65535U
#define MOTOR_FLAG_REQUESTED 0x01U
#define MOTOR_FLAG_RUNNING 0x02U
#define MOTOR_FLAG_TRANSITION 0x04U

typedef struct {
    uint8_t flags;
    uint16_t sequence;
    uint8_t valid;
    int16_t rpm[MOTOR_COUNT]; /* signed 0.1 RPM, NOT Hall mrad/s */
    uint16_t age_ms[MOTOR_COUNT];
} MotorSnapshot;

typedef struct {
    MotorSnapshot sample;
    uint32_t received_ms;
    uint8_t seen;
} MotorCache;

static uint16_t Motor_ReadLE16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void Motor_WriteLE16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void MotorFrame_Build(uint8_t frame[MOTOR_FRAME_SIZE], const MotorSnapshot *s)
{
    uint8_t i, x = 0U;
    frame[0] = 0xAAU; frame[1] = 0x55U;
    frame[2] = MOTOR_MODULE_ID; frame[3] = MOTOR_PAYLOAD_SIZE;
    frame[4] = MOTOR_FRAME_VERSION; frame[5] = s->flags;
    Motor_WriteLE16(frame + 6, s->sequence);
    frame[8] = (uint8_t)(s->valid & 0x1FU); frame[9] = 0U;
    for (i = 0U; i < MOTOR_COUNT; ++i) {
        Motor_WriteLE16(frame + 10U + 2U * i, (uint16_t)s->rpm[i]);
        Motor_WriteLE16(frame + 20U + 2U * i, s->age_ms[i]);
    }
    for (i = 2U; i < MOTOR_FRAME_SIZE - 1U; ++i) x ^= frame[i];
    frame[MOTOR_FRAME_SIZE - 1U] = x;
}

static uint8_t MotorFrame_Parse(const uint8_t *frame, MotorSnapshot *s)
{
    uint8_t i, x = 0U;
    uint16_t raw;
    if (frame == 0 || s == 0 || frame[0] != 0xAAU || frame[1] != 0x55U ||
        frame[2] != MOTOR_MODULE_ID || frame[3] != MOTOR_PAYLOAD_SIZE ||
        frame[4] != MOTOR_FRAME_VERSION || frame[9] != 0U || (frame[8] & 0xE0U)) return 0U;
    for (i = 2U; i < MOTOR_FRAME_SIZE - 1U; ++i) x ^= frame[i];
    if (x != frame[MOTOR_FRAME_SIZE - 1U]) return 0U;
    s->flags = frame[5]; s->sequence = Motor_ReadLE16(frame + 6); s->valid = frame[8];
    for (i = 0U; i < MOTOR_COUNT; ++i) {
        raw = Motor_ReadLE16(frame + 10U + 2U * i);
        s->rpm[i] = (int16_t)((raw & 0x8000U) ? ((int32_t)raw - 65536L) : (int32_t)raw);
        s->age_ms[i] = Motor_ReadLE16(frame + 20U + 2U * i);
        if (s->age_ms[i] > MOTOR_TIMEOUT_MS) s->valid &= (uint8_t)~(1U << i);
    }
    return 1U;
}

static void MotorCache_Store(MotorCache *cache, const MotorSnapshot *s, uint32_t received_ms)
{
    cache->sample = *s;
    cache->received_ms = received_ms;
    cache->seen = 1U;
}

static void MotorCache_Get(const MotorCache *cache, uint32_t now_ms, MotorSnapshot *out)
{
    uint8_t i;
    uint32_t elapsed;
    if (!cache->seen) {
        memset(out, 0, sizeof(*out));
        for (i = 0; i < MOTOR_COUNT; ++i) out->age_ms[i] = MOTOR_AGE_UNKNOWN;
        return;
    }
    *out = cache->sample;
    elapsed = (uint32_t)(now_ms - cache->received_ms);
    for (i = 0; i < MOTOR_COUNT; ++i) {
        uint16_t age = out->age_ms[i];
        out->age_ms[i] = elapsed >= (uint32_t)(MOTOR_AGE_UNKNOWN - age) ?
            MOTOR_AGE_UNKNOWN : (uint16_t)(age + elapsed);
        if (out->age_ms[i] > MOTOR_TIMEOUT_MS) out->valid &= (uint8_t)~(1U << i);
    }
}

#endif

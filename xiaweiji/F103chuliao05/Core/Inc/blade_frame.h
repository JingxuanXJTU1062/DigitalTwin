#ifndef BLADE_FRAME_H
#define BLADE_FRAME_H

#include <stdint.h>

#define BLADE_MODULE_ID           0x07U
#define BLADE_FRAME_VERSION       0x01U
#define BLADE_PAYLOAD_SIZE        8U
#define BLADE_FRAME_SIZE          13U
#define BLADE_REPORT_INTERVAL_MS  100U
#define BLADE_TIMEOUT_MS          500U
#define BLADE_AGE_UNKNOWN         0xFFFFU
#define BLADE_STATUS_VALID        0x01U
#define BLADE_STATUS_LINK_TIMEOUT 0x80U

typedef struct {
    uint16_t sequence;
    int16_t rpm;
    uint16_t age_ms;
    uint8_t status;
} BladeSnapshot;

typedef struct {
    BladeSnapshot sample;
    uint32_t age_updated_ms;
    uint16_t link_age_ms;
    uint8_t seen;
} BladeCache;

static inline uint16_t Blade_ReadLE16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static inline void Blade_WriteLE16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static inline uint16_t BladeAge_Add(uint16_t age, uint32_t elapsed)
{
    if (elapsed >= (uint32_t)(BLADE_AGE_UNKNOWN - age)) return BLADE_AGE_UNKNOWN;
    return (uint16_t)(age + elapsed);
}

static inline uint8_t BladeFrame_Checksum(const uint8_t frame[BLADE_FRAME_SIZE])
{
    uint8_t checksum = 0U;
    uint8_t i;
    for (i = 2U; i < BLADE_FRAME_SIZE - 1U; ++i) {
        checksum ^= frame[i];
    }
    return checksum;
}

static inline void BladeSnapshot_Expire(BladeSnapshot *sample)
{
    if (sample->age_ms > BLADE_TIMEOUT_MS || (sample->status & BLADE_STATUS_LINK_TIMEOUT)) {
        sample->status &= (uint8_t)~BLADE_STATUS_VALID;
    }
}

static inline void BladeFrame_Build(uint8_t frame[BLADE_FRAME_SIZE], const BladeSnapshot *sample)
{
    frame[0] = 0xAAU;
    frame[1] = 0x55U;
    frame[2] = BLADE_MODULE_ID;
    frame[3] = BLADE_PAYLOAD_SIZE;
    frame[4] = BLADE_FRAME_VERSION;
    frame[5] = sample->status;
    Blade_WriteLE16(frame + 6, sample->sequence);
    Blade_WriteLE16(frame + 8, (uint16_t)sample->rpm);
    Blade_WriteLE16(frame + 10, sample->age_ms);
    frame[12] = BladeFrame_Checksum(frame);
}

static inline uint8_t BladeFrame_Parse(const uint8_t frame[BLADE_FRAME_SIZE], BladeSnapshot *sample)
{
    uint16_t raw;
    if (frame[0] != 0xAAU || frame[1] != 0x55U || frame[2] != BLADE_MODULE_ID ||
        frame[3] != BLADE_PAYLOAD_SIZE || frame[4] != BLADE_FRAME_VERSION ||
        BladeFrame_Checksum(frame) != frame[12]) {
        return 0U;
    }
    raw = Blade_ReadLE16(frame + 8);
    sample->rpm = (int16_t)((raw & 0x8000U) ? (int32_t)raw - 65536L : (int32_t)raw);
    sample->sequence = Blade_ReadLE16(frame + 6);
    sample->age_ms = Blade_ReadLE16(frame + 10);
    sample->status = frame[5] & (BLADE_STATUS_VALID | BLADE_STATUS_LINK_TIMEOUT);
    BladeSnapshot_Expire(sample);
    return 1U;
}

static inline void BladeCache_Store(volatile BladeCache *cache, const BladeSnapshot *sample, uint32_t received_ms)
{
    cache->sample = *sample;
    cache->age_updated_ms = received_ms;
    cache->link_age_ms = 0U;
    cache->seen = 1U;
}

static inline uint8_t BladeCache_Snapshot(volatile BladeCache *cache, uint32_t now, BladeSnapshot *sample)
{
    uint32_t elapsed;
    if (!cache->seen) {
        sample->sequence = 0U;
        sample->rpm = 0;
        sample->age_ms = BLADE_AGE_UNKNOWN;
        sample->status = 0U;
        return 0U;
    }

    /* Keep both ages saturated across timer wraps until a new frame arrives. */
    elapsed = now - cache->age_updated_ms;
    cache->age_updated_ms = now;
    cache->sample.age_ms = BladeAge_Add(cache->sample.age_ms, elapsed);
    cache->link_age_ms = BladeAge_Add(cache->link_age_ms, elapsed);
    *sample = cache->sample;
    if (cache->link_age_ms > BLADE_TIMEOUT_MS) {
        sample->status |= BLADE_STATUS_LINK_TIMEOUT;
    }
    BladeSnapshot_Expire(sample);
    return 1U;
}

#endif

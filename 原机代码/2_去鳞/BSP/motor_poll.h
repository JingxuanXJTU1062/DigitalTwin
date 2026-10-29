#ifndef MOTOR_POLL_H
#define MOTOR_POLL_H
#include "motor_frame.h"

#define MOTOR_QUERY_SLOT_MS 40U
#define MOTOR_REPLY_TIMEOUT_MS 20U

typedef struct {
    int16_t rpm[MOTOR_COUNT];
    uint32_t updated_ms[MOTOR_COUNT];
    uint8_t seen;
    uint8_t next_address;
    uint8_t pending;
    uint32_t last_query_ms;
    uint32_t quiet_ms;
    uint8_t has_query;
    uint8_t quiet;
    uint8_t window[6];
    uint8_t used;
} MotorPoll;

void MotorPoll_Init(MotorPoll *p, uint32_t now);
void MotorPoll_Pause(MotorPoll *p, uint32_t now);
uint8_t MotorPoll_Next(MotorPoll *p, uint32_t now);
void MotorPoll_Input(MotorPoll *p, uint8_t byte, uint32_t received_ms);
void MotorPoll_Snapshot(const MotorPoll *p, uint32_t now, uint8_t flags,
                        uint16_t sequence, MotorSnapshot *out);
#endif

#ifndef BLADE_POLL_H
#define BLADE_POLL_H

#include "blade_frame.h"
#include "motor_poll.h"

#define BLADE_DRIVE_ADDRESS   0x03U
#define GUTTING_DRIVE_COUNT   3U

typedef struct {
    MotorPoll motor;
    uint32_t idle_started_ms;
    uint32_t age_updated_ms[GUTTING_DRIVE_COUNT];
    uint16_t sample_age_ms[GUTTING_DRIVE_COUNT];
    uint8_t idle_open;
    uint8_t queried;
} BladePoll;

void BladePoll_Open(BladePoll *poll, uint32_t now);
void BladePoll_Close(BladePoll *poll);
uint8_t BladePoll_StartQuery(BladePoll *poll, uint32_t now, uint32_t last_bus_rx);
void BladePoll_Pause(BladePoll *poll, uint32_t now);
uint8_t BladePoll_Input(BladePoll *poll, uint8_t byte, uint32_t received_ms);
void BladePoll_Snapshot(BladePoll *poll, uint32_t now, uint16_t sequence,
                        BladeSnapshot *sample);

#endif

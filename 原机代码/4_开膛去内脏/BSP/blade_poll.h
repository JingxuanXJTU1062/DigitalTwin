#ifndef BLADE_POLL_H
#define BLADE_POLL_H

#include "blade_frame.h"

#define BLADE_DRIVE_ADDRESS  0x03U
#define BLADE_SPEED_COMMAND  0x35U
#define BLADE_DRIVE_TAIL     0x6BU

typedef struct {
    uint32_t idle_started_ms;
    uint32_t query_sent_ms;
    uint32_t age_updated_ms;
    int16_t rpm;
    uint16_t sample_age_ms;
    uint8_t response[6];
    uint8_t used;
    uint8_t idle_open;
    uint8_t queried;
    uint8_t pending;
    uint8_t seen;
} BladePoll;

void BladePoll_Open(BladePoll *poll, uint32_t now);
void BladePoll_Close(BladePoll *poll);
uint8_t BladePoll_StartQuery(BladePoll *poll, uint32_t now, uint32_t last_bus_rx);
void BladePoll_QuerySent(BladePoll *poll, uint32_t now);
void BladePoll_Input(BladePoll *poll, uint8_t byte, uint32_t received_ms);
void BladePoll_Snapshot(BladePoll *poll, uint32_t now, uint16_t sequence,
                        BladeSnapshot *sample);

#endif

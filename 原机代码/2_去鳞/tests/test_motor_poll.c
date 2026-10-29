#include <assert.h>
#include "motor_poll.h"

static void feed(MotorPoll *poll, const uint8_t *data, unsigned size, uint32_t tick)
{
    unsigned i;
    for (i = 0; i < size; ++i) MotorPoll_Input(poll, data[i], tick);
}

int main(void)
{
    MotorPoll p;
    MotorSnapshot s;
    uint8_t positive[] = {1,0x35,0,1,0x2C,0x6B};
    uint8_t negative[] = {2,0x35,1,0x4E,0x20,0x6B};
    uint8_t ack[] = {1,0xF6,2,0x6B};
    uint8_t bad[] = {3,0x35,2,1,0x2C,0x6B};
    MotorPoll_Init(&p, 0);
    assert(MotorPoll_Next(&p, 0) == 1);
    feed(&p, ack, sizeof(ack), 1);
    feed(&p, positive, sizeof(positive), 2);
    MotorPoll_Snapshot(&p, 10, 3, 9, &s);
    assert(s.valid == 1 && s.rpm[0] == 300 && s.age_ms[0] == 8);
    assert(MotorPoll_Next(&p, 39) == 0);
    assert(MotorPoll_Next(&p, 40) == 2);
    feed(&p, negative, sizeof(negative), 41);
    MotorPoll_Snapshot(&p, 42, 3, 10, &s);
    assert(s.rpm[1] == -20000 && s.valid == 3);
    assert(MotorPoll_Next(&p, 80) == 3);
    feed(&p, bad, sizeof(bad), 81);
    MotorPoll_Snapshot(&p, 90, 0, 11, &s);
    assert(s.valid == 3);
    MotorPoll_Pause(&p, 90);
    assert(MotorPoll_Next(&p, 109) == 0);
    assert(MotorPoll_Next(&p, 120) == 4);
    MotorPoll_Snapshot(&p, 600, 0, 12, &s);
    assert(s.valid == 0 && s.age_ms[2] == 65535);
    /* Late replies and replies for other addresses cannot satisfy a query. */
    MotorPoll_Init(&p, 0);
    assert(MotorPoll_Next(&p, 0) == 1);
    feed(&p, negative, sizeof(negative), 1);
    feed(&p, positive, sizeof(positive), 30);
    MotorPoll_Snapshot(&p, 31, 0, 0, &s);
    assert(s.valid == 0);
    MotorPoll_Init(&p, 0xFFFFFFF0U);
    assert(MotorPoll_Next(&p, 0xFFFFFFF0U) == 1);
    feed(&p, positive, sizeof(positive), 0xFFFFFFF2U);
    MotorPoll_Snapshot(&p, 4, 0, 0, &s);
    assert(s.rpm[0] == 300 && s.age_ms[0] == 18);
    return 0;
}

#include <assert.h>
#include <string.h>
#include "motor_frame.h"

int main(void)
{
    MotorSnapshot s = {0}, parsed, out;
    MotorCache cache = {0};
    uint8_t frame[31];
    unsigned i;
    s.flags = 3; s.sequence = 0x1234; s.valid = 0x1F;
    s.rpm[0] = 300; s.rpm[1] = -20000; s.rpm[2] = 0;
    s.age_ms[0] = 100; s.age_ms[1] = 490; s.age_ms[2] = 0;
    MotorFrame_Build(frame, &s);
    assert(frame[2] == 6 && frame[3] == 26 && frame[4] == 1);
    assert(frame[6] == 0x34 && frame[7] == 0x12);
    assert(frame[10] == 0x2C && frame[11] == 1);
    assert(frame[12] == 0xE0 && frame[13] == 0xB1);
    assert(MotorFrame_Parse(frame, &parsed));
    assert(parsed.rpm[1] == -20000 && parsed.age_ms[1] == 490);
    frame[10] ^= 1; assert(!MotorFrame_Parse(frame, &parsed)); frame[10] ^= 1;
    frame[4] = 2; frame[30] ^= 3; assert(!MotorFrame_Parse(frame, &parsed));
    MotorCache_Get(&cache, 100, &out);
    assert(out.valid == 0 && out.age_ms[0] == 65535);
    MotorCache_Store(&cache, &s, 1000);
    MotorCache_Get(&cache, 1010, &out);
    assert(out.rpm[2] == 0 && (out.valid & 4));
    assert((out.valid & 2) != 0); /* age exactly 500 remains valid */
    MotorCache_Get(&cache, 1011, &out);
    assert((out.valid & 2) == 0 && out.age_ms[1] == 501);
    /* Relaying the same sample must accumulate, not reset, its age. */
    MotorCache_Store(&cache, &out, 1011);
    MotorCache_Get(&cache, 1600, &out);
    assert(out.valid == 0);
    MotorCache_Get(&cache, 90000, &out);
    for (i = 0; i < 5; ++i) assert(out.age_ms[i] == 65535);
    MotorCache_Store(&cache, &s, 0xFFFFFFF0U);
    MotorCache_Get(&cache, 4, &out);
    assert(out.age_ms[0] == 120);
    return 0;
}

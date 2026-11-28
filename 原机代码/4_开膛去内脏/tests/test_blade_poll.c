#include <assert.h>
#include "blade_poll.h"

static const uint8_t drive2[] = {2, 0x35, 0, 0x01, 0x2C, 0x6B};
static const uint8_t blade[] = {3, 0x35, 1, 0x3A, 0x98, 0x6B};
static const uint8_t blade_zero[] = {3, 0x35, 0, 0, 0, 0x6B};
static const uint8_t drive1_zero[] = {1, 0x35, 0, 0, 0, 0x6B};

static uint8_t receive(BladePoll *poll, const uint8_t *bytes, unsigned length, uint32_t tick)
{
    uint8_t accepted = 0U;
    unsigned i;
    for (i = 0U; i < length; ++i) {
        accepted = BladePoll_Input(poll, bytes[i], tick);
        if (i + 1U < length) assert(accepted == 0U);
    }
    return accepted;
}

static void next_window(BladePoll *poll, uint32_t start, uint8_t expected)
{
    BladePoll_Close(poll);
    BladePoll_Open(poll, start);
    assert(BladePoll_StartQuery(poll, start + 20U, start) == expected);
    assert(BladePoll_StartQuery(poll, start + 21U, start) == 0U);
}

static void test_round_robin_and_blade_output(void)
{
    BladePoll poll = {0};
    BladeSnapshot sample;
    const uint8_t bad_tail[] = {3, 0x35, 1, 0, 20, 0};

    assert(!BladePoll_StartQuery(&poll, 1000U, 900U));
    BladePoll_Open(&poll, 1000U);
    assert(!BladePoll_StartQuery(&poll, 1019U, 900U));
    assert(!BladePoll_StartQuery(&poll, 1020U, 1015U));
    assert(!receive(&poll, drive2, sizeof(drive2), 1020U));
    assert(!BladePoll_StartQuery(&poll, 1060U, 1000U));

    next_window(&poll, 1100U, 2U);
    assert(!receive(&poll, blade, sizeof(blade), 1122U));
    assert(receive(&poll, drive2, sizeof(drive2), 1123U) == 2U);
    BladePoll_Snapshot(&poll, 1130U, 1U, &sample);
    assert(poll.motor.rpm[1] == 300 && poll.sample_age_ms[1] == 7U);
    assert(poll.sample_age_ms[0] == BLADE_AGE_UNKNOWN && sample.age_ms == BLADE_AGE_UNKNOWN);
    assert(sample.status == 0U && sample.sequence == 1U);

    next_window(&poll, 1200U, 3U);
    assert(!receive(&poll, bad_tail, sizeof(bad_tail), 1224U));
    assert(!receive(&poll, blade, sizeof(blade), 1241U));  /* 21 ms after the query. */
    next_window(&poll, 1300U, 1U);
    assert(receive(&poll, drive1_zero, sizeof(drive1_zero), 1324U) == 1U);
    BladePoll_Snapshot(&poll, 1330U, 2U, &sample);
    assert(poll.sample_age_ms[0] == 6U && poll.sample_age_ms[1] == 207U);
    assert(poll.sample_age_ms[2] == BLADE_AGE_UNKNOWN && !sample.status);
    assert(!sample.rpm && sample.age_ms == BLADE_AGE_UNKNOWN);

    next_window(&poll, 1400U, 2U);  /* No response. The next window still advances. */
    next_window(&poll, 1500U, 3U);
    assert(receive(&poll, blade, sizeof(blade), 1540U) == 3U);  /* 20 ms is accepted. */
    assert(!receive(&poll, blade, sizeof(blade), 1540U));
    BladePoll_Snapshot(&poll, 2040U, 3U, &sample);
    assert(sample.rpm == -15000 && sample.age_ms == 500U && sample.status == 1U);
    BladePoll_Snapshot(&poll, 2041U, 4U, &sample);
    assert(sample.rpm == -15000 && sample.age_ms == 501U && !sample.status);

    next_window(&poll, 2100U, 1U);
    next_window(&poll, 2200U, 2U);
    assert(receive(&poll, drive2, sizeof(drive2), 2223U) == 2U);
    BladePoll_Snapshot(&poll, 2230U, 5U, &sample);
    assert(poll.sample_age_ms[1] == 7U && sample.age_ms == 690U && !sample.status);
    next_window(&poll, 2300U, 3U);
    assert(receive(&poll, blade_zero, sizeof(blade_zero), 2322U) == 3U);
    BladePoll_Snapshot(&poll, 2325U, 6U, &sample);
    assert(sample.rpm == 0 && sample.age_ms == 3U && sample.status == 1U);
}

static void test_uart_error_and_age_rollover(void)
{
    BladePoll poll = {0};
    BladeSnapshot sample;
    next_window(&poll, UINT32_MAX - 110U, 2U);
    assert(receive(&poll, drive2, sizeof(drive2), UINT32_MAX - 88U) == 2U);
    next_window(&poll, UINT32_MAX - 10U, 3U);
    assert(!receive(&poll, blade, 3U, 10U));
    BladePoll_Pause(&poll, 11U);
    assert(!receive(&poll, blade + 3U, 3U, 11U));
    assert(!receive(&poll, blade, sizeof(blade), 12U));
    BladePoll_Snapshot(&poll, 15U, 1U, &sample);
    assert(poll.sample_age_ms[1] == 104U && sample.age_ms == BLADE_AGE_UNKNOWN);

    next_window(&poll, 100U, 1U);
    assert(receive(&poll, drive1_zero, sizeof(drive1_zero), 121U) == 1U);
    next_window(&poll, 200U, 2U);
    next_window(&poll, 300U, 3U);
    assert(receive(&poll, blade, sizeof(blade), 322U) == 3U);
    BladePoll_Snapshot(&poll, 330U, 2U, &sample);
    assert(poll.sample_age_ms[0] == 209U && poll.sample_age_ms[1] == 419U);
    assert(sample.age_ms == 8U && sample.status == 1U);

    BladePoll_Snapshot(&poll, UINT32_MAX - 7U, 3U, &sample);
    BladePoll_Snapshot(&poll, 15U, 4U, &sample);
    assert(poll.sample_age_ms[0] == BLADE_AGE_UNKNOWN);
    assert(poll.sample_age_ms[1] == BLADE_AGE_UNKNOWN);
    assert(poll.sample_age_ms[2] == BLADE_AGE_UNKNOWN && !sample.status);
    next_window(&poll, 100U, 1U);
    assert(receive(&poll, drive1_zero, sizeof(drive1_zero), 122U) == 1U);
    BladePoll_Snapshot(&poll, 130U, 5U, &sample);
    assert(poll.sample_age_ms[0] == 8U && poll.sample_age_ms[1] == BLADE_AGE_UNKNOWN);
    assert(sample.age_ms == BLADE_AGE_UNKNOWN && !sample.status);
}

int main(void)
{
    test_round_robin_and_blade_output();
    test_uart_error_and_age_rollover();
    return 0;
}

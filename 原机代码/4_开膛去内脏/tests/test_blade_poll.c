#include <assert.h>
#include "blade_poll.h"

static void receive(BladePoll *poll, const uint8_t *bytes, unsigned length, uint32_t tick)
{
    unsigned i;
    for (i = 0; i < length; ++i) BladePoll_Input(poll, bytes[i], tick);
}

int main(void)
{
    BladePoll poll = {0};
    BladeSnapshot sample;
    const uint8_t negative[] = {3, 0x35, 1, 0x3A, 0x98, 0x6B};
    const uint8_t zero[] = {3, 0x35, 0, 0, 0, 0x6B};
    const uint8_t invalid[] = {2, 0x35, 0, 0, 0, 0x6B, 3, 0x35, 0, 0, 0, 0x00};

    assert(!BladePoll_StartQuery(&poll, 1000U, 900U));
    BladePoll_Open(&poll, 1000U);
    assert(!BladePoll_StartQuery(&poll, 1019U, 900U));
    assert(!BladePoll_StartQuery(&poll, 1020U, 1015U));
    assert(BladePoll_StartQuery(&poll, 1020U, 1000U));
    receive(&poll, negative, sizeof(negative), 1020U);  /* No request on the wire yet. */
    BladePoll_Snapshot(&poll, 1020U, 1U, &sample);
    assert(sample.status == 0U && sample.age_ms == 0xFFFFU);

    BladePoll_QuerySent(&poll, 1021U);
    receive(&poll, invalid, sizeof(invalid), 1030U);
    receive(&poll, negative, sizeof(negative), 1041U);
    assert(!BladePoll_StartQuery(&poll, 1041U, 1000U));
    BladePoll_Close(&poll);
    BladePoll_Snapshot(&poll, 1541U, 2U, &sample);
    assert(sample.rpm == -15000 && sample.age_ms == 500U && sample.status == 1U);
    BladePoll_Snapshot(&poll, 1542U, 3U, &sample);
    assert(sample.age_ms == 501U && sample.status == 0U);

    BladePoll_Open(&poll, 1600U);
    assert(!BladePoll_StartQuery(&poll, 1660U, 1600U));  /* Too late for a reply plus guard. */
    BladePoll_Close(&poll);
    BladePoll_Open(&poll, 1700U);
    assert(BladePoll_StartQuery(&poll, 1720U, 1700U));
    BladePoll_QuerySent(&poll, 1721U);
    receive(&poll, zero, sizeof(zero), 1742U);  /* A late reply must not reset the age. */
    BladePoll_Close(&poll);
    BladePoll_Snapshot(&poll, 1750U, 4U, &sample);
    assert(sample.rpm == -15000 && sample.status == 0U);

    BladePoll_Open(&poll, UINT32_MAX - 10U);
    assert(BladePoll_StartQuery(&poll, 9U, UINT32_MAX - 10U));
    BladePoll_QuerySent(&poll, 10U);
    receive(&poll, zero, sizeof(zero), 12U);
    BladePoll_Snapshot(&poll, 30U, 5U, &sample);
    assert(sample.rpm == 0 && sample.age_ms == 18U && sample.status == 1U);

    /* Continue servicing a disconnected driver through a complete 32-bit wrap. */
    BladePoll_Snapshot(&poll, 1000U, 6U, &sample);
    assert(sample.age_ms == 988U && sample.status == 0U);
    BladePoll_Snapshot(&poll, UINT32_MAX - 7U, 7U, &sample);
    BladePoll_Snapshot(&poll, 15U, 8U, &sample);
    assert(sample.age_ms == 0xFFFFU && sample.status == 0U);

    BladePoll_Close(&poll);
    BladePoll_Open(&poll, 40U);
    assert(BladePoll_StartQuery(&poll, 60U, 15U));
    BladePoll_QuerySent(&poll, 60U);
    receive(&poll, zero, sizeof(zero), 62U);
    BladePoll_Snapshot(&poll, 70U, 9U, &sample);
    assert(sample.age_ms == 8U && sample.status == 1U);
    return 0;
}

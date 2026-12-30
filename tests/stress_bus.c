#define _POSIX_C_SOURCE 200809L
#include "../include/c_agent_bus.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static double elapsed_sec(struct timespec a, struct timespec b) {
    return (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) * 1e-9;
}

int main(void) {
    const size_t arena_bytes = 64u * 1024u * 1024u;
    const size_t bus_cap     = 48u * 1024u * 1024u;
    const uint32_t iters     = 200000u;

    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, arena_bytes) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, bus_cap) == C_AGENT_OK);

    uint8_t payload[64];
    uint8_t expected[64];
    for (size_t i = 0; i < sizeof(payload); ++i) {
        uint8_t v = (uint8_t)(i * 7u + 3u);
        payload[i] = v;
        expected[i] = v;
    }

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    uint32_t pushed = 0;
    uint32_t popped = 0;

    for (uint32_t round = 0; round < 20u; ++round) {
        c_agent_bus_clear(&bus);
        uint32_t batch = iters / 20u;
        uint32_t round_pushed = 0;

        for (uint32_t i = 0; i < batch; ++i) {
            payload[0] = (uint8_t)(i & 0xFFu);
            int rc = c_agent_bus_push(&bus, (uint16_t)(i & 0xFFFFu), round, payload, sizeof(payload));
            if (rc != C_AGENT_OK) {
                break;
            }
            round_pushed++;
            pushed++;
        }

        c_agent_frame_hdr_t hdr;
        const void *out = NULL;
        uint32_t round_popped = 0;

        while (c_agent_bus_pop(&bus, &hdr, &out) == C_AGENT_OK) {
            expected[0] = (uint8_t)(round_popped & 0xFFu);
            assert(hdr.magic == C_AGENT_FRAME_MAGIC);
            assert(hdr.version == C_AGENT_ABI_VERSION);
            assert(hdr.msg_type == (uint16_t)(round_popped & 0xFFFFu));
            assert(hdr.flags == round);
            assert(hdr.payload_len == sizeof(expected));
            assert(out != NULL);
            assert(memcmp(out, expected, sizeof(expected)) == 0);
            round_popped++;
            popped++;
        }

        assert(round_popped == round_pushed);
        assert(bus.count == 0);
    }

    clock_gettime(CLOCK_MONOTONIC, &t1);
    double dt = elapsed_sec(t0, t1);
    double ops_per_sec = (dt > 0.0) ? ((double)(pushed + popped) / dt) : 0.0;

    c_agent_arena_destroy(&arena);
    printf("STRESS_BUS_OK pushed=%u popped=%u sec=%.3f ops_per_sec=%.0f\n",
           pushed, popped, dt, ops_per_sec);
    return 0;
}

#include "c_agent_bus.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 262144u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 131072u) == C_AGENT_OK);

    char payload[512];
    memset(payload, 0x5A, sizeof(payload));

    for (int cycle = 0; cycle < 5000; ++cycle) {
        assert(c_agent_bus_push(&bus, 1u, 0u, payload, sizeof(payload)) == C_AGENT_OK);
        c_agent_bus_mark_t mark;
        c_agent_bus_mark(&bus, &mark);

        assert(c_agent_bus_push(&bus, 2u, 0u, payload, 128u) == C_AGENT_OK);
        assert(c_agent_bus_restore(&bus, &mark) == C_AGENT_OK);

        c_agent_bus_clear(&bus);
        assert(c_agent_bus_restore(&bus, &mark) == C_AGENT_ERR_IO);

        assert(c_agent_bus_push(&bus, 3u, 0u, payload, 64u) == C_AGENT_OK);
        c_agent_frame_hdr_t hdr;
        const void *out = NULL;
        assert(c_agent_bus_pop(&bus, &hdr, &out) == C_AGENT_OK);
        assert(c_agent_bus_restore(&bus, &mark) == C_AGENT_ERR_IO);
    }

    c_agent_arena_destroy(&arena);
    printf("HEAVY_GEN_STRESS_OK cycles=5000\n");
    return 0;
}

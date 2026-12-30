#include "c_agent_bridge.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 65536u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 32768u) == C_AGENT_OK);

    uint32_t pushed = 99u;

    c_agent_run_result_t bad_ptr;
    memset(&bad_ptr, 0, sizeof(bad_ptr));
    bad_ptr.output_len = 16u;
    bad_ptr.output = NULL;
    int rc = c_agent_bridge_publish_result(&bus, &bad_ptr, &pushed);
    assert(rc == C_AGENT_ERR_INVALID_ARG);
    assert(pushed == 0u);

    char dummy = 'x';
    c_agent_run_result_t overflow_res;
    memset(&overflow_res, 0, sizeof(overflow_res));
    overflow_res.output_len = SIZE_MAX;
    overflow_res.output = &dummy;
    pushed = 99u;
    rc = c_agent_bridge_publish_result(&bus, &overflow_res, &pushed);
    assert(rc == C_AGENT_ERR_BOUNDS);
    assert(pushed == 0u);

    c_agent_arena_destroy(&arena);
    printf("BRIDGE_OVERFLOW_OK\n");
    return 0;
}

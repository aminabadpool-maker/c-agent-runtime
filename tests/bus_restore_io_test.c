#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "c_agent_abi.h"
#include "c_agent_arena.h"
#include "c_agent_bridge.h"
#include "c_agent_bus.h"

int main(void) {
    c_agent_arena_t arena;
    c_agent_bus_t bus;

    assert(c_agent_arena_init(&arena, 64u * 1024u) == 0);
    assert(c_agent_bus_init(&bus, &arena, 16u * 1024u) == C_AGENT_OK);

    const char first_msg[] = "frame-1";
    const char second_msg[] = "frame-2";
    assert(c_agent_bus_push(&bus, C_AGENT_MSG_RUN_CHUNK, 0u,
                            first_msg, (uint32_t)sizeof(first_msg)) == C_AGENT_OK);

    c_agent_bus_mark_t mark;
    c_agent_bus_mark(&bus, &mark);

    assert(c_agent_bus_push(&bus, C_AGENT_MSG_RUN_CHUNK, C_AGENT_CHUNK_FLAG_FINAL,
                            second_msg, (uint32_t)sizeof(second_msg)) == C_AGENT_OK);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(payload != NULL && strcmp((const char *)payload, first_msg) == 0);

    int rc = c_agent_bus_restore(&bus, &mark);
    assert(rc == C_AGENT_ERR_IO);

    assert(bus.count == 1u);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(payload != NULL && strcmp((const char *)payload, second_msg) == 0);

    printf("RESTORE_IO_ERR_OK rc=%d\n", rc);

    c_agent_arena_destroy(&arena);
    return 0;
}

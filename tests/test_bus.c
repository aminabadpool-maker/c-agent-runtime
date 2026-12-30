#include "../include/c_agent_bus.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 8192) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 4096) == C_AGENT_OK);

    const char msg[] = "ping-agent";
    assert(c_agent_bus_push(&bus, 1, 0, msg, (uint32_t)sizeof(msg)) == C_AGENT_OK);
    assert(c_agent_bus_push(&bus, 2, 1, NULL, 0) == C_AGENT_OK);

    /* Reject oversized payload and NULL payload with non-zero length */
    assert(c_agent_bus_push(&bus, 1, 0, msg, C_AGENT_MAX_MSG_BYTES + 1u) == C_AGENT_ERR_BOUNDS);
    assert(c_agent_bus_push(&bus, 1, 0, NULL, 4u) == C_AGENT_ERR_INVALID_ARG);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;

    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == 1);
    assert(strcmp((const char *)payload, msg) == 0);

    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.payload_len == sizeof(msg));

    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == 2 && hdr.flags == 1 && payload == NULL);
    assert(bus.count == 0);

    /* Corrupt magic byte and verify rejection */
    assert(c_agent_bus_push(&bus, 3, 0, "ok", 3) == C_AGENT_OK);
    bus.base[bus.read_pos] ^= 0xFFu;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_IO);

    c_agent_bus_clear(&bus);
    assert(c_agent_bus_push(&bus, 4, 0, "abi", 4) == C_AGENT_OK);
    c_agent_frame_hdr_t bad_hdr;
    memcpy(&bad_hdr, bus.base + bus.read_pos, sizeof(bad_hdr));
    bad_hdr.version = (uint16_t)(C_AGENT_ABI_VERSION + 1u);
    memcpy(bus.base + bus.read_pos, &bad_hdr, sizeof(bad_hdr));
    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_ERR_IO);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_IO);

    c_agent_bus_clear(&bus);
    c_agent_arena_destroy(&arena);

    printf("BUS_OK\n");
    return 0;
}

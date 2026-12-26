#include "../include/c_agent_bridge.h"
#include <assert.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void drain_bus_all(c_agent_bus_t *bus) {
    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    while (c_agent_bus_pop(bus, &hdr, &payload) == C_AGENT_OK) {
    }
    /* frame_bus is linear (write_pos is not reclaimed on pop alone) */
    c_agent_bus_clear(bus);
}

static void verify_exact_sequence(c_agent_bus_t *bus,
                                  const c_agent_run_result_t *res,
                                  uint32_t expected_chunks,
                                  uint32_t expected_pushed) {
    (void)expected_pushed;
    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;

    assert(c_agent_bus_pop(bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    assert(hdr.payload_len == sizeof(c_agent_run_meta_frame_t));

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.exit_code == (int32_t)res->exit_code);
    assert(meta.term_signal == (int32_t)res->term_signal);
    assert(meta.timed_out == (uint32_t)(res->timed_out != 0));
    assert(meta.elapsed_ms == res->elapsed_ms);
    assert(meta.output_len == (uint64_t)res->output_len);
    assert(meta.chunk_count == expected_chunks);

    if (expected_chunks == 0u) {
        return;
    }

    uint8_t *rebuilt = (uint8_t *)malloc(res->output_len);
    assert(rebuilt != NULL);

    size_t off = 0;
    for (uint32_t i = 0; i < expected_chunks; ++i) {
        assert(c_agent_bus_pop(bus, &hdr, &payload) == C_AGENT_OK);
        assert(hdr.msg_type == C_AGENT_MSG_RUN_CHUNK);
        assert(hdr.payload_len <= C_AGENT_MAX_MSG_BYTES);
        assert((hdr.flags & 0x7FFFFFFFu) == i);

        int is_final = (hdr.flags & C_AGENT_CHUNK_FLAG_FINAL) != 0;
        assert(is_final == (i + 1u == expected_chunks));

        memcpy(rebuilt + off, payload, hdr.payload_len);
        off += hdr.payload_len;
    }

    assert(off == res->output_len);
    assert(memcmp(rebuilt, res->output, res->output_len) == 0);
    free(rebuilt);
}

static void test_boundary_sizes_and_flags(void) {
    const size_t sizes[4] = {
        C_AGENT_MAX_MSG_BYTES - 1u,
        C_AGENT_MAX_MSG_BYTES,
        C_AGENT_MAX_MSG_BYTES + 1u,
        3u * C_AGENT_MAX_MSG_BYTES
    };
    const uint32_t chunks[4] = {1u, 1u, 2u, 3u};

    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 8u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 4u * 1024u * 1024u) == C_AGENT_OK);

    for (size_t t = 0; t < 4u; ++t) {
        size_t len = sizes[t];
        char *buf = (char *)malloc(len);
        assert(buf != NULL);
        for (size_t i = 0; i < len; ++i) {
            buf[i] = (char)('a' + ((i * 7u + t * 13u) % 26u));
        }

        c_agent_run_result_t res = {
            .exit_code = (int)t,
            .term_signal = 0,
            .timed_out = 0,
            .elapsed_ms = 10u + (uint32_t)t,
            .output_len = len,
            .output = buf
        };

        uint32_t pushed = 0;
        assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
        assert(pushed == 1u + chunks[t]);

        verify_exact_sequence(&bus, &res, chunks[t], pushed);
        free(buf);
    }

    c_agent_arena_destroy(&arena);
}

static void test_partial_bounds_rollback_accounting(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 256u * 1024u) == 0);

    c_agent_bus_t bus;
    /* Enough for META + ~1 chunk, not enough for full 3-chunk payload */
    const size_t tight_cap = sizeof(c_agent_frame_hdr_t) + sizeof(c_agent_run_meta_frame_t) +
                             sizeof(c_agent_frame_hdr_t) + C_AGENT_MAX_MSG_BYTES + 64u;
    assert(c_agent_bus_init(&bus, &arena, tight_cap) == C_AGENT_OK);

    const size_t len = 2u * C_AGENT_MAX_MSG_BYTES + 512u;
    char *buf = (char *)malloc(len);
    assert(buf != NULL);
    memset(buf, 'Z', len);

    c_agent_run_result_t res = {
        .exit_code = 2,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 42,
        .output_len = len,
        .output = buf
    };

    uint32_t pushed = 999u;
    int rc = c_agent_bridge_publish_result(&bus, &res, &pushed);
    assert(rc == C_AGENT_ERR_BOUNDS);
    assert(pushed >= 1u && pushed < 4u);

    free(buf);
    c_agent_arena_destroy(&arena);
}

static void test_soak_mixed_states_and_null_guard(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 2u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 1u * 1024u * 1024u) == C_AGENT_OK);

    const size_t payload_len = C_AGENT_MAX_MSG_BYTES + 4096u;
    char *payload_buf = (char *)malloc(payload_len);
    assert(payload_buf != NULL);
    for (size_t i = 0; i < payload_len; ++i) {
        payload_buf[i] = (char)(i & 0xFFu);
    }

    for (uint32_t iter = 0; iter < 500u; ++iter) {
        uint32_t mode = iter % 4u;
        uint32_t pushed = 0;

        if (mode == 0u) {
            c_agent_run_result_t res = {
                .exit_code = 0,
                .term_signal = 0,
                .timed_out = 0,
                .elapsed_ms = iter,
                .output_len = payload_len,
                .output = payload_buf
            };
            int rc_soak = c_agent_bridge_publish_result(&bus, &res, &pushed);
            if (rc_soak != C_AGENT_OK) {
                fprintf(stderr, "SOAK_FAIL iter=%u rc=%d pushed=%u len=%zu\n",
                        iter, rc_soak, pushed, payload_len);
                abort();
            }
            assert(pushed == 3u);
            verify_exact_sequence(&bus, &res, 2u, pushed);
        } else if (mode == 1u) {
            c_agent_run_result_t res = {
                .exit_code = 124,
                .term_signal = SIGTERM,
                .timed_out = 1,
                .elapsed_ms = 5000u + iter,
                .output_len = 0,
                .output = NULL
            };
            assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
            assert(pushed == 1u);
            verify_exact_sequence(&bus, &res, 0u, pushed);
        } else if (mode == 2u) {
            c_agent_run_result_t res = {
                .exit_code = -1,
                .term_signal = SIGKILL,
                .timed_out = 0,
                .elapsed_ms = 15u + iter,
                .output_len = 0,
                .output = ""
            };
            assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
            assert(pushed == 1u);
            verify_exact_sequence(&bus, &res, 0u, pushed);
        } else {
            /* Current guard contract: output_len > 0 with NULL output falls back to META */
            c_agent_run_result_t res = {
                .exit_code = 1,
                .term_signal = 0,
                .timed_out = 0,
                .elapsed_ms = 7u,
                .output_len = 256u,
                .output = NULL
            };
            assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
            assert(pushed == 1u);

            c_agent_frame_hdr_t hdr;
            const void *payload = NULL;
            assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
            assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
            c_agent_run_meta_frame_t meta;
            memcpy(&meta, payload, sizeof(meta));
            assert(meta.chunk_count == 0u);
            assert(meta.output_len == 256u);
        }

        drain_bus_all(&bus);
    }

    assert(c_agent_bridge_publish_result(NULL, NULL, NULL) == C_AGENT_ERR_INVALID_ARG);

    free(payload_buf);
    c_agent_arena_destroy(&arena);
}

int main(void) {
    test_boundary_sizes_and_flags();
    test_partial_bounds_rollback_accounting();
    test_soak_mixed_states_and_null_guard();
    printf("BRIDGE_BRUTAL_OK\n");
    return 0;
}

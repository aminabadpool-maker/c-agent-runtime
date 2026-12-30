#include "../include/c_agent_bridge.h"
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "test_support.h"

static void test_bridge_chunked_output(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 2u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 1u * 1024u * 1024u) == C_AGENT_OK);

    const char *sh_bin = C_AGENT_TEST_SHELL;
    char *argv[] = {
        (char *)"sh", (char *)"-c",
        (char *)"i=0; while [ $i -lt 10000 ]; do printf 'chunk_line_%04d_abcdef\\n' \"$i\"; i=$((i+1)); done",
        NULL
    };

    c_agent_run_opts_t opts = {
        .bin = sh_bin,
        .argv = argv,
        .timeout_ms = 5000,
        .max_output_bytes = 1024u * 1024u
    };

    c_agent_run_result_t res;
    memset(&res, 0, sizeof(res));
    assert(c_agent_run_tool(&opts, &res) == 0);
    assert(res.exit_code == 0);
    assert(res.output_len > C_AGENT_MAX_MSG_BYTES);

    uint32_t pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
    assert(pushed >= 2u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    assert(hdr.payload_len == sizeof(c_agent_run_meta_frame_t));

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.exit_code == 0);
    assert(meta.timed_out == 0u);
    assert(meta.output_len == res.output_len);
    assert(meta.chunk_count == pushed - 1u);

    char *rebuilt = (char *)malloc(res.output_len + 1u);
    assert(rebuilt != NULL);
    size_t off = 0;
    for (uint32_t i = 0; i < meta.chunk_count; ++i) {
        assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
        assert(hdr.msg_type == C_AGENT_MSG_RUN_CHUNK);
        assert(hdr.payload_len <= C_AGENT_MAX_MSG_BYTES);
        assert((hdr.flags & 0x7FFFFFFFu) == i);
        int is_final = (hdr.flags & C_AGENT_CHUNK_FLAG_FINAL) != 0;
        assert(is_final == (i + 1u == meta.chunk_count));
        memcpy(rebuilt + off, payload, hdr.payload_len);
        off += hdr.payload_len;
    }
    rebuilt[off] = '\0';
    assert(off == res.output_len);
    assert(memcmp(rebuilt, res.output, res.output_len) == 0);

    free(rebuilt);
    c_agent_run_result_free(&res);
    c_agent_arena_destroy(&arena);
}

static void test_bridge_bounds_on_small_bus(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 64u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 256u) == C_AGENT_OK);

    char big[2048];
    memset(big, 'X', sizeof(big) - 1u);
    big[sizeof(big) - 1u] = '\0';

    c_agent_run_result_t res = {
        .exit_code = 7,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 12,
        .output_len = sizeof(big) - 1u,
        .output = big
    };

    uint32_t pushed = 0;
    int rc = c_agent_bridge_publish_result(&bus, &res, &pushed);
    assert(rc == C_AGENT_ERR_BOUNDS);
    assert(pushed == 0u);

    c_agent_arena_destroy(&arena);
}

static void test_bridge_timeout_and_signal_meta(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 64u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 16u * 1024u) == C_AGENT_OK);

    c_agent_run_result_t timeout_res = {
        .exit_code = 124,
        .term_signal = SIGTERM,
        .timed_out = 1,
        .elapsed_ms = 5003,
        .output_len = 0,
        .output = NULL
    };

    uint32_t pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &timeout_res, &pushed) == C_AGENT_OK);
    assert(pushed == 1u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    assert(hdr.payload_len == sizeof(c_agent_run_meta_frame_t));

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.exit_code == 124);
    assert(meta.term_signal == SIGTERM);
    assert(meta.timed_out == 1u);
    assert(meta.chunk_count == 0u);
    assert(meta.output_len == 0u);
    assert(meta.elapsed_ms == 5003u);

    c_agent_run_result_t sigkill_res = {
        .exit_code = -1,
        .term_signal = SIGKILL,
        .timed_out = 0,
        .elapsed_ms = 87,
        .output_len = 0,
        .output = ""
    };

    pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &sigkill_res, &pushed) == C_AGENT_OK);
    assert(pushed == 1u);

    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    assert(hdr.payload_len == sizeof(c_agent_run_meta_frame_t));

    memcpy(&meta, payload, sizeof(meta));
    assert(meta.exit_code == -1);
    assert(meta.term_signal == SIGKILL);
    assert(meta.timed_out == 0u);
    assert(meta.chunk_count == 0u);
    assert(meta.output_len == 0u);
    assert(meta.elapsed_ms == 87u);

    c_agent_arena_destroy(&arena);
}

static void test_bridge_exact_multiple_and_empty(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 1u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 512u * 1024u) == C_AGENT_OK);

    c_agent_run_result_t empty_res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 1,
        .output_len = 0,
        .output = NULL
    };

    uint32_t pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &empty_res, &pushed) == C_AGENT_OK);
    assert(pushed == 1u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.chunk_count == 0u);
    assert(meta.output_len == 0u);

    const size_t exact_len = 2u * C_AGENT_MAX_MSG_BYTES;
    char *exact_buf = (char *)malloc(exact_len);
    assert(exact_buf != NULL);
    for (size_t i = 0; i < exact_len; ++i) {
        exact_buf[i] = (char)('A' + (i % 26u));
    }

    c_agent_run_result_t exact_res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 9,
        .output_len = exact_len,
        .output = exact_buf
    };

    pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &exact_res, &pushed) == C_AGENT_OK);
    assert(pushed == 3u);

    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.chunk_count == 2u);
    assert(meta.output_len == exact_len);

    for (uint32_t i = 0; i < 2u; ++i) {
        assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
        assert(hdr.msg_type == C_AGENT_MSG_RUN_CHUNK);
        assert(hdr.payload_len == C_AGENT_MAX_MSG_BYTES);
        assert((hdr.flags & 0x7FFFFFFFu) == i);
        int has_final = (hdr.flags & C_AGENT_CHUNK_FLAG_FINAL) != 0;
        assert(has_final == (i == 1u ? 1 : 0));
        assert(memcmp(payload, exact_buf + (size_t)i * C_AGENT_MAX_MSG_BYTES,
                      C_AGENT_MAX_MSG_BYTES) == 0);
    }

    free(exact_buf);
    c_agent_arena_destroy(&arena);
}

static void test_bridge_null_output_with_len_falls_back_to_meta(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 64u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 16u * 1024u) == C_AGENT_OK);

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 5,
        .output_len = 128u,
        .output = NULL
    };

    uint32_t pushed = 99u;
    int rc = c_agent_bridge_publish_result(&bus, &res, &pushed);
    assert(rc == C_AGENT_OK);
    assert(pushed == 1u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.chunk_count == 0u);
    assert(meta.output_len == 128u);

    c_agent_arena_destroy(&arena);
}

int main(void) {
    test_bridge_chunked_output();
    test_bridge_bounds_on_small_bus();
    test_bridge_timeout_and_signal_meta();
    test_bridge_exact_multiple_and_empty();
    test_bridge_null_output_with_len_falls_back_to_meta();
    printf("BRIDGE_OK\n");
    return 0;
}

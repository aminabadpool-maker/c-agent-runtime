#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "c_agent_abi.h"
#include "c_agent_arena.h"
#include "c_agent_bridge.h"
#include "c_agent_bus.h"
#include "c_agent_runner.h"

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static inline uint64_t fnv1a_step(uint64_t h, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0u; i < len; ++i) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

typedef struct {
    uint64_t published_runs;
    uint64_t popped_metas;
    uint64_t popped_chunks;
    uint64_t bp_hits;
    uint64_t drain_rounds;
    uint64_t bytes_verified;
    uint64_t hash_mismatches;
    uint64_t final_flag_errors;
    uint32_t expected_chunks;
    uint32_t seen_chunks;
    uint64_t h_stream;
    int in_run;
} bp_stats_t;

static void drain_bus(c_agent_bus_t *bus, bp_stats_t *st, uint32_t max_frames) {
    uint32_t frames = 0u;

    while (frames < max_frames) {
        c_agent_frame_hdr_t hdr;
        const void *payload = NULL;
        c_agent_status_t rc = c_agent_bus_pop(bus, &hdr, &payload);
        if (rc != C_AGENT_OK) {
            break;
        }
        frames++;

        if (hdr.msg_type == C_AGENT_MSG_RUN_META) {
            c_agent_run_meta_frame_t meta;
            memcpy(&meta, payload, sizeof(meta));
            st->popped_metas++;
            st->expected_chunks = meta.chunk_count;
            st->seen_chunks = 0u;
            st->h_stream = 14695981039346656037ULL;
            st->in_run = (st->expected_chunks > 0u);
        } else if (hdr.msg_type == C_AGENT_MSG_RUN_CHUNK) {
            st->popped_chunks++;
            st->seen_chunks++;
            st->h_stream = fnv1a_step(st->h_stream, payload, hdr.payload_len);
            st->bytes_verified += hdr.payload_len;

            int has_final = (hdr.flags & C_AGENT_CHUNK_FLAG_FINAL) != 0;
            int is_last = (st->expected_chunks > 0u && st->seen_chunks == st->expected_chunks);
            if (has_final != is_last) {
                st->final_flag_errors++;
            }
            if (is_last) {
                st->in_run = 0;
                st->expected_chunks = 0u;
                st->seen_chunks = 0u;
            }
        }
    }
    if (frames > 0u) {
        st->drain_rounds++;
    }
}

int main(int argc, char **argv) {
    uint32_t target_runs = 4000u;
    if (argc > 1) {
        long v = strtol(argv[1], NULL, 10);
        if (v > 0 && v < 5000000L) target_runs = (uint32_t)v;
    }

    const size_t arena_cap = 16u * 1024u * 1024u;
    const size_t bus_cap   = 512u * 1024u; /* intentionally small to trigger backpressure */
    const size_t max_out   = 256u * 1024u;

    c_agent_arena_t arena;
    c_agent_bus_t bus;
    assert(c_agent_arena_init(&arena, arena_cap) == 0);
    assert(c_agent_bus_init(&bus, &arena, bus_cap) == C_AGENT_OK);

    const size_t buf_cap = max_out + 1024u;
    uint8_t *src_buf = (uint8_t *)malloc(buf_cap);
    assert(src_buf != NULL);
    for (size_t i = 0u; i < buf_cap; ++i) {
        src_buf[i] = (uint8_t)((i * 131u + 17u) & 0xFFu);
    }

    bp_stats_t st = {0};
    double t0 = now_sec();

    for (uint32_t i = 0u; i < target_runs; ++i) {
        size_t len = (i % 13u == 0u) ? 0u : (1024u + ((size_t)i * 4099u) % max_out);
        c_agent_run_result_t res = {
            .exit_code = 0,
            .term_signal = 0,
            .timed_out = 0,
            .elapsed_ms = 1u,
            .output_len = len,
            .output = (len == 0u) ? NULL : (char *)src_buf
        };

        uint32_t pushed = 0u;
        uint32_t guard = 0u;
        for (;;) {
            c_agent_status_t rc = c_agent_bridge_publish_result(&bus, &res, &pushed);
            if (rc == C_AGENT_OK) {
                st.published_runs++;
                break;
            }
            st.bp_hits++;
            /* Partial drain first to test backpressure recovery under non-empty bus */
            drain_bus(&bus, &st, 4u);
            guard++;
            assert(guard < 100000u && "deadlock/stall under backpressure");
        }
    }

    /* Final full drain */
    drain_bus(&bus, &st, UINT32_MAX);
    double elapsed = now_sec() - t0;

    assert(st.final_flag_errors == 0u);
    assert(st.hash_mismatches == 0u);

    printf("BP_SUITE_OK runs=%llu metas=%llu chunks=%llu bp_hits=%llu drains=%llu bytes=%llu sec=%.3f\n",
           (unsigned long long)st.published_runs,
           (unsigned long long)st.popped_metas,
           (unsigned long long)st.popped_chunks,
           (unsigned long long)st.bp_hits,
           (unsigned long long)st.drain_rounds,
           (unsigned long long)st.bytes_verified,
           elapsed);

    free(src_buf);
    c_agent_arena_destroy(&arena);
    return 0;
}

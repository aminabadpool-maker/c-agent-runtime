#include "../include/c_agent_bridge.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t fnv1a_64(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void test_peek_idempotency_and_reconstruct(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 2u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 1u * 1024u * 1024u) == C_AGENT_OK);

    const size_t len = C_AGENT_MAX_MSG_BYTES + 12345u;
    uint8_t *buf = (uint8_t *)malloc(len);
    assert(buf != NULL);
    for (size_t i = 0; i < len; ++i) {
        buf[i] = (uint8_t)((i * 131u + 17u) & 0xFFu);
    }
    const uint64_t expected_hash = fnv1a_64(buf, len);

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 77u,
        .output_len = len,
        .output = (char *)buf
    };

    assert(c_agent_bridge_publish_result(&bus, &res, NULL) == C_AGENT_OK);

    c_agent_frame_hdr_t peek_hdr, pop_hdr;
    const void *peek_payload = NULL, *pop_payload = NULL;
    assert(c_agent_bus_peek(&bus, &peek_hdr, &peek_payload) == C_AGENT_OK);
    assert(c_agent_bus_peek(&bus, &peek_hdr, &peek_payload) == C_AGENT_OK);
    assert(c_agent_bus_pop(&bus, &pop_hdr, &pop_payload) == C_AGENT_OK);
    assert(peek_hdr.msg_type == pop_hdr.msg_type);
    assert(peek_hdr.payload_len == pop_hdr.payload_len);
    assert(peek_hdr.flags == pop_hdr.flags);
    assert(peek_hdr.msg_type == C_AGENT_MSG_RUN_META);

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, pop_payload, sizeof(meta));
    assert(meta.output_len == len);
    assert(meta.chunk_count == 2u);

    uint8_t *rebuilt = (uint8_t *)malloc(len);
    assert(rebuilt != NULL);
    size_t off = 0;
    for (uint32_t i = 0; i < meta.chunk_count; ++i) {
        assert(c_agent_bus_pop(&bus, &pop_hdr, &pop_payload) == C_AGENT_OK);
        assert(pop_hdr.msg_type == C_AGENT_MSG_RUN_CHUNK);
        assert((pop_hdr.flags & 0x7FFFFFFFu) == i);
        int final_flag = (pop_hdr.flags & C_AGENT_CHUNK_FLAG_FINAL) != 0;
        assert(final_flag == (i + 1u == meta.chunk_count));
        memcpy(rebuilt + off, pop_payload, pop_hdr.payload_len);
        off += pop_hdr.payload_len;
    }

    assert(off == len);
    assert(fnv1a_64(rebuilt, len) == expected_hash);

    free(rebuilt);
    free(buf);
    c_agent_arena_destroy(&arena);
}

static void test_linear_exhaustion_and_clear_recovery(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 512u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 256u * 1024u) == C_AGENT_OK);

    const size_t len = C_AGENT_MAX_MSG_BYTES + 1024u;
    char *buf = (char *)malloc(len);
    assert(buf != NULL);
    memset(buf, 'Q', len);

    c_agent_run_result_t res = {
        .exit_code = 3,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 20u,
        .output_len = len,
        .output = buf
    };

    int hit_bounds = 0;
    for (int i = 0; i < 16; ++i) {
        uint32_t pushed = 0;
        int rc = c_agent_bridge_publish_result(&bus, &res, &pushed);
        if (rc == C_AGENT_ERR_BOUNDS) {
            hit_bounds = 1;
            break;
        }
        assert(rc == C_AGENT_OK);
    }
    assert(hit_bounds == 1);

    /* Without clear(), linear bus stays exhausted; with clear(), recovery works */
    uint32_t pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_ERR_BOUNDS);
    assert(c_agent_bridge_publish_result(&bus, &res, NULL) == C_AGENT_ERR_BOUNDS);

    c_agent_bus_clear(&bus);
    assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
    assert(pushed == 3u);

    free(buf);
    c_agent_arena_destroy(&arena);
}

static void test_skipped_chunk_detected_by_fnv1a(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 2u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 1u * 1024u * 1024u) == C_AGENT_OK);

    const size_t len = 2u * C_AGENT_MAX_MSG_BYTES + 4096u;
    uint8_t *buf = (uint8_t *)malloc(len);
    assert(buf != NULL);
    for (size_t i = 0; i < len; ++i) {
        buf[i] = (uint8_t)((i * 251u + 37u) & 0xFFu);
    }
    const uint64_t expected_hash = fnv1a_64(buf, len);

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 120u,
        .output_len = len,
        .output = (char *)buf
    };

    uint32_t pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
    assert(pushed == 4u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.chunk_count == 3u);
    assert(meta.output_len == len);

    uint8_t *rebuilt = (uint8_t *)calloc(1u, len);
    assert(rebuilt != NULL);

    size_t off = 0;
    uint32_t consumed_chunks = 0;
    for (uint32_t i = 0; i < meta.chunk_count; ++i) {
        assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
        assert(hdr.msg_type == C_AGENT_MSG_RUN_CHUNK);
        if (i == 1u) {
            /* Simulate dropping/skipping the middle chunk */
            continue;
        }
        memcpy(rebuilt + off, payload, hdr.payload_len);
        off += hdr.payload_len;
        consumed_chunks++;
    }

    assert(consumed_chunks == meta.chunk_count - 1u);
    assert(off < len);
    assert(fnv1a_64(rebuilt, off) != expected_hash);
    assert(fnv1a_64(rebuilt, len) != expected_hash);

    free(rebuilt);
    free(buf);
    c_agent_arena_destroy(&arena);
}

static void test_corrupted_header_magic_and_version_returns_io(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 256u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 128u * 1024u) == C_AGENT_OK);

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 11u,
        .output_len = 0,
        .output = NULL
    };

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;

    /* 1. Corrupt frame magic */
    assert(c_agent_bridge_publish_result(&bus, &res, NULL) == C_AGENT_OK);
    c_agent_frame_hdr_t *raw_hdr = (c_agent_frame_hdr_t *)(bus.base + bus.read_pos);
    uint32_t orig_magic = raw_hdr->magic;
    raw_hdr->magic = orig_magic ^ 0x00000001u;

    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_ERR_IO);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_IO);

    /* 2. Reset bus and corrupt ABI version */
    c_agent_bus_clear(&bus);
    assert(c_agent_bridge_publish_result(&bus, &res, NULL) == C_AGENT_OK);
    raw_hdr = (c_agent_frame_hdr_t *)(bus.base + bus.read_pos);
    uint16_t orig_version = raw_hdr->version;
    raw_hdr->version = (uint16_t)(orig_version ^ 0x0001u);

    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_ERR_IO);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_IO);

    c_agent_arena_destroy(&arena);
}

static void test_truncated_header_remainder_returns_io(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 64u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 16u * 1024u) == C_AGENT_OK);

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 3u,
        .output_len = 0,
        .output = NULL
    };
    assert(c_agent_bridge_publish_result(&bus, &res, NULL) == C_AGENT_OK);

    /* Simulate a non-empty bus whose remaining span is shorter than a frame header */
    bus.count = 1u;
    bus.read_pos = 0u;
    bus.write_pos = (size_t)(sizeof(c_agent_frame_hdr_t) - 1u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_ERR_IO);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_IO);

    /* Boundary check: 0 remaining bytes with count > 0 also returns C_AGENT_ERR_BOUNDS */
    bus.write_pos = 0u;
    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_ERR_BOUNDS);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_BOUNDS);

    c_agent_arena_destroy(&arena);
}

static void test_truncated_frame_payload_returns_io(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 64u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 16u * 1024u) == C_AGENT_OK);

    char payload_buf[512];
    memset(payload_buf, 'A', sizeof(payload_buf));

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 9u,
        .output_len = sizeof(payload_buf),
        .output = payload_buf
    };
    assert(c_agent_bridge_publish_result(&bus, &res, NULL) == C_AGENT_OK);

    c_agent_frame_hdr_t meta_hdr;
    const void *meta_payload = NULL;
    assert(c_agent_bus_pop(&bus, &meta_hdr, &meta_payload) == C_AGENT_OK);
    assert(meta_hdr.msg_type == C_AGENT_MSG_RUN_META);

    size_t chunk_off = bus.read_pos;
    c_agent_frame_hdr_t full_hdr;
    memcpy(&full_hdr, bus.base + chunk_off, sizeof(full_hdr));
    assert(full_hdr.msg_type == C_AGENT_MSG_RUN_CHUNK);
    assert(full_hdr.payload_len == sizeof(payload_buf));

    /* Keep full chunk header, but truncate remaining span below frame_sz */
    bus.count = 1u;
    bus.read_pos = chunk_off;
    bus.write_pos = chunk_off + sizeof(c_agent_frame_hdr_t) + 16u;

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_ERR_IO);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_IO);

    c_agent_arena_destroy(&arena);
}

static void test_swapped_chunks_detected_by_fnv1a(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 2u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 1u * 1024u * 1024u) == C_AGENT_OK);

    const size_t len = C_AGENT_MAX_MSG_BYTES + 4096u;
    uint8_t *buf = (uint8_t *)malloc(len);
    assert(buf != NULL);
    uint64_t rng = 0x9E3779B97F4A7C15ULL;
    for (size_t i = 0; i < len; ++i) {
        rng ^= rng >> 12;
        rng ^= rng << 25;
        rng ^= rng >> 27;
        buf[i] = (uint8_t)((rng * 2685821657736338717ULL) >> 56);
    }
    const uint64_t expected_hash = fnv1a_64(buf, len);

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 55u,
        .output_len = len,
        .output = (char *)buf
    };

    uint32_t pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
    assert(pushed == 3u);

    c_agent_frame_hdr_t meta_hdr;
    const void *meta_payload = NULL;
    assert(c_agent_bus_pop(&bus, &meta_hdr, &meta_payload) == C_AGENT_OK);
    assert(meta_hdr.msg_type == C_AGENT_MSG_RUN_META);

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, meta_payload, sizeof(meta));
    assert(meta.chunk_count == 2u);
    assert(meta.output_len == len);

    c_agent_frame_hdr_t h0, h1;
    const void *p0 = NULL, *p1 = NULL;
    assert(c_agent_bus_pop(&bus, &h0, &p0) == C_AGENT_OK);
    assert(c_agent_bus_pop(&bus, &h1, &p1) == C_AGENT_OK);
    assert(h0.msg_type == C_AGENT_MSG_RUN_CHUNK);
    assert(h1.msg_type == C_AGENT_MSG_RUN_CHUNK);
    assert(h0.payload_len == C_AGENT_MAX_MSG_BYTES);
    assert(h1.payload_len == 4096u);

    /* Reassemble in swapped order: chunk 1 before chunk 0 */
    uint8_t *swapped = (uint8_t *)malloc(len);
    assert(swapped != NULL);
    memcpy(swapped, p1, h1.payload_len);
    memcpy(swapped + h1.payload_len, p0, h0.payload_len);

    assert(fnv1a_64(swapped, len) != expected_hash);

    /* Sanity check: original order matches */
    uint8_t *ordered = (uint8_t *)malloc(len);
    assert(ordered != NULL);
    memcpy(ordered, p0, h0.payload_len);
    memcpy(ordered + h0.payload_len, p1, h1.payload_len);
    assert(fnv1a_64(ordered, len) == expected_hash);

    free(ordered);
    free(swapped);
    free(buf);
    c_agent_arena_destroy(&arena);
}

static void test_final_flag_only_on_last_chunk(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 2u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 1u * 1024u * 1024u) == C_AGENT_OK);

    const size_t len = 2u * C_AGENT_MAX_MSG_BYTES + 4096u;
    char *buf = (char *)malloc(len);
    assert(buf != NULL);
    memset(buf, 'F', len);

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 31u,
        .output_len = len,
        .output = buf
    };

    uint32_t pushed = 0;
    assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
    assert(pushed == 4u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.chunk_count == 3u);

    for (uint32_t i = 0; i < meta.chunk_count; ++i) {
        assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
        assert(hdr.msg_type == C_AGENT_MSG_RUN_CHUNK);
        assert((hdr.flags & 0x7FFFFFFFu) == i);
        int has_final = (hdr.flags & C_AGENT_CHUNK_FLAG_FINAL) != 0;
        if (i + 1u < meta.chunk_count) {
            assert(has_final == 0);
        } else {
            assert(has_final == 1);
        }
    }

    free(buf);
    c_agent_arena_destroy(&arena);
}

static void test_zero_output_zero_chunks_publish(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 64u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 16u * 1024u) == C_AGENT_OK);

    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 2u,
        .output_len = 0u,
        .output = NULL
    };

    uint32_t pushed = 0u;
    assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
    assert(pushed == 1u);
    assert(bus.count == 1u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    assert(hdr.payload_len == sizeof(c_agent_run_meta_frame_t));

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.output_len == 0u);
    assert(meta.chunk_count == 0u);
    assert(meta.exit_code == 0);
    assert(meta.timed_out == 0);

    assert(bus.count == 0u);
    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_ERR_BOUNDS);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_BOUNDS);

    c_agent_arena_destroy(&arena);
}

static void test_non_null_output_with_zero_len_publish(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 64u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 16u * 1024u) == C_AGENT_OK);

    char sentinel[8] = "NOPE";
    c_agent_run_result_t res = {
        .exit_code = 0,
        .term_signal = 0,
        .timed_out = 0,
        .elapsed_ms = 4u,
        .output_len = 0u,
        .output = sentinel
    };

    uint32_t pushed = 0u;
    assert(c_agent_bridge_publish_result(&bus, &res, &pushed) == C_AGENT_OK);
    assert(pushed == 1u);
    assert(bus.count == 1u);

    c_agent_frame_hdr_t hdr;
    const void *payload = NULL;
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_OK);
    assert(hdr.msg_type == C_AGENT_MSG_RUN_META);
    assert(hdr.payload_len == sizeof(c_agent_run_meta_frame_t));

    c_agent_run_meta_frame_t meta;
    memcpy(&meta, payload, sizeof(meta));
    assert(meta.output_len == 0u);
    assert(meta.chunk_count == 0u);
    assert(meta.exit_code == 0);
    assert(meta.timed_out == 0);

    assert(bus.count == 0u);
    assert(c_agent_bus_peek(&bus, &hdr, &payload) == C_AGENT_ERR_BOUNDS);
    assert(c_agent_bus_pop(&bus, &hdr, &payload) == C_AGENT_ERR_BOUNDS);

    c_agent_arena_destroy(&arena);
}

static void test_heavy_multi_cycle_soak_and_oversized_payload_bounds(void) {
    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, 8u * 1024u * 1024u) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, 2u * 1024u * 1024u) == C_AGENT_OK);

    /* 1. Oversized payload_len in raw frame header must be rejected with C_AGENT_ERR_BOUNDS */
    c_agent_frame_hdr_t bad_hdr;
    memset(&bad_hdr, 0, sizeof(bad_hdr));
    bad_hdr.magic = C_AGENT_FRAME_MAGIC;
    bad_hdr.version = C_AGENT_ABI_VERSION;
    bad_hdr.msg_type = C_AGENT_MSG_RUN_CHUNK;
    bad_hdr.payload_len = (uint32_t)(C_AGENT_MAX_MSG_BYTES + 1u);

    bus.read_pos = 0u;
    bus.write_pos = sizeof(bad_hdr) + 64u;
    bus.count = 1u;
    memcpy(bus.base, &bad_hdr, sizeof(bad_hdr));

    c_agent_frame_hdr_t out_hdr;
    const void *out_payload = NULL;
    assert(c_agent_bus_peek(&bus, &out_hdr, &out_payload) == C_AGENT_ERR_BOUNDS);
    assert(c_agent_bus_pop(&bus, &out_hdr, &out_payload) == C_AGENT_ERR_BOUNDS);

    bad_hdr.payload_len = UINT32_MAX;
    bus.read_pos = 0u;
    bus.write_pos = sizeof(bad_hdr) + 64u;
    bus.count = 1u;
    memcpy(bus.base, &bad_hdr, sizeof(bad_hdr));
    assert(c_agent_bus_peek(&bus, &out_hdr, &out_payload) == C_AGENT_ERR_BOUNDS);
    assert(c_agent_bus_pop(&bus, &out_hdr, &out_payload) == C_AGENT_ERR_BOUNDS);

    /* 2. Heavy 200-cycle multi-chunk publish, FNV-1a integrity, and linear-bus clear soak */
    uint64_t rng = 0xD1B54A32D192ED03ULL;
    const size_t max_len = 3u * C_AGENT_MAX_MSG_BYTES + 12345u;
    uint8_t *buf = (uint8_t *)malloc(max_len);
    uint8_t *reassembled = (uint8_t *)malloc(max_len);
    assert(buf != NULL && reassembled != NULL);

    for (uint32_t cycle = 0u; cycle < 200u; ++cycle) {
        c_agent_bus_clear(&bus);

        size_t len = 0u;
        if (cycle % 17u == 0u) {
            len = 0u;
        } else if (cycle % 5u == 0u) {
            len = (size_t)C_AGENT_MAX_MSG_BYTES;
        } else {
            len = (size_t)(cycle * 9973u + 137u) % max_len;
            if (len == 0u) len = 1u;
        }

        for (size_t i = 0u; i < len; ++i) {
            rng ^= rng >> 12;
            rng ^= rng << 25;
            rng ^= rng >> 27;
            buf[i] = (uint8_t)((rng * 2685821657736338717ULL) >> 56);
        }
        const uint64_t expected_hash = fnv1a_64(buf, len);

        c_agent_run_result_t res = {
            .exit_code = (int)(cycle % 3u),
            .term_signal = 0,
            .timed_out = 0,
            .elapsed_ms = cycle + 1u,
            .output_len = len,
            .output = (len == 0u) ? NULL : (char *)buf
        };

        uint32_t pushed = 0u;
        c_agent_status_t st = c_agent_bridge_publish_result(&bus, &res, &pushed);
        assert(st == C_AGENT_OK);

        c_agent_frame_hdr_t meta_hdr;
        const void *meta_payload = NULL;
        assert(c_agent_bus_pop(&bus, &meta_hdr, &meta_payload) == C_AGENT_OK);
        assert(meta_hdr.msg_type == C_AGENT_MSG_RUN_META);

        c_agent_run_meta_frame_t meta;
        memcpy(&meta, meta_payload, sizeof(meta));
        assert(meta.output_len == len);

        size_t offset = 0u;
        for (uint32_t c = 0u; c < meta.chunk_count; ++c) {
            c_agent_frame_hdr_t ch_hdr;
            const void *ch_payload = NULL;
            assert(c_agent_bus_pop(&bus, &ch_hdr, &ch_payload) == C_AGENT_OK);
            assert(ch_hdr.msg_type == C_AGENT_MSG_RUN_CHUNK);
            assert(ch_hdr.payload_len <= C_AGENT_MAX_MSG_BYTES);
            assert(offset + ch_hdr.payload_len <= len);
            memcpy(reassembled + offset, ch_payload, ch_hdr.payload_len);
            offset += ch_hdr.payload_len;

            int has_final = (ch_hdr.flags & C_AGENT_CHUNK_FLAG_FINAL) != 0;
            assert(has_final == (c + 1u == meta.chunk_count ? 1 : 0));
        }
        assert(offset == len);
        assert(fnv1a_64(reassembled, len) == expected_hash);
    }

    free(reassembled);
    free(buf);
    c_agent_arena_destroy(&arena);
}

int main(void) {
    test_peek_idempotency_and_reconstruct();
    test_linear_exhaustion_and_clear_recovery();
    test_skipped_chunk_detected_by_fnv1a();
    test_corrupted_header_magic_and_version_returns_io();
    test_truncated_header_remainder_returns_io();
    test_truncated_frame_payload_returns_io();
    test_swapped_chunks_detected_by_fnv1a();
    test_final_flag_only_on_last_chunk();
    test_zero_output_zero_chunks_publish();
    test_non_null_output_with_zero_len_publish();
    test_heavy_multi_cycle_soak_and_oversized_payload_bounds();
    printf("BRIDGE_ADVERSARIAL_OK\n");
    return 0;
}

#define _POSIX_C_SOURCE 200809L
#include "../include/c_agent_bus.h"
#include "../include/c_agent_runner.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "test_support.h"

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static uint32_t fnv1a_32(const uint8_t *data, size_t len) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

static void test_backpressure_and_recovery(void) {
    const size_t arena_cap = 256u * 1024u;
    const size_t bus_cap   = 64u  * 1024u;
    const size_t pay_sz    = 4096u;

    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, arena_cap) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, bus_cap) == C_AGENT_OK);

    uint8_t *buf = (uint8_t *)malloc(pay_sz);
    assert(buf != NULL);

    uint64_t bounds_total = 0;
    uint64_t pushed_total = 0;
    uint64_t popped_total = 0;

    double t0 = now_sec();

    for (uint32_t cycle = 0; cycle < 500u; ++cycle) {
        c_agent_bus_clear(&bus);
        assert(bus.count == 0u && bus.read_pos == 0u && bus.write_pos == 0u);

        uint32_t pushed_in_cycle = 0;
        uint32_t expected_hashes[64] = {0};

        for (uint32_t i = 0; i < 64u; ++i) {
            for (size_t k = 0; k < pay_sz; ++k) {
                buf[k] = (uint8_t)((cycle * 131u + i * 17u + k) & 0xFFu);
            }
            uint32_t h = fnv1a_32(buf, pay_sz);
            int rc = c_agent_bus_push(&bus,
                                      (uint16_t)(i + 1u),
                                      h,
                                      buf,
                                      (uint32_t)pay_sz);
            if (rc == C_AGENT_ERR_BOUNDS) {
                bounds_total++;
                break;
            }
            assert(rc == C_AGENT_OK);
            expected_hashes[pushed_in_cycle] = h;
            pushed_in_cycle++;
            pushed_total++;
        }

        assert(bounds_total > 0u);

        c_agent_frame_hdr_t hdr;
        const void *out = NULL;
        uint32_t popped_in_cycle = 0;

        while (c_agent_bus_pop(&bus, &hdr, &out) == C_AGENT_OK) {
            assert(hdr.magic == C_AGENT_FRAME_MAGIC);
            assert(hdr.version == C_AGENT_ABI_VERSION);
            assert(hdr.msg_type == (uint16_t)(popped_in_cycle + 1u));
            assert(hdr.payload_len == pay_sz);
            assert(out != NULL);
            uint32_t got_h = fnv1a_32((const uint8_t *)out, pay_sz);
            assert(got_h == hdr.flags);
            assert(got_h == expected_hashes[popped_in_cycle]);
            popped_in_cycle++;
            popped_total++;
        }

        assert(popped_in_cycle == pushed_in_cycle);
        assert(bus.count == 0u);
    }

    double dt = now_sec() - t0;
    printf("BACKPRESSURE_OK cycles=500 pushed=%llu popped=%llu bounds=%llu sec=%.4f\n",
           (unsigned long long)pushed_total,
           (unsigned long long)popped_total,
           (unsigned long long)bounds_total,
           dt);

    free(buf);
    c_agent_arena_destroy(&arena);
}

static void test_runner_soak(void) {
    const char *sh_bin = C_AGENT_TEST_SHELL;
    char *argv_trunc[] = {
        (char *)"sh", (char *)"-c",
        (char *)"i=0; while [ $i -lt 300 ]; do printf '0123456789abcdef\\n'; i=$((i+1)); done",
        NULL
    };
    char *argv_err[] = { (char *)"sh", (char *)"-c", (char *)"exit 42", NULL };
    char *argv_to[]  = { (char *)"sh", (char *)"-c", (char *)"sleep 2", NULL };

    uint32_t ok_trunc = 0, ok_err = 0, ok_to = 0;
    double t0 = now_sec();

    for (uint32_t i = 0; i < 30u; ++i) {
        c_agent_run_result_t res;
        memset(&res, 0, sizeof(res));

        c_agent_run_opts_t opts_trunc = {
            .bin = sh_bin, .argv = argv_trunc, .timeout_ms = 3000, .max_output_bytes = 256u
        };
        assert(c_agent_run_tool(&opts_trunc, &res) == 0);
        assert(res.exit_code == 0 && res.timed_out == 0);
        assert(res.output_len <= 256u);
        c_agent_run_result_free(&res);
        ok_trunc++;

        memset(&res, 0, sizeof(res));
        c_agent_run_opts_t opts_err = {
            .bin = sh_bin, .argv = argv_err, .timeout_ms = 2000, .max_output_bytes = 1024u
        };
        assert(c_agent_run_tool(&opts_err, &res) == 0);
        assert(res.exit_code == 42 && res.timed_out == 0);
        c_agent_run_result_free(&res);
        ok_err++;

        if ((i % 3u) == 0u) {
            memset(&res, 0, sizeof(res));
            c_agent_run_opts_t opts_to = {
                .bin = sh_bin, .argv = argv_to, .timeout_ms = 80, .max_output_bytes = 1024u
            };
            assert(c_agent_run_tool(&opts_to, &res) == 0);
            assert(res.timed_out == 1 && res.term_signal == 9);
            c_agent_run_result_free(&res);
            ok_to++;
        }
    }

    double dt = now_sec() - t0;
    printf("RUNNER_SOAK_OK trunc=%u err=%u timeouts=%u sec=%.3f\n",
           ok_trunc, ok_err, ok_to, dt);
}

int main(void) {
    test_backpressure_and_recovery();
    test_runner_soak();
    printf("SOAK_BACKPRESSURE_OK\n");
    return 0;
}

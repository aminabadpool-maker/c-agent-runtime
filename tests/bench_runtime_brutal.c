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

static void bench_payload_size(size_t payload_sz, uint32_t rounds, uint32_t batch_per_round) {
    const size_t arena_cap = 128u * 1024u * 1024u;
    const size_t bus_cap   = 96u  * 1024u * 1024u;

    c_agent_arena_t arena;
    assert(c_agent_arena_init(&arena, arena_cap) == 0);

    c_agent_bus_t bus;
    assert(c_agent_bus_init(&bus, &arena, bus_cap) == C_AGENT_OK);

    uint8_t *src = NULL;
    uint8_t *exp = NULL;
    if (payload_sz > 0) {
        src = (uint8_t *)malloc(payload_sz);
        exp = (uint8_t *)malloc(payload_sz);
        assert(src && exp);
        for (size_t i = 0; i < payload_sz; ++i) {
            uint8_t v = (uint8_t)((i * 131u + 17u) & 0xFFu);
            src[i] = v;
            exp[i] = v;
        }
    }

    uint64_t total_pushed = 0;
    uint64_t total_popped = 0;
    uint64_t total_bytes  = 0;
    uint64_t bounds_hits  = 0;

    double t0 = now_sec();

    for (uint32_t r = 0; r < rounds; ++r) {
        c_agent_bus_clear(&bus);
        assert(bus.count == 0 && bus.read_pos == 0 && bus.write_pos == 0);

        uint32_t r_pushed = 0;
        for (uint32_t i = 0; i < batch_per_round; ++i) {
            if (src) {
                src[0] = (uint8_t)(i & 0xFFu);
            }
            int rc = c_agent_bus_push(&bus,
                                      (uint16_t)(i & 0xFFFFu),
                                      r ^ (i & 0xFFu),
                                      src,
                                      (uint32_t)payload_sz);
            if (rc == C_AGENT_ERR_BOUNDS) {
                bounds_hits++;
                break;
            }
            assert(rc == C_AGENT_OK);
            r_pushed++;
            total_pushed++;
            total_bytes += sizeof(c_agent_frame_hdr_t) + payload_sz;
        }

        c_agent_frame_hdr_t hdr;
        const void *out = NULL;
        uint32_t r_popped = 0;

        if (bus.count > 0) {
            assert(c_agent_bus_peek(&bus, &hdr, &out) == C_AGENT_OK);
        }

        while (c_agent_bus_pop(&bus, &hdr, &out) == C_AGENT_OK) {
            assert(hdr.magic == C_AGENT_FRAME_MAGIC);
            assert(hdr.version == C_AGENT_ABI_VERSION);
            assert(hdr.payload_len == payload_sz);
            if (payload_sz > 0) {
                exp[0] = (uint8_t)(r_popped & 0xFFu);
                assert(out != NULL);
                assert(memcmp(out, exp, payload_sz) == 0);
            }
            r_popped++;
            total_popped++;
        }

        assert(r_popped == r_pushed);
        assert(bus.count == 0);
    }

    double dt = now_sec() - t0;
    double ops = (total_pushed + total_popped) / (dt > 0.0 ? dt : 1e-9);
    double mib_s = ((double)total_bytes / (1024.0 * 1024.0)) / (dt > 0.0 ? dt : 1e-9);

    printf("BUS_BENCH payload=%5zuB rounds=%2u pushed=%8llu popped=%8llu bounds=%6llu "
           "sec=%.4f ops/s=%.0f MiB/s=%.1f\n",
           payload_sz, rounds,
           (unsigned long long)total_pushed,
           (unsigned long long)total_popped,
           (unsigned long long)bounds_hits,
           dt, ops, mib_s);

    free(src);
    free(exp);
    c_agent_arena_destroy(&arena);
}

static void bench_arena_churn(uint32_t cycles) {
    double t0 = now_sec();
    for (uint32_t i = 0; i < cycles; ++i) {
        c_agent_arena_t arena;
        c_agent_bus_t bus;
        assert(c_agent_arena_init(&arena, 2u * 1024u * 1024u) == 0);
        assert(c_agent_bus_init(&bus, &arena, 1u * 1024u * 1024u) == C_AGENT_OK);
        uint8_t buf[128];
        memset(buf, (int)(i & 0xFFu), sizeof(buf));
        for (int k = 0; k < 64; ++k) {
            assert(c_agent_bus_push(&bus, (uint16_t)k, i, buf, sizeof(buf)) == C_AGENT_OK);
        }
        c_agent_bus_clear(&bus);
        c_agent_arena_destroy(&arena);
    }
    double dt = now_sec() - t0;
    printf("ARENA_CHURN cycles=%u sec=%.4f cycles/s=%.1f\n",
           cycles, dt, (double)cycles / (dt > 0.0 ? dt : 1e-9));
}

static void bench_runner_cases(void) {
    const char *sh_bin = C_AGENT_TEST_SHELL;
    char *argv_ok[]   = { (char *)"sh", (char *)"-c", (char *)"i=0; while [ $i -lt 500 ]; do echo line_$i; i=$((i+1)); done", NULL };
    char *argv_fail[] = { (char *)"sh", (char *)"-c", (char *)"exit 7", NULL };
    char *argv_to[]   = { (char *)"sh", (char *)"-c", (char *)"sleep 5", NULL };

    c_agent_run_opts_t opts_ok = {
        .bin = sh_bin, .argv = argv_ok, .timeout_ms = 5000, .max_output_bytes = 512u * 1024u
    };
    c_agent_run_result_t res;
    memset(&res, 0, sizeof(res));

    double t0 = now_sec();
    int rc = c_agent_run_tool(&opts_ok, &res);
    double dt_ok = now_sec() - t0;
    printf("RUNNER_OK_CASE rc=%d exit=%d sig=%d timed_out=%d out_len=%zu elapsed_ms=%llu wall_ms=%.2f\n",
           rc, res.exit_code, res.term_signal, res.timed_out, res.output_len,
           (unsigned long long)res.elapsed_ms, dt_ok * 1000.0);
    c_agent_run_result_free(&res);

    c_agent_run_opts_t opts_fail = {
        .bin = sh_bin, .argv = argv_fail, .timeout_ms = 2000, .max_output_bytes = 4096u
    };
    memset(&res, 0, sizeof(res));
    rc = c_agent_run_tool(&opts_fail, &res);
    printf("RUNNER_FAIL_CASE rc=%d exit=%d sig=%d timed_out=%d out_len=%zu\n",
           rc, res.exit_code, res.term_signal, res.timed_out, res.output_len);
    c_agent_run_result_free(&res);

    c_agent_run_opts_t opts_to = {
        .bin = sh_bin, .argv = argv_to, .timeout_ms = 150, .max_output_bytes = 4096u
    };
    memset(&res, 0, sizeof(res));
    t0 = now_sec();
    rc = c_agent_run_tool(&opts_to, &res);
    double dt_to = now_sec() - t0;
    printf("RUNNER_TIMEOUT_CASE rc=%d exit=%d sig=%d timed_out=%d elapsed_ms=%llu wall_ms=%.2f\n",
           rc, res.exit_code, res.term_signal, res.timed_out,
           (unsigned long long)res.elapsed_ms, dt_to * 1000.0);
    c_agent_run_result_free(&res);
}

int main(void) {
    bench_payload_size(0u,     40u, 25000u);
    bench_payload_size(64u,    40u, 25000u);
    bench_payload_size(1024u,  30u, 12000u);
    bench_payload_size(16384u, 20u,  2000u);

    bench_arena_churn(500u);
    bench_runner_cases();

    printf("BRUTAL_BENCH_OK\n");
    return 0;
}

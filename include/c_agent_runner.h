#ifndef C_AGENT_RUNNER_H
#define C_AGENT_RUNNER_H

#include "c_agent_abi.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *bin;
    char *const *argv;
    uint32_t    timeout_ms;
    size_t      max_output_bytes;
} c_agent_run_opts_t;

typedef struct {
    int      exit_code;
    int      term_signal;
    int      timed_out;
    uint64_t elapsed_ms;
    size_t   output_len;
    char    *output; /* heap-allocated, NUL-terminated; caller frees */
} c_agent_run_result_t;

int  c_agent_run_tool(const c_agent_run_opts_t *opts, c_agent_run_result_t *out);
void c_agent_run_result_free(c_agent_run_result_t *res);

#endif

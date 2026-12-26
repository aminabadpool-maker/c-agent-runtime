#include "../include/c_agent_runner.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* 1. Normal exit + stdout capture */
    char *argv_ok[] = { "sh", "-c", "printf 'hello-runner'", NULL };
    c_agent_run_opts_t opts_ok = {
        .bin = "sh",
        .argv = argv_ok,
        .timeout_ms = 2000,
        .max_output_bytes = 4096
    };
    c_agent_run_result_t res_ok;
    assert(c_agent_run_tool(&opts_ok, &res_ok) == C_AGENT_OK);
    assert(res_ok.timed_out == 0);
    assert(res_ok.exit_code == 0);
    assert(strcmp(res_ok.output, "hello-runner") == 0);
    c_agent_run_result_free(&res_ok);

    /* 2. Non-zero exit code */
    char *argv_fail[] = { "sh", "-c", "exit 7", NULL };
    c_agent_run_opts_t opts_fail = {
        .bin = "sh",
        .argv = argv_fail,
        .timeout_ms = 2000,
        .max_output_bytes = 1024
    };
    c_agent_run_result_t res_fail;
    assert(c_agent_run_tool(&opts_fail, &res_fail) == C_AGENT_OK);
    assert(res_fail.exit_code == 7);
    c_agent_run_result_free(&res_fail);

    /* 3. Timeout kills hung process group */
    char *argv_hang[] = { "sh", "-c", "sleep 10", NULL };
    c_agent_run_opts_t opts_hang = {
        .bin = "sh",
        .argv = argv_hang,
        .timeout_ms = 120,
        .max_output_bytes = 1024
    };
    c_agent_run_result_t res_hang;
    assert(c_agent_run_tool(&opts_hang, &res_hang) == C_AGENT_OK);
    assert(res_hang.timed_out == 1);
    assert(res_hang.term_signal == 9); /* SIGKILL */
    c_agent_run_result_free(&res_hang);

    printf("RUNNER_OK\n");
    return 0;
}

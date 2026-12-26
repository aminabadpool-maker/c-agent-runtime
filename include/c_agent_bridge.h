#ifndef C_AGENT_BRIDGE_H
#define C_AGENT_BRIDGE_H

#include "c_agent_bus.h"
#include "c_agent_runner.h"
#include <stdint.h>

enum {
    C_AGENT_MSG_RUN_META  = 0x1001u,
    C_AGENT_MSG_RUN_CHUNK = 0x1002u,
    C_AGENT_CHUNK_FLAG_FINAL = 0x80000000u
};

typedef struct {
    int32_t  exit_code;
    int32_t  term_signal;
    uint32_t timed_out;
    uint32_t chunk_count;
    uint64_t elapsed_ms;
    uint64_t output_len;
} c_agent_run_meta_frame_t;

int c_agent_bridge_publish_result(c_agent_bus_t *bus,
                                  const c_agent_run_result_t *res,
                                  uint32_t *out_frames_pushed);

#endif

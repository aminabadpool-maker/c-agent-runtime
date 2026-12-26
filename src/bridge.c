#include "../include/c_agent_bridge.h"
#include <string.h>

int c_agent_bridge_publish_result(c_agent_bus_t *bus,
                                  const c_agent_run_result_t *res,
                                  uint32_t *out_frames_pushed) {
    if (!bus || !res) {
        return C_AGENT_ERR_INVALID_ARG;
    }

    const size_t saved_write_pos = bus->write_pos;
    const size_t saved_read_pos  = bus->read_pos;
    const size_t saved_count     = bus->count;

    const size_t max_chunk = C_AGENT_MAX_MSG_BYTES;
    uint32_t chunk_count = 0;
    if (res->output_len > 0 && res->output != NULL) {
        size_t rem = res->output_len;
        while (rem > 0) {
            size_t step = rem > max_chunk ? max_chunk : rem;
            rem -= step;
            chunk_count++;
        }
    }

    c_agent_run_meta_frame_t meta;
    memset(&meta, 0, sizeof(meta));
    meta.exit_code   = (int32_t)res->exit_code;
    meta.term_signal = (int32_t)res->term_signal;
    meta.timed_out   = (uint32_t)(res->timed_out != 0);
    meta.chunk_count = chunk_count;
    meta.elapsed_ms  = res->elapsed_ms;
    meta.output_len  = (uint64_t)res->output_len;

    uint32_t pushed = 0;
    int rc = c_agent_bus_push(bus,
                              C_AGENT_MSG_RUN_META,
                              0u,
                              &meta,
                              (uint32_t)sizeof(meta));
    if (rc != C_AGENT_OK) {
        bus->write_pos = saved_write_pos;
        bus->read_pos  = saved_read_pos;
        bus->count     = saved_count;
        if (out_frames_pushed) *out_frames_pushed = 0u;
        return rc;
    }
    pushed++;

    if (chunk_count > 0) {
        size_t offset = 0;
        for (uint32_t idx = 0; idx < chunk_count; ++idx) {
            size_t remaining = res->output_len - offset;
            uint32_t len = (uint32_t)(remaining > max_chunk ? max_chunk : remaining);
            uint32_t flags = idx;
            if (idx + 1u == chunk_count) {
                flags |= C_AGENT_CHUNK_FLAG_FINAL;
            }
            rc = c_agent_bus_push(bus,
                                  C_AGENT_MSG_RUN_CHUNK,
                                  flags,
                                  res->output + offset,
                                  len);
            if (rc != C_AGENT_OK) {
                bus->write_pos = saved_write_pos;
                bus->count     = saved_count;
                if (out_frames_pushed) *out_frames_pushed = 0u;
                return rc;
            }
            offset += (size_t)len;
            pushed++;
        }
    }

    if (out_frames_pushed) {
        *out_frames_pushed = pushed;
    }
    return C_AGENT_OK;
}

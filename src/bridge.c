#include "c_agent_bridge.h"
#include <limits.h>
#include <string.h>

int c_agent_bridge_publish_result(c_agent_bus_t *bus,
                                  const c_agent_run_result_t *res,
                                  uint32_t *out_frames_pushed) {
    if (!bus || !res) return C_AGENT_ERR_INVALID_ARG;
    const size_t max_chunk = C_AGENT_MAX_MSG_BYTES;
    uint32_t chunk_count = 0;
    if (res->output_len > 0 && res->output == NULL) {
        if (out_frames_pushed) *out_frames_pushed = 0u;
        return C_AGENT_ERR_INVALID_ARG;
    }
    const size_t meta_frame_sz = sizeof(c_agent_frame_hdr_t) + sizeof(c_agent_run_meta_frame_t);
    size_t total_needed = meta_frame_sz;
    if (res->output_len > 0 && res->output != NULL) {
        size_t rem = res->output_len;
        while (rem > 0) {
            size_t step = rem > max_chunk ? max_chunk : rem;
            if (step > SIZE_MAX - sizeof(c_agent_frame_hdr_t)) {
                if (out_frames_pushed) *out_frames_pushed = 0u;
                return C_AGENT_ERR_BOUNDS;
            }
            size_t frame_sz = sizeof(c_agent_frame_hdr_t) + step;
            if (total_needed > SIZE_MAX - frame_sz || chunk_count == UINT32_MAX) {
                if (out_frames_pushed) *out_frames_pushed = 0u;
                return C_AGENT_ERR_BOUNDS;
            }
            total_needed += frame_sz;
            rem -= step;
            chunk_count++;
        }
    }
    int rc = c_agent_bus_reserve_total(bus, total_needed);
    if (rc != C_AGENT_OK) { if (out_frames_pushed) *out_frames_pushed = 0u; return rc; }

    c_agent_bus_mark_t mark;
    c_agent_bus_mark(bus, &mark);

    c_agent_run_meta_frame_t meta;
    memset(&meta, 0, sizeof(meta));
    meta.exit_code = (int32_t)res->exit_code; meta.term_signal = (int32_t)res->term_signal;
    meta.timed_out = (uint32_t)(res->timed_out != 0); meta.chunk_count = chunk_count;
    meta.elapsed_ms = res->elapsed_ms; meta.output_len = (uint64_t)res->output_len;

    uint32_t pushed = 0;
    rc = c_agent_bus_push(bus, C_AGENT_MSG_RUN_META, 0u, &meta, (uint32_t)sizeof(meta));
    if (rc != C_AGENT_OK) { (void)c_agent_bus_restore(bus, &mark); if (out_frames_pushed) *out_frames_pushed = 0u; return rc; }
    pushed++;

    size_t offset = 0;
    for (uint32_t idx = 0; idx < chunk_count; ++idx) {
        size_t rem = res->output_len - offset;
        uint32_t len = (uint32_t)(rem > max_chunk ? max_chunk : rem);
        uint32_t flags = idx | ((idx + 1u == chunk_count) ? C_AGENT_CHUNK_FLAG_FINAL : 0u);
        rc = c_agent_bus_push(bus, C_AGENT_MSG_RUN_CHUNK, flags, res->output + offset, len);
        if (rc != C_AGENT_OK) { (void)c_agent_bus_restore(bus, &mark); if (out_frames_pushed) *out_frames_pushed = 0u; return rc; }
        offset += (size_t)len;
        pushed++;
    }
    if (out_frames_pushed) *out_frames_pushed = pushed;
    return C_AGENT_OK;
}

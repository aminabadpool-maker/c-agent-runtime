#ifndef C_AGENT_ABI_H
#define C_AGENT_ABI_H

#include <stddef.h>
#include <stdint.h>

#define C_AGENT_ABI_VERSION 1u
#define C_AGENT_MAX_MSG_BYTES 65536u

typedef enum {
    C_AGENT_OK = 0,
    C_AGENT_ERR_INVALID_ARG = 1,
    C_AGENT_ERR_BOUNDS = 2,
    C_AGENT_ERR_TIMEOUT = 3,
    C_AGENT_ERR_IO = 4
} c_agent_status_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t msg_type;
    uint32_t payload_len;
    uint32_t flags;
} c_agent_frame_hdr_t;

typedef struct {
    uint64_t timeout_ms;
    size_t   max_arena_bytes;
    int      max_exit_code;
} c_agent_limits_t;

_Static_assert(sizeof(c_agent_frame_hdr_t) == 16, "frame header must be 16 bytes");

#endif

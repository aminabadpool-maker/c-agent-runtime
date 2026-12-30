#ifndef C_AGENT_BUS_H
#define C_AGENT_BUS_H

#include "c_agent_abi.h"
#include "c_agent_arena.h"
#include <stddef.h>
#include <stdint.h>

#define C_AGENT_FRAME_MAGIC 0x43414731u /* "CAG1" */

typedef struct {
    c_agent_arena_t *arena;
    uint8_t         *base;
    size_t           cap;
    size_t           write_pos;
    size_t           read_pos;
    size_t           count;
    uint64_t        generation;
} c_agent_bus_t;

int  c_agent_bus_init(c_agent_bus_t *bus, c_agent_arena_t *arena, size_t cap);
int  c_agent_bus_push(c_agent_bus_t *bus,
                      uint16_t msg_type,
                      uint32_t flags,
                      const void *payload,
                      uint32_t payload_len);
int  c_agent_bus_peek(const c_agent_bus_t *bus,
                      c_agent_frame_hdr_t *out_hdr,
                      const void **out_payload);
int  c_agent_bus_pop(c_agent_bus_t *bus,
                     c_agent_frame_hdr_t *out_hdr,
                     const void **out_payload);
void c_agent_bus_clear(c_agent_bus_t *bus);


typedef struct {
    size_t   write_pos;
    size_t   read_pos;
    size_t   count;
    uint64_t generation;
} c_agent_bus_mark_t;

int  c_agent_bus_reserve_total(c_agent_bus_t *bus, size_t total_bytes);
void c_agent_bus_mark(const c_agent_bus_t *bus, c_agent_bus_mark_t *out_mark);
int  c_agent_bus_restore(c_agent_bus_t *bus, const c_agent_bus_mark_t *mark);

#endif

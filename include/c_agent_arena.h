#ifndef C_AGENT_ARENA_H
#define C_AGENT_ARENA_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t *buf;
    size_t   cap;
    size_t   offset;
    size_t   peak;
    int      owns_buf;
} c_agent_arena_t;

int   c_agent_arena_init(c_agent_arena_t *a, size_t cap);
int   c_agent_arena_init_static(c_agent_arena_t *a, uint8_t *buf, size_t cap);
void *c_agent_arena_alloc(c_agent_arena_t *a, size_t size, size_t align);
void  c_agent_arena_reset(c_agent_arena_t *a);
void  c_agent_arena_destroy(c_agent_arena_t *a);

#endif

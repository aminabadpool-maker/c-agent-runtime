#include "../include/c_agent_arena.h"
#include <stdalign.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static int is_pow2(size_t x) {
    return x != 0 && (x & (x - 1)) == 0;
}

static size_t align_up(size_t val, size_t align) {
    size_t mask = align - 1;
    return (val + mask) & ~mask;
}

int c_agent_arena_init(c_agent_arena_t *a, size_t cap) {
    if (!a || cap == 0) {
        return -1;
    }
    uint8_t *buf = (uint8_t *)malloc(cap);
    if (!buf) {
        return -1;
    }
    a->buf = buf;
    a->cap = cap;
    a->offset = 0;
    a->peak = 0;
    a->owns_buf = 1;
    return 0;
}

int c_agent_arena_init_static(c_agent_arena_t *a, uint8_t *buf, size_t cap) {
    if (!a || !buf || cap == 0) {
        return -1;
    }
    a->buf = buf;
    a->cap = cap;
    a->offset = 0;
    a->peak = 0;
    a->owns_buf = 0;
    return 0;
}

void *c_agent_arena_alloc(c_agent_arena_t *a, size_t size, size_t align) {
    if (!a || !a->buf || size == 0) {
        return NULL;
    }
    if (align == 0) {
        align = alignof(max_align_t);
    }
    if (!is_pow2(align)) {
        return NULL;
    }

    size_t aligned = align_up(a->offset, align);
    if (aligned < a->offset || aligned > a->cap || size > a->cap - aligned) {
        return NULL;
    }

    void *ptr = a->buf + aligned;
    a->offset = aligned + size;
    if (a->offset > a->peak) {
        a->peak = a->offset;
    }
    return ptr;
}

void c_agent_arena_reset(c_agent_arena_t *a) {
    if (!a) {
        return;
    }
    a->offset = 0;
}

void c_agent_arena_destroy(c_agent_arena_t *a) {
    if (!a) {
        return;
    }
    if (a->owns_buf && a->buf) {
        free(a->buf);
    }
    memset(a, 0, sizeof(*a));
}

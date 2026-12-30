#include "../include/c_agent_arena.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    c_agent_arena_t a;
    assert(c_agent_arena_init(&a, 4096) == 0);

    uint64_t *p1 = (uint64_t *)c_agent_arena_alloc(&a, sizeof(uint64_t), 8);
    assert(p1 != NULL);
    assert(((uintptr_t)p1 % 8u) == 0u);
    *p1 = 0xDEADBEEFULL;

    uint8_t *p2 = (uint8_t *)c_agent_arena_alloc(&a, 13, 1);
    assert(p2 != NULL);

    /* Reject overflow and non-power-of-two alignment */
    assert(c_agent_arena_alloc(&a, 8, 3) == NULL);
    assert(c_agent_arena_alloc(&a, 1024 * 1024, 16) == NULL);

    size_t peak_before = a.peak;
    c_agent_arena_reset(&a);
    assert(a.offset == 0);
    assert(a.peak == peak_before);

    c_agent_arena_destroy(&a);

    /* Static buffer mode */
    _Alignas(16) uint8_t slab[256];
    c_agent_arena_t sa;
    assert(c_agent_arena_init_static(&sa, slab, sizeof(slab)) == 0);
    void *sp = c_agent_arena_alloc(&sa, 64, 16);
    assert(sp != NULL);
    assert(((uintptr_t)sp % 16u) == 0u);
    c_agent_arena_destroy(&sa);

    _Alignas(16) uint8_t tiny_slab[10];
    c_agent_arena_t tiny;
    assert(c_agent_arena_init_static(&tiny, tiny_slab, sizeof(tiny_slab)) == 0);
    assert(c_agent_arena_alloc(&tiny, 9, 1) != NULL);
    assert(c_agent_arena_alloc(&tiny, 1, 16) == NULL);
    c_agent_arena_destroy(&tiny);

    printf("ARENA_OK peak=%zu\n", peak_before);
    return 0;
}

#include "c_agent_bus.h"
#include <stdalign.h>
#include <string.h>

static void bus_compact_if_needed(c_agent_bus_t *bus, size_t needed) {
    if (!bus || !bus->base) return;
    if (bus->count == 0) {
        bus->read_pos = 0;
        bus->write_pos = 0;
        return;
    }
    if (needed <= bus->cap - bus->write_pos) return;
    if (bus->read_pos > 0 && bus->read_pos <= bus->write_pos) {
        size_t live = bus->write_pos - bus->read_pos;
        memmove(bus->base, bus->base + bus->read_pos, live);
        bus->read_pos = 0;
        bus->write_pos = live;
    }
}

int c_agent_bus_init(c_agent_bus_t *bus, c_agent_arena_t *arena, size_t cap) {
    if (!bus || !arena || cap < sizeof(c_agent_frame_hdr_t)) return C_AGENT_ERR_INVALID_ARG;
    uint8_t *buf = (uint8_t *)c_agent_arena_alloc(arena, cap, alignof(max_align_t));
    if (!buf) return C_AGENT_ERR_BOUNDS;
    bus->arena = arena; bus->base = buf; bus->cap = cap;
    bus->write_pos = 0; bus->read_pos = 0; bus->count = 0; bus->generation = 1u;
    return C_AGENT_OK;
}

int c_agent_bus_reserve_total(c_agent_bus_t *bus, size_t total_bytes) {
    if (!bus || !bus->base) return C_AGENT_ERR_INVALID_ARG;
    if (total_bytes > bus->cap) return C_AGENT_ERR_BOUNDS;
    bus_compact_if_needed(bus, total_bytes);
    if (total_bytes > bus->cap - bus->write_pos) return C_AGENT_ERR_BOUNDS;
    return C_AGENT_OK;
}

void c_agent_bus_mark(const c_agent_bus_t *bus, c_agent_bus_mark_t *out_mark) {
    if (!bus || !out_mark) return;
    out_mark->write_pos = bus->write_pos;
    out_mark->read_pos  = bus->read_pos;
    out_mark->count     = bus->count;
    out_mark->generation = bus->generation;
}

int c_agent_bus_restore(c_agent_bus_t *bus, const c_agent_bus_mark_t *mark) {
    if (!bus || !mark) return C_AGENT_ERR_INVALID_ARG;
    if (mark->generation == 0u || bus->generation != mark->generation) return C_AGENT_ERR_IO;
    if (bus->read_pos != mark->read_pos) return C_AGENT_ERR_IO;
    if (mark->write_pos < bus->read_pos || mark->write_pos > bus->cap) return C_AGENT_ERR_BOUNDS;
    bus->write_pos = mark->write_pos;
    bus->count     = mark->count;
    if (bus->count == 0) { bus->read_pos = 0; bus->write_pos = 0; }
    return C_AGENT_OK;
}

int c_agent_bus_push(c_agent_bus_t *bus, uint16_t msg_type, uint32_t flags,
                      const void *payload, uint32_t payload_len) {
    if (!bus || !bus->base) return C_AGENT_ERR_INVALID_ARG;
    if (payload_len > C_AGENT_MAX_MSG_BYTES) return C_AGENT_ERR_BOUNDS;
    if (payload_len > 0 && !payload) return C_AGENT_ERR_INVALID_ARG;
    size_t frame_sz = sizeof(c_agent_frame_hdr_t) + (size_t)payload_len;
    if (frame_sz > bus->cap) return C_AGENT_ERR_BOUNDS;
    bus_compact_if_needed(bus, frame_sz);
    if (frame_sz > bus->cap - bus->write_pos) return C_AGENT_ERR_BOUNDS;
    c_agent_frame_hdr_t hdr = {
        .magic = C_AGENT_FRAME_MAGIC, .version = (uint16_t)C_AGENT_ABI_VERSION,
        .msg_type = msg_type, .payload_len = payload_len, .flags = flags
    };
    uint8_t *dst = bus->base + bus->write_pos;
    memcpy(dst, &hdr, sizeof(hdr));
    if (payload_len > 0) memcpy(dst + sizeof(hdr), payload, payload_len);
    bus->write_pos += frame_sz;
    bus->count += 1;
    return C_AGENT_OK;
}

static int bus_read_internal(c_agent_bus_t *bus, c_agent_frame_hdr_t *out_hdr,
                             const void **out_payload, int consume) {
    if (!bus || !bus->base || !out_hdr || !out_payload) return C_AGENT_ERR_INVALID_ARG;
    if (bus->count == 0 || bus->read_pos >= bus->write_pos) return C_AGENT_ERR_BOUNDS;
    if (bus->write_pos - bus->read_pos < sizeof(c_agent_frame_hdr_t)) return C_AGENT_ERR_IO;
    c_agent_frame_hdr_t hdr;
    const uint8_t *src = bus->base + bus->read_pos;
    memcpy(&hdr, src, sizeof(hdr));
    if (hdr.magic != C_AGENT_FRAME_MAGIC || hdr.version != C_AGENT_ABI_VERSION) return C_AGENT_ERR_IO;
    if (hdr.payload_len > C_AGENT_MAX_MSG_BYTES) return C_AGENT_ERR_BOUNDS;
    size_t frame_sz = sizeof(c_agent_frame_hdr_t) + (size_t)hdr.payload_len;
    if (frame_sz > bus->write_pos - bus->read_pos) return C_AGENT_ERR_IO;
    *out_hdr = hdr;
    *out_payload = (hdr.payload_len > 0) ? (const void *)(src + sizeof(hdr)) : NULL;
    if (consume) {
        bus->read_pos += frame_sz;
        bus->count -= 1;
        if (bus->count == 0) { bus->read_pos = 0; bus->write_pos = 0; }
    }
    return C_AGENT_OK;
}

int c_agent_bus_peek(const c_agent_bus_t *bus, c_agent_frame_hdr_t *out_hdr, const void **out_payload) {
    return bus_read_internal((c_agent_bus_t *)bus, out_hdr, out_payload, 0);
}

int c_agent_bus_pop(c_agent_bus_t *bus, c_agent_frame_hdr_t *out_hdr, const void **out_payload) {
    return bus_read_internal(bus, out_hdr, out_payload, 1);
}

void c_agent_bus_clear(c_agent_bus_t *bus) {
    if (!bus) return;
    bus->generation += 1u;
    bus->write_pos = 0; bus->read_pos = 0; bus->count = 0;
}

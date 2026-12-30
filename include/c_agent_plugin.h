#ifndef C_AGENT_PLUGIN_H
#define C_AGENT_PLUGIN_H

#include <stddef.h>
#include <stdint.h>

#define C_AGENT_PLUGIN_NAME_MAX 64u

typedef enum {
    C_AGENT_PLUGIN_OK = 0,
    C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT = -1,
    C_AGENT_PLUGIN_ERR_FULL = -2,
    C_AGENT_PLUGIN_ERR_DUPLICATE = -3,
    C_AGENT_PLUGIN_ERR_NOT_FOUND = -4,
    C_AGENT_PLUGIN_ERR_ABI_MISMATCH = -5,
    C_AGENT_PLUGIN_ERR_CAPABILITY_MISMATCH = -6
} c_agent_plugin_status_t;

typedef struct {
    const char *name;
    uint16_t min_abi_version;
    uint16_t max_abi_version;
    uint64_t capabilities;
} c_agent_plugin_descriptor_t;

typedef struct {
    char name[C_AGENT_PLUGIN_NAME_MAX];
    uint16_t min_abi_version;
    uint16_t max_abi_version;
    uint64_t capabilities;
} c_agent_plugin_entry_t;

/* The registry uses caller-owned storage and copies registered names into it. */
typedef struct {
    c_agent_plugin_entry_t *entries;
    size_t count;
    size_t capacity;
} c_agent_plugin_registry_t;

typedef struct {
    /* Points into registry storage and remains valid until that storage changes. */
    const c_agent_plugin_entry_t *plugin;
    uint16_t abi_version;
    /* The intersection of host and plugin capabilities. */
    uint64_t capabilities;
} c_agent_plugin_match_t;

c_agent_plugin_status_t c_agent_plugin_registry_init(
    c_agent_plugin_registry_t *registry,
    c_agent_plugin_entry_t *storage,
    size_t capacity);
void c_agent_plugin_registry_clear(c_agent_plugin_registry_t *registry);
c_agent_plugin_status_t c_agent_plugin_register(
    c_agent_plugin_registry_t *registry,
    const c_agent_plugin_descriptor_t *descriptor);
const c_agent_plugin_entry_t *c_agent_plugin_find(
    const c_agent_plugin_registry_t *registry,
    const char *name);
c_agent_plugin_status_t c_agent_plugin_negotiate(
    const c_agent_plugin_registry_t *registry,
    const char *name,
    uint16_t host_min_abi_version,
    uint16_t host_max_abi_version,
    uint64_t host_capabilities,
    uint64_t required_capabilities,
    c_agent_plugin_match_t *out_match);

#endif

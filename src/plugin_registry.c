#include "c_agent_plugin.h"

#include <string.h>

c_agent_plugin_status_t c_agent_plugin_registry_init(
    c_agent_plugin_registry_t *registry,
    c_agent_plugin_entry_t *storage,
    size_t capacity) {
    if (!registry || !storage || capacity == 0 ||
        capacity > SIZE_MAX / sizeof(*storage)) {
        return C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT;
    }

    memset(storage, 0, capacity * sizeof(*storage));
    registry->entries = storage;
    registry->count = 0;
    registry->capacity = capacity;
    return C_AGENT_PLUGIN_OK;
}

void c_agent_plugin_registry_clear(c_agent_plugin_registry_t *registry) {
    if (!registry || !registry->entries) {
        return;
    }

    size_t count = registry->count < registry->capacity
        ? registry->count
        : registry->capacity;
    memset(registry->entries, 0, count * sizeof(*registry->entries));
    registry->count = 0;
}

const c_agent_plugin_entry_t *c_agent_plugin_find(
    const c_agent_plugin_registry_t *registry,
    const char *name) {
    if (!registry || !registry->entries || !name ||
        registry->count > registry->capacity) {
        return NULL;
    }

    for (size_t i = 0; i < registry->count; ++i) {
        if (strcmp(registry->entries[i].name, name) == 0) {
            return &registry->entries[i];
        }
    }
    return NULL;
}

c_agent_plugin_status_t c_agent_plugin_register(
    c_agent_plugin_registry_t *registry,
    const c_agent_plugin_descriptor_t *descriptor) {
    if (!registry || !registry->entries || !descriptor || !descriptor->name ||
        registry->count > registry->capacity ||
        descriptor->min_abi_version == 0 ||
        descriptor->min_abi_version > descriptor->max_abi_version) {
        return C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT;
    }

    size_t name_len = 0;
    while (name_len < C_AGENT_PLUGIN_NAME_MAX && descriptor->name[name_len] != '\0') {
        ++name_len;
    }
    if (name_len == 0 || name_len == C_AGENT_PLUGIN_NAME_MAX) {
        return C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT;
    }
    if (c_agent_plugin_find(registry, descriptor->name)) {
        return C_AGENT_PLUGIN_ERR_DUPLICATE;
    }
    if (registry->count == registry->capacity) {
        return C_AGENT_PLUGIN_ERR_FULL;
    }

    c_agent_plugin_entry_t *entry = &registry->entries[registry->count];
    memcpy(entry->name, descriptor->name, name_len + 1);
    entry->min_abi_version = descriptor->min_abi_version;
    entry->max_abi_version = descriptor->max_abi_version;
    entry->capabilities = descriptor->capabilities;
    ++registry->count;
    return C_AGENT_PLUGIN_OK;
}

c_agent_plugin_status_t c_agent_plugin_negotiate(
    const c_agent_plugin_registry_t *registry,
    const char *name,
    uint16_t host_min_abi_version,
    uint16_t host_max_abi_version,
    uint64_t host_capabilities,
    uint64_t required_capabilities,
    c_agent_plugin_match_t *out_match) {
    if (!out_match) {
        return C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT;
    }
    memset(out_match, 0, sizeof(*out_match));

    if (!registry || !name || host_min_abi_version == 0 ||
        host_min_abi_version > host_max_abi_version) {
        return C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT;
    }

    const c_agent_plugin_entry_t *plugin = c_agent_plugin_find(registry, name);
    if (!plugin) {
        return C_AGENT_PLUGIN_ERR_NOT_FOUND;
    }

    uint16_t min_version = plugin->min_abi_version > host_min_abi_version
        ? plugin->min_abi_version
        : host_min_abi_version;
    uint16_t max_version = plugin->max_abi_version < host_max_abi_version
        ? plugin->max_abi_version
        : host_max_abi_version;
    if (min_version > max_version) {
        return C_AGENT_PLUGIN_ERR_ABI_MISMATCH;
    }

    uint64_t capabilities = plugin->capabilities & host_capabilities;
    if ((required_capabilities & capabilities) != required_capabilities) {
        return C_AGENT_PLUGIN_ERR_CAPABILITY_MISMATCH;
    }

    out_match->plugin = plugin;
    out_match->abi_version = max_version;
    out_match->capabilities = capabilities;
    return C_AGENT_PLUGIN_OK;
}

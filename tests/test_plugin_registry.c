#include "../include/c_agent_plugin.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_registration_and_lookup(void) {
    c_agent_plugin_entry_t storage[2];
    c_agent_plugin_registry_t registry;
    assert(c_agent_plugin_registry_init(&registry, storage, 2) == C_AGENT_PLUGIN_OK);

    const c_agent_plugin_descriptor_t render = {
        .name = "render",
        .min_abi_version = 1,
        .max_abi_version = 4,
        .capabilities = 0x5u
    };
    const c_agent_plugin_descriptor_t search = {
        .name = "search",
        .min_abi_version = 2,
        .max_abi_version = 3,
        .capabilities = 0xAu
    };

    assert(c_agent_plugin_register(&registry, &render) == C_AGENT_PLUGIN_OK);
    assert(c_agent_plugin_register(&registry, &search) == C_AGENT_PLUGIN_OK);
    assert(registry.count == 2);
    assert(c_agent_plugin_register(&registry, &render) == C_AGENT_PLUGIN_ERR_DUPLICATE);

    const c_agent_plugin_entry_t *entry = c_agent_plugin_find(&registry, "render");
    assert(entry != NULL);
    assert(strcmp(entry->name, "render") == 0);
    assert(entry->min_abi_version == 1);
    assert(entry->max_abi_version == 4);
    assert(entry->capabilities == 0x5u);
    assert(c_agent_plugin_find(&registry, "missing") == NULL);

    c_agent_plugin_registry_clear(&registry);
    assert(registry.count == 0);
    assert(c_agent_plugin_find(&registry, "render") == NULL);
}

static void test_abi_and_capability_negotiation(void) {
    c_agent_plugin_entry_t storage[1];
    c_agent_plugin_registry_t registry;
    assert(c_agent_plugin_registry_init(&registry, storage, 1) == C_AGENT_PLUGIN_OK);

    const c_agent_plugin_descriptor_t plugin = {
        .name = "vector",
        .min_abi_version = 1,
        .max_abi_version = 3,
        .capabilities = 0x7u
    };
    assert(c_agent_plugin_register(&registry, &plugin) == C_AGENT_PLUGIN_OK);

    c_agent_plugin_match_t match;
    assert(c_agent_plugin_negotiate(
               &registry, "vector", 3, 2, 0x7u, 0, &match) ==
           C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT);
    assert(match.plugin == NULL);

    assert(c_agent_plugin_negotiate(
               &registry, "vector", 2, 4, 0xBu, 0x3u, &match) == C_AGENT_PLUGIN_OK);
    assert(match.plugin != NULL);
    assert(match.abi_version == 3);
    assert(match.capabilities == 0x3u);

    assert(c_agent_plugin_negotiate(
               &registry, "vector", 4, 5, 0x7u, 0, &match) ==
           C_AGENT_PLUGIN_ERR_ABI_MISMATCH);
    assert(match.plugin == NULL);
    assert(match.abi_version == 0);

    assert(c_agent_plugin_negotiate(
               &registry, "vector", 1, 3, 0x3u, 0x7u, &match) ==
           C_AGENT_PLUGIN_ERR_CAPABILITY_MISMATCH);
    assert(match.plugin == NULL);
    assert(match.capabilities == 0);

    assert(c_agent_plugin_negotiate(
               &registry, "absent", 1, 3, UINT64_MAX, 0, &match) ==
           C_AGENT_PLUGIN_ERR_NOT_FOUND);
}

static void test_invalid_descriptors_and_capacity(void) {
    c_agent_plugin_entry_t storage[1];
    c_agent_plugin_registry_t registry;
    assert(c_agent_plugin_registry_init(&registry, storage, 1) == C_AGENT_PLUGIN_OK);
    assert(c_agent_plugin_registry_init(NULL, storage, 1) ==
           C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT);
    assert(c_agent_plugin_registry_init(&registry, NULL, 1) ==
           C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT);
    assert(c_agent_plugin_registry_init(&registry, storage, 0) ==
           C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT);

    const c_agent_plugin_descriptor_t empty_name = {
        .name = "",
        .min_abi_version = 1,
        .max_abi_version = 1,
        .capabilities = 0
    };
    const c_agent_plugin_descriptor_t invalid_range = {
        .name = "invalid",
        .min_abi_version = 2,
        .max_abi_version = 1,
        .capabilities = 0
    };
    char long_name[C_AGENT_PLUGIN_NAME_MAX + 1u];
    memset(long_name, 'x', sizeof(long_name) - 1u);
    long_name[sizeof(long_name) - 1u] = '\0';
    const c_agent_plugin_descriptor_t too_long = {
        .name = long_name,
        .min_abi_version = 1,
        .max_abi_version = 1,
        .capabilities = 0
    };
    assert(c_agent_plugin_register(&registry, &empty_name) ==
           C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT);
    assert(c_agent_plugin_register(&registry, &invalid_range) ==
           C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT);
    assert(c_agent_plugin_register(&registry, &too_long) ==
           C_AGENT_PLUGIN_ERR_INVALID_ARGUMENT);

    const c_agent_plugin_descriptor_t first = {
        .name = "first",
        .min_abi_version = 1,
        .max_abi_version = 1,
        .capabilities = 0
    };
    const c_agent_plugin_descriptor_t second = {
        .name = "second",
        .min_abi_version = 1,
        .max_abi_version = 1,
        .capabilities = 0
    };
    assert(c_agent_plugin_register(&registry, &first) == C_AGENT_PLUGIN_OK);
    assert(c_agent_plugin_register(&registry, &second) == C_AGENT_PLUGIN_ERR_FULL);
}

int main(void) {
    test_registration_and_lookup();
    test_abi_and_capability_negotiation();
    test_invalid_descriptors_and_capacity();
    puts("PLUGIN_REGISTRY_OK");
    return 0;
}

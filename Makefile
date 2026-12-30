CC        ?= cc
STDFLAGS  := -std=c11 -Wall -Wextra -Werror -Iinclude
RELFLAGS  := -O3
SAN_BASE  := -O1 -g -fno-omit-frame-pointer
ASANFLAGS := $(SAN_BASE) -fsanitize=address,undefined
UBSANFLAGS:= $(SAN_BASE) -fsanitize=undefined

BUILD_DIR := build

ARENA_SRC  := src/arena.c
BUS_SRC    := src/frame_bus.c $(ARENA_SRC)
RUNNER_SRC := src/runner.c
BRIDGE_SRC := src/bridge.c $(BUS_SRC) $(RUNNER_SRC)

.PHONY: all release asan ubsan bench soak bridge clean

all: release

release: $(BUILD_DIR)/guard_abi $(BUILD_DIR)/test_arena $(BUILD_DIR)/test_bus $(BUILD_DIR)/test_plugin_registry $(BUILD_DIR)/test_runner $(BUILD_DIR)/stress_bus $(BUILD_DIR)/test_bridge $(BUILD_DIR)/test_bridge_brutal $(BUILD_DIR)/test_bridge_adversarial
	$(BUILD_DIR)/guard_abi
	$(BUILD_DIR)/test_arena
	$(BUILD_DIR)/test_bus
	$(BUILD_DIR)/test_plugin_registry
	$(BUILD_DIR)/test_runner
	$(BUILD_DIR)/stress_bus
	$(BUILD_DIR)/test_bridge
	$(BUILD_DIR)/test_bridge_brutal
	$(BUILD_DIR)/test_bridge_adversarial

asan: $(BUILD_DIR)/test_arena_asan $(BUILD_DIR)/test_bus_asan $(BUILD_DIR)/test_plugin_registry_asan $(BUILD_DIR)/test_runner_asan $(BUILD_DIR)/stress_bus_asan $(BUILD_DIR)/test_bridge_asan $(BUILD_DIR)/soak_asan $(BUILD_DIR)/test_bridge_brutal_asan $(BUILD_DIR)/test_bridge_adversarial_asan
	$(BUILD_DIR)/test_arena_asan
	$(BUILD_DIR)/test_bus_asan
	$(BUILD_DIR)/test_plugin_registry_asan
	$(BUILD_DIR)/test_runner_asan
	$(BUILD_DIR)/stress_bus_asan
	$(BUILD_DIR)/test_bridge_asan
	$(BUILD_DIR)/soak_asan
	$(BUILD_DIR)/test_bridge_brutal_asan
	$(BUILD_DIR)/test_bridge_adversarial_asan

ubsan: $(BUILD_DIR)/test_arena_ubsan $(BUILD_DIR)/test_bus_ubsan $(BUILD_DIR)/test_plugin_registry_ubsan $(BUILD_DIR)/test_runner_ubsan $(BUILD_DIR)/stress_bus_ubsan $(BUILD_DIR)/test_bridge_ubsan $(BUILD_DIR)/test_bridge_brutal_ubsan $(BUILD_DIR)/test_bridge_adversarial_ubsan
	$(BUILD_DIR)/test_arena_ubsan
	$(BUILD_DIR)/test_bus_ubsan
	$(BUILD_DIR)/test_plugin_registry_ubsan
	$(BUILD_DIR)/test_runner_ubsan
	$(BUILD_DIR)/stress_bus_ubsan
	$(BUILD_DIR)/test_bridge_ubsan
	$(BUILD_DIR)/test_bridge_brutal_ubsan
	$(BUILD_DIR)/test_bridge_adversarial_ubsan

bridge: $(BUILD_DIR)/test_bridge $(BUILD_DIR)/test_bridge_brutal
	$(BUILD_DIR)/test_bridge
	$(BUILD_DIR)/test_bridge_brutal

bench: $(BUILD_DIR)/bench_runtime_brutal
	$(BUILD_DIR)/bench_runtime_brutal

soak: $(BUILD_DIR)/soak_and_backpressure
	$(BUILD_DIR)/soak_and_backpressure

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Release builds
$(BUILD_DIR)/guard_abi: tests/guard_abi.c | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $< -o $@

$(BUILD_DIR)/test_arena: tests/test_arena.c $(ARENA_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

$(BUILD_DIR)/test_bus: tests/test_bus.c $(BUS_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

$(BUILD_DIR)/test_plugin_registry: tests/test_plugin_registry.c src/plugin_registry.c include/c_agent_plugin.h | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) tests/test_plugin_registry.c src/plugin_registry.c -o $@

$(BUILD_DIR)/test_runner: tests/test_runner.c $(RUNNER_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

$(BUILD_DIR)/stress_bus: tests/stress_bus.c $(BUS_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

$(BUILD_DIR)/test_bridge: tests/test_bridge.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

$(BUILD_DIR)/bench_runtime_brutal: tests/bench_runtime_brutal.c $(BUS_SRC) $(RUNNER_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

$(BUILD_DIR)/soak_and_backpressure: tests/soak_and_backpressure.c $(BUS_SRC) $(RUNNER_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

# ASan + UBSan builds
$(BUILD_DIR)/test_arena_asan: tests/test_arena.c $(ARENA_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) $^ -o $@

$(BUILD_DIR)/test_bus_asan: tests/test_bus.c $(BUS_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) $^ -o $@

$(BUILD_DIR)/test_plugin_registry_asan: tests/test_plugin_registry.c src/plugin_registry.c include/c_agent_plugin.h | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) tests/test_plugin_registry.c src/plugin_registry.c -o $@

$(BUILD_DIR)/test_runner_asan: tests/test_runner.c $(RUNNER_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) $^ -o $@

$(BUILD_DIR)/stress_bus_asan: tests/stress_bus.c $(BUS_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) $^ -o $@

$(BUILD_DIR)/test_bridge_asan: tests/test_bridge.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) $^ -o $@

$(BUILD_DIR)/soak_asan: tests/soak_and_backpressure.c $(BUS_SRC) $(RUNNER_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) $^ -o $@

# UBSan builds
$(BUILD_DIR)/test_arena_ubsan: tests/test_arena.c $(ARENA_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(UBSANFLAGS) $^ -o $@

$(BUILD_DIR)/test_bus_ubsan: tests/test_bus.c $(BUS_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(UBSANFLAGS) $^ -o $@

$(BUILD_DIR)/test_plugin_registry_ubsan: tests/test_plugin_registry.c src/plugin_registry.c include/c_agent_plugin.h | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(UBSANFLAGS) tests/test_plugin_registry.c src/plugin_registry.c -o $@

$(BUILD_DIR)/test_runner_ubsan: tests/test_runner.c $(RUNNER_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(UBSANFLAGS) $^ -o $@

$(BUILD_DIR)/stress_bus_ubsan: tests/stress_bus.c $(BUS_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(UBSANFLAGS) $^ -o $@

$(BUILD_DIR)/test_bridge_ubsan: tests/test_bridge.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(UBSANFLAGS) $^ -o $@

clean:
	rm -rf $(BUILD_DIR)

$(BUILD_DIR)/test_bridge_brutal: tests/test_bridge_brutal.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

$(BUILD_DIR)/test_bridge_brutal_asan: tests/test_bridge_brutal.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) $^ -o $@

$(BUILD_DIR)/test_bridge_brutal_ubsan: tests/test_bridge_brutal.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(UBSANFLAGS) $^ -o $@

$(BUILD_DIR)/test_bridge_adversarial: tests/test_bridge_adversarial.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(RELFLAGS) $^ -o $@

$(BUILD_DIR)/test_bridge_adversarial_ubsan: tests/test_bridge_adversarial.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(UBSANFLAGS) $^ -o $@

$(BUILD_DIR)/test_bridge_adversarial_asan: tests/test_bridge_adversarial.c $(BRIDGE_SRC) | $(BUILD_DIR)
	$(CC) $(STDFLAGS) $(ASANFLAGS) $^ -o $@

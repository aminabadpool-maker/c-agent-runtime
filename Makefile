CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror -Iinclude
SAN_FLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer -g

.PHONY: all test san clean

all: guard_abi test_arena

guard_abi: tests/guard_abi.c include/c_agent_abi.h
	mkdir -p build
	$(CC) $(CFLAGS) $< -o build/guard_abi

test_arena: tests/test_arena.c src/arena.c include/c_agent_arena.h
	mkdir -p build
	$(CC) $(CFLAGS) tests/test_arena.c src/arena.c -o build/test_arena

test: all
	./build/guard_abi
	./build/test_arena

san:
	mkdir -p build
	$(CC) -std=c11 -O1 -Wall -Wextra -Werror $(SAN_FLAGS) -Iinclude tests/guard_abi.c -o build/guard_abi_san
	$(CC) -std=c11 -O1 -Wall -Wextra -Werror $(SAN_FLAGS) -Iinclude tests/test_arena.c src/arena.c -o build/test_arena_san
	./build/guard_abi_san
	./build/test_arena_san

clean:
	rm -rf build

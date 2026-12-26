CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror -Iinclude
SAN_FLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer -g

.PHONY: all test san clean

all: guard_abi

guard_abi: tests/guard_abi.c include/c_agent_abi.h
	$(CC) $(CFLAGS) $< -o build/guard_abi

test:
	mkdir -p build
	$(MAKE) guard_abi
	./build/guard_abi

san:
	mkdir -p build
	$(CC) -std=c11 -O1 -Wall -Wextra -Werror $(SAN_FLAGS) -Iinclude tests/guard_abi.c -o build/guard_abi_san
	./build/guard_abi_san

clean:
	rm -rf build

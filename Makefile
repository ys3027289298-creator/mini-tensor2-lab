CC ?= gcc
BASE ?= -D_POSIX_C_SOURCE=200809L -std=c11 -Wall -Wextra -Iinclude -g -MMD
MODE ?= asan
ifeq ($(MODE),asan)
SAN := -fsanitize=address,undefined -fno-omit-frame-pointer
else
SAN :=
endif
CFLAGS := $(BASE) $(SAN)
LDFLAGS := $(SAN)
SRCS := $(wildcard src/*.c)
OBJS := $(SRCS:src/%.c=build/$(MODE)/%.o)
TESTS := $(patsubst tests/test_%.c,build/$(MODE)/test_%,$(wildcard tests/test_*.c))
all: $(TESTS)
build/$(MODE):
	mkdir -p build/$(MODE)
build/$(MODE)/%.o: src/%.c | build/$(MODE)
	$(CC) $(CFLAGS) -c $< -o $@
build/$(MODE)/test_%: tests/test_%.c $(OBJS) | build/$(MODE)
	$(CC) $(CFLAGS) $< $(OBJS) $(LDFLAGS) -lm -o $@
run: all
	@for t in $(TESTS); do echo "== $$t"; ./$$t; echo "exit=$$?"; done
# tile 五条验收中的性能门禁（3000x4<=2us，30000000x4<=20ms），优化构建
bench: tests/bench_tile.c src/tile.c | build/$(MODE)
	$(CC) -D_POSIX_C_SOURCE=200809L -std=c11 -Wall -Wextra -Iinclude -O2 \
		tests/bench_tile.c src/tile.c -lm -o build/$(MODE)/bench_tile
	./build/$(MODE)/bench_tile
clean:
	rm -rf build
-include $(wildcard build/*/*.d)
.PHONY: all run bench clean

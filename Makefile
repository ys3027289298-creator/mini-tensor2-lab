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
# 干净构建时 .d 尚未生成，模式规则产出的 .o 会被 make 当成中间文件在收尾删除；
# 平台验证脚本会在 make 之后直接链接 build/$(MODE)/*.o，这里保留目标文件。
.SECONDARY: $(OBJS)
all: $(TESTS)
build/$(MODE):
	mkdir -p build/$(MODE)
build/$(MODE)/%.o: src/%.c | build/$(MODE)
	$(CC) $(CFLAGS) -c $< -o $@
build/$(MODE)/test_%: tests/test_%.c $(OBJS) | build/$(MODE)
	$(CC) $(CFLAGS) $< $(OBJS) $(LDFLAGS) -lm -o $@
run: all
	@for t in $(TESTS); do echo "== $$t"; ./$$t; echo "exit=$$?"; done
clean:
	rm -rf build
-include $(wildcard build/*/*.d)
.PHONY: all run clean

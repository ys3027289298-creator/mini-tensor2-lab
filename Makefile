CC ?= gcc
BASE ?= -D_POSIX_C_SOURCE=200809L -std=c11 -Wall -Wextra -Iinclude -g -MMD
MODE ?= asan
ifeq ($(MODE),asan)
SAN := -fsanitize=address,undefined -fno-omit-frame-pointer
OPT := -O1
else
SAN :=
OPT := -O2
endif
CFLAGS := $(BASE) $(OPT) $(SAN)
LDFLAGS := $(SAN) -pthread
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
clean:
	rm -rf build
-include $(wildcard build/*/*.d)
# 并行构建时 GNU make 可能把仅由模式规则生成的 $(OBJS) 当作中间文件，
# 在收尾阶段 rm 掉（平台验证脚本常有“make 后直接编译探针链接 build/$(MODE)/*.o”
# 的步骤）；显式声明为 secondary，保留目标文件。
.SECONDARY: $(OBJS)
.PHONY: all run clean

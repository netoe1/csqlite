CC ?= gcc
AR ?= ar

CFLAGS := -std=c11 -Wall -Wextra -Werror -Wpedantic -Iinclude
DEPFLAGS := -MMD -MP
LDFLAGS :=
LDLIBS := -lsqlite3

ASAN ?= 0
ifeq ($(ASAN),1)
    BUILD_DIR := build/asan
    CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer -g
    LDFLAGS += -fsanitize=address,undefined
else
    BUILD_DIR := build/default
    CFLAGS += -O2
endif

LIB_TARGET := $(BUILD_DIR)/libcsqlite.a
TEST_TARGET := $(BUILD_DIR)/test_runner

LIB_SRCS := $(wildcard src/*.c)
LIB_OBJS := $(patsubst src/%.c,$(BUILD_DIR)/src/%.o,$(LIB_SRCS))

TEST_SRCS := $(wildcard tests/*.c)
TEST_OBJS := $(patsubst tests/%.c,$(BUILD_DIR)/tests/%.o,$(TEST_SRCS))

DEPS := $(LIB_OBJS:.o=.d) $(TEST_OBJS:.o=.d)

.PHONY: all lib test clean

all: lib

lib: $(LIB_TARGET)

$(LIB_TARGET): $(LIB_OBJS)
	@mkdir -p $(@D)
	$(AR) rcs $@ $^

$(BUILD_DIR)/src/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/tests/%.o: tests/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Isrc $(DEPFLAGS) -c $< -o $@

$(TEST_TARGET): $(TEST_OBJS) $(LIB_TARGET)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) $(TEST_OBJS) $(LIB_TARGET) $(LDLIBS) -o $@

test: $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	rm -rf build

-include $(DEPS)

CC ?= cc
STD ?= c11
CFLAGS ?= -O2
WARN := -std=$(STD) -Wall -Wextra -Werror -pedantic -ffp-contract=off
CPPFLAGS += -Iinclude
LDLIBS += -lm
BUILD ?= build-make
EXAMPLES := $(addprefix $(BUILD)/,calculator conversion custom)

.PHONY: all test threads examples bench sanitize clean
all: test examples
$(BUILD):
	mkdir -p $(BUILD)
$(BUILD)/reckon.o: src/reckon.c include/reckon.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -c $< -o $@
$(BUILD)/test: tests/test_reckon.c include/reckon.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/calculator $(BUILD)/conversion $(BUILD)/custom: $(BUILD)/%: examples/%.c $(BUILD)/reckon.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD)/bench: bench/bench_reckon.c bench/native.c $(BUILD)/reckon.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ $(LDFLAGS) $(LDLIBS) -o $@
test: $(BUILD)/test
	$(BUILD)/test
$(BUILD)/threads: tests/test_threads.c $(BUILD)/reckon.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -pthread $^ $(LDFLAGS) $(LDLIBS) -o $@
threads: $(BUILD)/threads
	$(BUILD)/threads
examples: $(EXAMPLES)
bench: $(BUILD)/bench
	$(BUILD)/bench
sanitize:
	$(MAKE) BUILD=$(BUILD)-san CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined" test
clean:
	rm -rf $(BUILD) $(BUILD)-san

# Optional integration test; provide an existing Radix checkout (no fetch).
RADIX_INCLUDE ?= ../radix.h/include
.PHONY: test-radix
test-radix: | $(BUILD)
	$(CC) $(CPPFLAGS) -I$(RADIX_INCLUDE) $(CFLAGS) $(WARN) -DRECKON_USE_RADIX tests/test_reckon.c tests/radix_impl.c $(LDFLAGS) $(LDLIBS) -o $(BUILD)/test-radix
	$(BUILD)/test-radix

NUMBERWANG_INCLUDE ?= ../mathbits/include
MATHBITS_INCLUDE ?= $(NUMBERWANG_INCLUDE)
.PHONY: test-typed
test-typed: | $(BUILD)
	$(CC) $(CPPFLAGS) -I$(RADIX_INCLUDE) -I$(NUMBERWANG_INCLUDE) $(CFLAGS) $(WARN) tests/test_typed.c tests/radix_impl.c $(LDFLAGS) $(LDLIBS) -o $(BUILD)/test-typed
	$(BUILD)/test-typed

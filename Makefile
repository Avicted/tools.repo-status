# Native build, tests and ASan run.

VERSION := $(shell cat VERSION)
CC      := cc
comma   := ,

# Returns $(1) if the compiler/linker accepts it, else nothing, so older
# toolchains still build; they just get less hardening.
cc-option = $(shell $(CC) $(1) -Werror -x c -c /dev/null -o /dev/null 2>/dev/null && echo $(1))
# -Werror in both probes: a flag the toolchain accepts but ignores (Apple clang
# and -pie, since every macOS binary is already PIE) would otherwise pass the
# probe and then fail every real build that adds -Werror.
ld-option = $(shell printf 'int main(void){return 0;}' | $(CC) $(1) -Werror -x c - -o /dev/null 2>/dev/null && echo $(1))

BASE_CFLAGS   := -pthread -std=c11 -D_POSIX_C_SOURCE=200809L -Iinclude -DRS_VERSION='"$(VERSION)"'
WARN_CFLAGS   := -Wall -Wextra -Wshadow -Wvla -Wstrict-prototypes -Wpointer-arith -Wwrite-strings \
                 -Wconversion -Wsign-conversion -Wformat -Wformat-security -Wcast-qual \
                 -Wmissing-prototypes -Wundef
HARDEN_CFLAGS := -fstack-protector-strong -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2 -fPIE \
                 -fno-delete-null-pointer-checks -fno-strict-aliasing \
                 $(call cc-option,-ftrivial-auto-var-init=zero) \
                 $(call cc-option,-fcf-protection=full) \
                 $(call cc-option,-fstack-clash-protection)
HARDEN_LDFLAGS := $(call ld-option,-pie) $(call ld-option,-Wl$(comma)-z$(comma)relro$(comma)-z$(comma)now) \
                       $(call ld-option,-Wl$(comma)-z$(comma)noexecstack)

CFLAGS       ?= -O2
EXTRA_CFLAGS ?=
ALL_CFLAGS    = $(BASE_CFLAGS) $(WARN_CFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(EXTRA_CFLAGS)

# Sanitizers replace hardening: FORTIFY conflicts with ASan.
ASAN_FLAGS := $(BASE_CFLAGS) $(WARN_CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1 $(EXTRA_CFLAGS)

# cmocka is a test-time dependency only; it is never linked into the binary.
CMOCKA_CFLAGS := $(shell pkg-config --cflags cmocka 2>/dev/null)
CMOCKA_LIBS   := $(shell pkg-config --libs cmocka 2>/dev/null || echo -lcmocka)
TEST_CFLAGS   := -Itests $(CMOCKA_CFLAGS)

BUILD      := build
BIN        := $(BUILD)/repo-status
ASAN_BIN   := $(BUILD)/asan-repo-status
LIB_SRC    := $(filter-out src/main.c,$(wildcard src/*.c))
BIN_SRC    := src/main.c $(LIB_SRC)
HEADERS    := $(wildcard include/*.h)
TESTS      := $(sort $(patsubst tests/test_%.c,%,$(wildcard tests/test_*.c)))
TEST_BINS  := $(addprefix $(BUILD)/test_,$(TESTS))
ASAN_TESTS := $(addprefix $(BUILD)/asan_test_,$(TESTS))

.DEFAULT_GOAL := build

.PHONY: build test test-asan install uninstall clean

build: $(BIN)

$(BIN): $(BIN_SRC) $(HEADERS) VERSION
	@mkdir -p $(BUILD)
	$(CC) $(ALL_CFLAGS) -o $@ $(BIN_SRC) $(HARDEN_LDFLAGS) $(LDFLAGS)

$(ASAN_BIN): $(BIN_SRC) $(HEADERS) VERSION
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) -o $@ $(BIN_SRC)

$(BUILD)/test_%: tests/test_%.c $(LIB_SRC) $(HEADERS) VERSION
	@mkdir -p $(BUILD)
	$(CC) $(ALL_CFLAGS) $(TEST_CFLAGS) -o $@ $< $(LIB_SRC) $(HARDEN_LDFLAGS) $(CMOCKA_LIBS)

$(BUILD)/asan_test_%: tests/test_%.c $(LIB_SRC) $(HEADERS) VERSION
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) $(TEST_CFLAGS) -o $@ $< $(LIB_SRC) $(CMOCKA_LIBS)

test: $(TEST_BINS) $(BIN)
	@for t in $(TEST_BINS); do "$$t" || exit 1; done
	@./tests/cli.sh $(BIN)

test-asan: $(ASAN_TESTS) $(ASAN_BIN)
	@for t in $(ASAN_TESTS); do $(ASAN_ENV) "$$t" || exit 1; done
	@$(ASAN_ENV) ./tests/cli.sh $(ASAN_BIN)

# make install [PREFIX=~/.local] [DESTDIR=staging-dir]
PREFIX ?= /usr/local

install: $(BIN)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 $(BIN) $(DESTDIR)$(PREFIX)/bin/repo-status

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/repo-status

clean:
	@rm -rf $(BUILD)

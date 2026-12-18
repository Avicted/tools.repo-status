# Native build, tests, static analysis and hooks. `make` lists every target.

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

BASE_CFLAGS   := -pthread -std=c11 -D_XOPEN_SOURCE=700 -Iinclude -isystem vendor/va_arena -DRS_VERSION='"$(VERSION)"'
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

# Sanitizers replace hardening: FORTIFY conflicts with ASan. Leaks and any undefined behavior
# fail the run (UBSan reports and carries on unless told to halt).
ASAN_ENV   := ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
ASAN_FLAGS := $(BASE_CFLAGS) $(WARN_CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1 $(EXTRA_CFLAGS)

# cmocka is a test-time dependency only; it is never linked into the binary.
CMOCKA_CFLAGS := $(shell pkg-config --cflags cmocka 2>/dev/null)
CMOCKA_LIBS   := $(shell pkg-config --libs cmocka 2>/dev/null || echo -lcmocka)
TEST_CFLAGS   := -Itests $(CMOCKA_CFLAGS)

# NO_COLOR=1 turns the help menu's colors off.
ifdef NO_COLOR
BOLD   :=
RESET  :=
CYAN   :=
YELLOW :=
else
BOLD   := \033[1m
RESET  := \033[0m
CYAN   := \033[36m
YELLOW := \033[33m
endif

BUILD      := build
BIN        := $(BUILD)/repo-status
ASAN_BIN   := $(BUILD)/asan-repo-status
LIB_SRC    := $(filter-out src/main.c,$(wildcard src/*.c))
BIN_SRC    := src/main.c $(LIB_SRC)
# the vendored header is a dependency too (it is not ours to warn about: -isystem)
HEADERS    := $(wildcard include/*.h) $(wildcard vendor/va_arena/*.h)
TESTS      := $(sort $(patsubst tests/test_%.c,%,$(wildcard tests/test_*.c)))
TEST_BINS  := $(addprefix $(BUILD)/test_,$(TESTS))
ASAN_TESTS := $(addprefix $(BUILD)/asan_test_,$(TESTS))

.DEFAULT_GOAL := help

# Every target is documented by a line "## name@Category: what it does" above it; help lists
# them per category, alphabetically. Add the line and the target shows up.
## help@Build: show this menu (the default target)
.PHONY: help
help:
	@printf "\n$(BOLD)repo-status $(VERSION)$(RESET) (make <command>):\n"
	@for cat in Build Test Quality Hooks; do \
		printf "\n$(YELLOW)$(BOLD)%s$(RESET)\n" "$$cat"; \
		grep -hE "^## [^@:]+@$$cat: " Makefile | \
			sed -E 's/^## ([^@:]+)@[^:]+:[[:space:]]*(.*)/\1\t\2/' | \
			LC_ALL=C sort | \
			awk -F'\t' '{printf "  $(CYAN)%-16s$(RESET) %s\n", $$1, $$2}'; \
	done
	@printf "\n"

## build@Build: build build/repo-status with the hardened, warning-heavy flags
.PHONY: build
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

## test@Test: unit tests (cmocka) and black-box tests against throwaway repos
.PHONY: test
test: $(TEST_BINS) $(BIN)
	@for t in $(TEST_BINS); do "$$t" || exit 1; done
	@./tests/cli.sh $(BIN)

## test-asan@Test: the same tests under AddressSanitizer and UBSan (leaks fail)
.PHONY: test-asan
test-asan: $(ASAN_TESTS) $(ASAN_BIN)
	@for t in $(ASAN_TESTS); do $(ASAN_ENV) "$$t" || exit 1; done
	@$(ASAN_ENV) ./tests/cli.sh $(ASAN_BIN)

# Formatting and the other hooks run through prek, so they use the versions pinned in
# .pre-commit-config.yaml, not whatever is installed.
## format@Quality: clang-format every C source and header in place, at the pinned version
.PHONY: format
format:
	prek run clang-format --all-files || prek run clang-format --all-files

## analyze@Quality: clang-tidy over src/, include/ and tests/ (bug-finding checks, see .clang-tidy)
.PHONY: analyze
analyze:
	clang-tidy --quiet $(BIN_SRC) $(wildcard tests/test_*.c)

## lint@Quality: run every pre-commit hook on every file
.PHONY: lint
lint:
	prek run --all-files --show-diff-on-failure

## check@Quality: everything: lint, tests, ASan tests, static analysis
.PHONY: check
check: lint test test-asan analyze

## hooks@Hooks: install the git pre-commit hook with prek
.PHONY: hooks
hooks:
	prek install

# make install [PREFIX=~/.local] [DESTDIR=staging-dir]
PREFIX ?= /usr/local

## install@Build: install repo-status into PREFIX/bin (default /usr/local; DESTDIR stages)
.PHONY: install
install: $(BIN)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 $(BIN) $(DESTDIR)$(PREFIX)/bin/repo-status

## uninstall@Build: remove what install put in PREFIX/bin
.PHONY: uninstall
uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/repo-status

## clean@Build: remove build/
.PHONY: clean
clean:
	@rm -rf $(BUILD)

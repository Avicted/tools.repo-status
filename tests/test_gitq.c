/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <cmocka.h>

#include "arena.h"
#include "gitq.h"

#include <time.h>

static va_arena_t *arena;

static int
setup(void **state)
{
	(void)state;
	arena = arena_new((size_t)64 * 1024 * 1024);
	return arena != NULL ? 0 : -1;
}

static int
teardown(void **state)
{
	(void)state;
	va_arena_destroy(&arena);
	return 0;
}

static void
test_captures_stdout(void **state)
{
	(void)state;
	const char *const args[] = {"--version", NULL};
	char *output = NULL;
	size_t output_len = 0;
	assert_int_equal(gitq_run(arena, ".", args, &output, &output_len), 0);
	assert_non_null(output);
	assert_true(output_len > 0);
	assert_int_equal(strncmp(output, "git version", 11), 0);
	assert_int_equal(output[output_len], '\0');
	assert_true(va_arena_used_size(arena) > 0); /* it lives in the arena */
}

static void
test_reports_git_failure(void **state)
{
	(void)state;
	const char *const args[] = {"status", NULL};
	char *output = NULL;
	size_t output_len = 0;
	int exit_status = gitq_run(arena, "/nonexistent/repo-status-test", args, &output, &output_len);
	assert_true(exit_status > 0);
	assert_null(output); /* nothing to free on failure */
}

static void
test_empty_output(void **state)
{
	(void)state;
	const char *const args[] = {"stash", "list", NULL};
	char *output = NULL;
	size_t output_len = 0;
	/* outside any repo this fails; inside one it may be empty. Either way no crash. */
	(void)gitq_run(arena, "/", args, &output, &output_len);
}

static void
test_timeout_kills_git_and_children(void **state)
{
	(void)state;
	const char *const args[] = {"-c", "alias.slow=!sleep 5", "slow", NULL};
	char *output = NULL;
	size_t output_len = 0;
	struct timespec started, finished;
	clock_gettime(CLOCK_MONOTONIC, &started);
	assert_int_equal(gitq_run_timeout(arena, ".", args, 200, &output, &output_len), -1);
	clock_gettime(CLOCK_MONOTONIC, &finished);
	assert_true(finished.tv_sec - started.tv_sec < 3);
}

static void
test_output_grows_past_the_first_buffer(void **state)
{
	(void)state;
	/* more than the 4096-byte first buffer: forces the in-place growth */
	const char *const args[] = {"-c", "alias.big=!yes 0123456789 | head -c 100000", "big", NULL};
	char *output = NULL;
	size_t output_len = 0;
	assert_int_equal(gitq_run(arena, ".", args, &output, &output_len), 0);
	assert_int_equal(output_len, 100000);
	assert_int_equal(strlen(output), 100000);
	assert_int_equal(strncmp(output, "0123456789\n0123456789", 21), 0);
}

static void
test_full_arena_is_a_failure_not_a_crash(void **state)
{
	(void)state;
	va_arena_t *tiny = va_arena_create(256);
	const char *const args[] = {"--version", NULL};
	char *output = (char *)1;
	size_t output_len = 0;
	assert_non_null(tiny);
	assert_int_equal(gitq_run(tiny, ".", args, &output, &output_len), -1);
	assert_null(output);
	va_arena_destroy(&tiny);
}

static void
test_timeout_not_hit(void **state)
{
	(void)state;
	const char *const args[] = {"--version", NULL};
	char *output = NULL;
	size_t output_len = 0;
	assert_int_equal(gitq_run_timeout(arena, ".", args, 5000, &output, &output_len), 0);
	assert_int_equal(strncmp(output, "git version", 11), 0);
}

int
main(void)
{
	/* one test per line, whatever clang-format would pack */
	/* clang-format off */
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_captures_stdout),
		cmocka_unit_test(test_reports_git_failure),
		cmocka_unit_test(test_empty_output),
		cmocka_unit_test(test_timeout_kills_git_and_children),
		cmocka_unit_test(test_output_grows_past_the_first_buffer),
		cmocka_unit_test(test_full_arena_is_a_failure_not_a_crash),
		cmocka_unit_test(test_timeout_not_hit),
	};
	/* clang-format on */
	return cmocka_run_group_tests(tests, setup, teardown);
}

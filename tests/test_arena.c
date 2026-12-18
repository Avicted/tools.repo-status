/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <cmocka.h>

#include "arena.h"

static void
test_arena_is_usable_and_resettable(void **state)
{
	(void)state;
	va_arena_t *a = arena_new((size_t)16 * 1024 * 1024);
	assert_non_null(a);
	char *s = va_arena_strdup(a, "hello");
	assert_string_equal(s, "hello");
	assert_true(va_arena_used_size(a) > 0);
	va_arena_reset(a);
	assert_int_equal(va_arena_used_size(a), 0);
	va_arena_destroy(&a);
	assert_null(a);
}

static void
test_reserve_shrinks_instead_of_failing(void **state)
{
	(void)state;
	/* far more address space than any system grants: it must ask for less, not give up */
	va_arena_t *a = arena_new(SIZE_MAX / 4);
	assert_non_null(a);
	void *p = va_arena_alloc(a, 1024 * 1024);
	assert_non_null(p);
	memset(p, 0xAB, 1024 * 1024);
	va_arena_destroy(&a);
}

static void
test_too_small_a_request_is_refused(void **state)
{
	(void)state;
	assert_null(arena_new(0));
	assert_null(arena_new(1024)); /* below the 16 MiB floor */
}

int
main(void)
{
	/* one test per line, whatever clang-format would pack */
	/* clang-format off */
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_arena_is_usable_and_resettable),
		cmocka_unit_test(test_reserve_shrinks_instead_of_failing),
		cmocka_unit_test(test_too_small_a_request_is_refused),
	};
	/* clang-format on */
	return cmocka_run_group_tests(tests, NULL, NULL);
}

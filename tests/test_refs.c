/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <cmocka.h>

#include "refs.h"

static void
test_no_upstream_counts(void **state)
{
	(void)state;
	assert_int_equal(refs_count_unpushed("master\torigin/master\t\nfeature\t\t\n", "master"), 1);
}

static void
test_ahead_counts_behind_only_does_not(void **state)
{
	(void)state;
	const char *data = "a\torigin/a\t[ahead 2]\nb\torigin/b\t[behind 3]\nc\torigin/c\t[ahead 1, behind 1]\n"
					   "d\torigin/d\t\ne\torigin/e\t[gone]\n";
	assert_int_equal(refs_count_unpushed(data, NULL), 2);
}

static void
test_current_branch_excluded(void **state)
{
	(void)state;
	assert_int_equal(refs_count_unpushed("feature\t\t\nfeature-x\t\t\n", "feature"), 1);
}

static void
test_empty_and_malformed(void **state)
{
	(void)state;
	assert_int_equal(refs_count_unpushed("", "x"), 0);
	assert_int_equal(refs_count_unpushed("no-tabs-here\n", "x"), 0);
}

int
main(void)
{
	/* one test per line, whatever clang-format would pack */
	/* clang-format off */
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_no_upstream_counts),
		cmocka_unit_test(test_ahead_counts_behind_only_does_not),
		cmocka_unit_test(test_current_branch_excluded),
		cmocka_unit_test(test_empty_and_malformed),
	};
	/* clang-format on */
	return cmocka_run_group_tests(tests, NULL, NULL);
}

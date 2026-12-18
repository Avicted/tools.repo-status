/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <cmocka.h>

#include "gitq.h"

static void
test_captures_stdout(void **state)
{
	(void)state;
	const char *const args[] = {"--version", NULL};
	char *out = NULL;
	size_t len = 0;
	assert_int_equal(gitq_run(".", args, &out, &len), 0);
	assert_non_null(out);
	assert_true(len > 0);
	assert_int_equal(strncmp(out, "git version", 11), 0);
	assert_int_equal(out[len], '\0');
	free(out);
}

static void
test_reports_git_failure(void **state)
{
	(void)state;
	const char *const args[] = {"status", NULL};
	char *out = NULL;
	size_t len = 0;
	int rc = gitq_run("/nonexistent/repo-status-test", args, &out, &len);
	assert_true(rc > 0);
	free(out);
}

static void
test_empty_output(void **state)
{
	(void)state;
	const char *const args[] = {"stash", "list", NULL};
	char *out = NULL;
	size_t len = 0;
	/* outside any repo this fails; inside one it may be empty. Either way no crash. */
	int rc = gitq_run("/", args, &out, &len);
	if (rc >= 0)
	{
		free(out);
	}
}

int
main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_captures_stdout),
		cmocka_unit_test(test_reports_git_failure),
		cmocka_unit_test(test_empty_output),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}

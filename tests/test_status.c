/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <string.h>

#include <cmocka.h>

#include "status.h"

/* Parses a literal that may contain embedded NULs written as '|'. */
static int
parse(const char *text, struct repo_status *status)
{
	char buffer[1024];
	size_t length = strlen(text);
	assert_true(length < sizeof buffer);
	memcpy(buffer, text, length + 1);
	for (size_t i = 0; i < length; i++)
	{
		if (buffer[i] == '|')
		{
			buffer[i] = '\0';
		}
	}
	return status_parse(buffer, length, status);
}

static void
test_clean_branch(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(
		parse("# branch.oid abc|# branch.head master|# branch.upstream origin/master|# branch.ab +0 -0|", &status), 0);
	assert_string_equal(status.branch, "master");
	assert_string_equal(status.upstream, "origin/master");
	assert_true(status.has_upstream);
	assert_false(status.upstream_gone);
	assert_false(status.detached);
	assert_int_equal(status.ahead, 0);
	assert_int_equal(status.behind, 0);
	assert_int_equal(status.staged + status.modified + status.untracked + status.conflicts, 0);
}

static void
test_ahead_behind(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(
		parse("# branch.oid abc|# branch.head feature|# branch.upstream origin/feature|# branch.ab +3 -12|", &status),
		0);
	assert_int_equal(status.ahead, 3);
	assert_int_equal(status.behind, 12);
}

static void
test_detached(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(parse("# branch.oid abc|# branch.head (detached)|", &status), 0);
	assert_true(status.detached);
	assert_string_equal(status.branch, "");
	assert_false(status.has_upstream);
}

static void
test_no_upstream(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(parse("# branch.oid abc|# branch.head feature-x|", &status), 0);
	assert_string_equal(status.branch, "feature-x");
	assert_false(status.has_upstream);
	assert_false(status.upstream_gone);
}

static void
test_gone_upstream(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(parse("# branch.oid abc|# branch.head topic|# branch.upstream origin/topic|", &status), 0);
	assert_true(status.has_upstream);
	assert_true(status.upstream_gone);
}

static void
test_initial_commit(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(parse("# branch.oid (initial)|# branch.head master|? new.c|", &status), 0);
	assert_true(status.no_commits);
	assert_int_equal(status.untracked, 1);
}

static void
test_file_counts(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(parse("# branch.oid abc|# branch.head master|"
						   "1 M. N... 100644 100644 100644 h h staged.c|"
						   "1 .M N... 100644 100644 100644 h h worktree.c|"
						   "1 MM N... 100644 100644 100644 h h both.c|"
						   "2 R. N... 100644 100644 100644 h h R100 new name.c|old name.c|"
						   "u UU N... 100644 100644 100644 100644 h h h conflict.c|"
						   "? a.txt|? b.txt|! build/|",
						   &status),
					 0);
	assert_int_equal(status.staged, 3);
	assert_int_equal(status.modified, 2);
	assert_int_equal(status.untracked, 2);
	assert_int_equal(status.conflicts, 1);
}

static void
test_rename_orig_path_not_counted(void **state)
{
	(void)state;
	struct repo_status status;
	/* the original path starts like an untracked entry and must not be one */
	assert_int_equal(parse("2 R. N... 100644 100644 100644 h h R100 n.c|? looks untracked|", &status), 0);
	assert_int_equal(status.untracked, 0);
	assert_int_equal(status.staged, 1);
}

static void
test_empty(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(status_parse("", 0, &status), 0);
	assert_int_equal(status.staged, 0);
}

static void
test_malformed(void **state)
{
	(void)state;
	struct repo_status status;
	assert_int_equal(status_parse("? unterminated", 14, &status), -1);
	assert_int_equal(parse("garbage|", &status), -1);
	assert_int_equal(parse("# branch.ab +x -1|", &status), -1);
	assert_int_equal(parse("2 R. N... 100644 100644 100644 h h R100 n.c|", &status), -1);
}

static void
test_long_name_truncated(void **state)
{
	(void)state;
	struct repo_status status;
	char buffer[STATUS_NAME_MAX + 100] = "# branch.head ";
	size_t prefix_len = strlen(buffer);
	memset(buffer + prefix_len, 'x', STATUS_NAME_MAX + 50);
	buffer[prefix_len + STATUS_NAME_MAX + 50] = '\0';
	assert_int_equal(status_parse(buffer, prefix_len + STATUS_NAME_MAX + 51, &status), 0);
	assert_int_equal(strlen(status.branch), STATUS_NAME_MAX - 1);
}

int
main(void)
{
	/* one test per line, whatever clang-format would pack */
	/* clang-format off */
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_clean_branch),
		cmocka_unit_test(test_ahead_behind),
		cmocka_unit_test(test_detached),
		cmocka_unit_test(test_no_upstream),
		cmocka_unit_test(test_gone_upstream),
		cmocka_unit_test(test_initial_commit),
		cmocka_unit_test(test_file_counts),
		cmocka_unit_test(test_rename_orig_path_not_counted),
		cmocka_unit_test(test_empty),
		cmocka_unit_test(test_malformed),
		cmocka_unit_test(test_long_name_truncated),
	};
	/* clang-format on */
	return cmocka_run_group_tests(tests, NULL, NULL);
}

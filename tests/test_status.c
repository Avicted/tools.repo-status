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
parse(const char *s, struct repo_status *st)
{
	char buf[1024];
	size_t n = strlen(s);
	assert_true(n < sizeof buf);
	memcpy(buf, s, n + 1);
	for (size_t i = 0; i < n; i++)
	{
		if (buf[i] == '|')
		{
			buf[i] = '\0';
		}
	}
	return status_parse(buf, n, st);
}

static void
test_clean_branch(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(
		parse("# branch.oid abc|# branch.head master|# branch.upstream origin/master|# branch.ab +0 -0|", &st), 0);
	assert_string_equal(st.branch, "master");
	assert_string_equal(st.upstream, "origin/master");
	assert_true(st.has_upstream);
	assert_false(st.upstream_gone);
	assert_false(st.detached);
	assert_int_equal(st.ahead, 0);
	assert_int_equal(st.behind, 0);
	assert_int_equal(st.staged + st.modified + st.untracked + st.conflicts, 0);
}

static void
test_ahead_behind(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(
		parse("# branch.oid abc|# branch.head feature|# branch.upstream origin/feature|# branch.ab +3 -12|", &st), 0);
	assert_int_equal(st.ahead, 3);
	assert_int_equal(st.behind, 12);
}

static void
test_detached(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(parse("# branch.oid abc|# branch.head (detached)|", &st), 0);
	assert_true(st.detached);
	assert_string_equal(st.branch, "");
	assert_false(st.has_upstream);
}

static void
test_no_upstream(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(parse("# branch.oid abc|# branch.head feature-x|", &st), 0);
	assert_string_equal(st.branch, "feature-x");
	assert_false(st.has_upstream);
	assert_false(st.upstream_gone);
}

static void
test_gone_upstream(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(parse("# branch.oid abc|# branch.head topic|# branch.upstream origin/topic|", &st), 0);
	assert_true(st.has_upstream);
	assert_true(st.upstream_gone);
}

static void
test_initial_commit(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(parse("# branch.oid (initial)|# branch.head master|? new.c|", &st), 0);
	assert_true(st.no_commits);
	assert_int_equal(st.untracked, 1);
}

static void
test_file_counts(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(parse("# branch.oid abc|# branch.head master|"
						   "1 M. N... 100644 100644 100644 h h staged.c|"
						   "1 .M N... 100644 100644 100644 h h worktree.c|"
						   "1 MM N... 100644 100644 100644 h h both.c|"
						   "2 R. N... 100644 100644 100644 h h R100 new name.c|old name.c|"
						   "u UU N... 100644 100644 100644 100644 h h h conflict.c|"
						   "? a.txt|? b.txt|! build/|",
						   &st),
					 0);
	assert_int_equal(st.staged, 3);
	assert_int_equal(st.modified, 2);
	assert_int_equal(st.untracked, 2);
	assert_int_equal(st.conflicts, 1);
}

static void
test_rename_orig_path_not_counted(void **state)
{
	(void)state;
	struct repo_status st;
	/* the original path starts like an untracked entry and must not be one */
	assert_int_equal(parse("2 R. N... 100644 100644 100644 h h R100 n.c|? looks untracked|", &st), 0);
	assert_int_equal(st.untracked, 0);
	assert_int_equal(st.staged, 1);
}

static void
test_empty(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(status_parse("", 0, &st), 0);
	assert_int_equal(st.staged, 0);
}

static void
test_malformed(void **state)
{
	(void)state;
	struct repo_status st;
	assert_int_equal(status_parse("? unterminated", 14, &st), -1);
	assert_int_equal(parse("garbage|", &st), -1);
	assert_int_equal(parse("# branch.ab +x -1|", &st), -1);
	assert_int_equal(parse("2 R. N... 100644 100644 100644 h h R100 n.c|", &st), -1);
}

static void
test_long_name_truncated(void **state)
{
	(void)state;
	struct repo_status st;
	char buf[STATUS_NAME_MAX + 100] = "# branch.head ";
	size_t n = strlen(buf);
	memset(buf + n, 'x', STATUS_NAME_MAX + 50);
	buf[n + STATUS_NAME_MAX + 50] = '\0';
	assert_int_equal(status_parse(buf, n + STATUS_NAME_MAX + 51, &st), 0);
	assert_int_equal(strlen(st.branch), STATUS_NAME_MAX - 1);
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

/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <cmocka.h>

#include "scan.h"

#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[256];

static void
mk(const char *rel)
{
	char p[512];
	snprintf(p, sizeof p, "%s/%s", root, rel);
	assert_int_equal(mkdir(p, 0700), 0);
}

static void
touch(const char *rel)
{
	char p[512];
	snprintf(p, sizeof p, "%s/%s", root, rel);
	FILE *f = fopen(p, "w");
	assert_non_null(f);
	fclose(f);
}

static int
setup(void **state)
{
	(void)state;
	snprintf(root, sizeof root, "/tmp/repo-status-scan-XXXXXX");
	assert_non_null(mkdtemp(root));
	mk("b");
	mk("b/.git"); /* repo with a .git directory */
	mk("a");
	touch("a/.git"); /* worktree: .git is a file */
	mk("plain");	 /* not a repo */
	mk("plain/inner");
	mk("plain/inner/.git");
	mk(".hidden");
	mk(".hidden/.git");
	mk("b/nested");
	mk("b/nested/.git"); /* inside a repo: never reached */
	touch("file.txt");
	return 0;
}

static int
teardown(void **state)
{
	(void)state;
	char cmd[300];
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
	return system(cmd);
}

static void
test_depth_one(void **state)
{
	(void)state;
	struct repo_list l = {0};
	assert_int_equal(scan_repos(root, 1, &l), 0);
	repo_list_finish(&l);
	assert_int_equal(l.count, 2);
	assert_true(strstr(l.paths[0], "/a") != NULL);
	assert_true(strstr(l.paths[1], "/b") != NULL);
	repo_list_free(&l);
}

static void
test_depth_two_finds_nested(void **state)
{
	(void)state;
	struct repo_list l = {0};
	assert_int_equal(scan_repos(root, 2, &l), 0);
	repo_list_finish(&l);
	assert_int_equal(l.count, 3);
	assert_true(strstr(l.paths[2], "/plain/inner") != NULL);
	repo_list_free(&l);
}

static void
test_root_is_repo(void **state)
{
	(void)state;
	char b[300];
	snprintf(b, sizeof b, "%s/b", root);
	struct repo_list l = {0};
	assert_int_equal(scan_repos(b, 3, &l), 0);
	assert_int_equal(l.count, 1);
	repo_list_free(&l);
}

static void
test_trailing_slash_is_the_same_directory(void **state)
{
	(void)state;
	char with_slash[300];
	snprintf(with_slash, sizeof with_slash, "%s//", root);
	struct repo_list l = {0};
	assert_int_equal(scan_repos(root, 1, &l), 0);
	assert_int_equal(scan_repos(with_slash, 1, &l), 0);
	repo_list_finish(&l);
	assert_int_equal(l.count, 2); /* not 4: no "root//a" next to "root/a" */
	assert_null(strstr(l.paths[0], "//"));
	repo_list_free(&l);
}

static void
test_unreadable_root(void **state)
{
	(void)state;
	struct repo_list l = {0};
	assert_int_equal(scan_repos("/nonexistent/repo-status", 1, &l), -1);
	assert_int_equal(l.count, 0);
	repo_list_free(&l);
}

static void
test_duplicates_removed(void **state)
{
	(void)state;
	struct repo_list l = {0};
	assert_int_equal(scan_repos(root, 1, &l), 0);
	assert_int_equal(scan_repos(root, 1, &l), 0);
	assert_int_equal(l.count, 4);
	repo_list_finish(&l);
	assert_int_equal(l.count, 2);
	repo_list_free(&l);
}

int
main(void)
{
	/* one test per line, whatever clang-format would pack */
	/* clang-format off */
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(test_depth_one),
		cmocka_unit_test(test_depth_two_finds_nested),
		cmocka_unit_test(test_root_is_repo),
		cmocka_unit_test(test_trailing_slash_is_the_same_directory),
		cmocka_unit_test(test_unreadable_root),
		cmocka_unit_test(test_duplicates_removed),
	};
	/* clang-format on */
	return cmocka_run_group_tests(tests, setup, teardown);
}

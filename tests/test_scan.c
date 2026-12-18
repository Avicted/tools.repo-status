/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <cmocka.h>

#include "arena.h"
#include "scan.h"

#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[256];
static va_arena_t *arena;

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
	arena = arena_new((size_t)64 * 1024 * 1024);
	assert_non_null(arena);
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
	va_arena_destroy(&arena);
	char cmd[300];
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
	return system(cmd);
}

static void
test_depth_one(void **state)
{
	(void)state;
	struct repo_list l;
	repo_list_init(&l, arena);
	assert_int_equal(scan_repos(root, 1, &l), 0);
	repo_list_finish(&l);
	assert_int_equal(l.count, 2);
	assert_true(strstr(l.paths[0], "/a") != NULL);
	assert_true(strstr(l.paths[1], "/b") != NULL);
}

static void
test_depth_two_finds_nested(void **state)
{
	(void)state;
	struct repo_list l;
	repo_list_init(&l, arena);
	assert_int_equal(scan_repos(root, 2, &l), 0);
	repo_list_finish(&l);
	assert_int_equal(l.count, 3);
	assert_true(strstr(l.paths[2], "/plain/inner") != NULL);
}

static void
test_root_is_repo(void **state)
{
	(void)state;
	char b[300];
	snprintf(b, sizeof b, "%s/b", root);
	struct repo_list l;
	repo_list_init(&l, arena);
	assert_int_equal(scan_repos(b, 3, &l), 0);
	assert_int_equal(l.count, 1);
}

static void
test_trailing_slash_is_the_same_directory(void **state)
{
	(void)state;
	char with_slash[300];
	snprintf(with_slash, sizeof with_slash, "%s//", root);
	struct repo_list l;
	repo_list_init(&l, arena);
	assert_int_equal(scan_repos(root, 1, &l), 0);
	assert_int_equal(scan_repos(with_slash, 1, &l), 0);
	repo_list_finish(&l);
	assert_int_equal(l.count, 2); /* not 4: no "root//a" next to "root/a" */
	assert_null(strstr(l.paths[0], "//"));
}

static void
test_many_repos_grow_the_list(void **state)
{
	(void)state;
	char many[300], p[600];
	snprintf(many, sizeof many, "%s/many", root);
	assert_int_equal(mkdir(many, 0700), 0);
	for (int i = 0; i < 300; i++) /* past the first capacity of 64, twice */
	{
		snprintf(p, sizeof p, "%s/r%03d", many, i);
		assert_int_equal(mkdir(p, 0700), 0);
		snprintf(p, sizeof p, "%s/r%03d/.git", many, i);
		assert_int_equal(mkdir(p, 0700), 0);
	}
	struct repo_list l;
	repo_list_init(&l, arena);
	assert_int_equal(scan_repos(many, 1, &l), 0);
	repo_list_finish(&l);
	assert_int_equal(l.count, 300);
	assert_true(strstr(l.paths[0], "/r000") != NULL);
	assert_true(strstr(l.paths[299], "/r299") != NULL);
}

static void
test_unreadable_root(void **state)
{
	(void)state;
	struct repo_list l;
	repo_list_init(&l, arena);
	assert_int_equal(scan_repos("/nonexistent/repo-status", 1, &l), -1);
	assert_int_equal(l.count, 0);
}

static void
test_duplicates_removed(void **state)
{
	(void)state;
	struct repo_list l;
	repo_list_init(&l, arena);
	assert_int_equal(scan_repos(root, 1, &l), 0);
	assert_int_equal(scan_repos(root, 1, &l), 0);
	assert_int_equal(l.count, 4);
	repo_list_finish(&l);
	assert_int_equal(l.count, 2);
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
		cmocka_unit_test(test_many_repos_grow_the_list),
		cmocka_unit_test(test_unreadable_root),
		cmocka_unit_test(test_duplicates_removed),
	};
	/* clang-format on */
	return cmocka_run_group_tests(tests, setup, teardown);
}

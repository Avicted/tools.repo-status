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

#include <ftw.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[256];
static va_arena_t *arena;

static void
mk(const char *rel)
{
	char path[512];
	snprintf(path, sizeof path, "%s/%s", root, rel);
	assert_int_equal(mkdir(path, 0700), 0);
}

static void
touch(const char *rel)
{
	char path[512];
	snprintf(path, sizeof path, "%s/%s", root, rel);
	FILE *file = fopen(path, "w");
	assert_non_null(file);
	fclose(file);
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

/* nftw hands over contents before their directory (FTW_DEPTH), so remove() finds each one empty. */
static int
remove_entry(const char *path, const struct stat *info, int type, struct FTW *position)
{
	(void)info;
	(void)type;
	(void)position;
	return remove(path);
}

static int
teardown(void **state)
{
	(void)state;
	va_arena_destroy(&arena);
	return nftw(root, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
}

static void
test_depth_one(void **state)
{
	(void)state;
	struct repo_list list;
	repo_list_init(&list, arena);
	assert_int_equal(scan_repos(root, 1, &list), 0);
	repo_list_finish(&list);
	assert_int_equal(list.count, 2);
	assert_true(strstr(list.paths[0], "/a") != NULL);
	assert_true(strstr(list.paths[1], "/b") != NULL);
}

static void
test_depth_two_finds_nested(void **state)
{
	(void)state;
	struct repo_list list;
	repo_list_init(&list, arena);
	assert_int_equal(scan_repos(root, 2, &list), 0);
	repo_list_finish(&list);
	assert_int_equal(list.count, 3);
	assert_true(strstr(list.paths[2], "/plain/inner") != NULL);
}

static void
test_root_is_repo(void **state)
{
	(void)state;
	char repo_path[300];
	snprintf(repo_path, sizeof repo_path, "%s/b", root);
	struct repo_list list;
	repo_list_init(&list, arena);
	assert_int_equal(scan_repos(repo_path, 3, &list), 0);
	assert_int_equal(list.count, 1);
}

static void
test_trailing_slash_is_the_same_directory(void **state)
{
	(void)state;
	char with_slash[300];
	snprintf(with_slash, sizeof with_slash, "%s//", root);
	struct repo_list list;
	repo_list_init(&list, arena);
	assert_int_equal(scan_repos(root, 1, &list), 0);
	assert_int_equal(scan_repos(with_slash, 1, &list), 0);
	repo_list_finish(&list);
	assert_int_equal(list.count, 2); /* not 4: no "root//a" next to "root/a" */
	assert_null(strstr(list.paths[0], "//"));
}

static void
test_many_repos_grow_the_list(void **state)
{
	(void)state;
	char many[300], path[600];
	snprintf(many, sizeof many, "%s/many", root);
	assert_int_equal(mkdir(many, 0700), 0);
	for (int i = 0; i < 300; i++) /* past the first capacity of 64, twice */
	{
		snprintf(path, sizeof path, "%s/r%03d", many, i);
		assert_int_equal(mkdir(path, 0700), 0);
		snprintf(path, sizeof path, "%s/r%03d/.git", many, i);
		assert_int_equal(mkdir(path, 0700), 0);
	}
	struct repo_list list;
	repo_list_init(&list, arena);
	assert_int_equal(scan_repos(many, 1, &list), 0);
	repo_list_finish(&list);
	assert_int_equal(list.count, 300);
	assert_true(strstr(list.paths[0], "/r000") != NULL);
	assert_true(strstr(list.paths[299], "/r299") != NULL);
}

static void
test_unreadable_root(void **state)
{
	(void)state;
	struct repo_list list;
	repo_list_init(&list, arena);
	assert_int_equal(scan_repos("/nonexistent/repo-status", 1, &list), -1);
	assert_int_equal(list.count, 0);
}

static void
test_duplicates_removed(void **state)
{
	(void)state;
	struct repo_list list;
	repo_list_init(&list, arena);
	assert_int_equal(scan_repos(root, 1, &list), 0);
	assert_int_equal(scan_repos(root, 1, &list), 0);
	assert_int_equal(list.count, 4);
	repo_list_finish(&list);
	assert_int_equal(list.count, 2);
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

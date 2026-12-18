/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "scan.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

void
repo_list_init(struct repo_list *list, va_arena_t *arena)
{
	*list = (struct repo_list){.arena = arena};
}

static int
list_add(struct repo_list *list, const char *path)
{
	if (list->count == list->capacity)
	{
		size_t grown = list->capacity > 0 ? list->capacity * 2 : 64;
		char **paths =
			va_arena_realloc(list->arena, list->paths, list->capacity * sizeof *paths, grown * sizeof *paths);
		if (paths == NULL)
		{
			return -1;
		}
		list->paths = paths;
		list->capacity = grown;
	}
	char *copy = va_arena_strdup(list->arena, path);
	if (copy == NULL)
	{
		return -1;
	}
	list->paths[list->count++] = copy;
	return 0;
}

static int
is_repo(const char *dir)
{
	char path[4096];
	struct stat sb;
	if (snprintf(path, sizeof path, "%s/.git", dir) >= (int)sizeof path)
	{
		return 0;
	}
	return stat(path, &sb) == 0;
}

static int
walk(const char *dir, int levels, struct repo_list *list)
{
	DIR *d = opendir(dir);
	if (d == NULL)
	{
		return 1; /* unreadable */
	}
	int rc = 0;
	struct dirent *e;
	while (rc == 0 && (e = readdir(d)) != NULL)
	{
		if (e->d_name[0] == '.')
		{
			continue;
		}
		char child[4096];
		struct stat sb;
		if (snprintf(child, sizeof child, "%s/%s", dir, e->d_name) >= (int)sizeof child || lstat(child, &sb) != 0 ||
			!S_ISDIR(sb.st_mode))
		{
			continue;
		}
		if (is_repo(child))
		{
			rc = list_add(list, child);
		}
		else if (levels > 1)
		{
			/* an unreadable subdirectory is skipped; running out of memory is not */
			rc = walk(child, levels - 1, list) < 0 ? -1 : 0;
		}
	}
	closedir(d);
	return rc;
}

int
scan_repos(const char *root, int depth, struct repo_list *list)
{
	char norm[4096];
	size_t n = strlen(root);
	if (n >= sizeof norm)
	{
		return -1;
	}
	memcpy(norm, root, n + 1);
	while (n > 1 && norm[n - 1] == '/')
	{
		norm[--n] = '\0'; /* "dir/" and "dir" are the same directory */
	}

	if (is_repo(norm))
	{
		/* a repo named directly gets its real name, not "." or "dir/.." */
		char real[4096];
		return list_add(list, realpath(norm, real) != NULL ? real : norm);
	}
	return walk(norm, depth, list) == 0 ? 0 : -1;
}

static int
cmp_paths(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

void
repo_list_finish(struct repo_list *list)
{
	if (list->count == 0)
	{
		return;
	}
	qsort(list->paths, list->count, sizeof *list->paths, cmp_paths);
	size_t out = 1;
	for (size_t i = 1; i < list->count; i++)
	{
		if (strcmp(list->paths[i], list->paths[out - 1]) != 0)
		{
			list->paths[out++] = list->paths[i];
		}
	}
	list->count = out;
}

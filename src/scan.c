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
	struct stat git_stat;
	if (snprintf(path, sizeof path, "%s/.git", dir) >= (int)sizeof path)
	{
		return 0;
	}
	return stat(path, &git_stat) == 0;
}

static int
walk(const char *dir, int levels, struct repo_list *list)
{
	DIR *directory = opendir(dir);
	if (directory == NULL)
	{
		return 1; /* unreadable */
	}
	int result = 0;
	struct dirent *entry;
	while (result == 0 && (entry = readdir(directory)) != NULL)
	{
		if (entry->d_name[0] == '.')
		{
			continue;
		}
		char child[4096];
		struct stat child_stat;
		if (snprintf(child, sizeof child, "%s/%s", dir, entry->d_name) >= (int)sizeof child ||
			lstat(child, &child_stat) != 0 || !S_ISDIR(child_stat.st_mode))
		{
			continue;
		}
		if (is_repo(child))
		{
			result = list_add(list, child);
		}
		else if (levels > 1)
		{
			/* an unreadable subdirectory is skipped; running out of memory is not */
			result = walk(child, levels - 1, list) < 0 ? -1 : 0;
		}
	}
	closedir(directory);
	return result;
}

int
scan_repos(const char *root, int depth, struct repo_list *list)
{
	char normalized[4096];
	size_t length = strlen(root);
	if (length >= sizeof normalized)
	{
		return -1;
	}
	memcpy(normalized, root, length + 1);
	while (length > 1 && normalized[length - 1] == '/')
	{
		normalized[--length] = '\0'; /* "dir/" and "dir" are the same directory */
	}

	if (is_repo(normalized))
	{
		/* a repo named directly gets its real name, not "." or "dir/.." */
		char resolved[4096];
		return list_add(list, realpath(normalized, resolved) != NULL ? resolved : normalized);
	}
	return walk(normalized, depth, list) == 0 ? 0 : -1;
}

static int
cmp_paths(const void *left, const void *right)
{
	return strcmp(*(char *const *)left, *(char *const *)right);
}

void
repo_list_finish(struct repo_list *list)
{
	if (list->count == 0)
	{
		return;
	}
	qsort(list->paths, list->count, sizeof *list->paths, cmp_paths);
	size_t kept = 1;
	for (size_t i = 1; i < list->count; i++)
	{
		if (strcmp(list->paths[i], list->paths[kept - 1]) != 0)
		{
			list->paths[kept++] = list->paths[i];
		}
	}
	list->count = kept;
}

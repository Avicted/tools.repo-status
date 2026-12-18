/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "scan.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int
list_add(struct repo_list *list, const char *path)
{
	char **grown = realloc(list->paths, (list->count + 1) * sizeof *grown);
	if (grown == NULL)
	{
		return -1;
	}
	list->paths = grown;
	char *copy = strdup(path);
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
		return -1;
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
		if (snprintf(child, sizeof child, "%s/%s", dir, e->d_name) >= (int)sizeof child
		    || lstat(child, &sb) != 0 || !S_ISDIR(sb.st_mode))
		{
			continue;
		}
		if (is_repo(child))
		{
			rc = list_add(list, child);
		}
		else if (levels > 1)
		{
			walk(child, levels - 1, list); /* an unreadable subdirectory is skipped */
		}
	}
	closedir(d);
	return rc;
}

int
scan_repos(const char *root, int depth, struct repo_list *list)
{
	if (is_repo(root))
	{
		return list_add(list, root);
	}
	return walk(root, depth, list);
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
		if (strcmp(list->paths[i], list->paths[out - 1]) == 0)
		{
			free(list->paths[i]);
		}
		else
		{
			list->paths[out++] = list->paths[i];
		}
	}
	list->count = out;
}

void
repo_list_free(struct repo_list *list)
{
	for (size_t i = 0; i < list->count; i++)
	{
		free(list->paths[i]);
	}
	free(list->paths);
	list->paths = NULL;
	list->count = 0;
}

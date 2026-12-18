/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef SCAN_H
#define SCAN_H

#include <stddef.h>

struct repo_list
{
	char **paths; /* sorted, no duplicates */
	size_t count;
};

/* Finds git working trees at or below root, at most depth directory levels
 * down (depth 1 = root's direct children). A directory holding a .git entry
 * (directory or gitfile) is a repo and is not searched further. Hidden
 * directories are skipped. Appends to list; returns -1 if root is unreadable
 * or on allocation failure. */
int scan_repos(const char *root, int depth, struct repo_list *list);

/* Sorts and removes duplicate paths. */
void repo_list_finish(struct repo_list *list);

void repo_list_free(struct repo_list *list);

#endif

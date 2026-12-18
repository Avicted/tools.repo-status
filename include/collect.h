/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef COLLECT_H
#define COLLECT_H

#include "status.h"

#include <stdbool.h>

struct repo_info
{
	const char *path;
	const char *name; /* last path component, points into path */
	struct repo_status st;
	bool error;          /* git failed; the other fields are not meaningful */
	bool has_remote;     /* at least one remote configured */
	unsigned stash;      /* stash entries */
	unsigned unpushed;   /* other local branches with unpushed work */
};

/* Asks git about one repo. Never fails hard: problems set info->error. */
void collect_repo(const char *path, struct repo_info *info);

/* Whether the repo has anything worth looking at: errors, local changes,
 * stashes, commits to push or pull, unpushed branches, a detached HEAD, a
 * lost upstream, or (when a remote exists) a branch that tracks nothing. */
bool repo_needs_attention(const struct repo_info *info);

#endif

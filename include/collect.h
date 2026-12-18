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
	bool fetch_failed;   /* --fetch failed or timed out; sync counts may be stale */
	unsigned stash;      /* stash entries */
	unsigned unpushed;   /* other local branches with unpushed work */
};

/* Asks git about one repo, fetching its remotes first if fetch is set. Never
 * fails hard: problems set info->error. Safe to call from several threads. */
void collect_repo(const char *path, bool fetch, struct repo_info *info);

/* The current branch tracks nothing although the repo has a remote. */
bool repo_no_upstream(const struct repo_info *info);

/* Whether the repo has anything worth looking at: errors, local changes,
 * stashes, commits to push or pull, unpushed branches, a detached HEAD, a
 * lost upstream, or (when a remote exists) a branch that tracks nothing. */
bool repo_needs_attention(const struct repo_info *info);

#endif

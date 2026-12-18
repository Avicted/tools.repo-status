/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef COLLECT_H
#define COLLECT_H

#include "status.h"
#include "va_arena.h"

#include <stdbool.h>

struct repo_info
{
	const char *path;
	const char *name; /* last path component, points into path */
	struct repo_status status;
	bool error;		   /* git failed; the other fields are not meaningful */
	bool has_remote;   /* at least one remote configured */
	bool fetch_failed; /* --fetch failed or timed out; sync counts may be stale */
	unsigned stash;	   /* stash entries */
	unsigned unpushed; /* other local branches with unpushed work */
};

/* Asks git about one repo, fetching its remotes first if fetch is set. Never fails hard:
 * problems, including a NULL or full arena, set info->error. Git's output is allocated from
 * arena and nothing in info points into it, so the caller may reset the arena right after.
 * Safe to call from several threads, each with its own arena. */
void
collect_repo(const char *path, bool fetch, struct repo_info *info, va_arena_t *arena);

/* The current branch tracks nothing although the repo has a remote. */
bool
repo_no_upstream(const struct repo_info *info);

/* Whether the repo has anything worth looking at: errors, local changes,
 * stashes, commits to push or pull, unpushed branches, a detached HEAD, a
 * lost upstream, or (when a remote exists) a branch that tracks nothing. */
bool
repo_needs_attention(const struct repo_info *info);

#endif

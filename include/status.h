/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef STATUS_H
#define STATUS_H

#include <stdbool.h>
#include <stddef.h>

#define STATUS_NAME_MAX 4096

/* What `git status --porcelain=v2 --branch -z` says about one working tree. */
struct repo_status
{
	char branch[STATUS_NAME_MAX];	/* empty when detached */
	char upstream[STATUS_NAME_MAX]; /* empty when none is configured */
	bool detached;
	bool has_upstream;
	bool upstream_gone; /* configured, but the remote-tracking ref is missing */
	bool no_commits;	/* initial branch, nothing committed yet */
	unsigned ahead;
	unsigned behind;
	unsigned staged;
	unsigned modified;
	unsigned untracked;
	unsigned conflicts;
};

/* Parses the NUL-separated output of `git status --porcelain=v2 --branch -z`.
 * Returns 0, or -1 when the data is malformed (status is then unspecified). */
int
status_parse(const char *data, size_t data_len, struct repo_status *status);

#endif

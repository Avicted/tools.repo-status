/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef REFS_H
#define REFS_H

#include <stddef.h>

/* Counts local branches, other than current, that have unpushed work: no
 * upstream, or ahead of it. data is the NUL-terminated output of
 * `git for-each-ref --format='%(refname:lstrip=2)%09%(upstream:short)%09%(upstream:track)' refs/heads`.
 * current may be NULL or empty (detached HEAD). */
unsigned
refs_count_unpushed(const char *data, const char *current);

#endif

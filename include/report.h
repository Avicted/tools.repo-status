/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef REPORT_H
#define REPORT_H

#include "collect.h"
#include "options.h"
#include "va_arena.h"

#include <stdio.h>

/* Whether to color output going to stdout: --color=always/never win, else
 * a terminal that is not "dumb", unless NO_COLOR is set to anything. */
bool
report_use_color(enum color_mode mode);

/* One tab-separated line:
 * name branch ahead behind staged modified untracked conflicts stash unpushed flags
 * branch is "-" when detached or unknown; flags is a comma list of detached,
 * no-upstream, gone, fetch-failed, error, or "-". */
void
report_porcelain(FILE *stream, const struct repo_info *info);

/* Aligned table of the given repos, then nothing else. Scratch memory comes from arena and is
 * given back before returning. Names that come from
 * the file system or from git have control characters replaced by '?'. */
void
report_table(FILE *stream, const struct repo_info *const *rows, size_t row_count, bool color, va_arena_t *arena);

#endif

/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef POOL_H
#define POOL_H

#include "collect.h"
#include "va_arena.h"

#include <stddef.h>

/* Fills infos[i] for paths[i] (i < count) using up to jobs threads; jobs <= 0
 * picks one per CPU. infos must have room for count entries. Each thread gets its own arena for git's
 * output, reset after every repo; arena (the caller's, used by one thread at a time) holds the
 * thread handles. */
void
collect_all(va_arena_t *arena, const char *const *paths, size_t count, bool fetch, int jobs, struct repo_info *infos);

#endif

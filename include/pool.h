/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef POOL_H
#define POOL_H

#include "collect.h"

#include <stddef.h>

/* Fills infos[i] for paths[i] (i < n) using up to jobs threads; jobs <= 0
 * picks one per CPU. infos must have room for n entries. */
void
collect_all(const char *const *paths, size_t n, bool fetch, int jobs, struct repo_info *infos);

#endif

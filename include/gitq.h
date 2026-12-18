/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef GITQ_H
#define GITQ_H

#include "va_arena.h"

#include <stdbool.h>
#include <stddef.h>

#define GITQ_MAX_OUT ((size_t)64 * 1024 * 1024)

/* Call once, before any thread runs git: git must never prompt or take optional locks, and
 * SIGINT, SIGTERM and SIGHUP kill every running git (and what it started) before this process
 * dies. A signal that is being ignored stays ignored. */
void
gitq_init(void);

/* Runs `git -C repo args...` without a shell and captures stdout in a NUL-terminated buffer
 * allocated from arena; it lives until the arena is reset or popped, and is never freed
 * separately. Stderr and stdin are /dev/null. args is NULL-terminated. Safe to call from several
 * threads, each with its own arena (an arena is not thread-safe).
 *
 * timeout_ms > 0 kills git and anything it started once that much time has
 * passed. Returns git's exit status, or -1 if git could not run, was killed,
 * timed output, printed more than GITQ_MAX_OUT bytes, or the arena is full.
 * *output is NULL unless the return value is 0. */
int
gitq_run_timeout(va_arena_t *arena, const char *repo, const char *const *args, int timeout_ms, char **output,
				 size_t *output_len);

/* gitq_run_timeout without a timeout. */
int
gitq_run(va_arena_t *arena, const char *repo, const char *const *args, char **output, size_t *output_len);

#endif

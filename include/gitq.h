/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef GITQ_H
#define GITQ_H

#include <stddef.h>

/* Runs `git -C repo args...` without a shell and captures stdout in a
 * malloc'd, NUL-terminated buffer (caller frees). Stderr is discarded and git
 * never prompts or takes optional locks. args is NULL-terminated.
 * Returns git's exit status, or -1 if git could not run, was killed, or
 * printed more than GITQ_MAX_OUT bytes. */
#define GITQ_MAX_OUT ((size_t)64 << 20)

int gitq_run(const char *repo, const char *const *args, char **out, size_t *out_len);

#endif

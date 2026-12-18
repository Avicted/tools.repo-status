/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef GITQ_H
#define GITQ_H

#include <stdbool.h>
#include <stddef.h>

#define GITQ_MAX_OUT ((size_t)64 * 1024 * 1024)

/* Call once, before any thread runs git: git must never prompt or take
 * optional locks. With batch_ssh, ssh is also told never to ask questions
 * (unless GIT_SSH_COMMAND is already set), so a fetch cannot hang on a
 * passphrase or host key prompt. */
void
gitq_init(bool batch_ssh);

/* Runs `git -C repo args...` without a shell and captures stdout in a
 * malloc'd, NUL-terminated buffer. The caller owns the buffer, and only when
 * the return value is 0; otherwise *out is not set to a buffer. Stderr and stdin are
 * /dev/null. args is NULL-terminated. Safe to call from several threads.
 *
 * timeout_ms > 0 kills git and anything it started once that much time has
 * passed. Returns git's exit status, or -1 if git could not run, was killed,
 * timed out, or printed more than GITQ_MAX_OUT bytes. */
int
gitq_run_timeout(const char *repo, const char *const *args, int timeout_ms, char **out, size_t *out_len);

/* gitq_run_timeout without a timeout. */
int
gitq_run(const char *repo, const char *const *args, char **out, size_t *out_len);

#endif

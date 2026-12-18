/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "collect.h"

#include "arena.h"
#include "gitq.h"
#include "refs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FETCH_TIMEOUT_MS 30000

static unsigned
count_lines(const char *data, size_t len)
{
	unsigned n = 0;
	for (size_t i = 0; i < len; i++)
	{
		if (data[i] == '\n')
		{
			n++;
		}
	}
	return n;
}

/* A fetch must never wait for a password or a host key answer. ssh is told so with BatchMode,
 * added to whatever ssh command the repository is already set up to use (core.sshCommand), so a
 * per-repo key keeps working. An ssh command chosen through the environment is left alone. */
static bool
fetch_remotes(va_arena_t *arena, const char *path)
{
	const char *args[8] = {"fetch", "--all", "--prune", "--quiet", NULL};
	char opt[1100];
	char *out = NULL;
	size_t len = 0;

	if (getenv("GIT_SSH_COMMAND") == NULL && getenv("GIT_SSH") == NULL)
	{
		static const char *const get_args[] = {"config", "--get", "core.sshCommand", NULL};
		int rc = gitq_run(arena, path, get_args, &out, &len);
		while (rc == 0 && len > 0 && (out[len - 1] == '\n' || out[len - 1] == ' '))
		{
			out[--len] = '\0';
		}
		/* exit status 1 means the key is not set */
		const char *base = rc == 0 && len > 0 ? out : "ssh";
		if ((rc == 0 || rc == 1) && len < 1000 &&
			snprintf(opt, sizeof opt, "core.sshCommand=%s -o BatchMode=yes", base) < (int)sizeof opt)
		{
			static const char *const batched[] = {"-c", NULL, "fetch", "--all", "--prune", "--quiet", NULL};
			memcpy(args, batched, sizeof batched);
			args[1] = opt;
		}
		out = NULL;
	}

	bool ok = gitq_run_timeout(arena, path, args, FETCH_TIMEOUT_MS, &out, &len) == 0;
	return ok;
}

void
collect_repo(const char *path, bool fetch, struct repo_info *info, va_arena_t *arena)
{
	static const char *const status_args[] = {"status", "--porcelain=v2",			"--branch",
											  "-z",		"--untracked-files=normal", NULL};
	static const char *const stash_args[] = {"stash", "list", NULL};
	static const char *const refs_args[] = {
		"for-each-ref", "--format=%(refname:lstrip=2)%09%(upstream:short)%09%(upstream:track)", "refs/heads", NULL};
	static const char *const remote_args[] = {"remote", NULL};

	char *out = NULL;
	size_t len = 0;

	memset(info, 0, sizeof *info);
	info->path = path;
	const char *slash = strrchr(path, '/');
	info->name = (slash != NULL && slash[1] != '\0') ? slash + 1 : path;
	if (arena == NULL)
	{
		info->error = true;
		return;
	}

	if (gitq_run(arena, path, remote_args, &out, &len) != 0)
	{
		info->error = true;
		return;
	}
	info->has_remote = len > 0;

	if (fetch && info->has_remote)
	{
		info->fetch_failed = !fetch_remotes(arena, path);
	}

	if (gitq_run(arena, path, status_args, &out, &len) != 0)
	{
		info->error = true;
		return;
	}
	int bad = status_parse(out, len, &info->st);
	if (bad != 0)
	{
		info->error = true;
		return;
	}

	if (gitq_run(arena, path, stash_args, &out, &len) != 0)
	{
		info->error = true;
		return;
	}
	info->stash = count_lines(out, len);

	if (gitq_run(arena, path, refs_args, &out, &len) != 0)
	{
		info->error = true;
		return;
	}
	info->unpushed = info->has_remote ? refs_count_unpushed(out, info->st.branch) : 0;
}

bool
repo_needs_attention(const struct repo_info *info)
{
	const struct repo_status *st = &info->st;

	if (info->error)
	{
		return true;
	}
	if (st->staged + st->modified + st->untracked + st->conflicts > 0 || info->stash > 0 || info->unpushed > 0)
	{
		return true;
	}
	if (st->ahead > 0 || st->behind > 0 || st->detached || st->upstream_gone)
	{
		return true;
	}
	return repo_no_upstream(info);
}

bool
repo_no_upstream(const struct repo_info *info)
{
	return !info->error && info->has_remote && !info->st.has_upstream && !info->st.no_commits && !info->st.detached;
}

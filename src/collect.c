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
	unsigned lines = 0;
	for (size_t i = 0; i < len; i++)
	{
		if (data[i] == '\n')
		{
			lines++;
		}
	}
	return lines;
}

/* A fetch must never wait for a password or a host key answer. ssh is told so with BatchMode,
 * added to whatever ssh command the repository is already set up to use (core.sshCommand), so a
 * per-repo key keeps working. An ssh command chosen through the environment is left alone. */
static bool
fetch_remotes(va_arena_t *arena, const char *path)
{
	const char *args[8] = {"fetch", "--all", "--prune", "--quiet", NULL};
	char ssh_option[1100];
	char *output = NULL;
	size_t output_len = 0;

	if (getenv("GIT_SSH_COMMAND") == NULL && getenv("GIT_SSH") == NULL)
	{
		static const char *const get_args[] = {"config", "--get", "core.sshCommand", NULL};
		int config_exit = gitq_run(arena, path, get_args, &output, &output_len);
		while (config_exit == 0 && output_len > 0 && (output[output_len - 1] == '\n' || output[output_len - 1] == ' '))
		{
			output[--output_len] = '\0';
		}
		/* exit status 1 means the key is not set */
		const char *ssh_command = config_exit == 0 && output_len > 0 ? output : "ssh";
		if ((config_exit == 0 || config_exit == 1) && output_len < 1000 &&
			snprintf(ssh_option, sizeof ssh_option, "core.sshCommand=%s -o BatchMode=yes", ssh_command) <
				(int)sizeof ssh_option)
		{
			static const char *const batched[] = {"-c", NULL, "fetch", "--all", "--prune", "--quiet", NULL};
			memcpy(args, batched, sizeof batched);
			args[1] = ssh_option;
		}
		output = NULL;
	}

	bool fetched = gitq_run_timeout(arena, path, args, FETCH_TIMEOUT_MS, &output, &output_len) == 0;
	return fetched;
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

	char *output = NULL;
	size_t output_len = 0;

	memset(info, 0, sizeof *info);
	info->path = path;
	const char *last_slash = strrchr(path, '/');
	info->name = (last_slash != NULL && last_slash[1] != '\0') ? last_slash + 1 : path;
	if (arena == NULL)
	{
		info->error = true;
		return;
	}

	if (gitq_run(arena, path, remote_args, &output, &output_len) != 0)
	{
		info->error = true;
		return;
	}
	info->has_remote = output_len > 0;

	if (fetch && info->has_remote)
	{
		info->fetch_failed = !fetch_remotes(arena, path);
	}

	if (gitq_run(arena, path, status_args, &output, &output_len) != 0)
	{
		info->error = true;
		return;
	}
	int parse_failed = status_parse(output, output_len, &info->status);
	if (parse_failed != 0)
	{
		info->error = true;
		return;
	}

	if (gitq_run(arena, path, stash_args, &output, &output_len) != 0)
	{
		info->error = true;
		return;
	}
	info->stash = count_lines(output, output_len);

	if (gitq_run(arena, path, refs_args, &output, &output_len) != 0)
	{
		info->error = true;
		return;
	}
	info->unpushed = info->has_remote ? refs_count_unpushed(output, info->status.branch) : 0;
}

bool
repo_needs_attention(const struct repo_info *info)
{
	const struct repo_status *status = &info->status;

	if (info->error)
	{
		return true;
	}
	if (status->staged + status->modified + status->untracked + status->conflicts > 0 || info->stash > 0 ||
		info->unpushed > 0)
	{
		return true;
	}
	if (status->ahead > 0 || status->behind > 0 || status->detached || status->upstream_gone)
	{
		return true;
	}
	return repo_no_upstream(info);
}

bool
repo_no_upstream(const struct repo_info *info)
{
	return !info->error && info->has_remote && !info->status.has_upstream && !info->status.no_commits &&
		   !info->status.detached;
}

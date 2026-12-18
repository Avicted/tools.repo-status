/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "collect.h"

#include "gitq.h"
#include "refs.h"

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

void
collect_repo(const char *path, bool fetch, struct repo_info *info)
{
	static const char *const status_args[] = {"status", "--porcelain=v2", "--branch", "-z",
	                                          "--untracked-files=normal", NULL};
	static const char *const stash_args[] = {"stash", "list", NULL};
	static const char *const refs_args[] = {
		"for-each-ref", "--format=%(refname:short)%09%(upstream:short)%09%(upstream:track)", "refs/heads", NULL};
	static const char *const remote_args[] = {"remote", NULL};
	static const char *const fetch_args[] = {"fetch", "--all", "--prune", "--quiet", NULL};

	char *out = NULL;
	size_t len = 0;

	memset(info, 0, sizeof *info);
	info->path = path;
	const char *slash = strrchr(path, '/');
	info->name = (slash != NULL && slash[1] != '\0') ? slash + 1 : path;

	if (gitq_run(path, remote_args, &out, &len) != 0)
	{
		info->error = true;
		return;
	}
	info->has_remote = len > 0;
	free(out);

	if (fetch && info->has_remote)
	{
		if (gitq_run_timeout(path, fetch_args, FETCH_TIMEOUT_MS, &out, &len) == 0)
		{
			free(out);
		}
		else
		{
			info->fetch_failed = true;
		}
	}

	if (gitq_run(path, status_args, &out, &len) != 0)
	{
		info->error = true;
		return;
	}
	int bad = status_parse(out, len, &info->st);
	free(out);
	if (bad != 0)
	{
		info->error = true;
		return;
	}

	if (gitq_run(path, stash_args, &out, &len) != 0)
	{
		info->error = true;
		return;
	}
	info->stash = count_lines(out, len);
	free(out);

	if (gitq_run(path, refs_args, &out, &len) != 0)
	{
		info->error = true;
		return;
	}
	info->unpushed = info->has_remote ? refs_count_unpushed(out, info->st.branch) : 0;
	free(out);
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
	return info->has_remote && !info->st.has_upstream && !info->st.no_commits && !info->st.detached;
}

/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "collect.h"
#include "options.h"
#include "scan.h"

#include <stdio.h>

static void
print_porcelain(const struct repo_info *r)
{
	const struct repo_status *st = &r->st;
	if (r->error)
	{
		printf("%s\t-\t0\t0\t0\t0\t0\t0\t0\t0\terror\n", r->name);
		return;
	}
	printf("%s\t%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t", r->name, st->detached || st->branch[0] == '\0' ? "-" : st->branch,
	       st->ahead, st->behind, st->staged, st->modified, st->untracked, st->conflicts, r->stash, r->unpushed);
	const char *sep = "";
	if (st->detached)
	{
		printf("%sdetached", sep);
		sep = ",";
	}
	if (r->has_remote && !st->has_upstream && !st->no_commits && !st->detached)
	{
		printf("%sno-upstream", sep);
		sep = ",";
	}
	if (st->upstream_gone)
	{
		printf("%sgone", sep);
		sep = ",";
	}
	puts(*sep == '\0' ? "-" : "");
}

int
main(int argc, const char *argv[])
{
	struct options opts;
	switch (parse_args(argc, argv, &opts))
	{
	case OPTS_EXIT_OK:
		options_free(&opts);
		return 0;
	case OPTS_EXIT_USAGE:
		options_free(&opts);
		return 2;
	case OPTS_RUN:
		break;
	}

	struct repo_list list = {0};
	int rc = 0;
	for (size_t i = 0; i < opts.ndirs; i++)
	{
		if (scan_repos(opts.dirs[i], opts.depth, &list) != 0)
		{
			fprintf(stderr, "repo-status: cannot read '%s'\n", opts.dirs[i]);
			rc = 2;
		}
	}
	repo_list_finish(&list);

	unsigned attention = 0;
	for (size_t i = 0; i < list.count; i++)
	{
		struct repo_info info;
		collect_repo(list.paths[i], &info);
		bool flagged = repo_needs_attention(&info);
		attention += flagged ? 1u : 0u;
		if (flagged || opts.all)
		{
			print_porcelain(&info);
		}
	}

	repo_list_free(&list);
	options_free(&opts);
	if (rc != 0)
	{
		return rc;
	}
	return attention > 0 ? 1 : 0;
}

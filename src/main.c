/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "collect.h"
#include "gitq.h"
#include "options.h"
#include "pool.h"
#include "report.h"
#include "scan.h"

#include <stdio.h>
#include <stdlib.h>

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

	gitq_init(opts.fetch);
	struct repo_info *infos = calloc(list.count > 0 ? list.count : 1, sizeof *infos);
	const struct repo_info **shown = calloc(list.count > 0 ? list.count : 1, sizeof *shown);
	if (infos == NULL || shown == NULL)
	{
		fputs("repo-status: out of memory\n", stderr);
		free(infos);
		free(shown);
		repo_list_free(&list);
		options_free(&opts);
		return 2;
	}
	collect_all((const char *const *)list.paths, list.count, opts.fetch, opts.jobs, infos);

	size_t attention = 0, nshown = 0;
	for (size_t i = 0; i < list.count; i++)
	{
		bool flagged = repo_needs_attention(&infos[i]);
		attention += flagged ? 1 : 0;
		if (flagged || opts.all)
		{
			shown[nshown++] = &infos[i];
		}
	}

	if (opts.porcelain)
	{
		for (size_t i = 0; i < nshown; i++)
		{
			report_porcelain(stdout, shown[i]);
		}
	}
	else
	{
		if (nshown > 0)
		{
			report_table(stdout, shown, nshown, report_use_color(opts.color));
			putchar('\n');
		}
		if (attention == 0)
		{
			printf("%zu repos scanned, all clean\n", list.count);
		}
		else
		{
			printf("%zu repos scanned, %zu need attention\n", list.count, attention);
		}
	}

	free(shown);
	free(infos);
	repo_list_free(&list);
	options_free(&opts);
	if (fflush(stdout) != 0)
	{
		return 2;
	}
	if (rc != 0)
	{
		return rc;
	}
	return attention > 0 ? 1 : 0;
}

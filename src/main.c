/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "arena.h"
#include "collect.h"
#include "gitq.h"
#include "options.h"
#include "pool.h"
#include "report.h"
#include "scan.h"

#include <stdio.h>
#include <stdlib.h>

static int
run(int argc, const char *argv[], va_arena_t *arena);

/* Everything the program allocates lives in one arena (git's output, per thread, in
 * the pool's own), released when it ends. */
#define MAIN_RESERVE ((size_t)1024 * 1024 * 1024)

int
main(int argc, const char *argv[])
{
	va_arena_t *arena = arena_new(MAIN_RESERVE);
	if (arena == NULL)
	{
		fputs("repo-status: out of memory\n", stderr);
		return 2;
	}
	int return_code = run(argc, argv, arena);
	va_arena_destroy(&arena);
	return return_code;
}

static int
run(int argc, const char *argv[], va_arena_t *arena)
{
	struct options opts;
	switch (parse_args(argc, argv, &opts, arena))
	{
	case OPTS_EXIT_OK:
		return 0;
	case OPTS_EXIT_USAGE:
		return 2;
	case OPTS_RUN:
		break;
	}

	struct repo_list list;
	repo_list_init(&list, arena);
	int return_code = 0;
	for (size_t i = 0; i < opts.ndirs; i++)
	{
		if (scan_repos(opts.dirs[i], opts.depth, &list) != 0)
		{
			fprintf(stderr, "repo-status: cannot read '%s'\n", opts.dirs[i]);
			return_code = 2;
		}
	}
	repo_list_finish(&list);

	gitq_init();
	struct repo_info *infos = VA_ARENA_PUSH_ARRAY_ZERO(arena, struct repo_info, list.count);
	const struct repo_info **shown = VA_ARENA_PUSH_ARRAY(arena, const struct repo_info *, list.count);
	if (infos == NULL || shown == NULL)
	{
		fputs("repo-status: out of memory\n", stderr);
		return 2;
	}
	collect_all(arena, (const char *const *)list.paths, list.count, opts.fetch, opts.jobs, infos);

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
			report_table(stdout, shown, nshown, report_use_color(opts.color), arena);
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

	if (fflush(stdout) != 0)
	{
		return 2;
	}
	if (return_code != 0)
	{
		return return_code;
	}
	return attention > 0 ? 1 : 0;
}

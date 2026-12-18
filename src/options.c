/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "options.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 8

static void
print_help(FILE *out)
{
	fputs("usage: repo-status [options] [DIR...]\n"
	      "\n"
	      "Lists git repos under each DIR (default: $REPO_STATUS_ROOT, else .) that\n"
	      "need attention. Exits 1 if any do.\n"
	      "\n"
	      "      --all        also list repos that need no attention\n"
	      "      --depth N    search N directory levels below DIR (default 1, max 8)\n"
	      "      --porcelain  stable tab-separated output for scripts\n"
	      "  -h, --help       show this help\n"
	      "      --version    show the version\n",
	      out);
}

static bool
parse_depth(const char *s, int *out)
{
	char *end;
	errno = 0;
	long v = strtol(s, &end, 10);
	if (errno != 0 || end == s || *end != '\0' || v < 1 || v > MAX_DEPTH)
	{
		return false;
	}
	*out = (int)v;
	return true;
}

enum parse_result
parse_args(int argc, const char *argv[], struct options *opts)
{
	memset(opts, 0, sizeof *opts);
	opts->depth = 1;
	opts->dirs = malloc((size_t)(argc > 0 ? argc : 1) * sizeof *opts->dirs);
	if (opts->dirs == NULL)
	{
		fputs("repo-status: out of memory\n", stderr);
		return OPTS_EXIT_USAGE;
	}

	bool dirs_only = false;
	for (int i = 1; i < argc; i++)
	{
		const char *a = argv[i];
		if (dirs_only || a[0] != '-' || a[1] == '\0')
		{
			opts->dirs[opts->ndirs++] = a;
		}
		else if (strcmp(a, "--") == 0)
		{
			dirs_only = true;
		}
		else if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0)
		{
			print_help(stdout);
			return OPTS_EXIT_OK;
		}
		else if (strcmp(a, "--version") == 0)
		{
			printf("repo-status %s\n", RS_VERSION);
			return OPTS_EXIT_OK;
		}
		else if (strcmp(a, "--all") == 0)
		{
			opts->all = true;
		}
		else if (strcmp(a, "--porcelain") == 0)
		{
			opts->porcelain = true;
		}
		else if (strcmp(a, "--depth") == 0)
		{
			if (i + 1 >= argc || !parse_depth(argv[++i], &opts->depth))
			{
				fputs("repo-status: --depth needs a number from 1 to 8\n", stderr);
				return OPTS_EXIT_USAGE;
			}
		}
		else
		{
			fprintf(stderr, "repo-status: unknown argument '%s'\n", a);
			print_help(stderr);
			return OPTS_EXIT_USAGE;
		}
	}

	if (opts->ndirs == 0)
	{
		const char *root = getenv("REPO_STATUS_ROOT");
		opts->dirs[opts->ndirs++] = (root != NULL && root[0] != '\0') ? root : ".";
	}
	return OPTS_RUN;
}

void
options_free(struct options *opts)
{
	free(opts->dirs);
	opts->dirs = NULL;
}

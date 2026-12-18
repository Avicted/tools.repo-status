/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "options.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 8
#define MAX_JOBS  64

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
		  "      --fetch      run git fetch --all --prune on every repo with a remote first\n"
		  "                   (30 s limit each; never prompts)\n"
		  "  -j, --jobs N     examine N repos at once (default: one per CPU, up to 32; max 64)\n"
		  "      --color=WHEN auto, always or never (default auto; NO_COLOR is honored)\n"
		  "      --porcelain  stable tab-separated output for scripts\n"
		  "  -h, --help       show this help\n"
		  "      --version    show the version\n",
		  out);
}

static bool
parse_int(const char *s, int min, int max, int *out)
{
	char *end;
	errno = 0;
	long v = strtol(s, &end, 10);
	if (errno != 0 || end == s || *end != '\0' || v < min || v > max)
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
			const char *value = i + 1 < argc ? argv[++i] : "";
			if (!parse_int(value, 1, MAX_DEPTH, &opts->depth))
			{
				fputs("repo-status: --depth needs a number from 1 to 8\n", stderr);
				return OPTS_EXIT_USAGE;
			}
		}
		else if (strcmp(a, "--fetch") == 0)
		{
			opts->fetch = true;
		}
		else if (strcmp(a, "-j") == 0 || strcmp(a, "--jobs") == 0 || strncmp(a, "-j", 2) == 0)
		{
			const char *value = a[1] == 'j' && a[2] != '\0' ? a + 2 : (i + 1 < argc ? argv[++i] : "");
			if (!parse_int(value, 1, MAX_JOBS, &opts->jobs))
			{
				fputs("repo-status: --jobs needs a number from 1 to 64\n", stderr);
				return OPTS_EXIT_USAGE;
			}
		}
		else if (strncmp(a, "--color=", 8) == 0)
		{
			if (strcmp(a + 8, "auto") == 0)
			{
				opts->color = COLOR_AUTO;
			}
			else if (strcmp(a + 8, "always") == 0)
			{
				opts->color = COLOR_ALWAYS;
			}
			else if (strcmp(a + 8, "never") == 0)
			{
				opts->color = COLOR_NEVER;
			}
			else
			{
				fputs("repo-status: --color takes auto, always or never\n", stderr);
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

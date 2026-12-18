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
print_help(FILE *stream)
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
		  stream);
}

static bool
parse_int(const char *text, int min, int max, int *result)
{
	char *after_number;
	errno = 0;
	long number = strtol(text, &after_number, 10);
	if (errno != 0 || after_number == text || *after_number != '\0' || number < min || number > max)
	{
		return false;
	}
	*result = (int)number;
	return true;
}

enum parse_result
parse_args(int argc, const char *argv[], struct options *opts, va_arena_t *arena)
{
	memset(opts, 0, sizeof *opts);
	opts->depth = 1;
	opts->dirs = VA_ARENA_PUSH_ARRAY(arena, const char *, (size_t)(argc > 0 ? argc : 1));
	if (opts->dirs == NULL)
	{
		fputs("repo-status: out of memory\n", stderr);
		return OPTS_EXIT_USAGE;
	}

	bool dirs_only = false;
	for (int i = 1; i < argc; i++)
	{
		const char *arg = argv[i];
		if (dirs_only || arg[0] != '-' || arg[1] == '\0')
		{
			opts->dirs[opts->ndirs++] = arg;
		}
		else if (strcmp(arg, "--") == 0)
		{
			dirs_only = true;
		}
		else if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0)
		{
			print_help(stdout);
			return OPTS_EXIT_OK;
		}
		else if (strcmp(arg, "--version") == 0)
		{
			printf("repo-status %s\n", RS_VERSION);
			return OPTS_EXIT_OK;
		}
		else if (strcmp(arg, "--all") == 0)
		{
			opts->all = true;
		}
		else if (strcmp(arg, "--porcelain") == 0)
		{
			opts->porcelain = true;
		}
		else if (strcmp(arg, "--depth") == 0)
		{
			const char *value = i + 1 < argc ? argv[++i] : "";
			if (!parse_int(value, 1, MAX_DEPTH, &opts->depth))
			{
				fputs("repo-status: --depth needs a number from 1 to 8\n", stderr);
				return OPTS_EXIT_USAGE;
			}
		}
		else if (strcmp(arg, "--fetch") == 0)
		{
			opts->fetch = true;
		}
		else if (strcmp(arg, "-j") == 0 || strcmp(arg, "--jobs") == 0 || strncmp(arg, "-j", 2) == 0)
		{
			const char *value = arg[1] == 'j' && arg[2] != '\0' ? arg + 2 : (i + 1 < argc ? argv[++i] : "");
			if (!parse_int(value, 1, MAX_JOBS, &opts->jobs))
			{
				fputs("repo-status: --jobs needs a number from 1 to 64\n", stderr);
				return OPTS_EXIT_USAGE;
			}
		}
		else if (strncmp(arg, "--color=", 8) == 0)
		{
			if (strcmp(arg + 8, "auto") == 0)
			{
				opts->color = COLOR_AUTO;
			}
			else if (strcmp(arg + 8, "always") == 0)
			{
				opts->color = COLOR_ALWAYS;
			}
			else if (strcmp(arg + 8, "never") == 0)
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
			fprintf(stderr, "repo-status: unknown argument '%s'\n", arg);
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

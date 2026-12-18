/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "options.h"

#include <stdio.h>
#include <string.h>

static void
print_help(FILE *out)
{
	fputs("usage: repo-status [options] [DIR...]\n"
	      "\n"
	      "Lists git repos under DIR that need attention.\n"
	      "\n"
	      "  -h, --help     show this help\n"
	      "      --version  show the version\n",
	      out);
}

enum parse_result
parse_args(int argc, const char *argv[])
{
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0)
		{
			print_help(stdout);
			return OPTS_EXIT_OK;
		}
		if (strcmp(argv[i], "--version") == 0)
		{
			printf("repo-status %s\n", RS_VERSION);
			return OPTS_EXIT_OK;
		}
		fprintf(stderr, "repo-status: unknown argument '%s'\n", argv[i]);
		print_help(stderr);
		return OPTS_EXIT_USAGE;
	}
	return OPTS_RUN;
}

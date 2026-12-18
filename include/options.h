/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef OPTIONS_H
#define OPTIONS_H

#include <stdbool.h>
#include <stddef.h>

enum parse_result
{
	OPTS_RUN,
	OPTS_EXIT_OK,
	OPTS_EXIT_USAGE,
};

enum color_mode
{
	COLOR_AUTO,
	COLOR_ALWAYS,
	COLOR_NEVER,
};

struct options
{
	const char **dirs; /* points into argv, or at the default root */
	size_t ndirs;
	int depth;      /* how many directory levels below each DIR to search */
	bool porcelain; /* stable tab-separated output */
	bool all;       /* also list repos that need no attention */
	bool fetch;     /* git fetch every remote first */
	int jobs;       /* repos examined at once; 0 = one per CPU */
	enum color_mode color;
};

/* Parses argv into opts (call options_free afterwards). Prints help or the
 * version itself and reports whether to continue. */
enum parse_result parse_args(int argc, const char *argv[], struct options *opts);

void options_free(struct options *opts);

#endif

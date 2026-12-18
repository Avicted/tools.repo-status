/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef OPTIONS_H
#define OPTIONS_H

enum parse_result
{
	OPTS_RUN,
	OPTS_EXIT_OK,
	OPTS_EXIT_USAGE,
};

/* Parses argv. Prints help or version itself and reports whether to continue. */
enum parse_result parse_args(int argc, const char *argv[]);

#endif

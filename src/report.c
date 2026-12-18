/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define COLS 5
#define CELL_MAX 640

#define C_RESET "\033[0m"
#define C_BOLD "\033[1m"
#define C_RED "\033[31m"
#define C_GREEN "\033[32m"
#define C_YELLOW "\033[33m"
#define C_CYAN "\033[36m"

bool
report_use_color(enum color_mode mode)
{
	if (mode != COLOR_AUTO)
	{
		return mode == COLOR_ALWAYS;
	}
	const char *no_color = getenv("NO_COLOR");
	const char *term = getenv("TERM");
	if ((no_color != NULL && no_color[0] != '\0') || (term != NULL && strcmp(term, "dumb") == 0))
	{
		return false;
	}
	return isatty(STDOUT_FILENO) != 0;
}

/* Appends src to dst (capacity CELL_MAX) with control characters, including
 * the C1 range as UTF-8, replaced by '?', so a hostile directory or branch
 * name cannot drive the terminal or break the porcelain format. */
static void
append_clean(char *dst, const char *src)
{
	size_t n = strlen(dst);
	for (; *src != '\0' && n + 1 < CELL_MAX; src++)
	{
		unsigned char c = (unsigned char)*src;
		bool c1 = c == 0xC2 && (unsigned char)src[1] >= 0x80 && (unsigned char)src[1] <= 0x9F;
		if (c < 0x20 || c == 0x7F || c1)
		{
			dst[n++] = '?';
			src += c1 ? 1 : 0;
		}
		else
		{
			dst[n++] = (char)c;
		}
	}
	dst[n] = '\0';
}

static void
append(char *dst, const char *src)
{
	size_t n = strlen(dst);
	size_t m = strlen(src);
	if (n + m + 1 > CELL_MAX)
	{
		m = CELL_MAX - n - 1;
	}
	memcpy(dst + n, src, m);
	dst[n + m] = '\0';
}

static void
append_num(char *dst, const char *prefix, unsigned v)
{
	char b[32];
	snprintf(b, sizeof b, "%s%u", prefix, v);
	append(dst, b);
}

/* Columns on screen: UTF-8 continuation bytes take none. */
static size_t
display_width(const char *s)
{
	size_t w = 0;
	for (; *s != '\0'; s++)
	{
		w += ((unsigned char)*s & 0xC0) != 0x80;
	}
	return w;
}

static void
sep(char *dst)
{
	if (dst[0] != '\0')
	{
		append(dst, " ");
	}
}

static void
add_flag_names(char *dst, const struct repo_info *r, const char *joiner)
{
	const struct repo_status *st = &r->st;
	const char *names[5];
	size_t k = 0;
	if (r->error)
	{
		names[k++] = "error";
	}
	if (st->detached)
	{
		names[k++] = "detached";
	}
	if (repo_no_upstream(r))
	{
		names[k++] = "no-upstream";
	}
	if (st->upstream_gone)
	{
		names[k++] = "gone";
	}
	if (r->fetch_failed)
	{
		names[k++] = "fetch-failed";
	}
	for (size_t i = 0; i < k; i++)
	{
		if (dst[0] != '\0')
		{
			append(dst, joiner);
		}
		append(dst, names[i]);
	}
}

void
report_porcelain(FILE *out, const struct repo_info *r)
{
	char name[CELL_MAX] = "";
	char branch[CELL_MAX] = "";
	char flags[CELL_MAX] = "";
	const struct repo_status *st = &r->st;

	append_clean(name, r->name);
	append_clean(branch, st->branch);
	/* porcelain flag names are the table's, comma-joined; errors read as in the table */
	add_flag_names(flags, r, ",");
	fprintf(out, "%s\t%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%s\n", name, branch[0] != '\0' && !st->detached ? branch : "-",
	        st->ahead, st->behind, st->staged, st->modified, st->untracked, st->conflicts, r->stash, r->unpushed,
	        flags[0] != '\0' ? flags : "-");
}

struct row
{
	char cell[COLS][CELL_MAX];
	const char *color[COLS];
};

static void
fill_row(struct row *row, const struct repo_info *r)
{
	const struct repo_status *st = &r->st;
	char *name = row->cell[0], *branch = row->cell[1], *sync = row->cell[2], *changes = row->cell[3],
	     *notes = row->cell[4];

	append_clean(name, r->name);
	row->color[0] = C_BOLD;
	if (r->error)
	{
		add_flag_names(notes, r, " ");
		row->color[4] = C_RED;
		return;
	}
	if (st->detached)
	{
		append(branch, "(detached)");
		row->color[1] = C_YELLOW;
	}
	else
	{
		append_clean(branch, st->branch);
	}
	if (st->ahead > 0)
	{
		append_num(sync, "\xE2\x86\x91", st->ahead);
	}
	if (st->behind > 0)
	{
		sep(sync);
		append_num(sync, "\xE2\x86\x93", st->behind);
	}
	row->color[2] = st->behind > 0 ? C_YELLOW : C_GREEN;
	if (st->staged > 0)
	{
		append_num(changes, "+", st->staged);
	}
	if (st->modified > 0)
	{
		sep(changes);
		append_num(changes, "~", st->modified);
	}
	if (st->untracked > 0)
	{
		sep(changes);
		append_num(changes, "?", st->untracked);
	}
	if (st->conflicts > 0)
	{
		sep(changes);
		append_num(changes, "!", st->conflicts);
	}
	row->color[3] = st->conflicts > 0 ? C_RED : C_YELLOW;
	if (r->stash > 0)
	{
		append_num(notes, "stash:", r->stash);
	}
	if (r->unpushed > 0)
	{
		sep(notes);
		append_num(notes, "unpushed-branches:", r->unpushed);
	}
	char flags[CELL_MAX] = "";
	add_flag_names(flags, r, " ");
	if (flags[0] != '\0')
	{
		sep(notes);
		append(notes, flags);
	}
	row->color[4] = st->conflicts > 0 || st->upstream_gone || r->fetch_failed ? C_RED : C_CYAN;
}

static void
put_cell(FILE *out, const char *text, const char *color, size_t pad, bool use_color)
{
	if (use_color && color != NULL && text[0] != '\0')
	{
		fprintf(out, "%s%s%s", color, text, C_RESET);
	}
	else
	{
		fputs(text, out);
	}
	for (size_t i = display_width(text); i < pad; i++)
	{
		fputc(' ', out);
	}
}

void
report_table(FILE *out, const struct repo_info *const *rows, size_t n, bool color)
{
	static const char *const heads[COLS] = {"REPO", "BRANCH", "SYNC", "CHANGES", "NOTES"};
	size_t width[COLS];
	struct row *table = calloc(n > 0 ? n : 1, sizeof *table);
	if (table == NULL)
	{
		return;
	}

	for (size_t c = 0; c < COLS; c++)
	{
		width[c] = strlen(heads[c]);
	}
	for (size_t i = 0; i < n; i++)
	{
		fill_row(&table[i], rows[i]);
		for (size_t c = 0; c < COLS; c++)
		{
			size_t w = display_width(table[i].cell[c]);
			width[c] = w > width[c] ? w : width[c];
		}
	}

	for (size_t c = 0; c < COLS; c++)
	{
		put_cell(out, heads[c], C_BOLD, c + 1 < COLS ? width[c] + 2 : 0, color);
	}
	fputc('\n', out);
	for (size_t i = 0; i < n; i++)
	{
		/* no padding after the last filled column, so lines carry no trailing spaces */
		size_t last = 0;
		for (size_t c = 0; c < COLS; c++)
		{
			last = table[i].cell[c][0] != '\0' ? c : last;
		}
		for (size_t c = 0; c <= last; c++)
		{
			put_cell(out, table[i].cell[c], table[i].color[c], c < last ? width[c] + 2 : 0, color);
		}
		fputc('\n', out);
	}
	free(table);
}

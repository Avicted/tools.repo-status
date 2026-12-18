/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define COLS	 5
#define CELL_MAX 640

#define C_RESET	 "\033[0m"
#define C_BOLD	 "\033[1m"
#define C_RED	 "\033[31m"
#define C_GREEN	 "\033[32m"
#define C_YELLOW "\033[33m"
#define C_CYAN	 "\033[36m"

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

/* Length (3) of a UTF-8 sequence that is invisible or reorders text: zero-width characters,
 * bidirectional overrides and isolates, line and paragraph separators, the byte order mark.
 * Otherwise 0. */
static size_t
invisible_len(const unsigned char *bytes)
{
	if (bytes[0] == 0xE2 && bytes[1] == 0x80)
	{
		return (bytes[2] >= 0x8B && bytes[2] <= 0x8F) || (bytes[2] >= 0xA8 && bytes[2] <= 0xAE) ? 3 : 0;
	}
	if (bytes[0] == 0xE2 && bytes[1] == 0x81)
	{
		return (bytes[2] >= 0xA0 && bytes[2] <= 0xA4) || (bytes[2] >= 0xA6 && bytes[2] <= 0xA9) ? 3 : 0;
	}
	return bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF ? 3 : 0;
}

/* Appends src to dst (capacity CELL_MAX) with control characters, including
 * the C1 range as UTF-8, and invisible or text-reordering characters replaced by '?', so a hostile directory or branch
 * name cannot drive the terminal or break the porcelain format. */
static void
append_clean(char *dst, const char *src)
{
	size_t length = strlen(dst);
	for (; *src != '\0' && length + 1 < CELL_MAX; src++)
	{
		unsigned char byte = (unsigned char)*src;
		bool is_c1_control = byte == 0xC2 && (unsigned char)src[1] >= 0x80 && (unsigned char)src[1] <= 0x9F;
		size_t invisible = byte >= 0xE2 ? invisible_len((const unsigned char *)src) : 0;
		if (byte < 0x20 || byte == 0x7F || is_c1_control || invisible > 0)
		{
			dst[length++] = '?';
			src += is_c1_control ? 1 : (invisible > 0 ? invisible - 1 : 0);
		}
		else
		{
			dst[length++] = (char)byte;
		}
	}
	dst[length] = '\0';
}

static void
append(char *dst, const char *src)
{
	size_t dst_len = strlen(dst);
	size_t src_len = strlen(src);
	if (dst_len + 1 >= CELL_MAX)
	{
		return; /* full */
	}
	if (dst_len + src_len + 1 > CELL_MAX)
	{
		src_len = CELL_MAX - dst_len - 1;
	}
	memcpy(dst + dst_len, src, src_len);
	dst[dst_len + src_len] = '\0';
}

static void
append_num(char *dst, const char *prefix, unsigned value)
{
	char number[32];
	snprintf(number, sizeof number, "%s%u", prefix, value);
	append(dst, number);
}

/* Columns on screen: UTF-8 continuation bytes take none. */
static size_t
display_width(const char *text)
{
	size_t columns = 0;
	for (; *text != '\0'; text++)
	{
		columns += (((unsigned)(unsigned char)*text) & 0xC0u) != 0x80u;
	}
	return columns;
}

static void
add_separator(char *dst)
{
	if (dst[0] != '\0')
	{
		append(dst, " ");
	}
}

static void
add_flag_names(char *dst, const struct repo_info *repo, const char *joiner)
{
	static const struct repo_status unknown;
	/* git failed, so nothing else about the repo is known */
	const struct repo_status *status = repo->error ? &unknown : &repo->status;
	const char *names[5];
	size_t name_count = 0;
	if (repo->error)
	{
		names[name_count++] = "error";
	}
	if (status->detached)
	{
		names[name_count++] = "detached";
	}
	if (repo_no_upstream(repo))
	{
		names[name_count++] = "no-upstream";
	}
	if (status->upstream_gone)
	{
		names[name_count++] = "gone";
	}
	if (repo->fetch_failed)
	{
		names[name_count++] = "fetch-failed";
	}
	for (size_t i = 0; i < name_count; i++)
	{
		if (dst[0] != '\0')
		{
			append(dst, joiner);
		}
		append(dst, names[i]);
	}
}

void
report_porcelain(FILE *stream, const struct repo_info *repo)
{
	char name[CELL_MAX] = "";
	char branch[CELL_MAX] = "";
	char flags[CELL_MAX] = "";
	const struct repo_status *status = &repo->status;

	append_clean(name, repo->name);
	append_clean(branch, status->branch);
	/* porcelain flag names are the table's, comma-joined; errors read as in the table */
	add_flag_names(flags, repo, ",");
	fprintf(stream, "%s\t%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%s\n", name,
			branch[0] != '\0' && !status->detached ? branch : "-", status->ahead, status->behind, status->staged,
			status->modified, status->untracked, status->conflicts, repo->stash, repo->unpushed,
			flags[0] != '\0' ? flags : "-");
}

struct row
{
	char cell[COLS][CELL_MAX];
	const char *color[COLS];
};

#define SYNC_SLOTS	 2
#define CHANGE_SLOTS 4

/* Widths of the SYNC and CHANGES sub-columns: each marker keeps its own slot in
 * every row, so "?1" sits under "?4" instead of under whatever came before it. */
struct slots
{
	size_t sync[SYNC_SLOTS];
	size_t change[CHANGE_SLOTS];
};

static const char *const sync_marks[SYNC_SLOTS] = {"\xE2\x86\x91", "\xE2\x86\x93"}; /* up, down arrow */
static const char *const change_marks[CHANGE_SLOTS] = {"+", "~", "?", "!"};

static size_t
digits(unsigned value)
{
	size_t count = 1;
	for (; value >= 10; value /= 10)
	{
		count++;
	}
	return count;
}

static void
sync_values(const struct repo_info *repo, unsigned values[SYNC_SLOTS])
{
	values[0] = repo->status.ahead;
	values[1] = repo->status.behind;
}

static void
change_values(const struct repo_info *repo, unsigned values[CHANGE_SLOTS])
{
	values[0] = repo->status.staged;
	values[1] = repo->status.modified;
	values[2] = repo->status.untracked;
	values[3] = repo->status.conflicts;
}

static void
widen(size_t *width, const unsigned *values, size_t slot_count)
{
	for (size_t slot = 0; slot < slot_count; slot++)
	{
		if (values[slot] > 0 && 1 + digits(values[slot]) > width[slot])
		{
			width[slot] = 1 + digits(values[slot]); /* marker plus digits; a marker is one column */
		}
	}
}

/* Writes the slots that any row uses, a space apart, each padded to its width.
 * Trailing padding is dropped; the column is as wide as its fullest row anyway. */
static void
append_slots(char *dst, const unsigned *values, const char *const *marks, const size_t *width, size_t slot_count)
{
	bool first = true;
	for (size_t slot = 0; slot < slot_count; slot++)
	{
		if (width[slot] == 0)
		{
			continue;
		}
		if (!first)
		{
			append(dst, " ");
		}
		first = false;
		size_t used = 0;
		if (values[slot] > 0)
		{
			append_num(dst, marks[slot], values[slot]);
			used = 1 + digits(values[slot]);
		}
		for (; used < width[slot]; used++)
		{
			append(dst, " ");
		}
	}
	size_t len = strlen(dst);
	while (len > 0 && dst[len - 1] == ' ')
	{
		dst[--len] = '\0';
	}
}

static void
fill_row(struct row *row, const struct repo_info *repo, const struct slots *slots)
{
	const struct repo_status *status = &repo->status;
	char *name = row->cell[0], *branch = row->cell[1], *sync = row->cell[2], *changes = row->cell[3],
		 *notes = row->cell[4];

	append_clean(name, repo->name);
	row->color[0] = C_BOLD;
	if (repo->error)
	{
		add_flag_names(notes, repo, " ");
		row->color[4] = C_RED;
		return;
	}
	if (status->detached)
	{
		append(branch, "(detached)");
		row->color[1] = C_YELLOW;
	}
	else
	{
		append_clean(branch, status->branch);
	}
	unsigned sync_counts[SYNC_SLOTS];
	sync_values(repo, sync_counts);
	append_slots(sync, sync_counts, sync_marks, slots->sync, SYNC_SLOTS);
	row->color[2] = status->behind > 0 ? C_YELLOW : C_GREEN;
	unsigned change_counts[CHANGE_SLOTS];
	change_values(repo, change_counts);
	append_slots(changes, change_counts, change_marks, slots->change, CHANGE_SLOTS);
	row->color[3] = status->conflicts > 0 ? C_RED : C_YELLOW;
	if (repo->stash > 0)
	{
		append_num(notes, "stash:", repo->stash);
	}
	if (repo->unpushed > 0)
	{
		add_separator(notes);
		append_num(notes, "unpushed-branches:", repo->unpushed);
	}
	char flags[CELL_MAX] = "";
	add_flag_names(flags, repo, " ");
	if (flags[0] != '\0')
	{
		add_separator(notes);
		append(notes, flags);
	}
	row->color[4] = status->conflicts > 0 || status->upstream_gone || repo->fetch_failed ? C_RED : C_CYAN;
}

static void
put_cell(FILE *stream, const char *text, const char *color, size_t pad_to, bool use_color)
{
	if (use_color && color != NULL && text[0] != '\0')
	{
		fprintf(stream, "%s%s%s", color, text, C_RESET);
	}
	else
	{
		fputs(text, stream);
	}
	for (size_t i = display_width(text); i < pad_to; i++)
	{
		fputc(' ', stream);
	}
}

void
report_table(FILE *stream, const struct repo_info *const *rows, size_t row_count, bool color, va_arena_t *arena)
{
	static const char *const headings[COLS] = {"REPO", "BRANCH", "SYNC", "CHANGES", "NOTES"};
	size_t width[COLS];
	va_arena_temp_t scratch = va_arena_temp_begin(arena);
	struct row *table = VA_ARENA_PUSH_ARRAY_ZERO(arena, struct row, row_count);
	if (table == NULL)
	{
		va_arena_temp_end(scratch);
		return;
	}

	for (size_t column = 0; column < COLS; column++)
	{
		width[column] = strlen(headings[column]);
	}
	struct slots slots = {{0}, {0}};
	for (size_t i = 0; i < row_count; i++)
	{
		unsigned sync_counts[SYNC_SLOTS], change_counts[CHANGE_SLOTS];
		sync_values(rows[i], sync_counts);
		change_values(rows[i], change_counts);
		if (!rows[i]->error)
		{
			widen(slots.sync, sync_counts, SYNC_SLOTS);
			widen(slots.change, change_counts, CHANGE_SLOTS);
		}
	}
	for (size_t i = 0; i < row_count; i++)
	{
		fill_row(&table[i], rows[i], &slots);
		for (size_t column = 0; column < COLS; column++)
		{
			size_t cell_width = display_width(table[i].cell[column]);
			width[column] = cell_width > width[column] ? cell_width : width[column];
		}
	}

	for (size_t column = 0; column < COLS; column++)
	{
		put_cell(stream, headings[column], C_BOLD, column + 1 < COLS ? width[column] + 2 : 0, color);
	}
	fputc('\n', stream);
	for (size_t i = 0; i < row_count; i++)
	{
		/* no padding after the last filled column, so lines carry no trailing spaces */
		size_t last = 0;
		for (size_t column = 0; column < COLS; column++)
		{
			last = table[i].cell[column][0] != '\0' ? column : last;
		}
		for (size_t column = 0; column <= last; column++)
		{
			put_cell(stream, table[i].cell[column], table[i].color[column], column < last ? width[column] + 2 : 0,
					 color);
		}
		fputc('\n', stream);
	}
	va_arena_temp_end(scratch);
}

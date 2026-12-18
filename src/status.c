/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "status.h"

#include <stdlib.h>
#include <string.h>

static void
copy_name(char *dst, const char *src, size_t len)
{
	if (len >= STATUS_NAME_MAX)
	{
		len = STATUS_NAME_MAX - 1;
	}
	memcpy(dst, src, len);
	dst[len] = '\0';
}

static int
parse_header(const char *line, size_t len, struct repo_status *st)
{
	const char *p = line + 2; /* past "# " */
	size_t n = len - 2;

	if (n > 12 && strncmp(p, "branch.head ", 12) == 0)
	{
		if (strcmp(p + 12, "(detached)") == 0)
		{
			st->detached = true;
		}
		else
		{
			copy_name(st->branch, p + 12, n - 12);
		}
	}
	else if (n > 11 && strncmp(p, "branch.oid ", 11) == 0)
	{
		st->no_commits = strcmp(p + 11, "(initial)") == 0;
	}
	else if (n > 16 && strncmp(p, "branch.upstream ", 16) == 0)
	{
		st->has_upstream = true;
		copy_name(st->upstream, p + 16, n - 16);
	}
	else if (n > 10 && strncmp(p, "branch.ab ", 10) == 0)
	{
		char *end;
		if (p[10] != '+')
		{
			return -1;
		}
		unsigned long a = strtoul(p + 11, &end, 10);
		if (end == p + 11 || end[0] != ' ' || end[1] != '-')
		{
			return -1;
		}
		unsigned long b = strtoul(end + 2, &end, 10);
		if (*end != '\0')
		{
			return -1;
		}
		st->ahead = (unsigned)a;
		st->behind = (unsigned)b;
	}
	return 0;
}

int
status_parse(const char *data, size_t len, struct repo_status *st)
{
	size_t pos = 0;
	bool saw_ab = false;

	memset(st, 0, sizeof *st);
	while (pos < len)
	{
		const char *line = data + pos;
		size_t n = strnlen(line, len - pos);
		if (pos + n >= len)
		{
			return -1; /* no terminating NUL */
		}
		pos += n + 1;

		if (n >= 2 && line[0] == '#' && line[1] == ' ')
		{
			if (strncmp(line + 2, "branch.ab ", 10) == 0)
			{
				saw_ab = true;
			}
			if (parse_header(line, n, st) != 0)
			{
				return -1;
			}
		}
		else if (n >= 4 && (line[0] == '1' || line[0] == '2') && line[1] == ' ')
		{
			if (line[2] != '.')
			{
				st->staged++;
			}
			if (line[3] != '.')
			{
				st->modified++;
			}
			if (line[0] == '2')
			{
				/* a rename's original path is its own NUL-terminated field */
				size_t m = strnlen(data + pos, len - pos);
				if (pos + m >= len)
				{
					return -1;
				}
				pos += m + 1;
			}
		}
		else if (n >= 2 && line[0] == 'u' && line[1] == ' ')
		{
			st->conflicts++;
		}
		else if (n >= 2 && line[0] == '?' && line[1] == ' ')
		{
			st->untracked++;
		}
		else if (n >= 2 && line[0] == '!' && line[1] == ' ')
		{
			/* ignored file */
		}
		else
		{
			return -1;
		}
	}
	st->upstream_gone = st->has_upstream && !saw_ab;
	return 0;
}

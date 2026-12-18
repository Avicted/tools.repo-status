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
parse_header(const char *line, size_t line_len, struct repo_status *status)
{
	const char *text = line + 2; /* past "# " */
	size_t text_len = line_len - 2;

	if (text_len > 12 && strncmp(text, "branch.head ", 12) == 0)
	{
		if (strcmp(text + 12, "(detached)") == 0)
		{
			status->detached = true;
		}
		else
		{
			copy_name(status->branch, text + 12, text_len - 12);
		}
	}
	else if (text_len > 11 && strncmp(text, "branch.oid ", 11) == 0)
	{
		status->no_commits = strcmp(text + 11, "(initial)") == 0;
	}
	else if (text_len > 16 && strncmp(text, "branch.upstream ", 16) == 0)
	{
		status->has_upstream = true;
		copy_name(status->upstream, text + 16, text_len - 16);
	}
	else if (text_len > 10 && strncmp(text, "branch.ab ", 10) == 0)
	{
		char *number_end;
		if (text[10] != '+')
		{
			return -1;
		}
		unsigned long ahead = strtoul(text + 11, &number_end, 10);
		if (number_end == text + 11 || number_end[0] != ' ' || number_end[1] != '-')
		{
			return -1;
		}
		unsigned long behind = strtoul(number_end + 2, &number_end, 10);
		if (*number_end != '\0')
		{
			return -1;
		}
		status->ahead = (unsigned)ahead;
		status->behind = (unsigned)behind;
	}
	return 0;
}

int
status_parse(const char *data, size_t data_len, struct repo_status *status)
{
	size_t pos = 0;
	bool saw_ab = false;

	memset(status, 0, sizeof *status);
	while (pos < data_len)
	{
		const char *line = data + pos;
		size_t line_len = strnlen(line, data_len - pos);
		if (pos + line_len >= data_len)
		{
			return -1; /* no terminating NUL */
		}
		pos += line_len + 1;

		if (line_len >= 2 && line[0] == '#' && line[1] == ' ')
		{
			if (strncmp(line + 2, "branch.ab ", 10) == 0)
			{
				saw_ab = true;
			}
			if (parse_header(line, line_len, status) != 0)
			{
				return -1;
			}
		}
		else if (line_len >= 4 && (line[0] == '1' || line[0] == '2') && line[1] == ' ')
		{
			if (line[2] != '.')
			{
				status->staged++;
			}
			if (line[3] != '.')
			{
				status->modified++;
			}
			if (line[0] == '2')
			{
				/* a rename's original path is its own NUL-terminated field */
				size_t original_path_len = strnlen(data + pos, data_len - pos);
				if (pos + original_path_len >= data_len)
				{
					return -1;
				}
				pos += original_path_len + 1;
			}
		}
		else if (line_len >= 2 && line[0] == 'u' && line[1] == ' ')
		{
			status->conflicts++;
		}
		else if (line_len >= 2 && line[0] == '?' && line[1] == ' ')
		{
			status->untracked++;
		}
		else if (line_len >= 2 && line[0] == '!' && line[1] == ' ')
		{
			/* ignored file */
		}
		else
		{
			return -1;
		}
	}
	status->upstream_gone = status->has_upstream && !saw_ab;
	return 0;
}

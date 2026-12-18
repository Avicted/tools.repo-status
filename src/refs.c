/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "refs.h"

#include <string.h>

unsigned
refs_count_unpushed(const char *data, const char *current)
{
	unsigned count = 0;
	size_t current_len = current != NULL ? strlen(current) : 0;

	while (*data != '\0')
	{
		size_t line_len = strcspn(data, "\n");
		const char *line = data;
		data += line_len + (data[line_len] == '\n' ? 1 : 0);

		size_t name_len = strcspn(line, "\t");
		if (name_len >= line_len)
		{
			continue; /* not three fields */
		}
		if (current_len > 0 && name_len == current_len && strncmp(line, current, current_len) == 0)
		{
			continue;
		}
		const char *upstream = line + name_len + 1;
		size_t upstream_len = strcspn(upstream, "\t\n");
		if (upstream_len == 0)
		{
			count++;
			continue;
		}
		const char *track = upstream + upstream_len;
		size_t track_len = (size_t)(line + line_len - track);
		for (size_t i = 0; i + 5 <= track_len; i++)
		{
			if (strncmp(track + i, "ahead", 5) == 0)
			{
				count++;
				break;
			}
		}
	}
	return count;
}

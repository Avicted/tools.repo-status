/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

/* The one place the vendored allocator is compiled. va_arena.h must come first: it defines the
 * feature macro the virtual memory backend needs. */
#define VA_ARENA_IMPLEMENTATION
#include "va_arena.h"

#include "arena.h"

#define MIN_RESERVE ((size_t)16 * 1024 * 1024)

va_arena_t *
arena_new(size_t reserve)
{
	for (; reserve >= MIN_RESERVE; reserve /= 4)
	{
		va_arena_t *arena = va_arena_create_reserve(reserve, 0);
		if (arena != NULL)
		{
			return arena;
		}
	}
	return NULL;
}

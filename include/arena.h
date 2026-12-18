/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#ifndef ARENA_H
#define ARENA_H

#include "va_arena.h"

/* Reserves address space for an arena (memory is committed as it is used, and never moves).
 * If the system refuses, as under a tight `ulimit -v`, it asks for a quarter as much, down to
 * 16 MiB. NULL only when even that fails. Free with va_arena_destroy. */
va_arena_t *
arena_new(size_t reserve);

#endif

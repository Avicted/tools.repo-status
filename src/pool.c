/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "pool.h"

#include "arena.h"

#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

#define DEFAULT_MAX_JOBS 32
/* Address space, not memory: it is committed as git's output arrives. Enough for the 64 MiB
 * output limit and the buffer doubling past it. */
#define WORKER_RESERVE ((size_t)256 * 1024 * 1024)

struct pool
{
	const char *const *paths;
	struct repo_info *infos;
	size_t count;
	size_t next;
	bool fetch;
	pthread_mutex_t lock;
};

static void *
worker(void *arg)
{
	struct pool *pool = arg;
	va_arena_t *arena = arena_new(WORKER_RESERVE);
	if (arena == NULL)
	{
		return NULL; /* leaves its share to the other threads; collect_all copes if none could */
	}
	for (;;)
	{
		pthread_mutex_lock(&pool->lock);
		size_t i = pool->next < pool->count ? pool->next++ : pool->count;
		pthread_mutex_unlock(&pool->lock);
		if (i >= pool->count)
		{
			break;
		}
		collect_repo(pool->paths[i], pool->fetch, &pool->infos[i], arena);
		va_arena_reset(arena); /* nothing in infos[i] points into it */
	}
	va_arena_destroy(&arena);
	return NULL;
}

void
collect_all(va_arena_t *arena, const char *const *paths, size_t count, bool fetch, int jobs, struct repo_info *infos)
{
	if (count == 0)
	{
		return;
	}
	if (jobs <= 0)
	{
		long cpus = sysconf(_SC_NPROCESSORS_ONLN);
		jobs = cpus < 1 ? 1 : cpus > DEFAULT_MAX_JOBS ? DEFAULT_MAX_JOBS : (int)cpus;
	}
	if ((size_t)jobs > count)
	{
		jobs = (int)count;
	}

	struct pool pool = {.paths = paths, .infos = infos, .count = count, .fetch = fetch};
	pthread_mutex_init(&pool.lock, NULL);

	pthread_t *threads = VA_ARENA_PUSH_ARRAY(arena, pthread_t, (size_t)jobs);
	int started = 0;
	/* the calling thread works too, so a failed pthread_create costs speed, not results */
	while (threads != NULL && started < jobs - 1 && pthread_create(&threads[started], NULL, worker, &pool) == 0)
	{
		started++;
	}
	worker(&pool);
	for (int i = 0; i < started; i++)
	{
		pthread_join(threads[i], NULL);
	}
	/* only reached when no thread could get an arena: report those repos as errors */
	for (; pool.next < count; pool.next++)
	{
		collect_repo(paths[pool.next], fetch, &infos[pool.next], NULL);
	}
	pthread_mutex_destroy(&pool.lock);
}

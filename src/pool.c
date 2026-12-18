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
	size_t n;
	size_t next;
	bool fetch;
	pthread_mutex_t lock;
};

static void *
worker(void *arg)
{
	struct pool *p = arg;
	va_arena_t *arena = arena_new(WORKER_RESERVE);
	if (arena == NULL)
	{
		return NULL; /* leaves its share to the other threads; collect_all copes if none could */
	}
	for (;;)
	{
		pthread_mutex_lock(&p->lock);
		size_t i = p->next < p->n ? p->next++ : p->n;
		pthread_mutex_unlock(&p->lock);
		if (i >= p->n)
		{
			break;
		}
		collect_repo(p->paths[i], p->fetch, &p->infos[i], arena);
		va_arena_reset(arena); /* nothing in infos[i] points into it */
	}
	va_arena_destroy(&arena);
	return NULL;
}

void
collect_all(va_arena_t *arena, const char *const *paths, size_t n, bool fetch, int jobs, struct repo_info *infos)
{
	if (n == 0)
	{
		return;
	}
	if (jobs <= 0)
	{
		long cpus = sysconf(_SC_NPROCESSORS_ONLN);
		jobs = cpus < 1 ? 1 : cpus > DEFAULT_MAX_JOBS ? DEFAULT_MAX_JOBS : (int)cpus;
	}
	if ((size_t)jobs > n)
	{
		jobs = (int)n;
	}

	struct pool p = {.paths = paths, .infos = infos, .n = n, .fetch = fetch};
	pthread_mutex_init(&p.lock, NULL);

	pthread_t *threads = VA_ARENA_PUSH_ARRAY(arena, pthread_t, (size_t)jobs);
	int started = 0;
	/* the calling thread works too, so a failed pthread_create costs speed, not results */
	while (threads != NULL && started < jobs - 1 && pthread_create(&threads[started], NULL, worker, &p) == 0)
	{
		started++;
	}
	worker(&p);
	for (int i = 0; i < started; i++)
	{
		pthread_join(threads[i], NULL);
	}
	/* only reached when no thread could get an arena: report those repos as errors */
	for (; p.next < n; p.next++)
	{
		collect_repo(paths[p.next], fetch, &infos[p.next], NULL);
	}
	pthread_mutex_destroy(&p.lock);
}

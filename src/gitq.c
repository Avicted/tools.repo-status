/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "gitq.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

/* A pipe's write end must not leak into a git another thread spawns at the
 * same moment, or this thread would not see end-of-file until that one exits.
 * Creating the pipe and spawning under one lock closes that window. */
static pthread_mutex_t spawn_lock = PTHREAD_MUTEX_INITIALIZER;

/* Every running git is in its own process group (so a timeout can kill ssh and hooks too), which
 * means a Ctrl-C at the terminal does not reach it. The signal handler kills those groups itself. */
#define MAX_LIVE 256
static _Atomic pid_t live[MAX_LIVE];

static int
track_add(pid_t pid)
{
	for (int i = 0; i < MAX_LIVE; i++)
	{
		pid_t free_slot = 0;
		if (atomic_compare_exchange_strong(&live[i], &free_slot, pid))
		{
			return i;
		}
	}
	return -1; /* more than MAX_LIVE at once: untracked, so a signal would leave it running */
}

static void
track_clear(int slot)
{
	if (slot >= 0)
	{
		atomic_store(&live[slot], 0);
	}
}

static void
on_signal(int sig)
{
	for (int i = 0; i < MAX_LIVE; i++)
	{
		pid_t pid = atomic_load(&live[i]);
		if (pid > 0)
		{
			kill(-pid, SIGKILL);
		}
	}
	signal(sig, SIG_DFL); /* then die as usual: raise() delivers it once this handler returns */
	raise(sig);
}

static const int handled_signals[] = {SIGINT, SIGTERM, SIGHUP};

void
gitq_init(void)
{
	setenv("GIT_TERMINAL_PROMPT", "0", 1);
	setenv("GIT_OPTIONAL_LOCKS", "0", 1);

	for (size_t i = 0; i < sizeof handled_signals / sizeof *handled_signals; i++)
	{
		struct sigaction old, act = {0};
		/* a signal the caller chose to ignore (nohup, a background job) stays ignored */
		if (sigaction(handled_signals[i], NULL, &old) == 0 && old.sa_handler != SIG_IGN)
		{
			act.sa_handler = on_signal;
			sigemptyset(&act.sa_mask);
			sigaction(handled_signals[i], &act, NULL);
		}
	}
}

static long long
now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* 0 on success, -1 on error, overflow or a full arena, -2 on timeout. The buffer grows in place:
 * it is the arena's most recent allocation while it is being read. */
static int
read_all(va_arena_t *arena, int fd, int timeout_ms, char **out, size_t *out_len)
{
	size_t cap = 4096, len = 0;
	long long deadline = timeout_ms > 0 ? now_ms() + timeout_ms : 0;
	char *buf = va_arena_alloc(arena, cap);
	if (buf == NULL)
	{
		return -1;
	}
	for (;;)
	{
		if (deadline != 0)
		{
			long long left = deadline - now_ms();
			if (left <= 0)
			{
				return -2;
			}
			struct pollfd p = {.fd = fd, .events = POLLIN};
			int ready = poll(&p, 1, left > 1000000 ? 1000000 : (int)left);
			if (ready < 0 && errno != EINTR)
			{
				return -1;
			}
			if (ready <= 0)
			{
				continue;
			}
		}
		if (len + 1 >= cap)
		{
			char *grown = va_arena_realloc(arena, buf, cap, cap * 2);
			if (grown == NULL)
			{
				return -1;
			}
			buf = grown;
			cap *= 2;
		}
		ssize_t got = read(fd, buf + len, cap - len - 1);
		if (got < 0 && errno == EINTR)
		{
			continue;
		}
		if (got < 0 || (got > 0 && len + (size_t)got > GITQ_MAX_OUT))
		{
			return -1;
		}
		if (got == 0)
		{
			break;
		}
		len += (size_t)got;
	}
	buf[len] = '\0';
	*out = buf;
	*out_len = len;
	return 0;
}

static int
spawn_git(va_arena_t *arena, const char *repo, const char *const *args, int *read_fd, pid_t *pid, int *slot)
{
	size_t nargs = 0;
	while (args[nargs] != NULL)
	{
		nargs++;
	}
	const char **argv = VA_ARENA_PUSH_ARRAY(arena, const char *, nargs + 4);
	if (argv == NULL)
	{
		return -1;
	}
	argv[0] = "git";
	argv[1] = "-C";
	argv[2] = repo;
	memcpy(argv + 3, args, (nargs + 1) * sizeof *argv);

	int rc = -1;
	int fds[2];
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	sigset_t blocked, previous, none;

	/* Between spawning and registering the group, a signal would miss this git. */
	sigemptyset(&blocked);
	for (size_t i = 0; i < sizeof handled_signals / sizeof *handled_signals; i++)
	{
		sigaddset(&blocked, handled_signals[i]);
	}
	pthread_sigmask(SIG_BLOCK, &blocked, &previous);
	pthread_mutex_lock(&spawn_lock);
	if (pipe(fds) == 0)
	{
		fcntl(fds[0], F_SETFD, FD_CLOEXEC);
		fcntl(fds[1], F_SETFD, FD_CLOEXEC);
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		posix_spawn_file_actions_adddup2(&fa, fds[1], STDOUT_FILENO);
		posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
		posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
		/* its own process group, so a timeout can kill ssh and hooks too */
		sigemptyset(&none); /* git starts with nothing blocked, not with our mask */
		posix_spawnattr_setsigmask(&attr, &none);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK);
		posix_spawnattr_setpgroup(&attr, 0);
		if (posix_spawnp(pid, "git", &fa, &attr, (char *const *)(void *)argv, environ) == 0)
		{
			*read_fd = fds[0];
			*slot = track_add(*pid);
			rc = 0;
		}
		else
		{
			close(fds[0]);
		}
		close(fds[1]);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}
	pthread_mutex_unlock(&spawn_lock);
	pthread_sigmask(SIG_SETMASK, &previous, NULL);
	return rc;
}

int
gitq_run_timeout(va_arena_t *arena, const char *repo, const char *const *args, int timeout_ms, char **out,
				 size_t *out_len)
{
	int fd, slot = -1;
	pid_t pid;
	*out = NULL;
	*out_len = 0;
	if (spawn_git(arena, repo, args, &fd, &pid, &slot) != 0)
	{
		return -1;
	}

	int rc = read_all(arena, fd, timeout_ms, out, out_len);
	close(fd);
	if (rc != 0)
	{
		kill(-pid, SIGKILL);
	}

	int wstatus;
	while (waitpid(pid, &wstatus, 0) < 0)
	{
		if (errno != EINTR)
		{
			track_clear(slot);
			*out = NULL;
			return -1;
		}
	}
	track_clear(slot);
	if (rc != 0 || !WIFEXITED(wstatus))
	{
		*out = NULL;
		return -1;
	}
	int status = WEXITSTATUS(wstatus);
	if (status != 0)
	{
		*out = NULL;
	}
	return status;
}

int
gitq_run(va_arena_t *arena, const char *repo, const char *const *args, char **out, size_t *out_len)
{
	return gitq_run_timeout(arena, repo, args, 0, out, out_len);
}

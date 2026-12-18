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
		pid_t expected_empty = 0;
		if (atomic_compare_exchange_strong(&live[i], &expected_empty, pid))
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
on_signal(int signal_number)
{
	for (int i = 0; i < MAX_LIVE; i++)
	{
		pid_t pid = atomic_load(&live[i]);
		if (pid > 0)
		{
			kill(-pid, SIGKILL);
		}
	}
	signal(signal_number, SIG_DFL); /* then die as usual: raise() delivers it once this handler returns */
	raise(signal_number);
}

static const int handled_signals[] = {SIGINT, SIGTERM, SIGHUP};

void
gitq_init(void)
{
	setenv("GIT_TERMINAL_PROMPT", "0", 1);
	setenv("GIT_OPTIONAL_LOCKS", "0", 1);

	for (size_t i = 0; i < sizeof handled_signals / sizeof *handled_signals; i++)
	{
		struct sigaction previous_action, action = {0};
		/* a signal the caller chose to ignore (nohup, a background job) stays ignored */
		if (sigaction(handled_signals[i], NULL, &previous_action) == 0 && previous_action.sa_handler != SIG_IGN)
		{
			action.sa_handler = on_signal;
			sigemptyset(&action.sa_mask);
			sigaction(handled_signals[i], &action, NULL);
		}
	}
}

static long long
now_ms(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

/* 0 on success, -1 on error, overflow or a full arena, -2 on timeout. The buffer grows in place:
 * it is the arena's most recent allocation while it is being read. */
static int
read_all(va_arena_t *arena, int output_fd, int timeout_ms, char **output, size_t *output_len)
{
	size_t capacity = 4096, len = 0;
	long long deadline = timeout_ms > 0 ? now_ms() + timeout_ms : 0;
	char *buffer = va_arena_alloc(arena, capacity);
	if (buffer == NULL)
	{
		return -1;
	}
	for (;;)
	{
		if (deadline != 0)
		{
			long long ms_left = deadline - now_ms();
			if (ms_left <= 0)
			{
				return -2;
			}
			struct pollfd poll_fd = {.fd = output_fd, .events = POLLIN};
			int ready = poll(&poll_fd, 1, ms_left > 1000000 ? 1000000 : (int)ms_left);
			if (ready < 0 && errno != EINTR)
			{
				return -1;
			}
			if (ready <= 0)
			{
				continue;
			}
		}
		if (len + 1 >= capacity)
		{
			char *grown = va_arena_realloc(arena, buffer, capacity, capacity * 2);
			if (grown == NULL)
			{
				return -1;
			}
			buffer = grown;
			capacity *= 2;
		}
		ssize_t bytes_read = read(output_fd, buffer + len, capacity - len - 1);
		if (bytes_read < 0 && errno == EINTR)
		{
			continue;
		}
		if (bytes_read < 0 || (bytes_read > 0 && len + (size_t)bytes_read > GITQ_MAX_OUT))
		{
			return -1;
		}
		if (bytes_read == 0)
		{
			break;
		}
		len += (size_t)bytes_read;
	}
	buffer[len] = '\0';
	*output = buffer;
	*output_len = len;
	return 0;
}

static int
spawn_git(va_arena_t *arena, const char *repo, const char *const *args, int *read_fd, pid_t *pid, int *slot)
{
	size_t arg_count = 0;
	while (args[arg_count] != NULL)
	{
		arg_count++;
	}
	const char **argv = VA_ARENA_PUSH_ARRAY(arena, const char *, arg_count + 4);
	if (argv == NULL)
	{
		return -1;
	}
	argv[0] = "git";
	argv[1] = "-C";
	argv[2] = repo;
	memcpy(argv + 3, args, (arg_count + 1) * sizeof *argv);

	int spawn_result = -1;
	int pipe_fds[2];
	posix_spawn_file_actions_t file_actions;
	posix_spawnattr_t spawn_attr;
	sigset_t blocked_signals, previous_mask, empty_mask;

	/* Between spawning and registering the group, a signal would miss this git. */
	sigemptyset(&blocked_signals);
	for (size_t i = 0; i < sizeof handled_signals / sizeof *handled_signals; i++)
	{
		sigaddset(&blocked_signals, handled_signals[i]);
	}
	pthread_sigmask(SIG_BLOCK, &blocked_signals, &previous_mask);
	pthread_mutex_lock(&spawn_lock);
	if (pipe(pipe_fds) == 0)
	{
		fcntl(pipe_fds[0], F_SETFD, FD_CLOEXEC);
		fcntl(pipe_fds[1], F_SETFD, FD_CLOEXEC);
		posix_spawn_file_actions_init(&file_actions);
		posix_spawnattr_init(&spawn_attr);
		posix_spawn_file_actions_adddup2(&file_actions, pipe_fds[1], STDOUT_FILENO);
		posix_spawn_file_actions_addopen(&file_actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
		posix_spawn_file_actions_addopen(&file_actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
		/* its own process group, so a timeout can kill ssh and hooks too */
		sigemptyset(&empty_mask); /* git starts with nothing blocked, not with our mask */
		posix_spawnattr_setsigmask(&spawn_attr, &empty_mask);
		posix_spawnattr_setflags(&spawn_attr, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK);
		posix_spawnattr_setpgroup(&spawn_attr, 0);
		if (posix_spawnp(pid, "git", &file_actions, &spawn_attr, (char *const *)(void *)argv, environ) == 0)
		{
			*read_fd = pipe_fds[0];
			*slot = track_add(*pid);
			spawn_result = 0;
		}
		else
		{
			close(pipe_fds[0]);
		}
		close(pipe_fds[1]);
		posix_spawn_file_actions_destroy(&file_actions);
		posix_spawnattr_destroy(&spawn_attr);
	}
	pthread_mutex_unlock(&spawn_lock);
	pthread_sigmask(SIG_SETMASK, &previous_mask, NULL);
	return spawn_result;
}

int
gitq_run_timeout(va_arena_t *arena, const char *repo, const char *const *args, int timeout_ms, char **output,
				 size_t *output_len)
{
	int output_fd, slot = -1;
	pid_t pid;
	*output = NULL;
	*output_len = 0;
	if (spawn_git(arena, repo, args, &output_fd, &pid, &slot) != 0)
	{
		return -1;
	}

	int read_result = read_all(arena, output_fd, timeout_ms, output, output_len);
	close(output_fd);
	if (read_result != 0)
	{
		kill(-pid, SIGKILL);
	}

	int wait_status;
	while (waitpid(pid, &wait_status, 0) < 0)
	{
		if (errno != EINTR)
		{
			track_clear(slot);
			*output = NULL;
			return -1;
		}
	}
	track_clear(slot);
	if (read_result != 0 || !WIFEXITED(wait_status))
	{
		*output = NULL;
		return -1;
	}
	int exit_status = WEXITSTATUS(wait_status);
	if (exit_status != 0)
	{
		*output = NULL;
	}
	return exit_status;
}

int
gitq_run(va_arena_t *arena, const char *repo, const char *const *args, char **output, size_t *output_len)
{
	return gitq_run_timeout(arena, repo, args, 0, output, output_len);
}

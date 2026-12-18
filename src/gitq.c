/* SPDX-License-Identifier: GPL-3.0-only
 * SPDX-FileCopyrightText: 2026 Victor Anderssén */

#include "gitq.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static size_t
args_count(const char *const *args)
{
	size_t n = 0;
	while (args[n] != NULL)
	{
		n++;
	}
	return n;
}

static int
read_all(int fd, char **out, size_t *out_len)
{
	size_t cap = 4096, len = 0;
	char *buf = malloc(cap);
	if (buf == NULL)
	{
		return -1;
	}
	for (;;)
	{
		if (len + 1 >= cap)
		{
			cap *= 2;
			char *grown = realloc(buf, cap);
			if (grown == NULL)
			{
				free(buf);
				return -1;
			}
			buf = grown;
		}
		ssize_t got = read(fd, buf + len, cap - len - 1);
		if (got < 0 && errno == EINTR)
		{
			continue;
		}
		if (got < 0 || (got > 0 && len + (size_t)got > GITQ_MAX_OUT))
		{
			free(buf);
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

int
gitq_run(const char *repo, const char *const *args, char **out, size_t *out_len)
{
	int fds[2];
	size_t nargs = args_count(args);
	const char **argv = malloc((nargs + 4) * sizeof *argv);
	if (argv == NULL)
	{
		return -1;
	}
	argv[0] = "git";
	argv[1] = "-C";
	argv[2] = repo;
	memcpy(argv + 3, args, (nargs + 1) * sizeof *argv);

	if (pipe(fds) != 0)
	{
		free(argv);
		return -1;
	}
	pid_t pid = fork();
	if (pid < 0)
	{
		close(fds[0]);
		close(fds[1]);
		free(argv);
		return -1;
	}
	if (pid == 0)
	{
		int devnull = open("/dev/null", O_RDWR);
		dup2(fds[1], STDOUT_FILENO);
		if (devnull >= 0)
		{
			dup2(devnull, STDIN_FILENO);
			dup2(devnull, STDERR_FILENO);
		}
		close(fds[0]);
		close(fds[1]);
		setenv("GIT_TERMINAL_PROMPT", "0", 1);
		setenv("GIT_OPTIONAL_LOCKS", "0", 1);
		execvp("git", (char *const *)(void *)argv);
		_exit(127);
	}
	close(fds[1]);
	free(argv);

	int rc = read_all(fds[0], out, out_len);
	close(fds[0]);

	int wstatus;
	while (waitpid(pid, &wstatus, 0) < 0)
	{
		if (errno != EINTR)
		{
			if (rc == 0)
			{
				free(*out);
			}
			return -1;
		}
	}
	if (rc != 0 || !WIFEXITED(wstatus) || WEXITSTATUS(wstatus) == 127)
	{
		if (rc == 0)
		{
			free(*out);
		}
		return -1;
	}
	return WEXITSTATUS(wstatus);
}

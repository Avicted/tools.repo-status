# Design

## Why shell out to git

`git status --porcelain=v2 --branch -z` is the format git promises to keep
stable, and it agrees with what `git status` shows by definition. libgit2 would
add a dependency and differ from git on edge cases (sparse checkouts, worktrees,
config). The cost is one process per question; the thread pool pays for it.

## Layout

| File | Job |
|------|-----|
| `src/gitq.c` | run `git -C repo ...` without a shell, capture stdout, enforce a timeout |
| `src/status.c` | parse porcelain v2 output (pure, unit tested) |
| `src/refs.c` | count branches with unpushed work from `for-each-ref` output (pure) |
| `src/scan.c` | find repos below a directory |
| `src/collect.c` | ask git the per-repo questions; decide what needs attention |
| `src/pool.c` | run `collect_repo` over all repos on a thread pool |
| `src/report.c` | porcelain rows and the table |
| `src/options.c`, `src/main.c` | arguments and glue |

## Memory

There is no `malloc` or `free` in this repository's own code; memory comes from the vendored
[`va_arena`](../vendor/va_arena/README.md) allocator, which is **not thread-safe**. So:

- **One arena for the whole run** (`main.c`): the options, the list of repos, the result array and
  the table's scratch space. It is released in one call when the program ends.
- **One arena per worker thread** (`pool.c`): git's output. `gitq_run` allocates the output buffer
  there, so no caller frees anything, and the worker resets the arena after each repo. Nothing in
  `struct repo_info` points into it, which is what makes that safe; the unit and ASan tests would
  catch a pointer that did, because ASan poisons the reset memory.
- Both are *reserved* arenas: address space is claimed up front and committed page by page, and
  the memory never moves, so the output buffer grows in place with no copying. `arena_new` asks for
  less when the system refuses (a tight `ulimit -v`), and a worker that cannot get any arena leaves
  its share to the others.
- A full arena is an ordinary failure: git's output is dropped and the repo reports `error`.

## Per repo

Up to five git calls: `remote`, `fetch` (only with `--fetch`), `status`,
`stash list`, `for-each-ref refs/heads`. Any failure marks the repo `error` and
the run continues.

## Decisions that are not obvious

- **posix_spawn, not fork.** The program is multithreaded, and only
  async-signal-safe calls are allowed between `fork` and `exec`. `gitq_init`
  sets the environment once, before threads exist, and the child needs no code.
- **A lock around pipe and spawn.** Pipe ends are close-on-exec, but a gap
  between creating the pipe and marking it would let another thread's git
  inherit the write end, and this thread would not see end-of-file until that
  git exited.
- **A process group per git.** A timeout kills `-pid`, so ssh and hooks that git
  started die with it. The price is that a Ctrl-C at the terminal no longer reaches them, so
  `gitq_init` installs handlers for SIGINT, SIGTERM and SIGHUP that kill every live group (a
  fixed table of atomics, safe to read in a handler) and then re-raise the signal. Signals are
  blocked from spawn until the group is registered, and git starts with an empty signal mask.
- **ssh keeps its configuration.** `GIT_SSH_COMMAND` beats `core.sshCommand`, so exporting one would
  silently discard a per-repo `ssh -i key`. `--fetch` instead reads `core.sshCommand` and passes the
  same command plus `-o BatchMode=yes` through `git -c`. A command the user put in the environment is
  never touched.
- **`GIT_OPTIONAL_LOCKS=0`.** `git status` normally refreshes the index, which
  would make a read-only tool write to every repo and fight with a running
  editor or build.
- **Output only after all repos finish.** The table needs column widths, and
  sorting by path keeps the order the same on every run regardless of thread
  timing.
- **Sanitizing at the edge.** Directory and branch names are untrusted. They are
  cleaned (control and C1 characters become `?`) when rendered, in the table and
  the porcelain output alike.
- **No remote, no complaint.** A repo with no remote cannot have an upstream, so
  flagging it would bury real findings under local-only experiments.
- **Counts of unpushed branches exclude the current branch**, which the SYNC and
  `no-upstream` columns already cover.

## Not done

- Display width of wide characters (CJK, emoji): columns are counted by code point.
- Tags that exist locally but on no remote. It needs `ls-remote` (network) or a
  guess from cached refs, and neither was worth the complexity for v1.

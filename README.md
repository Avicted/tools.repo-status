# repo-status

One command that lists every git repo under a directory that needs attention:
uncommitted changes, unpushed commits, stashes, branches that were never
pushed, a detached HEAD, a lost upstream. Offline by default, and fast: it checks
repos in parallel, so a few hundred take about a second.

```
$ repo-status ~/projects
REPO      BRANCH     SYNC  CHANGES  NOTES
api       main       ↑1             stash:3
dotfiles  feature-x                 no-upstream
website   main             ~12 ?3

3 repos scanned, 3 need attention
```

Clean, fully pushed repos are hidden; `--all` shows them too.

## Install

```sh
make build
make install PREFIX=~/.local
```

`make` on its own lists every target.

It needs a C11 compiler, POSIX threads and `git` 2.13 or newer. The tests also need cmocka.
It is developed and tested on Linux; other POSIX systems should work but are untested.

## Usage

```
repo-status [options] [DIR...]
```

DIR defaults to `$REPO_STATUS_ROOT`, then the current directory. Every
directory directly below DIR that holds a `.git` entry (a directory, or the
file a worktree has) is a repo. If DIR is itself a repo, it is the only one.

| Option          | Meaning |
|-----------------|---------|
| `--all`         | also list repos that need no attention |
| `--depth N`     | search N levels below DIR (default 1, max 8); hidden directories and the insides of repos are skipped |
| `--fetch`       | `git fetch --all --prune` in every repo with a remote first |
| `-j, --jobs N`  | repos examined at once (default one per CPU, up to 32; at most 64) |
| `--color=WHEN`  | `auto`, `always` or `never`; `auto` honors `NO_COLOR` and `TERM=dumb` |
| `--porcelain`   | stable tab-separated output, no summary |

Exit status: 0 when nothing needs attention, 1 when something does, 2 on a
usage error or an unreadable DIR. So `repo-status ~/projects && echo tidy` works.

### What counts as needing attention

- git failed for the repo (shown as `error`)
- staged, modified, untracked or conflicted files
- stashes
- commits ahead of or behind the upstream
- a detached HEAD
- an upstream that no longer exists (`gone`)
- the current branch tracks nothing while the repo has a remote (`no-upstream`)
- other local branches with no upstream or ahead of it (`unpushed-branches:N`)

A repo with no remote at all is never flagged for lacking an upstream.

Table columns: `SYNC` is `↑ahead ↓behind`; `CHANGES` is `+staged ~modified
?untracked !conflicts`.

### `--porcelain`

One line per repo, tab-separated, with these fields:

```
name  branch  ahead  behind  staged  modified  untracked  conflicts  stash  unpushed  flags
```

`branch` is `-` when detached. `flags` is a comma-separated list of
`detached`, `no-upstream`, `gone`, `fetch-failed` and `error`, or `-`. Control
characters in names are replaced with `?`, so every record is exactly 11 fields.

### `--fetch`

Each fetch gets 30 seconds, then git and everything it started are killed. git never prompts.
ssh gets `-o BatchMode=yes` added to the ssh command the repository already uses
(`core.sshCommand`, so a per-repo key keeps working), so a missing key or an unknown host fails
fast instead of waiting for an answer. If you set `GIT_SSH_COMMAND` or `GIT_SSH` yourself, they are
used as they are; make sure they cannot prompt. A failed fetch is flagged `fetch-failed`, because
the SYNC counts may then be stale, but it does not by itself make a repo need attention.

Ctrl-C (or SIGTERM or SIGHUP) stops every git that is running, along with the ssh and hooks it
started, before repo-status exits.

### Names

Directory and branch names are shown with control characters, zero-width characters and
bidirectional overrides replaced by `?`, so a hostile name cannot rewrite your terminal or forge a
`--porcelain` record.

### Limits

- Tags that were never pushed are not reported.
- Names in wide scripts (CJK, emoji) take two columns on screen but are counted as one, so the
  table can misalign.
- A repo nested inside another repo is not found, at any `--depth`: a directory with a `.git` entry
  is never searched further.

## Development

`make` prints the menu of targets, by category. The ones you use:

```sh
make test        # unit tests (cmocka) and black-box tests against throwaway repos
make test-asan   # the same under AddressSanitizer and UBSan
make format      # clang-format everything, at the version pinned in .pre-commit-config.yaml
make analyze     # clang-tidy, with the bug-finding checks in .clang-tidy
make lint        # every pre-commit hook on every file
make check       # lint, tests, ASan tests and analysis: run this before pushing
make hooks       # install the git pre-commit hook
```

Hooks run through [prek](https://github.com/j178/prek) (or `pre-commit`, which reads the same
`.pre-commit-config.yaml`). They are all published, pinned hooks: hygiene checks, gitleaks,
clang-format and shellcheck. Commit subjects follow
[Conventional Commits](https://www.conventionalcommits.org/); nothing enforces that here.

clangd needs no setup: `compile_flags.txt` holds the flags and `.clangd` and `.clang-tidy`
configure the diagnostics, so the editor shows the same findings as `make analyze`.

See [docs/DESIGN.md](docs/DESIGN.md).

## License

GPL-3.0-only, see `LICENSE`.

`vendor/va_arena/va_arena.h` is the arena allocator from
[va_c_libs](https://github.com/Avicted/va_c_libs), copied unchanged, and is licensed under
MPL-2.0 (`vendor/va_arena/LICENSE`). MPL-2.0 allows combining it with GPL code: that one file
keeps its own license and the program as a whole is distributed under the GPL.

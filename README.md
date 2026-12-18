# repo-status

One command that lists every git repo under a directory that needs attention:
uncommitted changes, unpushed commits, stashes, branches that were never
pushed, a detached HEAD, a lost upstream. Offline by default, and fast: about
0.8 s for 177 repos.

```
$ repo-status ~/projects
REPO                        BRANCH       SYNC  CHANGES  NOTES
grund_engine                rally        ↑1             stash:3 unpushed-branches:4
racing-sound                rally-sound                 unpushed-branches:2 no-upstream
tools.conventional-commits  master             ~12 ?3   unpushed-branches:1

177 repos scanned, 3 need attention
```

Clean, fully pushed repos are hidden; `--all` shows them too.

## Install

```sh
make build
make install PREFIX=~/.local
```

`make` on its own lists every target.

It needs a C11 compiler, POSIX threads and `git`. The tests also need cmocka.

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
| `-j, --jobs N`  | repos examined at once (default one per CPU, max 64) |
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

Each fetch gets 30 seconds, then git and everything it started are killed.
git never prompts, and ssh runs with `BatchMode=yes` (unless you set
`GIT_SSH_COMMAND` yourself), so a missing key or an unknown host fails fast
instead of hanging. A failed fetch is flagged `fetch-failed`, because the
SYNC counts may then be stale, but it does not by itself make a repo need
attention.

## Development

`make` prints the menu of targets, by category. The ones you use:

```sh
make test        # unit tests (cmocka) and black-box tests against throwaway repos
make test-asan   # the same under AddressSanitizer and UBSan
make format      # clang-format everything, at the version pinned in .pre-commit-config.yaml
make analyze     # clang-tidy, with the bug-finding checks in .clang-tidy
make lint        # every pre-commit hook on every file
make check       # lint, tests, ASan tests and analysis: run this before pushing
make hooks       # install the git hooks: the same hooks on commit, and the commit subject check
```

Hooks run through [prek](https://github.com/j178/prek) (or `pre-commit`, which reads the same
`.pre-commit-config.yaml`). They are all published, pinned hooks: hygiene checks, gitleaks,
clang-format and shellcheck, plus the [Conventional Commits checker](https://github.com/Avicted/tools.conventional-commits)
on the commit subject. That last one is a Docker image from ghcr.io, so it needs Docker and
`docker login ghcr.io`, and a message file inside the repository (a worktree's lives outside, so
commit from the main checkout).

clangd needs no setup: `compile_flags.txt` holds the flags and `.clangd` and `.clang-tidy`
configure the diagnostics, so the editor shows the same findings as `make analyze`.

See [docs/DESIGN.md](docs/DESIGN.md).

## License

GPL-3.0-only.

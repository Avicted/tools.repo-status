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
make
make install PREFIX=~/.local
```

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

```sh
make test        # unit tests (cmocka) and black-box tests against throwaway repos
make test-asan   # the same under AddressSanitizer and UBSan
```

See [docs/DESIGN.md](docs/DESIGN.md).

## License

GPL-3.0-only.

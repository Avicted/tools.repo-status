#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# SPDX-FileCopyrightText: 2026 Victor Anderssén
# Black-box tests of the binary: tests/cli.sh <binary>
set -u
bin=$(realpath "${1:?usage: cli.sh <binary>}")
vers=$(cat "$(dirname "$(realpath "$0")")/../VERSION")
fail=0

# expect <name> <expected-exit> <expected-stdout-substring> -- <args...>
expect() {
	name=$1 want=$2 sub=$3
	shift 4
	out=$("$bin" "$@" 2>/dev/null)
	rc=$?
	if [ "$rc" -ne "$want" ]; then
		echo "FAIL $name: exit $rc, want $want"
		fail=1
	elif [ -n "$sub" ] && ! printf '%s' "$out" | grep -q -- "$sub"; then
		echo "FAIL $name: stdout lacks '$sub'"
		fail=1
	fi
}

expect help 0 "usage: repo-status" -- --help
expect version 0 "repo-status $vers" -- --version
expect unknown-arg 2 "" -- --bogus

# --- fixtures: throwaway repos, each in one state --------------------------
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
g() { git -c commit.gpgsign=false -c init.defaultBranch=main "$@" >/dev/null 2>&1; }

mkdir "$tmp/fx"
cd "$tmp/fx" || exit 1
g init --bare remote.git
g clone remote.git seed
(cd seed && echo 1 >f && g add f && g commit -m one && g push -u origin main)
for n in clean dirty untracked ahead behind stash detached branch noup; do g clone remote.git "$n"; done
echo changed >dirty/f
echo new >untracked/new.txt
(cd ahead && echo 2 >g && g add g && g commit -m two)
(cd seed && echo 2 >g && g add g && g commit -m two && g push)
(cd behind && g fetch)
(cd stash && echo s >f && g stash)
(cd detached && g checkout --detach)
(cd branch && g branch side)
(cd noup && g checkout -b topic)
g init localonly
(cd localonly && echo 1 >f && g add f && g commit -m one)
g init unborn

# row <name>: the porcelain row for one repo in the fixture directory
row() { "$bin" --porcelain --all "$tmp/fx" 2>/dev/null | awk -F'\t' -v n="$1" '$1 == n'; }
# field <name> <column>
field() { row "$1" | cut -f"$2"; }
check() { # <label> <actual> <expected>
	if [ "$2" != "$3" ]; then
		echo "FAIL $1: got '$2', want '$3'"
		fail=1
	fi
}

check clean-row "$(row clean | cut -f2-)" "main	0	0	0	0	0	0	0	0	-"
check dirty-modified "$(field dirty 6)" 1
check untracked-count "$(field untracked 7)" 1
check ahead-count "$(field ahead 3)" 1
check behind-count "$(field behind 4)" 1
check stash-count "$(field stash 9)" 1
check detached-flag "$(field detached 11)" detached
check detached-branch "$(field detached 2)" -
check unpushed-branch "$(field branch 10)" 1
check noup-flag "$(field noup 11)" no-upstream
check localonly-clean "$(field localonly 11)" -
check unborn-listed "$(row unborn | cut -f1)" unborn

# default view hides clean repos; the exit code reports whether any remain
hidden=$("$bin" --porcelain "$tmp/fx" 2>/dev/null | cut -f1 | tr '\n' ' ')
check hides-clean "$hidden" "ahead behind branch detached dirty noup stash untracked "
"$bin" --porcelain "$tmp/fx" >/dev/null 2>&1
check exit-attention $? 1

mkdir "$tmp/tidy"
g clone "$tmp/fx/remote.git" "$tmp/tidy/one"
"$bin" --porcelain "$tmp/tidy" >/dev/null 2>&1
check exit-clean $? 0
check clean-hidden "$("$bin" --porcelain "$tmp/tidy" 2>/dev/null)" ""

"$bin" --porcelain "$tmp/nonexistent" >/dev/null 2>&1
check exit-bad-dir $? 2
"$bin" --depth 0 >/dev/null 2>&1
check exit-bad-depth $? 2

# a repo passed directly, and the default root from the environment
check direct-repo "$("$bin" --porcelain --all "$tmp/fx/dirty" 2>/dev/null | cut -f1)" dirty
check env-root "$(REPO_STATUS_ROOT="$tmp/fx" "$bin" --porcelain 2>/dev/null | head -1 | cut -f1)" ahead

cd / || exit 1

[ "$fail" -eq 0 ] && echo "cli: OK"
exit "$fail"

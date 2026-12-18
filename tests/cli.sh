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
	name=$1 want=$2 substring=$3
	shift 4
	output=$("$bin" "$@" 2>/dev/null)
	exit_code=$?
	if [ "$exit_code" -ne "$want" ]; then
		echo "FAIL $name: exit $exit_code, want $want"
		fail=1
	elif [ -n "$substring" ] && ! printf '%s' "$output" | grep -q -- "$substring"; then
		echo "FAIL $name: stdout lacks '$substring'"
		fail=1
	fi
}

expect help 0 "usage: repo-status" -- --help
expect version 0 "repo-status $vers" -- --version
expect unknown-arg 2 "" -- --bogus

# --- fixtures: throwaway repos, each in one state --------------------------
scratch=$(mktemp -d) || exit 1
trap 'rm -rf "$scratch"' EXIT
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
git_quiet() { git -c commit.gpgsign=false -c init.defaultBranch=main "$@" >/dev/null 2>&1; }

mkdir "$scratch/fx"
cd "$scratch/fx" || exit 1
git_quiet init --bare remote.git
git_quiet clone remote.git seed
(cd seed && echo 1 >f && git_quiet add f && git_quiet commit -m one && git_quiet push -u origin main)
for state in clean dirty untracked ahead behind stash detached branch noup; do git_quiet clone remote.git "$state"; done
echo changed >dirty/f
echo new >untracked/new.txt
(cd ahead && echo 2 >git_quiet && git_quiet add git_quiet && git_quiet commit -m two)
(cd seed && echo 2 >git_quiet && git_quiet add git_quiet && git_quiet commit -m two && git_quiet push)
(cd behind && git_quiet fetch)
(cd stash && echo s >f && git_quiet stash)
(cd detached && git_quiet checkout --detach)
(cd branch && git_quiet branch side)
(cd noup && git_quiet checkout -b topic)
git_quiet init localonly
(cd localonly && echo 1 >f && git_quiet add f && git_quiet commit -m one)
git_quiet init unborn

# row <name>: the porcelain row for one repo in the fixture directory
row() { "$bin" --porcelain --all "$scratch/fx" 2>/dev/null | awk -F'\t' -v wanted="$1" '$1 == wanted'; }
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
hidden=$("$bin" --porcelain "$scratch/fx" 2>/dev/null | cut -f1 | tr '\n' ' ')
check hides-clean "$hidden" "ahead behind branch detached dirty noup stash untracked "
"$bin" --porcelain "$scratch/fx" >/dev/null 2>&1
check exit-attention $? 1

mkdir "$scratch/tidy"
git_quiet clone "$scratch/fx/remote.git" "$scratch/tidy/one"
"$bin" --porcelain "$scratch/tidy" >/dev/null 2>&1
check exit-clean $? 0
check clean-hidden "$("$bin" --porcelain "$scratch/tidy" 2>/dev/null)" ""

"$bin" --porcelain "$scratch/nonexistent" >/dev/null 2>&1
check exit-bad-dir $? 2
"$bin" --depth 0 >/dev/null 2>&1
check exit-bad-depth $? 2
check depth-message "$("$bin" --depth x 2>&1 >/dev/null)" "repo-status: --depth needs a number from 1 to 8"
check jobs-message "$("$bin" -j 0 2>&1 >/dev/null)" "repo-status: --jobs needs a number from 1 to 64"

# a repo passed directly, and the default root from the environment
check direct-repo "$("$bin" --porcelain --all "$scratch/fx/dirty" 2>/dev/null | cut -f1)" dirty
check env-root "$(REPO_STATUS_ROOT="$scratch/fx" "$bin" --porcelain 2>/dev/null | head -1 | cut -f1)" ahead

# --- table, color, sanitizing, jobs ---------------------------------------
table=$("$bin" --color=never "$scratch/fx" 2>/dev/null)
check table-header "$(printf '%s\n' "$table" | head -1)" "$(printf '%s\n' "$table" | head -1 | sed 's/ *$//')"
printf '%s\n' "$table" | head -1 | grep -q '^REPO  *BRANCH  *SYNC  *CHANGES  *NOTES$' || { echo "FAIL table-header-text"; fail=1; }
printf '%s\n' "$table" | grep -q '^dirty  *main  *~1$' || { echo "FAIL table-dirty-row"; fail=1; }
printf '%s\n' "$table" | grep -q '^ahead  *main  *↑1$' || { echo "FAIL table-ahead-row"; fail=1; }
printf '%s\n' "$table" | grep -q '^behind  *main  *↓1$' || { echo "FAIL table-behind-row"; fail=1; }
printf '%s\n' "$table" | grep -q '^detached  *(detached)' || { echo "FAIL table-detached-row"; fail=1; }
printf '%s\n' "$table" | grep -q ' $' && { echo "FAIL table-trailing-space"; fail=1; }
printf '%s\n' "$table" | grep -q '^clean ' && { echo "FAIL table-shows-clean"; fail=1; }
printf '%s\n' "$table" | grep -q '^12 repos scanned, 8 need attention$' || { echo "FAIL table-summary: $(printf '%s\n' "$table" | tail -1)"; fail=1; }
check summary-clean "$("$bin" --color=never "$scratch/tidy" 2>/dev/null)" "1 repos scanned, all clean"

# each marker keeps its own column: "?1" (untracked) sits under no other marker
# than "?", however many other markers other rows use
mkdir "$scratch/align"
git_quiet init "$scratch/align/both"
(cd "$scratch/align/both" && echo a >a && git_quiet add a && git_quiet commit -m a && echo b >>a && echo c >c)
git_quiet init "$scratch/align/onlyuntracked"
echo u >"$scratch/align/onlyuntracked/u"
aligned=$("$bin" --color=never "$scratch/align" 2>/dev/null | awk '
	/^both /           { b = index($0, "?1") }
	/^onlyuntracked /  { u = index($0, "?1") }
	END { print (b != 0 && b == u) ? "yes" : "no " b " " u }')
check marker-columns "$aligned" yes

esc=$(printf '\033')
"$bin" --color=always "$scratch/fx" 2>/dev/null | grep -q "$esc\[" || { echo "FAIL color-always"; fail=1; }
"$bin" --color=never "$scratch/fx" 2>/dev/null | grep -q "$esc" && { echo "FAIL color-never"; fail=1; }
"$bin" "$scratch/fx" 2>/dev/null | grep -q "$esc" && { echo "FAIL color-auto-pipe"; fail=1; }
"$bin" --color=maybe >/dev/null 2>&1
check exit-bad-color $? 2

# names from the file system never reach the terminal raw
mkdir "$scratch/hostile"
hostile=$(printf 'x\033[31mred\ty')
git_quiet init "$scratch/hostile/$hostile"
echo u >"$scratch/hostile/$hostile/u"
check sanitized-table "$("$bin" --color=never "$scratch/hostile" 2>/dev/null | grep -c "$esc")" 0
check sanitized-porcelain "$("$bin" --porcelain "$scratch/hostile" 2>/dev/null | cut -f1)" "x?[31mred?y"
check sanitized-fields "$("$bin" --porcelain "$scratch/hostile" 2>/dev/null | awk -F'\t' '{print NF}')" 11

# same answers for any number of jobs
one=$("$bin" -j 1 --porcelain --all "$scratch/fx" 2>/dev/null)
many=$("$bin" -j8 --porcelain --all "$scratch/fx" 2>/dev/null)
check jobs-agree "$many" "$one"
"$bin" -j 0 >/dev/null 2>&1
check exit-bad-jobs $? 2
check jobs-long "$("$bin" --jobs 2 --porcelain --all "$scratch/fx/clean" 2>/dev/null | cut -f1)" clean

# --- --fetch ----------------------------------------------------------------
mkdir "$scratch/ff"
git_quiet init --bare "$scratch/ff/remote.git"
git_quiet clone "$scratch/ff/remote.git" "$scratch/ff-seed"
(cd "$scratch/ff-seed" && echo 1 >f && git_quiet add f && git_quiet commit -m one && git_quiet push -u origin main)
git_quiet clone "$scratch/ff/remote.git" "$scratch/ff/stale"
mkdir "$scratch/ffbad"
git_quiet clone "$scratch/ff/remote.git" "$scratch/ffbad/broken"
(cd "$scratch/ffbad/broken" && git_quiet remote set-url origin "$scratch/does-not-exist.git")
(cd "$scratch/ff-seed" && echo 2 >git_quiet && git_quiet add git_quiet && git_quiet commit -m two && git_quiet push)

check no-fetch-stale "$("$bin" --porcelain --all "$scratch/ff" 2>/dev/null | cut -f4)" 0
check fetch-updates "$("$bin" --fetch --porcelain --all "$scratch/ff" 2>/dev/null | cut -f4)" 1
"$bin" --fetch --porcelain --all "$scratch/ff" >/dev/null 2>&1
check fetch-exit-behind $? 1
check fetch-failed-flag "$("$bin" --fetch --porcelain --all "$scratch/ffbad" 2>/dev/null | cut -f11)" fetch-failed
"$bin" --fetch --porcelain "$scratch/ffbad" >/dev/null 2>&1
check fetch-failed-not-attention $? 0

# --- --fetch keeps the ssh setup it finds -----------------------------------
# A fake ssh records its arguments and fails, so no network is involved.
mkdir "$scratch/bin"
cat >"$scratch/bin/ssh" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >>"$FAKE_SSH_LOG"
exit 255
EOF
chmod +x "$scratch/bin/ssh"
sshrepo() { # <name>: a clone whose remote is reached over (fake) ssh
	git_quiet clone "$scratch/ff/remote.git" "$scratch/$1" && git -C "$scratch/$1" remote set-url origin ssh://git@fake.invalid/x.git
}
noenv() { env -u GIT_SSH_COMMAND -u GIT_SSH "$@"; }

sshrepo ssh-cfg
git -C "$scratch/ssh-cfg" config core.sshCommand "$scratch/bin/ssh -i cfgmarker"
noenv FAKE_SSH_LOG="$scratch/cfg.log" "$bin" --fetch --porcelain "$scratch/ssh-cfg" >/dev/null 2>&1
grep -q -- '-i cfgmarker' "$scratch/cfg.log" 2>/dev/null || { echo "FAIL ssh-config-kept"; fail=1; }
grep -q 'BatchMode=yes' "$scratch/cfg.log" 2>/dev/null || { echo "FAIL ssh-config-batchmode"; fail=1; }

sshrepo ssh-default
noenv PATH="$scratch/bin:$PATH" FAKE_SSH_LOG="$scratch/def.log" "$bin" --fetch --porcelain "$scratch/ssh-default" >/dev/null 2>&1
grep -q 'BatchMode=yes' "$scratch/def.log" 2>/dev/null || { echo "FAIL ssh-default-batchmode"; fail=1; }

sshrepo ssh-env
noenv GIT_SSH_COMMAND="$scratch/bin/ssh -i envmarker" FAKE_SSH_LOG="$scratch/env.log" "$bin" --fetch --porcelain "$scratch/ssh-env" >/dev/null 2>&1
grep -q -- '-i envmarker' "$scratch/env.log" 2>/dev/null || { echo "FAIL ssh-env-used"; fail=1; }
grep -q 'BatchMode' "$scratch/env.log" 2>/dev/null && { echo "FAIL ssh-env-left-alone"; fail=1; }

# --- a signal takes the running gits down with it ---------------------------
if command -v pgrep >/dev/null 2>&1; then
	printf '#!/bin/sh\nexec sleep 3137\n' >"$scratch/slow-ssh"
	chmod +x "$scratch/slow-ssh"
	sshrepo ssh-slow
	git -C "$scratch/ssh-slow" config core.sshCommand "$scratch/slow-ssh"
	# env, not the noenv function: $! must be the pid of repo-status itself
	env -u GIT_SSH_COMMAND -u GIT_SSH "$bin" --fetch --porcelain "$scratch/ssh-slow" >/dev/null 2>&1 &
	pid=$!
	tries=0
	while ! pgrep -f 'sleep 3137' >/dev/null && [ "$tries" -lt 50 ]; do sleep 0.1; tries=$((tries + 1)); done
	pgrep -f 'sleep 3137' >/dev/null || { echo "FAIL signal-setup: fetch never started"; fail=1; }
	kill -TERM "$pid"
	wait "$pid"
	check signal-exit $? 143
	sleep 0.3
	if pgrep -f 'sleep 3137' >/dev/null; then
		echo "FAIL signal-orphans: git or ssh still running"
		pkill -f 'sleep 3137'
		fail=1
	fi
fi

# --- error rows, names, paths ------------------------------------------------
git_quiet clone "$scratch/ff/remote.git" "$scratch/broken"
echo garbage >"$scratch/broken/.git/index"
check error-row-flags "$("$bin" --porcelain --all "$scratch/broken" 2>/dev/null | cut -f11)" error

git_quiet clone "$scratch/ff/remote.git" "$scratch/clash"
(cd "$scratch/clash" && git_quiet checkout -b clash && git_quiet tag clash)
check tag-name-clash "$("$bin" --porcelain --all "$scratch/clash" 2>/dev/null | cut -f10)" 0

check dot-repo-name "$(cd "$scratch/fx/dirty" && "$bin" --porcelain --all 2>/dev/null | cut -f1)" dirty
check trailing-slash "$("$bin" --porcelain --all "$scratch/fx" "$scratch/fx/" 2>/dev/null | cut -f1 | sort | uniq -d | wc -l | tr -d ' ')" 0

mkdir "$scratch/bidi"
bidi=$(printf 'a\342\200\256b\342\200\213c')
git_quiet init "$scratch/bidi/$bidi"
echo u >"$scratch/bidi/$bidi/u"
check bidi-sanitized "$("$bin" --porcelain "$scratch/bidi" 2>/dev/null | cut -f1)" "a?b?c"

cd / || exit 1

[ "$fail" -eq 0 ] && echo "cli: OK"
exit "$fail"

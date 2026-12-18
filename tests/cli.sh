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

# --- table, color, sanitizing, jobs ---------------------------------------
table=$("$bin" --color=never "$tmp/fx" 2>/dev/null)
check table-header "$(printf '%s\n' "$table" | head -1)" "$(printf '%s\n' "$table" | head -1 | sed 's/ *$//')"
printf '%s\n' "$table" | head -1 | grep -q '^REPO  *BRANCH  *SYNC  *CHANGES  *NOTES$' || { echo "FAIL table-header-text"; fail=1; }
printf '%s\n' "$table" | grep -q '^dirty  *main  *~1$' || { echo "FAIL table-dirty-row"; fail=1; }
printf '%s\n' "$table" | grep -q '^ahead  *main  *↑1$' || { echo "FAIL table-ahead-row"; fail=1; }
printf '%s\n' "$table" | grep -q '^behind  *main  *↓1$' || { echo "FAIL table-behind-row"; fail=1; }
printf '%s\n' "$table" | grep -q '^detached  *(detached)' || { echo "FAIL table-detached-row"; fail=1; }
printf '%s\n' "$table" | grep -q ' $' && { echo "FAIL table-trailing-space"; fail=1; }
printf '%s\n' "$table" | grep -q '^clean ' && { echo "FAIL table-shows-clean"; fail=1; }
printf '%s\n' "$table" | grep -q '^12 repos scanned, 8 need attention$' || { echo "FAIL table-summary: $(printf '%s\n' "$table" | tail -1)"; fail=1; }
check summary-clean "$("$bin" --color=never "$tmp/tidy" 2>/dev/null)" "1 repos scanned, all clean"

# each marker keeps its own column: "?1" (untracked) sits under no other marker
# than "?", however many other markers other rows use
mkdir "$tmp/align"
g init "$tmp/align/both"
(cd "$tmp/align/both" && echo a >a && g add a && g commit -m a && echo b >>a && echo c >c)
g init "$tmp/align/onlyuntracked"
echo u >"$tmp/align/onlyuntracked/u"
aligned=$("$bin" --color=never "$tmp/align" 2>/dev/null | awk '
	/^both /           { b = index($0, "?1") }
	/^onlyuntracked /  { u = index($0, "?1") }
	END { print (b != 0 && b == u) ? "yes" : "no " b " " u }')
check marker-columns "$aligned" yes

esc=$(printf '\033')
"$bin" --color=always "$tmp/fx" 2>/dev/null | grep -q "$esc\[" || { echo "FAIL color-always"; fail=1; }
"$bin" --color=never "$tmp/fx" 2>/dev/null | grep -q "$esc" && { echo "FAIL color-never"; fail=1; }
"$bin" "$tmp/fx" 2>/dev/null | grep -q "$esc" && { echo "FAIL color-auto-pipe"; fail=1; }
"$bin" --color=maybe >/dev/null 2>&1
check exit-bad-color $? 2

# names from the file system never reach the terminal raw
mkdir "$tmp/hostile"
hostile=$(printf 'x\033[31mred\ty')
g init "$tmp/hostile/$hostile"
echo u >"$tmp/hostile/$hostile/u"
check sanitized-table "$("$bin" --color=never "$tmp/hostile" 2>/dev/null | grep -c "$esc")" 0
check sanitized-porcelain "$("$bin" --porcelain "$tmp/hostile" 2>/dev/null | cut -f1)" "x?[31mred?y"
check sanitized-fields "$("$bin" --porcelain "$tmp/hostile" 2>/dev/null | awk -F'\t' '{print NF}')" 11

# same answers for any number of jobs
one=$("$bin" -j 1 --porcelain --all "$tmp/fx" 2>/dev/null)
many=$("$bin" -j8 --porcelain --all "$tmp/fx" 2>/dev/null)
check jobs-agree "$many" "$one"
"$bin" -j 0 >/dev/null 2>&1
check exit-bad-jobs $? 2
check jobs-long "$("$bin" --jobs 2 --porcelain --all "$tmp/fx/clean" 2>/dev/null | cut -f1)" clean

# --- --fetch ----------------------------------------------------------------
mkdir "$tmp/ff"
g init --bare "$tmp/ff/remote.git"
g clone "$tmp/ff/remote.git" "$tmp/ff-seed"
(cd "$tmp/ff-seed" && echo 1 >f && g add f && g commit -m one && g push -u origin main)
g clone "$tmp/ff/remote.git" "$tmp/ff/stale"
mkdir "$tmp/ffbad"
g clone "$tmp/ff/remote.git" "$tmp/ffbad/broken"
(cd "$tmp/ffbad/broken" && g remote set-url origin "$tmp/does-not-exist.git")
(cd "$tmp/ff-seed" && echo 2 >g && g add g && g commit -m two && g push)

check no-fetch-stale "$("$bin" --porcelain --all "$tmp/ff" 2>/dev/null | cut -f4)" 0
check fetch-updates "$("$bin" --fetch --porcelain --all "$tmp/ff" 2>/dev/null | cut -f4)" 1
"$bin" --fetch --porcelain --all "$tmp/ff" >/dev/null 2>&1
check fetch-exit-behind $? 1
check fetch-failed-flag "$("$bin" --fetch --porcelain --all "$tmp/ffbad" 2>/dev/null | cut -f11)" fetch-failed
"$bin" --fetch --porcelain "$tmp/ffbad" >/dev/null 2>&1
check fetch-failed-not-attention $? 0

# --- --fetch keeps the ssh setup it finds -----------------------------------
# A fake ssh records its arguments and fails, so no network is involved.
mkdir "$tmp/bin"
cat >"$tmp/bin/ssh" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >>"$FAKE_SSH_LOG"
exit 255
EOF
chmod +x "$tmp/bin/ssh"
sshrepo() { # <name>: a clone whose remote is reached over (fake) ssh
	g clone "$tmp/ff/remote.git" "$tmp/$1" && git -C "$tmp/$1" remote set-url origin ssh://git@fake.invalid/x.git
}
noenv() { env -u GIT_SSH_COMMAND -u GIT_SSH "$@"; }

sshrepo ssh-cfg
git -C "$tmp/ssh-cfg" config core.sshCommand "$tmp/bin/ssh -i cfgmarker"
noenv FAKE_SSH_LOG="$tmp/cfg.log" "$bin" --fetch --porcelain "$tmp/ssh-cfg" >/dev/null 2>&1
grep -q -- '-i cfgmarker' "$tmp/cfg.log" 2>/dev/null || { echo "FAIL ssh-config-kept"; fail=1; }
grep -q 'BatchMode=yes' "$tmp/cfg.log" 2>/dev/null || { echo "FAIL ssh-config-batchmode"; fail=1; }

sshrepo ssh-default
noenv PATH="$tmp/bin:$PATH" FAKE_SSH_LOG="$tmp/def.log" "$bin" --fetch --porcelain "$tmp/ssh-default" >/dev/null 2>&1
grep -q 'BatchMode=yes' "$tmp/def.log" 2>/dev/null || { echo "FAIL ssh-default-batchmode"; fail=1; }

sshrepo ssh-env
noenv GIT_SSH_COMMAND="$tmp/bin/ssh -i envmarker" FAKE_SSH_LOG="$tmp/env.log" "$bin" --fetch --porcelain "$tmp/ssh-env" >/dev/null 2>&1
grep -q -- '-i envmarker' "$tmp/env.log" 2>/dev/null || { echo "FAIL ssh-env-used"; fail=1; }
grep -q 'BatchMode' "$tmp/env.log" 2>/dev/null && { echo "FAIL ssh-env-left-alone"; fail=1; }

# --- a signal takes the running gits down with it ---------------------------
if command -v pgrep >/dev/null 2>&1; then
	printf '#!/bin/sh\nexec sleep 3137\n' >"$tmp/slow-ssh"
	chmod +x "$tmp/slow-ssh"
	sshrepo ssh-slow
	git -C "$tmp/ssh-slow" config core.sshCommand "$tmp/slow-ssh"
	# env, not the noenv function: $! must be the pid of repo-status itself
	env -u GIT_SSH_COMMAND -u GIT_SSH "$bin" --fetch --porcelain "$tmp/ssh-slow" >/dev/null 2>&1 &
	pid=$!
	n=0
	while ! pgrep -f 'sleep 3137' >/dev/null && [ "$n" -lt 50 ]; do sleep 0.1; n=$((n + 1)); done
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
g clone "$tmp/ff/remote.git" "$tmp/broken"
echo garbage >"$tmp/broken/.git/index"
check error-row-flags "$("$bin" --porcelain --all "$tmp/broken" 2>/dev/null | cut -f11)" error

g clone "$tmp/ff/remote.git" "$tmp/clash"
(cd "$tmp/clash" && g checkout -b clash && g tag clash)
check tag-name-clash "$("$bin" --porcelain --all "$tmp/clash" 2>/dev/null | cut -f10)" 0

check dot-repo-name "$(cd "$tmp/fx/dirty" && "$bin" --porcelain --all 2>/dev/null | cut -f1)" dirty
check trailing-slash "$("$bin" --porcelain --all "$tmp/fx" "$tmp/fx/" 2>/dev/null | cut -f1 | sort | uniq -d | wc -l | tr -d ' ')" 0

mkdir "$tmp/bidi"
bidi=$(printf 'a\342\200\256b\342\200\213c')
g init "$tmp/bidi/$bidi"
echo u >"$tmp/bidi/$bidi/u"
check bidi-sanitized "$("$bin" --porcelain "$tmp/bidi" 2>/dev/null | cut -f1)" "a?b?c"

cd / || exit 1

[ "$fail" -eq 0 ] && echo "cli: OK"
exit "$fail"

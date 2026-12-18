#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# SPDX-FileCopyrightText: 2026 Victor Anderssén
# Black-box tests of the binary: tests/cli.sh <binary>
set -u
bin=${1:?usage: cli.sh <binary>}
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
expect version 0 "repo-status $(cat "$(dirname "$0")/../VERSION")" -- --version
expect unknown-arg 2 "" -- --bogus

[ "$fail" -eq 0 ] && echo "cli: OK"
exit "$fail"

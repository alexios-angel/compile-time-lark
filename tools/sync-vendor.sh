#!/bin/sh
# Bump the compile-time-lark SUBMODULE in the projects that consume it.
# compile-time-lark is the source of truth: edit here, commit, PUSH (the
# consumers' gitlinks must point at a commit that exists on origin), then
# run this. It fast-forwards each consumer's external/compile-time-lark
# checkout to this repo's current HEAD and leaves the gitlink STAGED -
# build the consumer (compiling IS the test) and commit there yourself.
#
#   tools/sync-vendor.sh [path-to-parent-dir]
#
# The parent dir defaults to the directory that contains this repo.
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
parent=${1:-$(dirname -- "$here")}
want=$(git -C "$here" rev-parse HEAD)

if ! git -C "$here" merge-base --is-ancestor "$want" "$(git -C "$here" rev-parse origin/main 2>/dev/null || echo "$want")" 2>/dev/null; then
	echo "note: HEAD ($want) is not on origin/main yet - push first or consumers cannot fetch it" >&2
fi

status=0
for p in compile-time-json compile-time-json5 compile-time-yaml compile-time-xml compile-time-html compile-time-javascript compile-time-css compile-time-python; do
	sub="$parent/$p/external/compile-time-lark"
	if [ ! -e "$sub/.git" ]; then
		echo "skip: $p (no external/compile-time-lark submodule)" >&2
		continue
	fi
	git -C "$sub" fetch -q origin
	git -C "$sub" checkout -q "$want"
	git -C "$parent/$p" add external/compile-time-lark
	echo "staged: $p -> $want (build, then commit the gitlink there)"
done
exit $status

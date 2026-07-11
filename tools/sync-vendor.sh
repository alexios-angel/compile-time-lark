#!/bin/sh
# Sync the ctlark/ctll headers into the projects that vendor them.
# compile-time-lark is the source of truth: edit here, then run this.
#
#   tools/sync-vendor.sh [path-to-parent-dir]
#
# The parent dir defaults to the directory that contains this repo.
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
parent=${1:-$(dirname -- "$here")}

status=0
for p in compile-time-json compile-time-json5 compile-time-yaml compile-time-xml; do
	dest="$parent/$p"
	if [ ! -d "$dest/include" ]; then
		echo "skip: $dest (no include/ directory)" >&2
		continue
	fi
	rm -rf "$dest/include/ctlark" "$dest/include/ctll"
	cp -R "$here/include/ctlark" "$here/include/ctll" "$dest/include/"
	cp "$here/include/ctlark.hpp" "$here/include/ctll.hpp" "$dest/include/"
	if diff -rq "$here/include/ctlark" "$dest/include/ctlark" >/dev/null \
	   && diff -rq "$here/include/ctll" "$dest/include/ctll" >/dev/null \
	   && diff -q "$here/include/ctlark.hpp" "$dest/include/ctlark.hpp" >/dev/null \
	   && diff -q "$here/include/ctll.hpp" "$dest/include/ctll.hpp" >/dev/null; then
		echo "synced: $p"
	else
		echo "MISMATCH after sync: $p" >&2
		status=1
	fi
done
exit $status

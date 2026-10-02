#!/bin/sh
# Refresh include/nfsu2.h, the vendored copy of the game reference header.
#
#   tools/sync_reference.sh           copy the reference over include/nfsu2.h
#   tools/sync_reference.sh --check   exit 1 if include/nfsu2.h differs from it
#
# The source, in order of preference:
#   $NFSU2_REFERENCE      a local file path, or an http(s) URL
#   ../nfsu2-reference/nfsu2.h   a sibling checkout of nfsu2-reference
#   https://raw.githubusercontent.com/rdpeake/nfsu2-reference/main/nfsu2.h
#
# The copy is byte-for-byte; the header is MIT-licensed (see
# THIRD_PARTY_LICENSES). After a sync, rebuild: the client static-asserts the
# record and stage layouts it depends on.
set -e
cd "$(dirname "$0")/.."

CHECK=0
for a in "$@"; do
    case "$a" in
        --check) CHECK=1 ;;
        -h|--help) sed -n '2,15p' "$0"; exit 0 ;;
        *) echo "! unknown option: $a" >&2; exit 2 ;;
    esac
done

DEST=include/nfsu2.h
URL=https://raw.githubusercontent.com/rdpeake/nfsu2-reference/main/nfsu2.h
SRC=${NFSU2_REFERENCE:-}
if [ -z "$SRC" ]; then
    if [ -f ../nfsu2-reference/nfsu2.h ]; then SRC=../nfsu2-reference/nfsu2.h
    else SRC=$URL; fi
fi

TMP=$(mktemp)
trap 'rm -f "$TMP"' EXIT
case "$SRC" in
    http://*|https://*) curl -sSfL -o "$TMP" "$SRC" ;;
    *) [ -f "$SRC" ] || { echo "! no reference header at $SRC" >&2; exit 1; }
       cp "$SRC" "$TMP" ;;
esac
grep -q "NFSU2_H" "$TMP" || { echo "! $SRC does not look like nfsu2.h" >&2; exit 1; }

if [ "$CHECK" = 1 ]; then
    if cmp -s "$TMP" "$DEST"; then
        echo "include/nfsu2.h matches $SRC"
    else
        echo "include/nfsu2.h DIFFERS from $SRC"
        exit 1
    fi
else
    cp "$TMP" "$DEST"
    echo "include/nfsu2.h <- $SRC"
fi

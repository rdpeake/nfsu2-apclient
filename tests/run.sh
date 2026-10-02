#!/bin/sh
# Build and run the host tests with the native compiler.
#   tests/run.sh
# The binaries go to a temporary directory and are deleted afterwards. They
# are built as the game side is (C++23, no exceptions, no RTTI, the strict
# warnings); tests/win32 stands in for <windows.h>.
set -e
cd "$(dirname "$0")/.."
HOSTCXX=${HOSTCXX:-c++}
. tools/strict_warnings.sh
HOST_FLAGS="-std=c++23 -fno-exceptions -fno-rtti -O1 $STRICT_WARNINGS -isystem include -Itests/win32 -Isrc"
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
# shellcheck disable=SC2086
"$HOSTCXX" $HOST_FLAGS \
    tests/test_main.cpp src/career/unlock_file.cpp src/core/fixed_text.cpp -o "$OUT/apclient_tests"
"$OUT/apclient_tests" tests/vectors
# shellcheck disable=SC2086
"$HOSTCXX" $HOST_FLAGS \
    tests/test_client.cpp src/launch/seed_paths.cpp \
    src/launch/connection_refused.cpp src/career/unlock_file.cpp \
    src/core/fixed_text.cpp src/launch/slot_data.cpp \
    -o "$OUT/apclient_client_tests"
"$OUT/apclient_client_tests"

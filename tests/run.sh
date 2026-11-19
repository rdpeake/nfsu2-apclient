#!/bin/sh
# Build and run the host tests with the native compiler.
#   tests/run.sh
# The binaries go to a temporary directory and are deleted afterwards. They
# are built as the game side is (C++23, no exceptions, no RTTI, the strict
# warnings); tests/win32 stands in for <windows.h>. The network test builds as
# network_thread.cpp does in the .asi (32-bit Windows, C++20, exceptions, the
# strict warnings, apclientpp and zlib from third_party/) and runs under Wine
# (WINE, else wine on the PATH, else /opt/wine-stable/bin/wine; WINEPREFIX as
# set). Without third_party/, the cross compiler or Wine it is skipped.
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
    tests/test_client.cpp src/launch/seed_paths.cpp src/hud/notice_queue.cpp src/hud/banner_timing.cpp \
    src/launch/connection_refused.cpp src/career/unlock_file.cpp src/career/pending_part_checks.cpp \
    src/parts/purchase_checks.cpp src/core/fixed_text.cpp src/launch/slot_data.cpp \
    src/trackers/tracker_state.cpp \
    -o "$OUT/apclient_client_tests"
"$OUT/apclient_client_tests"
TP=third_party
CROSSCXX=${CROSSCXX:-i686-w64-mingw32-g++}
WINE=${WINE:-$(command -v wine || echo /opt/wine-stable/bin/wine)}
if [ ! -d "$TP/apclientpp" ]; then
    echo "network: skipped why=no-third-party (./fetch_ap_deps.sh)"
    exit 0
fi
if ! command -v "$CROSSCXX" >/dev/null 2>&1; then
    echo "network: skipped why=no-cross-compiler ($CROSSCXX)"
    exit 0
fi
if [ ! -x "$WINE" ]; then
    echo "network: skipped why=no-wine (WINE=$WINE)"
    exit 0
fi
NETWORK_FLAGS="-std=c++20 -Os $STRICT_WARNINGS -DNDEBUG -DAP_NO_SCHEMA
               -DAP_NO_DEFAULT_DATA_PACKAGE_STORE -DWSWRAP_NO_SSL
               -D_WEBSOCKETPP_CPP11_STL_ -D_WEBSOCKETPP_CPP11_THREAD_ -Isrc
               -isystem $TP/apclientpp -isystem $TP/wswrap/include -isystem $TP
               -isystem $TP/asio/asio/include -isystem $TP/websocketpp -isystem $TP/zlib-install/include"
# shellcheck disable=SC2086
"$CROSSCXX" $NETWORK_FLAGS tests/test_network.cpp -static $TP/zlib-install/lib/libz.a -lws2_32 \
    -o "$OUT/apclient_network_tests.exe"
# Wine's own messages go to a file, shown when the test fails.
status=0
WINEDEBUG=${WINEDEBUG:--all} "$WINE" "$OUT/apclient_network_tests.exe" > "$OUT/network.out" \
    2> "$OUT/wine.err" || status=$?
tr -d '\r' < "$OUT/network.out"
[ "$status" = 0 ] || { cat "$OUT/wine.err"; exit 1; }

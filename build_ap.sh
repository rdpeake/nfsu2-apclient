#!/bin/sh
# Build nfsu2_ap.asi: a 32-bit PE DLL for retail SPEED2.EXE, cross-compiled
# with mingw-w64.
#
#   ./build_ap.sh            the shipped build: TLS (wss://) via OpenSSL
#   ./build_ap.sh --no-tls   ws:// only; needs no OpenSSL
#   ./build_ap.sh --diag     adds the shop probes and the perf_takeover switch
#                            (NFSU2_AP_DIAG); for development, not for play
#
# Run ./fetch_ap_deps.sh first. Without third_party/apclientpp the client half
# is built as a stub that reports status::disabled and never releases the launch
# gate, so it cannot be mistaken for a working build.
#
# Outputs: nfsu2_ap.asi (stripped) and nfsu2_ap.debug.dll (with symbols, for
# resolving a crash address; named .dll so an ASI loader never loads it).
# Object files go to .build-ap/.
#
# Two kinds of translation unit, kept apart on purpose: src/*.cpp and src/*/*.cpp
# are the game side (C++23, no exceptions, no RTTI) and know nothing of
# Archipelago beyond network_thread.h; network_thread.cpp carries
# apclientpp/asio/websocketpp, whose exceptions, RTTI and static initialisers
# stay out of the code that runs inside a frame. The object audits after the
# link hold that line.
#
# Our code builds with the strict warning set (tools/strict_warnings.sh), as errors: one warning
# stops the build. Third-party headers (include/nfsu2.h, third_party/) are
# system headers, so the set covers our code alone.
#
# network_thread.cpp is C++20, not 23: with RTTI, C++23's inline
# std::type_info::operator== is defined twice at the link (once in
# libstdc++.a) on this mingw-w64 GCC 13. Its websocketpp needs
# patches/websocketpp-cxx20.patch (fetch_ap_deps.sh applies it).
#
# Defines for network_thread.cpp:
#   _WEBSOCKETPP_CPP11_STL_     else websocketpp reaches for boost
#   _WEBSOCKETPP_CPP11_THREAD_  websocketpp's C++11 thread autodetect excludes
#                               MinGW and would fall back to boost
#   ASIO_STANDALONE             no boost at all
#   AP_NO_SCHEMA                no valijson: slot_data is parsed by hand
#   NDEBUG                      no apclientpp packet dumps
# Link: -static-libgcc -static-libstdc++ so no runtime DLL ships beside the
# game; --exclude-all-symbols because nothing links against this DLL (the three
# guest exports in frame_hook.cpp are exported explicitly with dllexport);
# --no-insert-timestamp so the same source links to the same bytes.
set -e
cd "$(dirname "$0")"

TLS=1
DIAG=0
for a in "$@"; do
    case "$a" in
        --no-tls) TLS=0 ;;
        --tls)    TLS=1 ;;
        --diag)   DIAG=1 ;;
        -h|--help) sed -n '2,12p' "$0"; exit 0 ;;
        *) echo "! unknown option: $a" >&2; exit 2 ;;
    esac
done

CXX=${CXX:-i686-w64-mingw32-g++}
NM=${NM:-i686-w64-mingw32-nm}
OBJDUMP=${OBJDUMP:-i686-w64-mingw32-objdump}
OBJCOPY=${OBJCOPY:-i686-w64-mingw32-objcopy}
command -v "$CXX" >/dev/null 2>&1 || CXX=/usr/bin/i686-w64-mingw32-g++-13-posix
command -v "$CXX" >/dev/null 2>&1 || { echo "! no i686-w64-mingw32-g++"; exit 1; }

TP=third_party
OBJ=.build-ap
rm -rf "$OBJ"; mkdir -p "$OBJ"

SSL_FLAGS="-DWSWRAP_NO_SSL"
SSL_LIBS=""
if [ "$TLS" = 1 ]; then
    [ -f "$TP/openssl-install/lib/libssl.a" ] || {
        echo "! the TLS build needs OpenSSL: run ./fetch_ap_deps.sh (or build with --no-tls)"
        exit 1; }
    SSL_FLAGS="-isystem $TP/openssl-install/include"
    SSL_LIBS="$TP/openssl-install/lib/libssl.a $TP/openssl-install/lib/libcrypto.a -lcrypt32 -lbcrypt"
fi

if [ -d "$TP/apclientpp" ]; then
    [ -f "$TP/zlib-install/lib/libz.a" ] || {
        echo "! websocket compression needs zlib: run ./fetch_ap_deps.sh"
        exit 1; }
    grep -q 'nfsu2_ap: no static instance' "$TP/asio/asio/include/asio/detail/winsock_init.hpp" || {
        echo "! third_party/asio lacks patches/asio-no-static-init.patch:"
        echo "  delete third_party/asio and run ./fetch_ap_deps.sh"
        exit 1; }
    CLIENT=1
    CLIENT_FLAGS="-D_WEBSOCKETPP_CPP11_STL_ -D_WEBSOCKETPP_CPP11_THREAD_ $SSL_FLAGS
                  -isystem $TP/apclientpp -isystem $TP/wswrap/include -isystem $TP
                  -isystem $TP/asio/asio/include -isystem $TP/websocketpp -isystem $TP/zlib-install/include"
    ZLIB_LIBS="$TP/zlib-install/lib/libz.a"
else
    CLIENT=0
    CLIENT_FLAGS="-DNFSU2_AP_NO_CLIENT"
    SSL_LIBS=""
    ZLIB_LIBS=""
    echo "! $TP/apclientpp is MISSING - building the client half as a STUB."
    echo "  Run ./fetch_ap_deps.sh to get a binary that can actually connect."
fi

. tools/strict_warnings.sh
GAME_FLAGS="-std=c++23 -fno-exceptions -fno-rtti -O2 -m32 $STRICT_WARNINGS -isystem include -Isrc"
[ "$DIAG" = 1 ] && GAME_FLAGS="$GAME_FLAGS -DNFSU2_AP_DIAG"

echo "=== src/*.cpp src/*/*.cpp (game side, C++ without exceptions) ==="
for f in src/*.cpp src/*/*.cpp; do
    [ "$f" = src/network_thread.cpp ] && continue
    # shellcheck disable=SC2086
    "$CXX" $GAME_FLAGS -c "$f" -o "$OBJ/$(basename "$f" .cpp).o"
    echo "$OBJ/$(basename "$f" .cpp).o" >> "$OBJ/game_objects.txt"
done

echo "=== src/network_thread.cpp (Archipelago side, C++) ==="
# shellcheck disable=SC2086
"$CXX" -std=c++20 -Os -m32 $STRICT_WARNINGS -DNDEBUG -DAP_NO_SCHEMA -DAP_NO_DEFAULT_DATA_PACKAGE_STORE \
       -Isrc $CLIENT_FLAGS -c src/network_thread.cpp -o "$OBJ/network_thread.o"

echo "=== link ==="
# shellcheck disable=SC2086
"$CXX" -shared -m32 -static-libgcc -static-libstdc++ -Wl,--exclude-all-symbols -Wl,--no-insert-timestamp \
       -o nfsu2_ap.debug.dll "$OBJ"/*.o \
       $SSL_LIBS $ZLIB_LIBS -lkernel32 -luser32 -lgdi32 -lws2_32
# objcopy stamps the time it ran unless SOURCE_DATE_EPOCH names one.
SOURCE_DATE_EPOCH=0 "$OBJCOPY" --strip-all nfsu2_ap.debug.dll nfsu2_ap.asi

ls -l nfsu2_ap.debug.dll nfsu2_ap.asi
echo "built nfsu2_ap.asi: TLS=$TLS diag=$DIAG client=$([ "$CLIENT" = 1 ] && echo present || echo STUB)"

# ---- import audit -------------------------------------------------------
# The DLL may import only system libraries and the CRT - nothing game-related
# and no networking stack beyond Winsock. ADVAPI32/CRYPT32 come with OpenSSL.
echo
echo "imports:"
"$OBJDUMP" -p nfsu2_ap.asi | sed -n 's/^\tDLL Name: //p' | sort | tee "$OBJ/dlls.txt" | sed 's/^/  /'
ALLOWED="ADVAPI32.dll CRYPT32.dll GDI32.dll KERNEL32.dll USER32.dll WS2_32.dll msvcrt.dll"
bad=0
while read -r d; do
    case " $ALLOWED " in *" $d "*) ;; *) echo "! unexpected import: $d"; bad=1 ;; esac
done < "$OBJ/dlls.txt"
[ "$bad" = 0 ] || { echo "! import audit FAILED"; exit 1; }
echo "import audit: ok"

# ---- object audits ------------------------------------------------------
# What the game side may not contain, checked on the objects:
#   - a static initialiser: it would run under the loader lock, before DllMain;
#   - on the frame path, in the log and in the crash filter, a heap call or an
#     atexit registration: the crash filter runs on the faulting thread, which
#     may hold the CRT heap's lock; a frame must not fail on a full heap;
#   - a libstdc++ or runtime symbol outside the allowed set below.
# The frame path is everything the frame hook and the shop hooks call:
# src/frame_hook.cpp, core/, hud/, career/, parts/, trackers/, settings.cpp,
# and launch/connection.cpp, connect_window.cpp and slot_data.cpp. The rest
# of launch/ and main.cpp run before the first frame or on their own threads.
# Of network_thread.o, the network:: functions frame-path objects call are
# audited through that object's own calls; Connect's network::start and
# network::stop may be called only from the window procedure.
echo
bad=0
while read -r o; do
    if "$NM" "$o" | grep -q '_GLOBAL__sub_I'; then
        echo "! static initialiser in $o:"; "$NM" "$o" | grep '_GLOBAL__sub_I' | sed 's/^/    /'; bad=1
    fi
done < "$OBJ/game_objects.txt"
[ "$bad" = 0 ] || { echo "! static-initialiser audit FAILED"; exit 1; }
echo "static-initialiser audit: ok (no game-side object has one)"

FRAME_PATH="frame_hook settings connection connect_window slot_data $(for d in core hud career parts trackers; do
    for f in src/$d/*.cpp; do basename "$f" .cpp; done; done)"
HEAP='^_?(_Znw|_Zna|malloc$|calloc$|realloc$|_?_?cxa_atexit$|atexit$|_onexit$)'
# log.o and fixed_text.o hold std::format's engine, whose floating-point and
# locale formatters reference operator new; checked_format.h refuses a float
# or an L spec at compile time, so those formatters never run. There, a heap
# reference is allowed in a libstdc++ function only, and none of our
# functions may call std::string.
FORMAT_OBJECTS="log fixed_text"
callers() { # object, symbol pattern: "<function> <symbol>" for each reference
    "$OBJDUMP" -dr "$1" | awk '/^[0-9a-f]+ <.*>:$/ {f=$2; gsub(/[<>:]/, "", f)}
        /^[ \t]+[0-9a-f]+: (dir32|DISP32)/ {print f, $NF}' | grep -E " $2" || true
}
for n in $FRAME_PATH; do
    if [ "$n" = log ] || [ "$n" = fixed_text ]; then
        hits=$(callers "$OBJ/$n.o" '_?(_Znw|_Zna|malloc|calloc|realloc|_?_?cxa_atexit|atexit|_onexit)' \
            | grep -vE '^__Z+(N|NK)?St' || true)
        strings=$(callers "$OBJ/$n.o" '__ZN.*basic_stringIc' | grep -vE '^__Z+(N|NK)?St' || true)
        hits="$hits$strings"
    else
        hits=$("$NM" -u "$OBJ/$n.o" | awk '{print $2}' | grep -E "$HEAP" || true)
    fi
    [ -z "$hits" ] || { echo "! heap or atexit in $n.o: $hits"; bad=1; }
done
# "<function> <symbol>" for every call, jump and relocation in an object: a
# call to a function of the same object has no relocation, only its target.
references() {
    "$OBJDUMP" -dr "$1" | awk '/^[0-9a-f]+ <.*>:$/ {f=$2; gsub(/[<>:]/, "", f); next}
        /^[ \t]+[0-9a-f]+: (dir32|DISP32)/ {print f, $NF; next}
        /\t(call|jmp)[ \t]+[0-9a-f]+ </ {t=$0; sub(/.*</, "", t); sub(/[+>].*/, "", t); if (t != f) print f, t}'
}
# object, root symbols: "<function> <symbol>" for every function of the
# object the roots reach.
reached_references() {
    o=$1
    shift
    references "$o" | awk -v roots="$*" '{edges[$1] = edges[$1] " " $2; defined[$1] = 1}
        END {count = split(roots, queue, " "); for (i = 1; i <= count; i++) seen[queue[i]] = 1
             for (head = 1; head <= count; head++) {
                 f = queue[head]; n = split(edges[f], to, " ")
                 for (i = 1; i <= n; i++) {
                     print f, to[i]
                     if (defined[to[i]] && !seen[to[i]]) { seen[to[i]] = 1; queue[++count] = to[i] }
                 }
             }}'
}
CONNECT='^__ZN7network(5start|4stop)E'
connect_calls=$(for n in $FRAME_PATH; do callers "$OBJ/$n.o" '__ZN7network(5start|4stop)E' | sed "s/^/$n.o /"; done \
    | grep -v '^connect_window.o __ZN6launch12_GLOBAL__N_116window_procedure' || true)
[ -z "$connect_calls" ] || { echo "! Connect's network functions called from: $connect_calls"; bad=1; }
FRAME_NETWORK=$(for n in $FRAME_PATH; do "$NM" -u "$OBJ/$n.o" | awk '{print $2}'; done | grep '^__ZN7network' \
    | grep -vE "$CONNECT" | sort -u)
LOCKS='(_?pthread_mutex|__cxa_guard_acquire$|_ZNSt5mutex)'
hits=$(reached_references "$OBJ/network_thread.o" $FRAME_NETWORK | awk '{print $2}' | sort -u \
    | grep -E "$HEAP|$LOCKS" || true)
[ -z "$hits" ] || { echo "! heap, atexit or mutex reached from network:: in network_thread.o: $hits"; bad=1; }
[ "$bad" = 0 ] || { echo "! frame-path heap audit FAILED"; exit 1; }
echo "frame-path heap audit: ok ($(echo $FRAME_PATH | wc -w) objects; network:" $FRAME_NETWORK")"

# Symbols the game side may take from libstdc++: std::format's engine, in
# $FORMAT_OBJECTS only (its locale, to_chars and string paths are reached only
# by the float and L formats checked_format.h refuses), and nothing anywhere
# else.
FORMAT_ENGINE="__ZNKSt6locale2id5_M_idEv __ZNKSt6locale4nameB5cxx11Ev __ZNKSt6localeeqERKS_
    __ZNSt6locale7classicEv __ZNSt6localeC1ERKS_ __ZNSt6localeC1Ev __ZNSt6localeD1Ev __ZNSt6localeaSERKS_
    __ZNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEE15_M_replace_coldEPcjPKcjj __ZNSt7__cxx118numpunctIcE2idE
    __ZSt16__throw_bad_castv __ZSt17__throw_bad_allocv __ZSt20__throw_length_errorPKc __ZSt24__throw_out_of_range_fmtPKcz
    __ZSt8to_charsPcS_d __ZSt8to_charsPcS_dSt12chars_format __ZSt8to_charsPcS_dSt12chars_formati
    __ZSt8to_charsPcS_e __ZSt8to_charsPcS_eSt12chars_format __ZSt8to_charsPcS_eSt12chars_formati
    __ZSt8to_charsPcS_f __ZSt8to_charsPcS_fSt12chars_format __ZSt8to_charsPcS_fSt12chars_formati
    __ZdlPvj __Znwj"
FORMAT_ENGINE=$(echo $FORMAT_ENGINE)
# The network thread's own functions (network_thread.h) are ours too; the
# heap audit above covers the ones a frame reaches.
{ xargs "$NM" --defined-only < "$OBJ/game_objects.txt"
  "$NM" --defined-only "$OBJ/network_thread.o" | grep ' T __ZN7network'; } | awk 'NF==3 {print $3}' | sort -u \
    > "$OBJ/game_defined.txt"
used=0
while read -r o; do
    allowed=""
    for f in $FORMAT_OBJECTS; do [ "$o" = "$OBJ/$f.o" ] && allowed=$FORMAT_ENGINE; done
    for sym in $("$NM" -u "$o" | awk 'NF==2 {print $2}' | sort -u | comm -23 - "$OBJ/game_defined.txt" \
                 | grep -E '^_?(_Z|__cxa_|__gxx_|_Unwind_)'); do
        used=$((used + 1))
        case " $allowed " in *" $sym "*) ;; *) echo "! $(basename "$o") uses $sym"; bad=1 ;; esac
    done
done < "$OBJ/game_objects.txt"
[ "$bad" = 0 ] || { echo "! runtime-symbol audit FAILED"; exit 1; }
echo "runtime-symbol audit: ok ($used references, all std::format's engine in $FORMAT_OBJECTS)"

# DllMain must be ours, with C linkage, or libmingw32's empty one is linked.
"$NM" "$OBJ/main.o" | grep -q ' T _DllMain@12$' || { echo "! main.o does not define _DllMain@12"; exit 1; }
echo "DllMain audit: ok"

# The shipped asi names no folder of the machine that built it.
STRINGS=${STRINGS:-i686-w64-mingw32-strings}
command -v "$STRINGS" >/dev/null 2>&1 || STRINGS=strings
paths=$({ "$STRINGS" -a -n 4 nfsu2_ap.asi
          "$STRINGS" -a -n 4 -e l nfsu2_ap.asi; } \
        | grep -F -e "$PWD" -e "$HOME" -e /home/ -e /mnt/ -e /Users/ -e '\Users\' -e :/Users -e /tmp/ || true)
[ -z "$paths" ] || { echo "! embedded-path audit FAILED: $paths"; exit 1; }
echo "embedded-path audit: ok"

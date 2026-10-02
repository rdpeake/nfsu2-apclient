#!/bin/sh
# Build nfsu2_ap.asi: a 32-bit PE DLL for retail SPEED2.EXE, cross-compiled
# with mingw-w64.
#
# Outputs: nfsu2_ap.asi (stripped) and nfsu2_ap.debug.dll (with symbols, for
# resolving a crash address; named .dll so an ASI loader never loads it).
# Object files go to .build-ap/.
#
# Our code builds with the strict warning set (tools/strict_warnings.sh), as errors: one warning
# stops the build. Third-party headers (include/nfsu2.h) are system headers, so
# the set covers our code alone.
#
# Link: -static-libgcc -static-libstdc++ so no runtime DLL ships beside the
# game; --exclude-all-symbols because nothing links against this DLL.
set -e
cd "$(dirname "$0")"

for a in "$@"; do
    case "$a" in
        -h|--help) sed -n '2,3p' "$0"; exit 0 ;;
        *) echo "! unknown option: $a" >&2; exit 2 ;;
    esac
done

CXX=${CXX:-i686-w64-mingw32-g++}
NM=${NM:-i686-w64-mingw32-nm}
OBJDUMP=${OBJDUMP:-i686-w64-mingw32-objdump}
OBJCOPY=${OBJCOPY:-i686-w64-mingw32-objcopy}
command -v "$CXX" >/dev/null 2>&1 || CXX=/usr/bin/i686-w64-mingw32-g++-13-posix
command -v "$CXX" >/dev/null 2>&1 || { echo "! no i686-w64-mingw32-g++"; exit 1; }

OBJ=.build-ap
rm -rf "$OBJ"; mkdir -p "$OBJ"

. tools/strict_warnings.sh
GAME_FLAGS="-std=c++23 -fno-exceptions -fno-rtti -O2 -m32 $STRICT_WARNINGS -isystem include -Isrc"

echo "=== src/*.cpp src/*/*.cpp (game side, C++ without exceptions) ==="
for f in src/*.cpp src/*/*.cpp; do
    # shellcheck disable=SC2086
    "$CXX" $GAME_FLAGS -c "$f" -o "$OBJ/$(basename "$f" .cpp).o"
    echo "$OBJ/$(basename "$f" .cpp).o" >> "$OBJ/game_objects.txt"
done

echo "=== link ==="
# shellcheck disable=SC2086
"$CXX" -shared -m32 -static-libgcc -static-libstdc++ -Wl,--exclude-all-symbols \
       -o nfsu2_ap.debug.dll "$OBJ"/*.o \
       -lkernel32
"$OBJCOPY" --strip-all nfsu2_ap.debug.dll nfsu2_ap.asi

ls -l nfsu2_ap.debug.dll nfsu2_ap.asi
echo "built nfsu2_ap.asi"

# ---- import audit -------------------------------------------------------
# The DLL may import only system libraries and the CRT - nothing game-related.
echo
echo "imports:"
"$OBJDUMP" -p nfsu2_ap.asi | sed -n 's/^\tDLL Name: //p' | sort | tee "$OBJ/dlls.txt" | sed 's/^/  /'
ALLOWED="KERNEL32.dll msvcrt.dll"
bad=0
while read -r d; do
    case " $ALLOWED " in *" $d "*) ;; *) echo "! unexpected import: $d"; bad=1 ;; esac
done < "$OBJ/dlls.txt"
[ "$bad" = 0 ] || { echo "! import audit FAILED"; exit 1; }
echo "import audit: ok"

# ---- object audits ------------------------------------------------------
# What the game side may not contain, checked on the objects:
#   - a static initialiser: it would run under the loader lock, before DllMain;
#   - a libstdc++ or runtime symbol outside the allowed set below.
echo
bad=0
while read -r o; do
    if "$NM" "$o" | grep -q '_GLOBAL__sub_I'; then
        echo "! static initialiser in $o:"; "$NM" "$o" | grep '_GLOBAL__sub_I' | sed 's/^/    /'; bad=1
    fi
done < "$OBJ/game_objects.txt"
[ "$bad" = 0 ] || { echo "! static-initialiser audit FAILED"; exit 1; }
echo "static-initialiser audit: ok (no game-side object has one)"

# log.o and fixed_text.o hold std::format's engine, whose floating-point and
# locale formatters reference operator new; checked_format.h refuses a float
# or an L spec at compile time, so those formatters never run.
FORMAT_OBJECTS="log fixed_text"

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
{ xargs "$NM" --defined-only < "$OBJ/game_objects.txt"; } | awk 'NF==3 {print $3}' | sort -u \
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

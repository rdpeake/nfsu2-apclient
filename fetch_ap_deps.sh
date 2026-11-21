#!/bin/sh
# Fetch the Archipelago client's dependencies into third_party/ (gitignored)
# and cross-build zlib (websocket compression) and OpenSSL (the TLS build).
#
#   ./fetch_ap_deps.sh               everything, including OpenSSL (the default)
#   ./fetch_ap_deps.sh --no-openssl  no OpenSSL; ./build_ap.sh then needs
#                                    --no-tls
#
# Every dependency is pinned. Two pins are load-bearing:
#
#   asio 1.24.0    later asio removed asio::io_service, which websocketpp still
#                  uses; a newer asio fails to compile with dozens of errors.
#   OpenSSL 3.0.x  fetched as the release tarball. A shallow git clone lacks
#                  util/perl/OpenSSL/fallback.pm and Configure stops with
#                  "Can't locate OpenSSL/fallback.pm in @INC".
#   zlib 1.3.1     the release tarball, checked against its SHA-256.
#
# The rest are pinned to the commits the shipped build is made from, so a
# rebuild produces the same client.
set -e
cd "$(dirname "$0")"

WITH_OPENSSL=1
for a in "$@"; do
    case "$a" in
        --no-openssl) WITH_OPENSSL=0 ;;
        -h|--help) sed -n '2,17p' "$0"; exit 0 ;;
        *) echo "! unknown option: $a" >&2; exit 2 ;;
    esac
done

APCLIENTPP_REV=79621690a3e845645f43888b0fe234a99c74892e
WSWRAP_REV=aeba7ac428028723fb26ce92488f260660f786b1
WEBSOCKETPP_REV=4dfe1be74e684acca19ac1cf96cce0df9eac2a2d
ASIO_TAG=asio-1-24-0
NLOHMANN_TAG=v3.12.0
OPENSSL_VER=3.0.15
ZLIB_VER=1.3.1
ZLIB_SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23

mkdir -p third_party
cd third_party

# clone <url> <dir> <commit-or-tag>: a shallow fetch of exactly that revision.
clone() {
    if [ -d "$2" ]; then echo "  $2 (present)"; return; fi
    git init -q "$2"
    git -C "$2" remote add origin "$1"
    git -C "$2" fetch -q --depth 1 origin "$3"
    git -C "$2" checkout -q FETCH_HEAD
    echo "  $2 @ $3"
}

echo "fetching the client's dependencies:"
clone https://github.com/black-sliver/apclientpp.git apclientpp "$APCLIENTPP_REV"
if [ ! -d wswrap ]; then
    clone https://github.com/black-sliver/wswrap.git wswrap "$WSWRAP_REV"
    # Adds an optional Server Name Indication call. It compiles to nothing
    # unless WSWRAP_WITH_SNI is defined, which build_ap.sh does not do.
    if ( cd wswrap && patch -p0 -s < ../../patches/wswrap-sni.patch ); then
        echo "  wswrap: SNI patch applied (inactive unless WSWRAP_WITH_SNI)"
    else
        echo "! wswrap: the SNI patch did not apply" >&2; exit 1
    fi
else
    echo "  wswrap (present)"
fi
if [ ! -d websocketpp ]; then
    clone https://github.com/zaphoyd/websocketpp.git websocketpp "$WEBSOCKETPP_REV"
    # C++20 refuses a constructor or destructor named with its template
    # arguments (basic<concurrency,names>(...), ~endpoint<connection,config>());
    # the patch drops the arguments, which changes nothing in C++17.
    if ( cd websocketpp && patch -p0 -s < ../../patches/websocketpp-cxx20.patch ); then
        echo "  websocketpp: C++20 patch applied"
    else
        echo "! websocketpp: the C++20 patch did not apply" >&2; exit 1
    fi
else
    echo "  websocketpp (present)"
fi
if [ ! -d asio ]; then
    clone https://github.com/chriskohlhoff/asio.git asio "$ASIO_TAG"
    # asio starts Winsock and OpenSSL from static objects, which in a DLL run
    # under the loader lock; the patch removes the two objects, and asio
    # starts both on the thread that makes the first io_context / ssl context.
    if ( cd asio && patch -p0 -s < ../../patches/asio-no-static-init.patch ); then
        echo "  asio: no-static-init patch applied"
    else
        echo "! asio: the no-static-init patch did not apply" >&2; exit 1
    fi
else
    echo "  asio (present)"
fi

mkdir -p nlohmann
if [ ! -f nlohmann/json.hpp ]; then
    curl -sSfL -o nlohmann/json.hpp \
        "https://raw.githubusercontent.com/nlohmann/json/$NLOHMANN_TAG/single_include/nlohmann/json.hpp"
    curl -sSfL -o nlohmann/LICENSE.MIT \
        "https://raw.githubusercontent.com/nlohmann/json/$NLOHMANN_TAG/LICENSE.MIT"
fi
echo "  nlohmann/json.hpp $NLOHMANN_TAG"

# ---- websocket compression ---------------------------------------------
# websocketpp's permessage-deflate extension uses zlib. Static, no asm.
if [ ! -f zlib-install/lib/libz.a ]; then
    if [ ! -d zlib ]; then
        curl -sSfL -o zlib.tar.gz \
            "https://github.com/madler/zlib/releases/download/v$ZLIB_VER/zlib-$ZLIB_VER.tar.gz"
        echo "$ZLIB_SHA256  zlib.tar.gz" | sha256sum -c --quiet - \
          || { echo "! zlib: the tarball's SHA-256 does not match" >&2; exit 1; }
        tar xzf zlib.tar.gz && mv "zlib-$ZLIB_VER" zlib && rm zlib.tar.gz
    fi
    echo "  building zlib $ZLIB_VER (static, i686-w64-mingw32)"
    ( cd zlib && make -f win32/Makefile.gcc PREFIX=i686-w64-mingw32- libz.a ) >zlib-build.log 2>&1 \
      || { echo "! zlib build failed - see third_party/zlib-build.log" >&2; exit 1; }
    mkdir -p zlib-install/include zlib-install/lib
    cp zlib/zlib.h zlib/zconf.h zlib-install/include/
    cp zlib/libz.a zlib-install/lib/
fi
echo "  zlib $ZLIB_VER (static)"

# ---- TLS ---------------------------------------------------------------
# asio's TLS layer includes <openssl/ssl.h> directly, so with websocketpp as
# the websocket layer OpenSSL is the TLS library. Static, no asm, no tests.
# OpenSSL compiles its prefix and openssldir into the library, so both name
# OpenSSL's own admin-only Windows folders instead of the build tree. Nothing
# loads from them: no config autoload, no engines, no provider modules, no DSO.
# The client verifies against the Windows certificate store. Configure takes
# "C:/..." as relative, so OPENSSLDIR is set on make's command line.
OPENSSL_PREFIX="C:/Program Files (x86)/OpenSSL"
OPENSSL_DIR="C:/Program Files (x86)/Common Files/SSL"
if [ "$WITH_OPENSSL" = 1 ]; then
    if [ ! -f openssl-install/lib/libssl.a ]; then
        if [ ! -d openssl ]; then
            curl -sSfL -o ossl.tar.gz \
                "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL_VER/openssl-$OPENSSL_VER.tar.gz"
            tar xzf ossl.tar.gz && mv "openssl-$OPENSSL_VER" openssl && rm ossl.tar.gz
        fi
        echo "  building OpenSSL $OPENSSL_VER (static, i686-w64-mingw32) - a few minutes"
        ( cd openssl \
          && ./Configure mingw --cross-compile-prefix=i686-w64-mingw32- \
                 no-shared no-asm no-tests no-legacy \
                 no-autoload-config no-engine no-module no-dso \
                 --prefix="$OPENSSL_PREFIX" \
          && make -j4 build_libs OPENSSLDIR="$OPENSSL_DIR" ) >openssl-build.log 2>&1 \
          || { echo "! OpenSSL build failed - see third_party/openssl-build.log" >&2; exit 1; }
        mkdir -p openssl-install/include openssl-install/lib
        cp -R openssl/include/openssl openssl-install/include/
        cp openssl/libssl.a openssl/libcrypto.a openssl-install/lib/
    fi
    echo "  openssl $OPENSSL_VER (static)"
fi
echo "done."

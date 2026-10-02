#!/bin/sh
# Regenerate THIRD_PARTY_LICENSES from the fetched dependencies and the
# toolchain's own copyright files. Run after ./fetch_ap_deps.sh, and again
# whenever a dependency pin or the toolchain changes.
#
#   tools/third_party_licenses.sh
#
# Reads third_party/ and, for the code the mingw-w64 toolchain links in,
# /usr/share/doc/gcc-mingw-w64-base/copyright and
# /usr/share/doc/mingw-w64-common/copyright (Debian/Ubuntu packages).
set -e
cd "$(dirname "$0")/.."
TP=third_party
GCC_DOC=/usr/share/doc/gcc-mingw-w64-base/copyright
MINGW_DOC=/usr/share/doc/mingw-w64-common/copyright
for f in "$TP/apclientpp/LICENSE" "$TP/wswrap/LICENSE" "$TP/nlohmann/LICENSE.MIT" \
         "$TP/asio/asio/LICENSE_1_0.txt" "$TP/websocketpp/COPYING" \
         "$TP/openssl/LICENSE.txt" "$TP/zlib/LICENSE" "$GCC_DOC" "$MINGW_DOC"; do
    [ -f "$f" ] || { echo "! missing $f - run ./fetch_ap_deps.sh / install the toolchain" >&2; exit 1; }
done

section() {
    printf '\n%s\n%s\n%s\n\n' \
      "==============================================================================" \
      "$1" \
      "=============================================================================="
}

{
cat <<'EOF'
Third-party software in nfsu2_ap.asi
====================================

nfsu2_ap.asi is built from this repository's sources (MIT, see LICENSE) and
statically links the components below. Their licence texts follow, verbatim.

  include/nfsu2.h            MIT         the game reference header (nfsu2-reference)
  apclientpp                 MIT         Archipelago client library
  wswrap                     MIT         websocket wrapper used by apclientpp
  nlohmann/json              MIT         JSON
  asio (standalone 1.24.0)   BSL-1.0     networking
  websocketpp                BSD-3       websocket protocol (incl. bundled code)
  OpenSSL 3.0                Apache-2.0  TLS, in the default (TLS) build
  zlib 1.3.1                 Zlib        websocket compression (permessage-deflate)
  libstdc++, libgcc          GPL-3.0 with the GCC Runtime Library Exception 3.1
  mingw-w64 runtime          ZPL-2.1, plus the gdtoa notices below
EOF

section "include/nfsu2.h - MIT"
cat <<'EOF'
MIT License

Copyright (c) 2026 Russell

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
EOF

section "apclientpp - MIT (https://github.com/black-sliver/apclientpp)"
cat "$TP/apclientpp/LICENSE"
section "wswrap - MIT (https://github.com/black-sliver/wswrap)"
cat "$TP/wswrap/LICENSE"
section "nlohmann/json - MIT (https://github.com/nlohmann/json)"
cat "$TP/nlohmann/LICENSE.MIT"
cat <<'EOF'

json.hpp also contains code by other authors, which its SPDX headers and
README identify:

  UTF-8 decoder          Copyright (c) 2008-2009 Bjoern Hoehrmann   MIT
  Grisu2 (dtoa)          Copyright (c) 2009 Florian Loitsch         MIT
  Hedley                 Copyright (c) 2016-2021 Evan Nemerson      CC0-1.0
  index_sequence helper  Copyright (c) 2018 The Abseil Authors      Apache-2.0
                         per nlohmann/json's README (MIT per the SPDX tag)

The MIT terms are those printed above, with these copyright lines. The
Apache License 2.0 text is reproduced in the OpenSSL section below.
EOF
section "asio - Boost Software License 1.0 (https://think-async.com/Asio/)"
cat "$TP/asio/asio/LICENSE_1_0.txt"
section "websocketpp - BSD-3-Clause and bundled notices (https://github.com/zaphoyd/websocketpp)"
cat "$TP/websocketpp/COPYING"
section "OpenSSL - Apache License 2.0 (https://www.openssl.org/)"
cat "$TP/openssl/LICENSE.txt"
section "zlib - Zlib License (https://zlib.net/)"
cat "$TP/zlib/LICENSE"
section "libstdc++ and libgcc - GPL-3.0 with the GCC Runtime Library Exception"
cat <<'EOF'
libstdc++ and libgcc are linked statically (-static-libstdc++ -static-libgcc).
They are licensed under the GNU General Public License version 3 with the GCC
Runtime Library Exception, version 3.1, which permits distributing the
combined program under terms of the program's choice:

EOF
awk '/^GCC RUNTIME LIBRARY EXCEPTION/{on=1} on{print} on && /^presumption that third-party/{getline; print; exit}' "$GCC_DOC"
section "mingw-w64 runtime - ZPL-2.1 and notices"
cat <<'EOF'
The mingw-w64 C runtime start-up code and support library are linked
statically. Copyright 2009-2016 the mingw-w64 project, licensed as follows:

EOF
awk '/^Files: \*$/{on=1} on && /^Files: / && !/^Files: \*$/{exit} on{print}' "$MINGW_DOC"
echo
awk '/^Files: mingw-w64-crt\/gdtoa\/\*/{on=1} on && /^Files: mingw-w64-crt\/math/{exit} on{print}' "$MINGW_DOC"
} > THIRD_PARTY_LICENSES
echo "THIRD_PARTY_LICENSES written ($(wc -l < THIRD_PARTY_LICENSES) lines)"

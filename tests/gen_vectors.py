#!/usr/bin/env python3
"""Generate the host tests' golden vectors from the apworld's own code.

    NFSU2_APWORLD=../nfsu2-apworld python3 tests/gen_vectors.py

The vectors are committed (tests/vectors/), so the tests run without the
apworld. Regenerate them whenever the .APUNLOCK format or the content CRC
changes; a test that then fails is a real disagreement between the apworld and
this client.

The apworld is imported as a package without running its `__init__.py` (which
needs Archipelago), and no bytecode is written into it.
"""
from __future__ import annotations

import importlib
import importlib.util
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "vectors")
PACKAGE = "nfsu2"


def load_apworld():
    src = os.environ.get("NFSU2_APWORLD",
                         os.path.join(HERE, "..", "..", "nfsu2-apworld"))
    src = os.path.abspath(src)
    if not os.path.isfile(os.path.join(src, "bundle.py")):
        sys.exit(f"no apworld at {src} - set NFSU2_APWORLD")
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location(
        PACKAGE, os.path.join(src, "__init__.py"), submodule_search_locations=[src])
    sys.modules[PACKAGE] = importlib.util.module_from_spec(spec)
    bundle = importlib.import_module(f"{PACKAGE}.bundle")
    return bundle


def write(name, lines):
    with open(os.path.join(OUT, name), "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def gen_crc():
    """`hexdata crc` and chained `hexA hexB crc32(B, crc32(A))`."""
    cases = [b"", b"a", b"123456789", bytes(range(256)),
             b"NFSU2APU\x01\x00\x02\x00\x05\x00\x10\x00\x07\x00\x20\x00"]
    lines = []
    for c in cases:
        lines.append(f"one {c.hex() or '-'} {zlib.crc32(c):08x}")
    for a, b in [(b"abc", b"def"), (cases[4], bytes([3, 3, 0, 0, 1, 1, 0, 1]))]:
        lines.append(f"chain {a.hex()} {b.hex()} {zlib.crc32(b, zlib.crc32(a)):08x}")
    write("crc32.txt", lines)


def gen_apunlock(bundle):
    """.APUNLOCK files built by bundle.unlock_file_bytes, with what the parser
    must read back, plus damaged variants it must refuse."""
    rows = [(3, 20101), (7, 20102), (12, 20000 + 1000), (40, 20203), (200, 0xFFFE)]
    races = [(3, 20101, "Stage 0 Circuit 1"), (7, 0xFFFF, "Sponsor Race"),
             (12, 21000, "Stage 1 Finale"), (40, 20203, "Stage 0 Sprint 3"),
             (200, 25901, "Stage 5 Drift 1")]
    ungated = [(5, 20901, "Stage 0 Hidden 1"), (41, 21901, "Stage 1 Hidden 1")]
    labels = [(5003, "Progressive Engine Part", ""),
              (5010, "Hookshot", "Link the Hero"),
              (6105, "An item name that is far longer than sixty characters, so it is cut", "")]
    columns = {3: bytes([0, 3, 0, 0]), 7: bytes([0, 1, 0, 0]),
               12: bytes([1, 3, 0, 0]), 40: bytes([0, 3, 1, 0]),
               200: bytes([5, 3, 0, 1])}
    crc = bundle.unlock_content_crc(rows, columns)
    table_crc = zlib.crc32(bundle.unlock_table_bytes(rows))

    def expect(name, blob, ok, *, races_=(), labels_=(), why=None):
        with open(os.path.join(OUT, name + ".bin"), "wb") as f:
            f.write(blob)
        lines = [f"ok {1 if ok else 0}"]
        if ok:
            lines.append(f"rows {len(rows)}")
            lines += [f"row {r} {o}" for r, o in rows]
            lines.append(f"table_crc {table_crc:08x}")
            lines += [f"col {r} {' '.join(str(b) for b in columns[r])}" for r, _ in rows]
            lines.append(f"content_crc {crc:08x}")
            lines.append(f"names {len(races_)}")
            lines += [f"name {r} {o} {bundle.label_text(n, bundle.RACE_NAME_MAX)}"
                      for r, o, n in races_]
            lines.append(f"labels {len(labels_)}")
            lines += [f"label {o} {bundle.label_text(i, bundle.LABEL_ITEM_MAX)}"
                      f"|{bundle.label_text(p, bundle.LABEL_PLAYER_MAX) if p else ''}"
                      for o, i, p in sorted(labels_)]
        else:
            lines.append(f"why {why}")
        write(name + ".expect", lines)

    full = bundle.unlock_file_bytes(rows, labels, races, ungated)
    expect("apunlock_full", full, True, races_=races + ungated, labels_=labels)
    nolabels = bundle.unlock_file_bytes(rows, None, races, [])
    expect("apunlock_nolabels", nolabels, True, races_=races)

    # A label section that does not parse is ignored, not refused.
    bad_lbl = bundle.unlock_file_bytes(rows, None, races, ungated) + b"APNM\x05\x00\x88"
    expect("apunlock_badlabels", bad_lbl, True, races_=races + ungated)

    # A '$' in a name on disk is drawn as '?'.
    dollar = bytearray(nolabels)
    i = dollar.index(b"Stage 0 Circuit 1")
    dollar[i + 5] = ord("$")
    with open(os.path.join(OUT, "apunlock_dollar.bin"), "wb") as f:
        f.write(dollar)
    write("apunlock_dollar.expect", ["ok 1", "drawn 3 Stage?0 Circuit 1"])

    table = bundle.unlock_table_bytes(rows)
    expect("apunlock_badmagic", b"NFSU2APX" + full[8:], False, why="does not start with")
    expect("apunlock_version", full[:8] + b"\x02\x00" + full[10:], False, why="format version 2")
    expect("apunlock_norows", bundle.unlock_table_bytes([]) + full[len(table):], False,
           why="has no rows")
    expect("apunlock_truncated", table[:20], False, why="truncated")
    swapped = bytearray(full)
    swapped[12:16], swapped[16:20] = full[16:20], full[12:16]
    expect("apunlock_unsorted", bytes(swapped), False, why="strictly ascending")
    expect("apunlock_noaprn", table, False, why="no APRN")
    mism = bytearray(full)
    j = len(table) + 4
    mism[j] = len(rows) - 1
    expect("apunlock_aprncount", bytes(mism), False, why="names 4 race(s) for 5 row(s)")
    overlap = bundle.unlock_table_bytes(rows) + bundle.race_names_bytes(races, rows)
    overlap += b"APRH" + struct.pack("<HHHB", 1, 3, 20901, 1) + b"X"
    expect("apunlock_hiddenrow", overlap, False, why="names a gated race")


def main():
    bundle = load_apworld()
    os.makedirs(OUT, exist_ok=True)
    gen_crc()
    gen_apunlock(bundle)
    print(f"vectors written to {OUT}")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Generate the host tests' golden vectors from the apworld's own code.

    NFSU2_APWORLD=../nfsu2-apworld python3 tests/gen_vectors.py

The vectors are committed (tests/vectors/), so the tests run without the
apworld. Regenerate them whenever the apworld's id table, the .APUNLOCK format
or the content CRC changes; a test that then fails is a real disagreement
between the apworld and this client.

The apworld is imported as a package without running its `__init__.py` (which
needs Archipelago), and no bytecode is written into it.
"""
from __future__ import annotations

import importlib
import importlib.util
import os
import re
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
    ids = importlib.import_module(f"{PACKAGE}.ids")
    gamedata = importlib.import_module(f"{PACKAGE}.gamedata")
    with open(os.path.join(src, "output.py"), encoding="utf-8") as f:
        m = re.search(r"^SLOT_DATA_VERSION\s*=\s*(\d+)", f.read(), re.M)
    slot_ver = int(m.group(1))
    return bundle, ids, gamedata, slot_ver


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


def gen_ids(ids, gamedata, slot_ver):
    """Every fixed-block id the client computes, from the apworld's table,
    and every other location offset (which must decode as no fixed block)."""
    ib, lb = ids.item_base(), ids.location_base()
    locs, items = ids.location_name_to_id(), ids.item_name_to_id()
    perf = gamedata.game_data().shop.perf
    slots = range(gamedata.N_GARAGE_SLOTS)
    lines = [f"scheme {ids.SCHEME_VERSION} {ids.scheme()['hash']}",
             f"slot_data_version {slot_ver}",
             f"bases {ib} {lb}"]
    claimed = set()

    for stage in range(8):
        for k in range(3):
            name = ids.sponsor_slot_name(stage, k)
            if name in locs:
                off = locs[name] - lb
                lines.append(f"sponsor {stage} {k} {off}")
                claimed.add(off)
    for term in ids.vocabulary(items=False):
        if term.kind == "win":
            off = locs[term.name] - lb
            lines.append(f"win {term.stage} {ids.WIN_COUNTERS.index(term.word)} {term.n} {off}")
            claimed.add(off)
    for part in perf.parts:
        off = locs[ids.part_location_name(part)] - lb
        lines.append(f"perf {part.id} {off}")
        claimed.add(off)
        for slot in slots:
            off = locs[ids.part_location_name(part, slot)] - lb
            lines.append(f"perfcar {slot} {part.id} {off}")
            claimed.add(off)
        lines.append(f"item_perf {part.id} {items[ids.part_item_name(part)] - ib}")
        for slot in slots:
            lines.append(f"item_perf_slot {slot} {part.id} {items[ids.part_item_name(part, slot)] - ib}")
    for cat, category in sorted(perf.categories.items()):
        lines.append(f"item_prog {cat} {items[ids.part_item_name(category, progressive=True)] - ib}")
        for slot in slots:
            name = ids.part_item_name(category, slot, progressive=True)
            lines.append(f"item_prog_slot {slot} {cat} {items[name] - ib}")
    lines.append(f"item_cash {items[ids.FILLER] - ib}")
    # Progressive copy order: the k-th copy of a category grants its k-th part in ascending catalogue order.
    ordinal = {}
    for part in perf.parts:
        ordinal[part.category] = ordinal.get(part.category, 0) + 1
        lines.append(f"prog_order {part.id} {part.category} {ordinal[part.category]}")
    for off in sorted(v - lb for v in locs.values()):
        if off not in claimed:
            lines.append(f"none {off}")
    # Every item that is not a performance part must decode as none.
    perf_items = {term.name for term in ids.vocabulary(items=True) if term.kind == "part"}
    for name, ident in sorted(items.items(), key=lambda kv: kv[1]):
        if name not in perf_items:
            lines.append(f"item_none {ident - ib}")
    write("ids.txt", lines)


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
    bundle, ids, gamedata, slot_ver = load_apworld()
    os.makedirs(OUT, exist_ok=True)
    gen_crc()
    gen_ids(ids, gamedata, slot_ver)
    gen_apunlock(bundle)
    print(f"vectors written to {OUT}")


if __name__ == "__main__":
    main()

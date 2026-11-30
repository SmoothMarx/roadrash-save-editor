#!/usr/bin/env python3
"""Save lab: map unknown fields by diffing saves you captured on purpose.

The point of this tool is to turn "here are six save files at known levels"
into a field table without guessing.

Usage
-----
    python tools/savelab.py fixtures/*.RRS
    python tools/savelab.py -r folder/            # all .RRS under folder
    python tools/savelab.py a.RRS b.RRS --json    # machine readable

Labels are read from a sidecar file next to each save (same name, .txt) or
from `<save>.label`, and the first line is used. Example:

    fixtures/level2-start.RRS
    fixtures/level2-start.txt      ->  "level 2, start of career, 0 races won"

What you get
------------
  * every byte that differs between the files, with the value in each file
  * which bytes are constant across all files (those cannot be mapped yet)
  * the known fields decoded (cash, name, bike id + name)
  * a suggestion of which bytes look like a counter (small increasing values)

Read the table like a matrix: bytes that move together as a group across the
files you captured are one field. A field you can name needs at least two
captures that differ in exactly that one thing.
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
import rrs  # noqa: E402

SIZE = 160


def read_label(path: str) -> str:
    for cand in (path + ".label", os.path.splitext(path)[0] + ".txt"):
        if os.path.exists(cand):
            with open(cand, encoding="utf-8", errors="replace") as f:
                line = f.readline().strip()
                if line:
                    return line
    return ""


def describe(off: int) -> str:
    if off == 0x00:
        return "checksum"
    if 0x04 <= off <= 0x07:
        return "magic"
    if 0x08 <= off <= 0x0F:
        return "header/state byte"
    if off == 0x0C:
        return "bike id"
    if 0x10 <= off <= 0x13:
        return "cash"
    if 0x14 <= off <= 0x27:
        return "name"
    if 0x28 <= off <= 0x2F:
        return "state (0x28-0x2F)"
    if off >= 0x30:
        return "records 0x30-0x9F"
    return ""


def load(paths):
    rows = []
    for p in paths:
        data = open(p, "rb").read()
        if len(data) != SIZE:
            print(f"skip {p}: {len(data)} bytes", file=sys.stderr)
            continue
        rows.append({
            "path": p,
            "name": os.path.basename(p),
            "label": read_label(p),
            "data": data,
            "cash": int.from_bytes(data[0x10:0x14], "little"),
            "bike": data[0x0C],
            "player": data[0x14:0x28].split(b"\x00")[0].decode("ascii", "replace"),
            "checksum_ok": rrs.checksum(data) == int.from_bytes(data[0:4], "little"),
        })
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description="Diff save files to map unknown fields")
    ap.add_argument("files", nargs="*")
    ap.add_argument("-r", "--recursive", metavar="DIR")
    ap.add_argument("--json", action="store_true", help="dump raw JSON")
    args = ap.parse_args()

    paths = list(args.files)
    if args.recursive:
        paths += sorted(glob.glob(os.path.join(args.recursive, "**", "*.RRS"), recursive=True))
        paths += sorted(glob.glob(os.path.join(args.recursive, "**", "*.rrs"), recursive=True))
    paths = [p for p in dict.fromkeys(paths)]
    if len(paths) < 2:
        ap.error("give at least two save files (or -r DIR)")

    rows = load(paths)
    if len(rows) < 2:
        ap.error("need at least two readable saves")

    if args.json:
        print(json.dumps([{k: v for k, v in r.items() if k != "data"} |
                          {"bytes": list(r["data"])} for r in rows], indent=2))
        return 0

    width = max(len(r["name"]) for r in rows)
    print("files")
    for r in rows:
        print(f"  {r['name']:<{width}}  cash {r['cash']:>10,}  bike {r['bike']:#04x} "
              f"{rrs.KNOWN_BIKES.get(r['bike'], '?'):<22} {r['player']!r}")
        if r["label"]:
            print(f"  {'':<{width}}  label: {r['label']}")
    print()

    differing = [i for i in range(SIZE) if len({r["data"][i] for r in rows}) > 1]
    constant = SIZE - len(differing)
    print(f"{len(differing)} byte(s) differ, {constant} constant across these files")
    print()

    if not differing:
        print("these files are identical")
        return 0

    head = "  off   " + "  ".join(f"{r['name'][:9]:>9}" for r in rows) + "   field"
    print(head)
    print("  " + "-" * (len(head) - 2))
    for i in differing:
        values = "  ".join(f"{r['data'][i]:>9}" for r in rows)
        print(f"  0x{i:03X}  {values}   {describe(i)}")
    print()

    # crude "looks like a counter" hint
    counters = []
    for i in differing:
        vals = [r["data"][i] for r in rows]
        if max(vals) - min(vals) <= 40 and len(set(vals)) == len(vals):
            counters.append(i)
    if counters:
        print("bytes that vary in small increments (candidates for level / races won /")
        print("busted count): " + ", ".join(f"0x{i:02X}" for i in counters))
    return 0


if __name__ == "__main__":
    sys.exit(main())

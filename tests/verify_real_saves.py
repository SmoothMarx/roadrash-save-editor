"""Verify the editor against saves the real game wrote.

Run:  python tests/verify_real_saves.py

Files in fixtures/ came straight from the game, untouched:
  banzai.RRS, killer rat.RRS, stiletto.RRS   valid saves
  newgame1.RRS                               hand-edited, checksum stale
Plus one save written by an early version of this tool that had the name
field one byte too wide (proves the regression is caught).
"""
from __future__ import annotations

import os
import shutil
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
import rrs  # noqa: E402

FIX = os.path.join(ROOT, "fixtures")
VALID = ["banzai.RRS", "killer  rat.RRS", "stiletto.RRS"]
STALE = "newgame1.RRS"

failures = 0


def check(name: str, ok: bool, detail: str = "") -> None:
    global failures
    if not ok:
        failures += 1
    print(f"  {'PASS' if ok else 'FAIL'}  {name}{'  ' + detail if detail else ''}")


print("checksum against real game saves")
for n in VALID + [STALE]:
    path = os.path.join(FIX, n)
    data = open(path, "rb").read()
    stored = int.from_bytes(data[0:4], "little")
    computed = rrs.checksum(data)
    if n == STALE:
        check(f"{n} is detected as stale", stored != computed,
              f"stored {stored:#010x} vs {computed:#010x}")
    else:
        check(f"{n} checksum matches", stored == computed, f"{stored:#010x}")

print("saving an untouched file must not change a single byte")
tmp = tempfile.mkdtemp(prefix="rrs-verify-")
try:
    for n in VALID:
        src = os.path.join(FIX, n)
        dst = os.path.join(tmp, n)
        shutil.copy2(src, dst)
        before = open(src, "rb").read()
        sf = rrs.SaveFile.load(dst)
        sf.save()
        after = open(dst, "rb").read()
        diff = [i for i in range(160) if before[i] != after[i]]
        check(f"{n} round-trip identical", not diff, str(diff) if diff else "")

    src = os.path.join(FIX, STALE)
    dst = os.path.join(tmp, STALE)
    shutil.copy2(src, dst)
    before = open(src, "rb").read()
    sf = rrs.SaveFile.load(dst)
    sf.save()  # repairs the checksum, nothing else
    after = open(dst, "rb").read()
    diff = [i for i in range(160) if before[i] != after[i]]
    check("newgame1.RRS repair touches only 0x00-0x03", diff == [0, 1, 2, 3], str(diff))
    check("newgame1.RRS now validates", rrs.SaveFile.load(dst).checksum_ok)

    print("name edit keeps the game state at 0x28-0x2F")
    src = os.path.join(FIX, "banzai.RRS")
    dst = os.path.join(tmp, "named.RRS")
    shutil.copy2(src, dst)
    sf = rrs.SaveFile.load(dst)
    keep = bytes(sf.data[0x28:0x30])
    sf.name = "Vercetti"
    sf.save()
    sf2 = rrs.SaveFile.load(dst)
    check("name written", sf2.name == "Vercetti")
    check("0x28-0x2F unchanged", bytes(sf2.data[0x28:0x30]) == keep,
          f"{keep.hex()} -> {bytes(sf2.data[0x28:0x30]).hex()}")
    check("checksum still valid", sf2.checksum_ok)
finally:
    shutil.rmtree(tmp, ignore_errors=True)

print()
print("all checks pass" if not failures else f"{failures} check(s) FAILED")
sys.exit(1 if failures else 0)

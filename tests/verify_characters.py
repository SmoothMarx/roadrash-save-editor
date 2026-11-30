#!/usr/bin/env python3
"""All eight characters: byte 0x09 must name the character in the file name.

The eight saves in fixtures/characters/ were written by the game itself, one
fresh career per character. They are the ground truth for the character field.
"""
import os
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, HERE)

import rrs  # noqa: E402

# file name -> expected character id
EXPECTED = {
    "Axle.RRS": 1,
    "Bose Jefferson.RRS": 2,
    "Cydney Bass.RRS": 3,
    "Milwaukee Jon.RRS": 4,
    "Pearl Mckurdy.RRS": 5,
    "Rhonda the Rash.RRS": 6,
    "Slim Jim.RRS": 7,
    "Teflon Mike.RRS": 8,
}


def main() -> int:
    folder = os.path.join(HERE, "fixtures", "characters")
    failures = 0
    seen = set()
    for name, expect in EXPECTED.items():
        path = os.path.join(folder, name)
        if not os.path.exists(path):
            print(f"MISSING {name}")
            failures += 1
            continue
        save = rrs.SaveFile.load(path)
        seen.add(save.character_id)
        ok_ck = save.checksum_ok
        if save.character_id != expect:
            print(f"FAIL {name}: character {save.character_id}, expected {expect}")
            failures += 1
        elif not ok_ck:
            print(f"FAIL {name}: checksum")
            failures += 1
        else:
            print(f"ok   {name:22s} id={save.character_id} "
                  f"{save.character_name:16s} {save.bike_name:20s} ${save.cash}")
    if len(seen) != 8:
        print(f"FAIL: only {len(seen)} distinct character ids")
        failures += 1
    print()
    print("all character checks pass" if not failures else f"{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

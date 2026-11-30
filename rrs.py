"""Road Rash (.RRS) save file core — parse, validate, edit, write.

Format (160 bytes, little-endian), confirmed against the original game code:

  0x00  4  uint32  checksum
  0x04  4  uint32  magic 0xCAFEDEAD
  0x08  4  header  (level / progression bytes)
  0x0C  1  uint8   active bike id
  0x0D  3  garage / owned-bike bytes
  0x10  4  uint32  cash
  0x14 20  char    player name, NUL padded ASCII (0x28..0x2F are NOT name -
                   they hold game state and must be preserved)
  0x30 112  track records / progression

Checksum algorithm, lifted from the ported original code
(`career_save_42f000` @0x141f449 and `career_load_42f110` @0x141fbb3 in the
road-sdl2-rash binary): over bytes 0x04..0x9F (156 bytes), taken two at a time
with n starting at 156 and stepping down by 2:

    sum  = (sum + a + b)            & 0xFFFFFFFF
    diff = (diff - a + b)           & 0xFFFFFFFF
    w    = (w + n*a + (n-1)*b)      & 0xFFFFFFFF

    checksum = ((diff << 16) | (sum & 0xFFFF)) ^ w

The game rejects a file whose 0x00 dword does not match this ("is a bogus
Road Rash Save file.").
"""
from __future__ import annotations

import os
import shutil
import struct
from dataclasses import dataclass

FILE_SIZE = 160
MAGIC = 0xCAFEDEAD
CHECKSUM_RANGE = (0x04, 0xA0)  # 156 bytes
NAME_OFFSET, NAME_SIZE = 0x14, 20
CASH_OFFSET = 0x10
BIKE_OFFSET = 0x0C
M = 0xFFFFFFFF

# The game's own 15-bike table (road-sdl2-rash 0x65c390); the save byte 0x0C
# is the index. Listed here the way a player shops: rat bikes, then sport, then
# super, slowest first in each class, with the engine size in the name.
# Character ids, from the game's own 8-entry table at 0x657040 (road-sdl2-rash).
# The save byte 0x09 is that index + 1: eight fresh careers (Axle .. Teflon Mike)
# read 01..08 in exactly this order.
KNOWN_CHARACTERS = {
    1: "Axle",
    2: "Bose Jefferson",
    3: "Cydney Bass",
    4: "Milwaukee Jon",
    5: "Pearl McKurdy",
    6: "Rhonda the Rash",
    7: "Slim Jim",
    8: "Teflon Mike",
}

KNOWN_BIKES = {
    0x04: "Perro Pico (125cc)",
    0x02: "Kamikaze ZYX 250 (250cc)",
    0x01: "Corsair Swallow (400cc)",
    0x00: "Banzai Sport 450 (450cc)",
    0x03: "Killer Rat (500cc)",
    0x0D: "Perro Grande (250cc)",
    0x0E: "Stiletto Aggressore (600cc)",
    0x0C: "Kamikaze ZYX 750 (750cc)",
    0x0A: "Diablo Vampiro (750cc)",
    0x0B: "DMG M10 (1000cc)",
    0x06: "Corsair Raven N (600cc)",
    0x08: "Kamikaze ZYX 750N (750cc)",
    0x05: "Banzai Super Sport (750/1100cc)",
    0x09: "Stiletto Assassino N (900cc)",
    0x07: "Diablo Vipera N (1000cc)",
}

# display order for pickers: rat -> sport -> super, weakest first
BIKE_ORDER = [0x04, 0x02, 0x01, 0x00, 0x03,
              0x0D, 0x0E, 0x0C, 0x0A, 0x0B,
              0x06, 0x08, 0x05, 0x09, 0x07]


def checksum(buf: bytes | bytearray) -> int:
    """Compute the 32-bit save checksum over bytes 0x04..0x9F."""
    if len(buf) < FILE_SIZE:
        raise ValueError(f"need {FILE_SIZE} bytes, got {len(buf)}")
    total = 0
    diff = 0
    weight = 0
    n = CHECKSUM_RANGE[1] - CHECKSUM_RANGE[0]  # 156
    i = CHECKSUM_RANGE[0]
    while n > 0:
        a, b = buf[i], buf[i + 1]
        total = (total + a + b) & M
        weight = (weight + n * a + (n - 1) * b) & M
        diff = (diff - a + b) & M
        i += 2
        n -= 2
    return (((diff << 16) & M) | (total & 0xFFFF)) ^ weight


@dataclass
class SaveFile:
    path: str
    data: bytearray

    # ---- construction -------------------------------------------------
    @classmethod
    def load(cls, path: str) -> "SaveFile":
        with open(path, "rb") as f:
            raw = f.read()
        if len(raw) != FILE_SIZE:
            raise ValueError(
                f"{os.path.basename(path)} is {len(raw)} bytes, "
                f"Road Rash saves are exactly {FILE_SIZE}"
            )
        magic = struct.unpack_from("<I", raw, 0x04)[0]
        if magic != MAGIC:
            raise ValueError(
                f"{os.path.basename(path)} has header {magic:#010x}, "
                f"not the Road Rash signature {MAGIC:#010x}"
            )
        return cls(path, bytearray(raw))

    # ---- fields -------------------------------------------------------
    @property
    def stored_checksum(self) -> int:
        return struct.unpack_from("<I", self.data, 0x00)[0]

    @property
    def computed_checksum(self) -> int:
        return checksum(self.data)

    @property
    def checksum_ok(self) -> bool:
        return self.stored_checksum == self.computed_checksum

    @property
    def cash(self) -> int:
        return struct.unpack_from("<I", self.data, CASH_OFFSET)[0]

    @cash.setter
    def cash(self, value: int) -> None:
        v = int(value)
        if not 0 <= v <= M:
            raise ValueError("cash must fit in an unsigned 32-bit integer")
        struct.pack_into("<I", self.data, CASH_OFFSET, v)

    @property
    def bike_id(self) -> int:
        return self.data[BIKE_OFFSET]

    @bike_id.setter
    def bike_id(self, value: int) -> None:
        v = int(value)
        if not 0 <= v <= 0xFF:
            raise ValueError("bike id must be 0..255")
        self.data[BIKE_OFFSET] = v

    @property
    def bike_name(self) -> str:
        return KNOWN_BIKES.get(self.bike_id, f"unknown id {self.bike_id}")

    @property
    def character_id(self) -> int:
        return self.data[0x09]

    @property
    def character_name(self) -> str:
        return KNOWN_CHARACTERS.get(self.character_id, f"unknown id {self.character_id}")

    @property
    def name(self) -> str:
        chunk = bytes(self.data[NAME_OFFSET:NAME_OFFSET + NAME_SIZE])
        return chunk.split(b"\x00", 1)[0].decode("ascii", "replace")

    @name.setter
    def name(self, value: str) -> None:
        # 20 bytes only: 0x28..0x2F belong to the game, not the name.
        raw = value.encode("ascii", "replace")[: NAME_SIZE - 1]  # keep a NUL terminator
        self.data[NAME_OFFSET:NAME_OFFSET + NAME_SIZE] = raw.ljust(NAME_SIZE, b"\x00")

    @property
    def header_hex(self) -> str:
        return " ".join(f"{b:02X}" for b in self.data[0x08:0x10])

    # ---- writing ------------------------------------------------------
    def refresh_checksum(self) -> int:
        value = checksum(self.data)
        struct.pack_into("<I", self.data, 0x00, value)
        return value

    def save(self, path: str | None = None, backup: bool = True) -> str:
        target = path or self.path
        if backup and os.path.exists(target):
            bak = target + ".bak"
            if not os.path.exists(bak):  # never overwrite the pristine backup
                shutil.copy2(target, bak)
        self.refresh_checksum()
        with open(target, "wb") as f:
            f.write(self.data)
        self.path = target
        return target


# ----------------------------------------------------------------------
# self-test data: four save files produced by the real game, one that was
# hand-edited without fixing the checksum (hence "bogus file" in-game).
# ----------------------------------------------------------------------
TEST_VECTORS = {
    "banzai.RRS": (
        "3A-22-63-00-AD-DE-FE-CA-00-08-02-03-00-02-02-01-40-14-00-00-53-6D-6F-6F-74-68-4D-61-72-78-00-00-00-00-00-00-00-00-00-00-00-20-00-00-00-00-00-00-00-50-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-34-00-00-00-3B-00-00-F4-01-01-00-00-00-00-00-00-00-00-00-CA-56-00-00-00-00-00-00-00-00-00-00-78-49-00-00-00-00-00-00-00-00-00-00-7C-73-00-00-00-00-00-00-00-60-01-00-A0-95-00-00-00-00-00-00-00-00-00-00-64-43-00-00-00-77-00-00-00-4E-00-00-00-60-00-00-00-00-00-00-00-00-00-00-E0-AB-00-00",
        0x0063223A,
    ),
    "killer rat.RRS": (
        "BD-52-46-00-AD-DE-FE-CA-00-08-02-03-03-02-02-01-5E-10-00-00-53-6D-6F-6F-74-68-4D-61-72-78-00-00-00-00-00-00-00-00-00-00-00-20-00-00-00-00-00-00-00-50-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-34-00-00-00-3B-00-00-F4-01-01-00-00-00-00-00-00-00-00-00-CA-56-00-00-00-00-00-00-00-00-00-00-78-49-00-00-00-00-00-00-00-00-00-00-7C-73-00-00-00-00-00-00-00-60-01-00-A0-95-00-00-00-00-00-00-00-00-00-00-64-43-00-00-00-77-00-00-00-4E-00-00-00-60-00-00-00-00-00-00-00-00-00-00-E0-AB-00-00",
        0x004652BD,
    ),
    "Road Rash.RRS": (
        "DD-9D-B9-FF-AD-DE-FE-CA-00-08-02-03-0D-02-02-01-D8-13-00-00-53-6D-6F-6F-74-68-4D-61-72-78-00-00-00-00-00-00-00-00-00-00-00-20-00-00-00-00-00-00-00-50-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-34-00-00-00-3B-00-00-F4-01-01-00-00-00-00-00-00-00-00-00-CA-56-00-00-00-00-00-00-00-00-00-00-78-49-00-00-00-00-00-00-00-00-00-00-7C-73-00-00-00-00-00-00-00-60-01-00-A0-95-00-00-00-00-00-00-00-00-00-00-64-43-00-00-00-77-00-00-00-4E-00-00-00-60-00-00-00-00-00-00-00-00-00-00-E0-AB-00-00",
        0xFFB99DDD,
    ),
    "stiletto.RRS": (
        "A7-49-16-00-AD-DE-FE-CA-00-08-02-03-0E-02-02-01-7D-0A-00-00-53-6D-6F-6F-74-68-4D-61-72-78-00-00-00-00-00-00-00-00-00-00-00-20-00-00-00-00-00-00-00-50-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-34-00-00-00-3B-00-00-F4-01-01-00-00-00-00-00-00-00-00-00-CA-56-00-00-00-00-00-00-00-00-00-00-78-49-00-00-00-00-00-00-00-00-00-00-7C-73-00-00-00-00-00-00-00-60-01-00-A0-95-00-00-00-00-00-00-00-00-00-00-64-43-00-00-00-77-00-00-00-4E-00-00-00-60-00-00-00-00-00-00-00-00-00-00-E0-AB-00-00",
        0x001649A7,
    ),
}

# Hand-edited save (cash was forced to $50,000 without recomputing 0x00).
STALE_VECTOR = (
    "newgame1.RRS",
    "A3-41-1A-02-AD-DE-FE-CA-04-00-00-00-0D-00-00-00-50-C3-00-00-53-6D-6F-6F-74-68-4D-61-72-78-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-70-00-00-00-00-00-00-00-00-00-00-00-50-00-00-00-00-00-00-00-00-00-00-00-40-00-00-00-00-00-00-00-00-00-00-00-30-00-00-00-00-00-00-00-00-00-00-00-01-00-00-00-00-00-00-00-00-00-00-00-60-00-00-00-00-00-00-00-00-00-00-00-50-00-00-00-00-00-00-00-00-00-00-00-80-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-00-3F-00-00",
)


def _hex_to_bytes(text: str) -> bytes:
    return bytes(int(b, 16) for b in text.split("-"))


def selftest(verbose: bool = True) -> bool:
    ok = True
    for name, (hx, expected) in TEST_VECTORS.items():
        buf = _hex_to_bytes(hx)
        got = checksum(buf)
        good = got == expected
        ok &= good
        if verbose:
            print(f"  {'PASS' if good else 'FAIL'}  {name:16s} stored {expected:#010x} computed {got:#010x}")

    name, hx = STALE_VECTOR
    buf = _hex_to_bytes(hx)
    stored = struct.unpack_from("<I", buf, 0x00)[0]
    computed = checksum(buf)
    stale = stored != computed
    ok &= stale
    if verbose:
        print(f"  {'PASS' if stale else 'FAIL'}  {name:16s} stale checksum detected "
              f"(stored {stored:#010x} vs real {computed:#010x})")

    if verbose:
        print("checksum algorithm confirmed" if ok else "SELFTEST FAILED")
    return ok


if __name__ == "__main__":
    import sys
    sys.exit(0 if selftest() else 1)

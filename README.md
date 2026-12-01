# Road Rash Game Save Editor

Edits PC Road Rash save files (Road Rash 95 / the Steam 30th Anniversary
release) without the game rejecting them as *"a bogus Road Rash Save file."*

Edit name, cash, bike, character, level and the races you have qualified, or
build a brand new career from scratch - the checksum is recomputed every time,
and the format is documented byte by byte in [`docs/MAPPING.md`](docs/MAPPING.md)
from saves the game itself wrote.

![The Windows app](docs/windows-app.png)

**Download:** grab `RoadRashSaveEditor-win64.zip` from
[Releases](../../releases) - one exe, no installer, no .NET, no Python.

Four parts, no external dependencies:

| File | What it is |
|---|---|
| `dist/RoadRashSaveEditor.exe` | **the Windows app**: native Win32, no Python, no .NET, no installer (built by `win32/build.sh`). |
| `win32/` | C source of that app (`main.c`, `rrs_core.h`, banner, icon, `build.sh`, `selftest.c`). |
| `rrs.py` | the format as a Python module: parse, checksum, edit, write. Also a self-test. |
| `rrs_editor.py` | the same editor in Python/tkinter (if you'd rather run source). Saves in place, keeps a `.bak`. |
| `rrs_editor.html` | zero-install version: drag a save in, edit, download the fixed file. Runs in any browser. |

## The Windows app

`dist/RoadRashSaveEditor.exe` — open a game save (button, drag-and-drop, or
double-click/"open with"), edit name / cash / bike, press Save. The checksum is
recomputed on every save and the status line says in colour whether the file
will load.

Two ways to save:

- **plain Save** — updates the save in place and copies the untouched original
  to `<file>.RRS.bak` the first time.
- **"Backup current Gamesave"** (checkbox next to Revert) — nothing is
  overwritten: the edited save is written beside it as `<name> boosted.RRS`.

```
win32/build.sh        # cross-compiles on Linux with mingw-w64, or run under MSYS2
```

Needs only `x86_64-w64-mingw32-gcc` and `windres`. Rebuild the self-test the same
way (`selftest.exe`) and run it to check the checksum code in the binary.

## Try it in ten seconds

Run `RoadRashSaveEditor.exe`, or double-click `rrs_editor.html` (or drag it into
a browser), drop a `.RRS` on it, change the cash, press **Download fixed .RRS**.
The file you get back has a correct checksum, so the game accepts it.

For in-place editing with an automatic backup:

```
python rrs_editor.pyw "C:\path\to\save.RRS"
```

or double-click `run_editor.bat`.

## What was verified, and how

Everything below was checked against the original game logic, not guessed.

**The format** — 160 bytes (0xA0), little-endian, magic `0xCAFEDEAD` at `0x04`.
The game reads the file into a 160-byte record and copies it straight into its
own state, so the on-disk layout *is* the memory layout.

| Offset | Size | Meaning | Status |
|---|---|---|---|
| `0x00` | 4 | checksum | **solved** (below) |
| `0x04` | 4 | magic `0xCAFEDEAD` | confirmed by the game's own check |
| `0x08` | 4 | progression bytes | observed in saves, semantics not proven |
| `0x0C` | 1 | active bike id | confirmed: changes with the bike |
| `0x0D` | 3 | garage / owned bikes | observed, semantics not proven |
| `0x10` | 4 | cash, unsigned LE | confirmed against 5 saves |
| `0x14` | 20 | player name, NUL-padded ASCII, 19 chars max | confirmed |
| `0x28` | 8 | game state (not name!) — `00 20 00 00 ...` in mid-game saves | preserved, never written |
| `0x30` | 112 | track records / progression flags | not mapped |

Bike ids come from the game's own 15-entry table (read out of
road-sdl2-rash at `0x65c390`). The dropdown lists them the way a player shops -
rat bikes, then sport, then super, weakest first in each class, with a
class header between the groups (the headers are not selectable - picking one
snaps back to the bike you had):

```
rat    04 Perro Pico (125cc)          01 Corsair Swallow (400cc)
       02 Kamikaze ZYX 250 (250cc)    00 Banzai Sport 450 (450cc)
       03 Killer Rat (500cc)
sport  0D Perro Grande (250cc)        0C Kamikaze ZYX 750 (750cc)
       0E Stiletto Aggressore (600cc) 0A Diablo Vampiro (750cc)
       0B DMG M10 (1000cc)
super  06 Corsair Raven N (600cc)     05 Banzai Super Sport (750/1100cc)
       08 Kamikaze ZYX 750N (750cc)   09 Stiletto Assassino N (900cc)
       07 Diablo Vipera N (1000cc)
```

The character is save byte `0x09`, an index+1 into the game's own 8-entry
table (`0x657040`): 1 Axle, 2 Bose Jefferson, 3 Cydney Bass, 4 Milwaukee Jon,
5 Pearl McKurdy, 6 Rhonda the Rash, 7 Slim Jim, 8 Teflon Mike — proven by eight
fresh careers the game wrote, all with valid checksums
(`python3 tests/verify_characters.py`).

**Level is save byte `0x0A`, zero based** (0 = level 1, 4 = level 5): eight
fresh careers read 0, the level-3 career reads 2, and racing never moves it.
**`0x0B` is a per-race "finished" bitmask for the current level** - bit 0 The City, 1 The
Peninsula, 2 Sierra Nevada, 3 Napa Valley, 4 Pacific Highway - and **the game
clears it when it promotes you**. Proven end to end by a save-per-race run from
a fresh career to level 2 (`fixtures/progression/`): the mask filled one bit at
a time, then went `0b01111` -> `0` in the same save where `0x0A` went 0 -> 1.
`0x0D` is the race slot. The app clears the mask when you change the level, the
same way the game does. The five boxes next to the bike show which races count
as done - the bit means *finished*, not *won* (a third place sets it too). They
are clickable and **the game honours them** - an edited mask shows up in the
garage as that set of races qualified (confirmed in game). Note that all five
bits set means the level is complete, so the game clears the mask when it
handles the level end.

Race *records* (times and per-track data in `0x30`-`0x9F`) are **not** mapped yet — see
`docs/MAPPING.md` for what is proven, what is suspected, and the captures that
would settle it (`python tools/savelab.py -r folder`).

**The checksum.** Lifted from the ported original code in
`speedydevil007/road-sdl2-rash` (`linux/roadrash-port`, not stripped):
the writer at `career_save_42f000` (loop at `0x141f449`) and the validator at
`career_load_42f110` (loop at `0x141fbb3`, `cmp 0xCAFEDEAD` at `0x141fb65`,
checksum compare at `0x141fc1d`) run the same routine over bytes `0x04..0x9F`,
two bytes at a time with `n` starting at 156 and stepping down by 2:

```
sum  = (sum  + a + b)        mod 2^32
diff = (diff - a + b)        mod 2^32
w    = (w + n*a + (n-1)*b)   mod 2^32

checksum = ((diff << 16) | (sum & 0xFFFF)) xor w
```

Proof — four saves produced by the real game, algorithm vs. stored value:

```
banzai.RRS       stored 0x0063223A  computed 0x0063223A   PASS
killer rat.RRS   stored 0x004652BD  computed 0x004652BD   PASS
Road Rash.RRS    stored 0xFFB99DDD  computed 0xFFB99DDD   PASS
stiletto.RRS     stored 0x001649A7  computed 0x001649A7   PASS
newgame1.RRS     stored 0x021A41A3  computed 0x0322665D   stale (hand-edited)
```

`newgame1.RRS` was the file the game rejected: cash had been forced to
`$50,000` without recomputing `0x00`. That is exactly the failure this tool
fixes.

Run the proof yourself:

```
python rrs.py
```

## How the Windows app was verified

Everything below was run, not assumed (`wine64` 9.0 on Xvfb, mingw-w64 13), on
the four save files in `fixtures/` taken straight from the game:

```
checksum against real game saves
  banzai.RRS       0x0063223A matches
  killer rat.RRS   0x004652BD matches
  stiletto.RRS     0x001649A7 matches
  newgame1.RRS     stale: stored 0x021A41A3, bytes say 0x0322665D

saving an untouched file does not change a single byte   (GUI, real clicks)
  banzai.RRS       identical
  killer rat.RRS   identical
  stiletto.RRS     identical
  newgame1.RRS     only 0x00-0x03 change (checksum repair)
  .bak             byte-identical to the original in every case

name edit
  "SmoothMarx" -> "Vercetti": only 0x14-0x1D and the checksum change,
  0x28-0x2F stays 00 20 00 00 00 00 00 00

bogus 160-byte file   rejected: "This is not a Road Rash save (header 0xAAAAAAAA)."
```

`python tests/verify_real_saves.py` re-runs the file-level checks.

### The 0x28 trap

The name field is 20 bytes (`0x14..0x27`), not 28. A first version wrote 28
bytes and zeroed `0x29`, which the game uses (`0x20` in every mid-game save,
`0x00` in a fresh one). The real binaries caught it: saving a loaded file
changed 3-5 bytes nobody asked for. Any tool that writes a save must be tested
by loading a real file and saving it untouched - the result has to be
byte-identical.

`dist/RoadRashSaveEditor.exe` — 316 KB, PE32+ x86-64, sha256
`f229da891938100298d05e38777f08cec0afb6ddbf4694d8c4ed893d43a125ce`.
Screenshots in `docs/`.

## Building the Windows .exe

```
win32/build.sh
```

Cross-compiles from Linux with mingw-w64, or run it inside MSYS2 on Windows.
No PyInstaller, no Python on the target machine. If you'd rather package the
Python editor instead, that one has to be built on Windows:

```
pip install pyinstaller
pyinstaller --onefile --windowed --name RoadRashSaveEditor rrs_editor.pyw
```

## Notes

- The tool never touches `0x30..0x9F` (track records). It edits name, cash and
  the active bike byte, then rewrites the checksum.
- Keep the original file. The Python editor writes `save.RRS.bak` once, the
  first time it saves over a file. The HTML version cannot overwrite in place —
  a browser only downloads.
- Road Rash is EA's property; this is a personal save-format utility, not a
  redistribution of game data.

## Weapon (experimental)

There is a **Weapon** dropdown that writes byte `0x4D`, offering **None** and
**Chain** - the only weapon seen so far. It is a test, not a proven field: that byte was 2 in the one save that finished a race holding a
club and 0 everywhere else, but it also sits inside a 16-bit value that looks
like a race time in other saves. Change it, load the save, and see what the
game does.

## New save builder and soundtrack

**New Save** (banner, bottom right) writes a fresh career from the form:
character, level, bike, name, cash and the five race boxes. Anything left alone
comes from an embedded base template - a real fresh career the game itself
wrote - so the file is always a complete, checksum-valid 160-byte save. With
nothing open, `Save` does the same thing and asks where to put the file.

**Soundtrack**: four tracks are compiled into the exe and played shuffled on
start, with mute and next-track buttons at the top right of the banner. MCI can
only open a file, so the tracks are unpacked to `%TEMP%\D0n8-RoadRash-Editor\`
on first run (once; rewritten only when the size changes). Drop your own MP3s in
a `songs\` folder next to the exe and they replace the built-in playlist.

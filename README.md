# Road Rash .RRS save editor

Edits PC Road Rash save files (Road Rash 95 / the Steam 30th Anniversary
release) without the game rejecting them as *"a bogus Road Rash Save file."*

Three parts, no external dependencies:

| File | What it is |
|---|---|
| `rrs.py` | the format: parse, checksum, edit, write. Also a self-test. |
| `rrs_editor.pyw` | Windows GUI (tkinter, bundled with python.org builds). Saves in place, keeps a `.bak`. |
| `rrs_editor.html` | zero-install version: drag a save in, edit, download the fixed file. Runs in any browser. |

## Try it in ten seconds

Double-click `rrs_editor.html` (or drag it into a browser), drop a `.RRS` on
it, change the cash, press **Download fixed .RRS**. The file you get back has a
correct checksum, so the game accepts it.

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
| `0x08` | 4 | level / progression bytes | observed in saves, semantics not proven |
| `0x0C` | 1 | active bike id | confirmed: changes with the bike |
| `0x0D` | 3 | garage / owned bikes | observed, semantics not proven |
| `0x10` | 4 | cash, unsigned LE | confirmed against 5 saves |
| `0x14` | 28 | player name, NUL-padded ASCII | confirmed |
| `0x30` | 112 | track records / progression flags | not mapped |

Bike ids seen in real saves: `00` Banzai, `03` Killer Rat, `0D` Perro Grande,
`0E` Stiletto. Other ids are not labelled because they were never proven.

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

## Building a single .exe (Windows)

PyInstaller cannot cross-compile, so this must run on a Windows machine with
Python 3 installed:

```
pip install pyinstaller
pyinstaller --onefile --windowed --name RoadRashSaveEditor rrs_editor.pyw
```

The executable lands in `dist\RoadRashSaveEditor.exe`. Or just use
`rrs_editor.html`, which needs nothing installed at all.

## Notes

- The tool never touches `0x30..0x9F` (track records). It edits name, cash and
  the active bike byte, then rewrites the checksum.
- Keep the original file. The Python editor writes `save.RRS.bak` once, the
  first time it saves over a file. The HTML version cannot overwrite in place —
  a browser only downloads.
- Road Rash is EA's property; this is a personal save-format utility, not a
  redistribution of game data.

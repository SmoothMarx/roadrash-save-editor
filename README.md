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
| [`Releases`](../../releases) | **the Windows app**: one native Win32 exe, no Python, no .NET, no installer. |
| `win32/` | C source of that app (`main.c`, `rrs_core.h`, banner, icon, `build.sh`, `selftest.c`). |
| `rrs.py` | the format as a Python module: parse, checksum, edit, write. Also a self-test. |
| `rrs_editor.py` | the same editor in Python/tkinter (if you'd rather run source). Saves in place, keeps a `.bak`. |
| `rrs_editor.html` | zero-install version: drag a save in, edit, download the fixed file. Runs in any browser. |

## The Windows app

Open a game save (button, drag-and-drop, or double-click/"open with"), change
character, level, name, cash, bike, the races qualified and the weapon byte,
press Save. The checksum is recomputed on every save and the status line says in
colour whether the file will load.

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
python rrs_editor.py "C:\path\to\save.RRS"
```

or double-click `run_editor.bat`.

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

**Soundtrack**: optional and not in the released exe - any MP3s in `win32/music/`
at build time are compiled in and played shuffled, with mute and next-track
buttons at the top right of the banner. You can also drop MP3s into a `songs\`
folder next to the exe. No tracks, no buttons.

# Road Rash Game Save Editor

Commemorating the 30th Anniversary of Road Rash, I wanted to return to the time of cheat codes and editors!
Edit PC Road Rash save files (Road Rash 95 / the Steam 30th Anniversary
release) to your biker heart's content.

Edit name, cash, bike, character, level and the races you have qualified, or
build a brand new career from scratch!

![The Windows app](docs/windows-app.png)

**Download:** grab `RoadRashSaveEditor-win64.zip` from
[Releases](../../releases) - one exe, no installer, no .NET, no Python.

## The Windows app

Open a game save (button, drag-and-drop, or double-click/"open with"), change
character, level, name, cash, bike, the races qualified and the weapon byte,
press Save. The checksum is recomputed on every save and the status line says in
colour whether the file will load.

Two ways to save:

- **"Backup current Gamesave"** (checkbox next to Revert) — nothing is
  overwritten: the edited save is written beside it as `<name> boosted.RRS`.

- **New Save** (banner, bottom right) writes a fresh career from the form:
character, level, bike, name, cash and the five race boxes. Anything left alone
comes from an embedded base template - a real fresh career the game itself
wrote - so the file is always a complete, checksum-valid 160-byte save. With
nothing open, `Save` does the same thing and asks where to put the file.

## Weapon (experimental)

There is a **Weapon** dropdown that writes byte `0x4D`, offering **None** and
**Chain** - the only weapon seen so far. It is a test, not a proven field: that byte was 2 in the one save that finished a race holding a
club and 0 everywhere else, but it also sits inside a 16-bit value that looks
like a race time in other saves. Change it, load the save, and see what the
game does.




ROAD RASH GAME SAVE EDITOR - Windows
====================================

A small native Windows program (no install, no Python, no .NET) that edits PC
Road Rash .RRS save files and fixes the checksum so the game loads them.

WHY IT EXISTS
-------------
Road Rash keeps a 32-bit checksum in the first 4 bytes of the save. Change the
cash or the bike by hand and the game answers "it was a bogus file". This tool
recalculates that checksum every time it saves, so the file is accepted.

HOW TO USE IT
-------------
1. Run RoadRashSaveEditor.exe.
2. Click "Open Game Save", or drag a save file onto the window, or start the
   program with a file:  RoadRashSaveEditor.exe "C:\path\to\save.RRS"
3. Edit the player name, the cash, or the bike.
4. Click Save.

Saving
  checkbox off   the save is updated in place, and the untouched original is
                 copied to <name>.RRS.bak the first time.
  checkbox on    ("Backup current Gamesave") nothing is overwritten: the edited
                 save is written next to it as "<name> boosted.RRS".

The status line at the bottom always tells you the truth:
  green  checksum verified, the game will load this file
  amber  stale checksum or unsaved changes - Save fixes it

WHAT IT EDITS
-------------
  name   bytes 0x14-0x27 (19 characters, ASCII, NUL padded)
  cash   bytes 0x10-0x13 (unsigned 32-bit, max 4,294,967,295)
  bike   byte  0x0C  (index into the game's 15-bike table: 00 Banzai Sport 450,
                      01 Corsair Swallow, 02 Kamikaze ZYX 250, 03 Killer Rat,
                      04 Perro Pico, 05 Banzai Super Sport, 06 Corsair Raven N,
                      07 Diablo Vipera N, 08 Kamikaze ZYX 750N,
                      09 Stiletto Assassino N, 0A Diablo Vampiro, 0B DMG M10,
                      0C Kamikaze ZYX 750, 0D Perro Grande, 0E Stiletto Aggressore)
  cksum  bytes 0x00-0x03, always recalculated
Everything else is left exactly as it was.

WHERE THE SAVES ARE
-------------------
Next to the game program for the 1996 / Steam 30th Anniversary release
(RoadRash95.exe folder, or Documents depending on the release), and in
port\userdata\saves when you play the road-sdl2-rash port.

WINDOWS SMARTSCREEN
-------------------
The .exe is not code-signed, so Windows may show "Windows protected your PC"
the first time. Click "More info" then "Run anyway". The program has no
network access and writes nothing except the save file and its copies.

VERIFIED
--------
The checksum code in this .exe was checked against four saves written by the
game itself (0x0063223A, 0x004652BD, 0xFFB99DDD, 0x001649A7 - all exact), and
the writer was checked by loading each real save and saving it untouched: the
result is byte-identical. Saves edited with this tool carry a matching
checksum.

Road Rash is a trademark of Electronic Arts. Personal save utility; no game
data is included or redistributed.

NEW GAME SAVE
  New Save builds a fresh career from the boxes: character, level, bike,
  name, cash, the race boxes and the weapon byte. Ticked races show up in the
  game as qualified - that was tested in game. All five ticked means the level
  is complete, so the game clears them when it ends the level. Anything you do not set comes from a base
  template (a real fresh career), so the file is always complete and valid.
  Save with nothing open does the same thing.

SOUNDTRACK
  Four tracks are built into the exe - it plays them shuffled on start, no
  extra files needed. The two buttons at the top right of the banner are
  mute/unmute and next track. If you put MP3s in a "songs" folder next to the
  exe they take over the playlist, so you can swap the soundtrack yourself.

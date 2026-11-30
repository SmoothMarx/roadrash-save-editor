ROAD RASH SAVE EDITOR - Windows
================================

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
2. Click "Open .RRS", or drag a save file onto the window.
3. Edit the player name, the cash, or the bike.
4. Click Save. A copy of the original is written as <name>.RRS.bak the first
   time, so you can always go back.

The status line at the bottom always tells you the truth:
  green  checksum verified, the game will load this file
  amber  stale checksum or unsaved changes - Save fixes it

You can also double-click an .RRS file and choose this program once, or start
it from a command line:
  RoadRashSaveEditor.exe "C:\path\to\save.RRS"

WHAT IT TOUCHES
---------------
  name   bytes 0x14-0x2F (27 characters, ASCII)
  cash   bytes 0x10-0x13 (unsigned 32-bit, max 4,294,967,295)
  bike   byte  0x0C  (only 00 Banzai, 03 Killer Rat, 0D Perro Grande and
                      0E Stiletto are named, because only those were proven
                      from saves the game itself wrote)
  cksum  bytes 0x00-0x03, always recalculated
  other  bytes 0x04-0x0F are read-only, bytes 0x30-0x9F are never touched

WHERE THE SAVES ARE
-------------------
Next to the game program for the 1996 / Steam 30th Anniversary release
(RoadRash95.exe folder, or Documents depending on the release), and in
port\userdata\saves when you play the road-sdl2-rash port.

WINDOWS SMARTSCREEN
-------------------
The .exe is not code-signed, so Windows may show "Windows protected your PC"
the first time. Click "More info" then "Run anyway". The program has no
network access and writes nothing except the save file and its .bak.

VERIFIED
--------
The checksum code in this .exe was checked against four saves written by the
game itself (0x0063223A, 0x004652BD, 0xFFB99DDD, 0x001649A7 - all exact) and
against the hand-edited save the game rejected. Saves edited with this tool
carry a matching checksum.

Road Rash is a trademark of Electronic Arts. Personal save utility; no game
data is included or redistributed.

# Field map: what is proven, what is suspected, what is next

Ground truth is a save file the game wrote. Anything marked *proven* has at
least one such file behind it; everything else is a hypothesis with an
experiment attached.

## Proven

| Offset | Size | Field | Evidence |
|---|---|---|---|
| `0x00` | 4 | checksum | recomputes exactly for 3 real saves; the game rejects mismatches |
| `0x04` | 4 | magic `0xCAFEDEAD` | the game's own load check |
| `0x09` | 1 | character, index+1 into an 8-entry table | eight fresh careers (Axle .. Teflon Mike) read 01..08 in the game's own order |
| `0x0C` | 1 | bike id, index into a 15-bike table | 0x00, 0x03, 0x0D, 0x0E match the bikes in four real saves |
| `0x10` | 4 | cash, unsigned LE | 5 saves, all consistent |
| `0x14` | 20 | player name, NUL-padded ASCII | every save, and writing it back is byte-identical |
| `0x28` | 8 | game state (not name) | `00 20 00 00 00 00 00 00` in mid-game saves; zeroing it broke them |

The 15-bike table was read out of `road-sdl2-rash` at file offset `0x65c390`
(16-byte records: key string, 0, display name, 0):

Raw table order (the ids the save stores), three per level:

```
00 Banzai Sport 450      05 Banzai Super Sport    0A Diablo Vampiro
01 Corsair Swallow       06 Corsair Raven N        0B DMG M10
02 Kamikaze ZYX 250      07 Diablo Vipera N        0C Kamikaze ZYX 750
03 Killer Rat            08 Kamikaze ZYX 750N      0D Perro Grande
04 Perro Pico            09 Stiletto Assassino N   0E Stiletto Aggressore
```

Power order used in the app (rat -> sport -> super, weakest first):
04 Perro Pico (125cc), 02 Kamikaze ZYX 250 (250cc), 01 Corsair Swallow
(400cc), 00 Banzai Sport 450 (450cc), 03 Killer Rat (500cc), 0D Perro Grande
(250cc), 0E Stiletto Aggressore (600cc), 0C Kamikaze ZYX 750 (750cc),
0A Diablo Vampiro (750cc), 0B DMG M10 (1000cc), 06 Corsair Raven N (600cc),
08 Kamikaze ZYX 750N (750cc), 05 Banzai Super Sport (750/1100cc),
09 Stiletto Assassino N (900cc), 07 Diablo Vipera N (1000cc).

## Suspected, needs one capture to prove

## The character set

Eight fresh careers, one per character, all with valid checksums:

```
Axle 1 $200 Corsair Swallow      Pearl McKurdy 5 $750  Perro Pico
Bose Jefferson 2 $500 Kamikaze ZYX 250   Rhonda the Rash 6 $800  Corsair Swallow
Cydney Bass 3 $1000 Kamikaze ZYX 250     Slim Jim 7 $600  Perro Pico
Milwaukee Jon 4 $400 Corsair Swallow     Teflon Mike 8 $500  Corsair Swallow
```

The ids and the order match the game's own string table at `0x657040`, so the
field is proven from both sides: what the game writes, and what it displays.

The three mid-game saves are all the same career and differ only in bike and
cash, so they say nothing about progression. `newgame1.RRS` is hand-edited
(cash forced to 50,000, whole 0x30 block differs), so it cannot be used as a
"new career" reference.

| Offset | Seen as | Hypothesis |
|---|---|---|
| `0x08` | 0 in every real save, 4 only in the hand-edited newgame1 | unknown, preserved untouched |
| `0x09` | **solved** - character (see above) | — |
| `0x0A` | 2 in mid-game | times busted, or level tier |
| `0x0B` | 3 in mid-game | level (1-based) |
| `0x0D`-`0x0F` | `02 02 01` in mid-game | owned bikes / garage, or per-level progress |
| `0x29` | `20` in mid-game | a game-state byte (bitfield) |
| `0x30`-`0x9F` | 28 dwords | per-track records: best times, wins, qualification flags |

## Captures that settle it

Each file is 160 bytes. Name them like the state, and drop a `.txt` next to
each with one line describing it (the lab tool reads it):

```
L1-start.RRS + L1-start.txt    "level 1, new career, 0 races"
L1-r1.RRS    + L1-r1.txt       "level 1, 1 race won, nothing bought"
L1-r2.RRS    + L1-r2.txt       "level 1, 2 races won, nothing bought"
L1-end.RRS   + L1-end.txt      "level 1, all races qualified"
L2-start.RRS + L2-start.txt    "level 2, first save after promotion"
L3-start.RRS + L3-start.txt    "level 3"
L5-start.RRS + L5-start.txt    "level 5"   (if you can get there)
```

Rules that make the diff readable: do not buy, sell or change the name between
the race captures, and save in the same slot each time.

Then:

```
python tools/savelab.py -r that/folder
```

The tool prints every byte that differs across the files, with the value in
each one, and flags the small-increment bytes (level, races, busts) for you.
`L1-r1` minus `L1-start` is the races-won field; `L2-start` minus `L1-end` is
the level field.

## What else is worth mapping after that

- **Races won / races remaining in the level** - the main progression control.
- **Level** - with it, a "jump to level N" feature is possible.
- **Track records (`0x30`-`0x9F`)** - captures before/after a single race will
  show which dwords move; that is best-times and per-track qualification, which
  means "unlock every track" becomes possible.
- **Owned bikes** - if the garage is in the save, a "give me all 15 bikes"
  button is a small step from the bike id field.
- **Busted / crash counters** - cosmetic, but easy once the method is set.
- **Character** - Axle, Teflon Mike, etc., if that lives in `0x08`.

### Evidence from the busted save (same career, later)

`fixtures/busted-level3.RRS` is the same career as `stiletto.RRS` after a lot
more racing (cash 2,685 -> 194,800, bike changed to Diablo Vipera N). Against
`stiletto.RRS`:

| Offset | stiletto | busted | what it means |
|---|---|---|---|
| `0x0A`, `0x0B` | 2, 3 | 2, 3 | **unchanged through many races** - per-level fields, not win counters |
| `0x0D` | 2 | 5 | advanced by racing - races completed in the level is the best fit |
| `0x0E` | 2 | 0 | moved the other way, still unexplained |
| `0x30`-`0x9F` | - | - | 20 of 28 dwords changed: per-race results/times, not a single flag |

A bust is a transient jail screen, so this save cannot prove a "busted" byte
exists - that needs a save from the same minute before and after a bust.

### What the game's own save routine says (career_save at 0x141ef80)

It copies the career state word for word, which pins the layout:

| save offset | game variable | note |
|---|---|---|
| `0x08` | `0x4b8a10` (dword) | character byte is `0x09` inside it |
| `0x0C` | `0x4b8a14` (dword) | bike id plus three state bytes, one word |
| `0x10` | `0x4b8a18` (dword) | cash - the game does `add prize, 0x4b8a18` on a win and `sub cost` on a purchase |
| `0x14` | `0x4b8a1c` | player name |
| `0x28`- | bike gear/tuning blocks copied per bike model | not user data |

Byte `0x0D` (= `0x4b8a15`) is **written when a race begins**
(`race_begin_4160c0`: `mov %dl,0x4b8a15`) and **zeroed when the race exits**
(`race_exit_416120`). That makes it the selected race slot (1..5) rather than a
stat, which is why it read 2 in the early saves and 5 in the busted one — the
player had race 5 selected, not five races won.

So neither `0x0B` nor `0x0D` is a win counter. The level is `0x0A` (2 in a
level-3 career, 0 in a fresh one = zero-based level index) with `0x0B` as the
per-level companion - still waiting on one save from a career started at
another level to say which is which.

## Level and race progress - solved

Two saves from the same career (Cydney Bass, level 1) one race apart -
`fixtures/characters/Cydney Bass.RRS` and `fixtures/cydney-race4-won.RRS`,
the second taken right after winning Napa Valley - differ in only five
meaningful bytes:

| offset | before | after | field |
|---|---|---|---|
| `0x0A` | 0 | 0 | level, unchanged (still level 1) |
| `0x0B` | `0b0000` | `0b1000` | races completed this level, **bit i = race i+1** |
| `0x0C` | 2 | 7 | bike (edited in the tool before the race) |
| `0x0D` | 1 | 4 | race slot - the race just run |
| `0x10` | 1,000 | 2,000 | cash, +1,000 prize |

**Everything lines up with the game's own track table** at `0x656f40`, which
lists level 1's five races in order: 1 The City, 2 Sierra Nevada, 3 The
Peninsula, **4 Napa Valley**, 5 Pacific Highway. Bit 3 set, slot 4 - Napa is
race four. Three independent sources agree.

So:

- **Level = `0x0A`, zero based** (0 = level 1 ... 4 = level 5). Eight fresh
  careers read 0; the career Pedro calls level 3 reads 2; racing never moves it,
  only promotion does.
- **`0x0B` = bitmask of races completed in the current level.**
- **`0x0D` = race slot 1..5** (written at race start, zeroed at race exit).

Not yet proven: whether a bit means "finished the race" or "won the race" - a
2nd or 3rd place finish would settle that.

### Confirmed on the second race (City + Napa)

`fixed: fixtures/cydney-race4-won.RRS` (Napa only) vs the next save (Napa + The
City): `0x0B` went `0b1000` (8) -> `0b1001` (9). Bit 0 is The City, bit 3 is
Napa Valley, and the game's own level-1 track table puts them at positions 1
and 4. Two wins, two bits, on the right positions. `0x0D` went 4 -> 1, the
race just run. Level stayed 0 and cash rose by another 1,000.

Also visible in the same week of saves (not yet proven, recorded here so it is
not lost):

- `0x3C` (16-bit) changed every race: 1 -> 3,224 -> 2,600. Last race time in
  hundredths of a second fits, a per-track record does not (it gets
  overwritten).
- `0x34`/`0x38` moved only on the Napa win (0 -> 36 / 35) and stayed 0 after
  The City: something per race that the City run did not update.
- `0x9C` moved once, between the fresh save and the first win - that same step
  also carried the bike edit (Kamikaze ZYX 250 -> Diablo Vipera N), so it is
  most likely bike derived, not race data.

## Promotion - solved

`fixtures/progression/` is the whole run from a fresh Cydney Bass career to
level 2, one save per race:

| save | `0x0A` level | `0x0B` races | slot `0x0D` | cash |
|---|---|---|---|---|
| fresh career | 0 | `0b00000` | 1 | 1,000 |
| + Napa Valley | 0 | `0b01000` | 4 | 2,000 |
| + The City | 0 | `0b01001` | 1 | 3,000 |
| + The Peninsula | 0 | `0b01011` | 2 | 4,000 |
| + Sierra Nevada | 0 | `0b01111` | 3 | 5,000 |
| **promoted** | **1** | **`0b00000`** | 5 | 6,000 |

That settles all three fields at once:

- **Level `0x0A` is zero based and only moves on promotion** - 0 here, 1 for
  level 2, 2 in the level-3 career. Straight line, three careers.
- **`0x0B` is a per-race bitmask and it is cleared when you are promoted**
  (`0b01111` -> `0` in the same step).
- Bit order, proven by name: bit 0 The City, bit 1 The Peninsula, bit 2 Sierra
  Nevada, bit 3 Napa Valley; bit 4 is Pacific Highway by elimination (the win
  that promoted him set it, and promotion reset the mask before it could be
  read).

The app follows the same rule: changing the level clears the race mask, so you
cannot leave level 4 marked with level 1's races.

The app exposes the mask as five clickable boxes ("Races done this level"), so
you can mark any combination of races without playing them. Toggling one and
saving changes `0x0B` and the checksum and nothing else - verified both ways
(`0b01111` -> `0b11111` on, `0b11111` -> `0b11110` off).

### The bit means "finished", not "won" - corrected

`fixtures/slimjim-3rd.RRS` is the same career as `fixtures/slimjim-club.RRS`
one race later, and Pedro finished **third**. `0x0B` still went `0` -> `0b1000`:
the bit tracks a race *completed*, not a race won. Any earlier wording that
called these "wins" was wrong; the app now says "Races done this level".

The same save puts `0x0E` at 2 where the base save has 0:

- every winning save from the Cydney run has `0x0E` = 0
- the level-3 career and this third place both have `0x0E` = 2
- third place -> 2

That fits **`0x0E` = finishing position - 1** (0 = first). Not proven: needs a
2nd or 4th place save to pin it.

### Weapons are not in the save

`fixtures/slimjim-club.RRS` was saved with a club in hand and differs from the
fresh Slim Jim career in only the level, bike, cash and checksum - all of which
came from the edit, not the game. No byte tracks the weapon. Weapons are race
session state, not career state, so a 160-byte career save has nowhere to keep
them.

## The race mask is editable - confirmed in game

Pedro loaded an edited save and the game showed the ticked races as
**qualified**. So `0x0B` is not a readout: what the editor writes is what the
game honours. The reset seen in `newbuilder-after-race-club` was the
**level-complete handler** (all five bits set = level finished, so the mask
clears - the same thing that happens at promotion), not the game rebuilding the
mask from its own data. My earlier "readout, not a switch" note was wrong and
is retired here.

The label in the app is "Races qualified this level - click to toggle".

`fixtures/newbuilder-before-race.RRS` was written by the New Save builder with
**all five boxes ticked** (`0x0B` = `0b11111`) at level 5. After one race
(Napa Valley, bit 3) it came back as `0b01000` (see `newbuilder-after-race-club`).

Two readings, and the data does not yet separate them:

1. **The game rebuilds the mask** from its own per-race data, so hand-set bits
   do not survive a race.
2. **The game saw a complete level and reset it.** All five bits set means the
   level is finished; the level-complete handler clears the mask (exactly what
   we saw at the Cydney promotion) and, at level 5, has nowhere to promote to -
   which is why `0x0A` stayed 4.

Pedro's reading is (2), and it fits the promotion evidence better than (1) did.
Decisive test: build a save at level **2** with four boxes ticked, load it and
look at the race map in the garage - if the game shows those four races as done,
the mask is real and editable.

## 0x4D is a "carrying a weapon" switch, not a weapon id

Tested in game: with `0x4D` set to 1, 2, 3, 4 or 5 the rider always starts the
race holding **the same weapon** (a chain, on Bose Jefferson). So the byte is
on/off - 0 = empty-handed, anything else = armed - and the type comes from
somewhere the save does not store.

The runtime weapon slots are per-rider race state, not save state:
`0x13504f6` and friends index `0x4c7f70 + slot*4`, four dwords for four riders,
cleared at the start of every race. Nothing in `career_save` copies them.

**Retracted theory**: "the weapon is the rider's, so the type comes from the
character". Pedro shoots that down - weapons are pickups, and any rider can end
a race holding anything. So the type is chosen at runtime, and if it survives a
save at all it has to live in a byte we have not identified.

What is still true: `0x4D` non-zero puts a weapon in your hands at the start of
the next race, and the value's size does not pick which one.

Next experiment (needs two saves, same career): finish one race holding a
**club**, save, then finish another holding a **chain**, save. Diff the pair -
whichever byte moves is the weapon type, and `0x4D` is just the flag that says
you are holding something.

## The club did not leave a mark

Two saves from the same freshly built career, one race apart, the second with a
club in hand at the finish. Every differing byte is explained by the race
itself (mask, slot, prize, record block). `0x4D` went 0 -> 2 and is the only
byte that could be a weapon id, but a race that finished *without* a weapon
would be needed to prove it - this pair cannot separate the two.

### The Slim Jim "club" save carries no weapon at all

`fixtures/slimjim-club.RRS` is the save Pedro describes as "Slim Jim boosted has
a weapon: a club". Byte for byte it differs from the fresh Slim Jim career in
**only** level, bike, cash and checksum - and `0x4D` is 0. Its whole
`0x30`-`0x9F` block is identical to the fresh career's, i.e. it was written
before any race. Whatever the club was, the file never saw it.

That also weakens the "0x4D non-zero = armed" reading: both saves where Pedro
saw a weapon were at **level 5**. The weapon may come from the level or from
the race start, not from the byte he edited. The clean test is the same edit at
level 1.

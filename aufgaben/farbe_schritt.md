## Task: colour display, less bookkeeping per step

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU, 256-byte instruction and data caches). The game picture is drawn in black and white into memory (640x400, one bit per point, 40x25 tiles of 16x16 points).
`plattform/farbe_anzeige.c` puts it on the colour screen tile by tile (4 planes on the TT, 8 planes on the Falcon with 256 colours). It is correct and already uses 32-bit tricks for drawing.
When the hero walks, all 529 tiles of the playing field change, and every one goes through `FarbeZeichnen` → `KachelGleich` → `KachelNeu` → `MerkSuchen` → drawing.
Your task: make this **step** faster, for 8 and for 4 planes. **What it draws must stay exactly the same, byte for byte, and the same tiles must be drawn and left alone** (the check compares with a reference version, `tests/farbe_ref.inc`).
File: `plattform/farbe_anzeige.c`. Keep its public functions and behaviour; everything inside may change (data layout of `Kopie`, `Merk`, `Eintrag` and friends included).

### Where the time goes (measured, TT in the emulator, `schritt8` = 90 ms)
- about 9.5 ms: the test itself writes 529 new black-and-white tiles before each step (part of the measurement, you cannot change it);
- about 21 ms: drawing the colour tiles (`PlanarZeichnen8`, `MischZeichnen`, `Zweifarbig8`);
- **about 60 ms: the bookkeeping**, about 110 µs per tile: `KachelGleich` (16 reads with a stride of `zeile` against `Kopie`), building the key in `KachelNeu` (16 words read from the picture, summed, stored in `k[]`, and written back into `Kopie` with a stride of 80 bytes), `MerkSuchen` (hash index, compare 8 longs, `Merk` is a 64 KB table), `Eintrag`/`EintragDa`/`Boden`/`GrundFeld`/`Art` updates.
So the drawing is not the problem; the work around it is. Find out what is expensive on a 68030 with small caches and reduce it.

Ideas, none of them checked, pick what convinces you:
- read each black-and-white tile only once per step (today a changed tile is read by `KachelGleich` and again in `KachelNeu`);
- give `Kopie` a layout per tile (16 words in a row) instead of the picture layout, so copying and comparing go over consecutive memory;
- a cheaper index or key for `Merk` (a worse key only costs one more compare);
- fewer separate arrays per tile (one small struct per tile instead of six arrays touched one after another);
- in a step most new tiles show what a neighbour showed before: maybe the known entry can be taken over instead of looking it up again (careful: the result must be the same as `MerkSuchen` would give).
Measured, not a good idea: comparing two neighbouring tiles at once (one 32-bit value covers tile tx and tx+1): it made "nothing changed" slower. A table "picture number → entry" passed in from `welt.c` was also measured and was slower in the game.

### Speed (TT in the emulator; the 8-plane cases measure the Falcon's work at TT speed)
Now: `alles` 69 ms, `nichts` 7.0 ms, `schritt` 76 ms (4 planes); `alles8` 91 ms, `nichts8` 7.5 ms, `schritt8` 90 ms (8 planes).
Required:
- `schritt8` at most **80 ms** and `schritt` at most **70 ms**;
- `alles8` at most 92 ms, `alles` at most 70 ms, `nichts8` at most 8 ms, `nichts` at most 7.5 ms (must not get slower).
Faster than required is welcome.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer and UndefinedBehaviorSanitizer. Make your own helpers `static`. gcc 4.6 stops inlining small functions that are called from two places: in inner loops use `__attribute__((always_inline))`.
Big-endian (Atari) and little-endian (PC) must give the same screen bytes; keep `BildWort`/`SchirmWort` or equivalent code for the byte order.

### What the check does (`make pruefe A=farbe_schritt`, about 2 minutes)
1. 20000 random cases on the PC (4 and 8 planes, transparent images, grounds that change, windows, inverted tiles, spots on unchanged tiles), your version against the reference on two screens; the first different byte is printed with its tile.
2. On the TT in the emulator: 120 such cases (half of them with 8 planes, here the big-endian code is tested), then the times above.
3. The whole test bench builds for PC and Atari.

Start now: read the file, run `make pruefe A=farbe_schritt` once to see the times, then change one thing at a time and check after each.

## Task: colour display, 32-bit tricks for 8 planes

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). The game picture is drawn in black and white into memory (640x400, one bit per point, 40x25 tiles of 16x16 points).
`plattform/farbe_anzeige.c` puts it on the colour screen tile by tile (4 planes on the TT, 8 planes on the Falcon with 256 colours). It is already fast and correct.
On the Falcon it is still a big part of every step: when the hero walks, all 529 tiles of the playing field change and are converted again.
Your task: make the **8-plane** case faster with 32-bit operations, without changing anything that is drawn.
**What it draws must stay exactly the same, byte for byte, and the same tiles must be drawn and left alone** (the check compares with a reference version, `tests/farbe_ref.inc`).
File: `plattform/farbe_anzeige.c`. Keep its functions and behaviour; everything inside may change.

### Read first
The file is about 380 lines. Important parts: `MerkSuchen` (remembers which colour image belongs to 32 bytes of black and white), `MischZeichnen` (draws a transparent image over its ground), `KachelNeu` (one tile), `FarbeZeichnen` (all tiles).
`SchirmWort(p, w)` writes one word to the screen in the byte order of the Atari (big endian) on both machines. The type `Lang` (uint32_t with `may_alias`) already exists in the file.
A planar row of a colour image is `ebenen` consecutive `uint16_t` (plane 0 first); `maske[j]` is the mask of row j of a transparent image (bit set: the image point, bit clear: the ground).

### What to do
a) **Mix two planes in one 32-bit operation** in `MischZeichnen` (8 planes, and 4 planes too if you like):
   now each of the 8 words of a row is computed as `(oben & m) | (unten & ~m)` with a 16-bit mask m. Read the planar data as 32-bit values (two planes at once), use the mask doubled, `(Lang)m * 0x10001u`, and compute two planes per operation.
   AND, OR and NOT have no carry between the two halves, so this is exact on both byte orders. The same works for the case without ground (`gu[]`: fill a `uint16_t` array and read it as `Lang` too; make it 4-byte aligned).
   Writing: on the Atari (big endian) one `Lang` store writes both words in the right order. On the PC (little endian) the low half of such a value is the first word in memory: write it with `SchirmWort(p, (uint16_t)l)` and the high half with `SchirmWort(p + 2, (uint16_t)(l >> 16))`.
   Use `#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__` for the two variants of the store only; the computing is the same on both.
b) **Compare in `MerkSuchen` with 32-bit values**: the 16 words of the key and of the remembered entry lie consecutively in memory; compare them as 8 `Lang` values instead of 16 words.
Anything else that makes the 8-plane step faster is welcome too, as long as the output stays the same.

### Measured, not a good idea
Comparing two neighbouring tiles at once (one `Lang` covers one row of tile tx and tx+1) was tried: it made the common case "nothing changed" slower (6.8 to 9.5 ms) and helped the step only by 1 ms. Do not spend time on it.

### Speed (TT in the emulator; the 8-plane cases measure the Falcon's work on TT speed)
Now: `alles` 73 ms, `nichts` 6.8 ms, `schritt` 79.5 ms (4 planes); `alles8` 96 ms, `nichts8` 7.3 ms, `schritt8` 95 ms (8 planes).
Required:
- `schritt8` (all 529 tiles of the playing field changed, 8 planes, a third of the images transparent): at most 91 ms.
- `alles8`: at most 93 ms. `nichts8`: at most 8.5 ms.
- 4 planes must not get slower: `alles` at most 76 ms, `nichts` at most 8 ms, `schritt` at most 81 ms.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer and UndefinedBehaviorSanitizer. Make your own helpers `static`.

### What the check does (`make pruefe A=farbe_langwort`, about 2 minutes)
1. 20000 random cases on the PC (4 and 8 planes, transparent images, grounds that change, windows, inverted tiles), your version against the reference on two screens with the same spots; the first different byte is printed with its tile.
2. On the TT in the emulator: 120 such cases (half of them with 8 planes, here the big-endian store is tested), then the times above.

Start now: read the file, run `make pruefe A=farbe_langwort` once to see the times, then do a), check, then b), check.

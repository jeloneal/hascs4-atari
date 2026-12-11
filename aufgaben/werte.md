## Task: draw the values and the equipment of the hero

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). On the Atari we draw into a black-and-white screen of 640x400 points: 40 columns and 25 rows of tiles with 16x16 points, counted from 0.
Text stands in cells of 8x16 points: 80 columns, 25 rows. Tile column tx covers the cell columns 2 * tx and 2 * tx + 1. The playing field and the frame are done (`plattform/welt.c`, `plattform/rahmen.c`, worth a look: same rules, same style).
File: `plattform/werte.c`. At the moment both functions there are empty.

```c
/* Anzeige für den Atari: ein Bild mit 640x400 Punkten, eine Ebene, schwarzweiß. Aufteilung wie in HASCS III (Kacheln zu 16x16 Punkten, 40 Spalten, 25 Zeilen):
   Spielfeld 23x23 Kacheln ab (1,1), Rahmen in Zeile 0 und 24 und in Spalte 0, 24 und 39, rechts davon (25 bis 38) Werte, Symbole und Meldungen.
   Jeder Teil zeichnet nur, was sich geändert hat, direkt in den Bildspeicher. */
#ifndef ANZEIGE_H
#define ANZEIGE_H

/* Wohin gezeichnet wird. Ein gesetztes Bit ist Schwarz, das höchste Bit eines Bytes liegt links. Der Bildspeicher kann breiter oder höher sein als das Bild:
   Die nächste Punktzeile beginnt `zeile` Bytes weiter. `basis` und `zeile` sind gerade. */
typedef struct { unsigned char *basis; unsigned zeile; } AnzeigeZiel;

/* Kacheln von (x1,y1) bis (x2,y2) einschließlich, gezählt wie oben */
typedef struct { unsigned x1, y1, x2, y2; } KachelRechteck;

/* welt.c: das Spielfeld */
void WeltZeichnen(const AnzeigeZiel *z, int alles, const KachelRechteck *frei);
void WeltVergessen(const KachelRechteck *r);

/* rahmen.c: Rahmen, Levelname, Name des Helden und die Symbolleiste */
void RahmenZeichnen(const AnzeigeZiel *z, int alles, const KachelRechteck *frei);
void RahmenVergessen(const KachelRechteck *r);

/* werte.c: Eigenschaften, Punkte und Ausrüstung des Helden (Kacheln 25 bis 38, Zeilen 1 bis 11) */
void WerteZeichnen(const AnzeigeZiel *z, int alles, const KachelRechteck *frei);
void WerteVergessen(const KachelRechteck *r);

/* meldungen.c: das Textfenster (Kacheln 25 bis 38, Zeilen 16 bis 23) */
void MeldungenZeichnen(const AnzeigeZiel *z, int alles, const KachelRechteck *frei);
void MeldungenVergessen(const KachelRechteck *r);

/* anzeige.c: alles zusammen, aufgerufen vor jedem Warten auf eine Eingabe */
void AnzeigeZeigen(void);
void AnzeigeAlles(void);                                /* beim nächsten Mal alles neu zeichnen */
const AnzeigeZiel *AnzeigeBild(void);
int AnzeigeAufSchirm(void);                             /* ab jetzt auf den echten Bildschirm (nur Atari) */
#endif
```

Finished routines paint one tile or one text cell. Use them; the address of cell (zx, zy) is `z->basis + zy * 16 * z->zeile + zx`:
```c
/* Eine Kachel von 16x16 Punkten in den Bildspeicher malen; gemeinsam für alle Teile der Anzeige. Die Schleife stammt aus der Aufgabe welt.
   always_inline, weil gcc 4.6 sonst bei mehreren Aufrufstellen echte Unterprogramme daraus macht.
   p: erstes Byte der Kachel (gerade Adresse), zl: Bytes je Punktzeile, b: 16 Worte in der Bytefolge des Rechners, inv: umgedreht */
#ifndef KACHEL_H
#define KACHEL_H
#include <stdint.h>
#include <arpa/inet.h>

/* Eine Kachel: 16 Punktzeilen, die linke Haelfte jeder Zeile zuerst --
   im Bildspeicher steht das hohe Byte vorn, auf beiden Rechnern. */
static inline void __attribute__((always_inline)) KachelZeichnen(unsigned char *p, unsigned zl, const uint16_t *b, int inv)
{
	unsigned j;

	if (inv)
		for (j = 0; j < 16; j += 4, p += 4 * zl) {
			*(unsigned short *)p = htons((unsigned short)~b[j]);
			*(unsigned short *)(p + zl) = htons((unsigned short)~b[j + 1]);
			*(unsigned short *)(p + 2 * zl) = htons((unsigned short)~b[j + 2]);
			*(unsigned short *)(p + 3 * zl) = htons((unsigned short)~b[j + 3]);
		}
	else
		for (j = 0; j < 16; j += 4, p += 4 * zl) {
			*(unsigned short *)p = htons(b[j]);
			*(unsigned short *)(p + zl) = htons(b[j + 1]);
			*(unsigned short *)(p + 2 * zl) = htons(b[j + 2]);
			*(unsigned short *)(p + 3 * zl) = htons(b[j + 3]);
		}
}

/* Eine Textzelle von 8x16 Punkten. p: ihr erstes Byte (jede Adresse), g: 16 Bytes, zum Beispiel von GlyphFor() (Graphics.h). GlyphFor gibt immer denselben
   Puffer zurück: erst malen, dann das nächste Zeichen holen. Eine Textzelle ist eine halbe Kachel breit. */
static inline void __attribute__((always_inline)) ZelleZeichnen(unsigned char *p, unsigned zl, const unsigned char *g)
{
	unsigned j;
	for (j = 0; j < 16; j += 4, p += 4 * zl) {
		p[0] = g[j]; p[zl] = g[j + 1]; p[2 * zl] = g[j + 2]; p[3 * zl] = g[j + 3];
	}
}
#endif
```

`const unsigned char *GlyphFor(unsigned cp)` (Graphics.h) gives the 16 bytes of a character, `unsigned Utf8Codepoint(const char *s, size_t *len)` (Charset.h) the character at s and its length in bytes, `size_t Utf8Length(const char *s)` the number of characters. All texts are UTF-8: count characters, not bytes.
The engine already has global names such as `Text`, `Print` and `Output`; choose other names for your own functions.

### What to draw
Your part is cell columns 50 to 77 (28 cells), rows 1 to 11. Every cell in it belongs to you; cells without other content show a blank (`GlyphFor(' ')`). Nothing outside may be touched. Columns below are counted inside the part: column 0 is cell column 50.

As long as `AnzeigeTitel` (Anzeige.h) is not 0 there is no hero yet: the whole part is blank.

Most entries are a pair of label and number:
- Label: a text number such as `"#10#"`. `TextNachschlagen(nr, t, sizeof t)` gives the text of the game, then `LabelKuerzen(t, width, k, sizeof k)` shortens it to the width (both Output.h). Write the result from the label column on.
- Number: as with `"%*lu"`, right-aligned in its width (`LongCardToString(n, width, s, sizeof s)` in Output.h). If it has more digits than the width it simply goes on to the right.
- Draw the pairs in the order of the table. Later ones overwrite earlier ones where they overlap, also label over number. Whatever would go beyond column 27 is cut off.

| Row | Label | Label column | Label width | Number | Number column | Number width |
|---|---|---|---|---|---|---|
| 1 | #10# | 0 | 10 | `Spieler.St` | 11 | 2 |
| 1 | #11# | 14 | 10 | `Spieler.Ge` | 25 | 2 |
| 2 | #12# | 0 | 10 | `Spieler.Ko` | 11 | 2 |
| 2 | #13# | 14 | 10 | `Spieler.In` | 25 | 2 |
| 3 | #14# | 0 | 10 | `Spieler.Zt` | 11 | 2 |
| 3 | #15# | 14 | 10 | `Spieler.Ch` (only if `Rules.HasCharisma`, otherwise neither label nor number) | 25 | 2 |
| 5 | #400# | 0 | 2 | `Spieler.EP` | 3 | 6 |
| 5 | #401# | 9 | 5 | `Spieler.Grad` | 14 | 2 |
| 5 | #404# | 17 | 7 | `Spieler.Nahrung` | 25 | 3 |
| 6 | #402# | 0 | 2 | `Spieler.TP` | 3 | 4 |
| 6 | #403# | 7 | 4 | `Spieler.TPMax` | 11 | 3 |
| 6 | #405# | 15 | 7 | `Spieler.Gold` | 23 | 5 |

Rows 4 and 7: the tile `SystemSprite[45]` in all 14 tile columns (25 to 38).

Rows 8 to 11: the equipment, one item per row: `Spieler.rechteHand`, `Spieler.linkeHand`, `Spieler.Ruestung`, `Spieler.Ring`.
- Tile column 25: the symbol `SystemSprite[43]`, `[44]`, `[41]`, `[42]` (in this order of rows), always.
- Only if `KennNummer` of the item is not 0: in tile column 27 its picture `*GetItemSprite(&item)` (Global.h, 16 `uint16_t`), and from column 7 on (cell column 57) its text from `GegenstandText(&item, t, sizeof t)` (Global.h), cut off after column 27.

### The functions
`WerteZeichnen(z, alles, frei)`
- Draws only text cells whose content differs from what this function drew there last, cell by cell. Cells that did not change must not be touched at all: the test puts spots on them and looks whether they are still there. So if the hit points go from 20 to 21, only one cell is drawn.
- `alles` not 0: treat every cell of your part as changed (pictures, font, texts or rules may be different now, or the screen memory is a new one).
- `frei` not NULL: a window covers these tiles (x1, y1 to x2, y2 inclusive, in **tiles**, not cells). Do not draw inside it. These cells stay due and are drawn by a later call in which they are not covered, also if that call has `alles` 0 and nothing else changed.

`WerteVergessen(r)`: something else was drawn over these tiles. They are due again at the next `WerteZeichnen`. The rectangle can contain tiles that are not yours.

`z->zeile` is not always 80. You may keep static data in the file. A simple way: one array with what should stand in each cell, one with what stands there, then draw the differences.

### Speed on the TT (measured in the emulator)
- `alles` 1: at most 30 ms.
- nothing changed: at most 1 ms. Compare the numbers and the four items with copies of the last call and return; do not build the texts first.
- only `Spieler.TP` changed: at most 13 ms. Looking up texts is the slow part.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer.

### What the check does (`make pruefe A=werte`, about 20 seconds)
20000 random cases on the PC against a slow reference; it prints the first wrong byte with the cell, the right content and the data. Then the speed test in the emulator.
Texts (`#10#` and so on) and `Rules` only change together with `alles` 1.

Start now: write a simple complete version of both functions, run `make pruefe A=werte`, then fix what it shows.

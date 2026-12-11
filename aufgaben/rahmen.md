## Task: draw the frame, the two names and the row of symbols

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). On the Atari we draw into a black-and-white screen of 640x400 points: 40 columns and 25 rows of tiles with 16x16 points,
counted from 0. The playing field is done (`plattform/welt.c`, worth a look: same rules, same style). You write the part around it. File: `plattform/rahmen.c`. At the moment both functions there are empty.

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

/* anzeige.c: alles zusammen, aufgerufen vor jedem Warten auf eine Eingabe */
void AnzeigeZeigen(void);
void AnzeigeAlles(void);                                /* beim nächsten Mal alles neu zeichnen */
const AnzeigeZiel *AnzeigeBild(void);
int AnzeigeAufSchirm(void);                             /* ab jetzt auf den echten Bildschirm (nur Atari) */
#endif
```

A finished routine paints one tile. Use it; the address of screen tile (tx, ty) is `z->basis + ty * 16 * z->zeile + tx * 2`:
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
#endif
```

### What to draw
Pictures are `uint16_t[16]` from the banks `SystemSprite[160]` and `GegenSprite[160]` (Graphics.h). Every tile below belongs to your part, all others do not and must not be touched.

1. **Frame**, picture `SystemSprite[9]`: row 0 and row 24 (columns 0 to 39), columns 0, 24 and 39 (all rows), rows 12 and 15 (columns 25 to 38).
2. **Name of the level** (`LevelName`, Global.h) in row 0, columns 1 to 23. Let n be the number of characters, at most 23. The first character stands in column 12 - n / 2 (but not left of column 1), one tile per character. The other tiles of these columns show the frame.
3. **Name of the hero** (`Spieler.Name`) in row 0, columns 25 to 38. n is at most 14, the first character stands in column 32 - n / 2 (but not left of column 25). As long as `AnzeigeTitel` (Anzeige.h) is not 0 there is no hero yet: then only the frame is shown there.
4. **Seven symbols** of 2x2 tiles in rows 13 and 14. Symbol i (0 to 6) starts at column 25 + 2 * i: top left `GegenSprite[128 + 4 * i]`, top right `[129 + 4 * i]`, bottom left `[130 + 4 * i]`, bottom right `[131 + 4 * i]`.

If a name is too long, the first characters are shown and the rest is cut off.

The names are UTF-8. `unsigned Utf8Codepoint(const char *s, size_t *len)` (Charset.h) gives the character at s and its length in bytes, `size_t Utf8Length(const char *s)` counts characters. The picture of a character is `SystemSprite[n]` with n as in the engine:
```c
	} else if (TextMode == 1) {
		/* Der Grossschrift-Satz bildet die Umlaute von Hand auf drei
		   Sprites ab; frueher stand hier das Atari-Byte, jetzt der
		   Codepoint. */
		if (cp < 0x80) cp = (unsigned)CAP((char)cp);
		if (cp >= 'A' && cp <= 'Z')
			n = 80 + cp - 'A';
		else if (cp == ' ')
			n = 0;
		else if (cp == 0x00C4 || cp == 0x00E4)   /* Ae ae */
			n = 106;
		else if (cp == 0x00D6 || cp == 0x00F6)   /* Oe oe */
			n = 107;
		else if (cp == 0x00DC || cp == 0x00FC)   /* Ue ue */
			n = 108;
		else if (cp == '_')
			n = 1;
		else
			n = 0;
```
(`CAP` is toupper. A blank is `SystemSprite[0]`, not the frame.)

### The functions
`RahmenZeichnen(z, alles, frei)`
- Draws only tiles whose picture differs from what this function drew there last, tile by tile. Tiles that did not change must not be touched at all: the test puts spots on them and looks whether they are still there. So if only one letter of a name changes, only that tile is drawn.
- `alles` not 0: treat every tile of your part as changed (the pictures themselves may be different now, or the screen memory is a new one).
- `frei` not NULL: a window covers these tiles (x1, y1 to x2, y2 inclusive). Do not draw tiles inside it. They stay due and are drawn by a later call in which they are not covered, also if that call has `alles` 0 and no name changed.

`RahmenVergessen(r)`: something else was drawn over these tiles. They are due again at the next `RahmenZeichnen`. The rectangle can contain tiles that are not yours.

`z->zeile` is not always 80. You may keep static data in the file (for example what is shown on each tile, and copies of the names).

### Speed on the TT (measured in the emulator)
- `alles` 1: at most 5 ms.
- nothing changed: at most 0.3 ms. This is the normal case; find out quickly that there is nothing to do instead of going through all tiles.
- name of the level changed: at most 2 ms.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer.

### What the check does (`make pruefe A=rahmen`, about 20 seconds)
20000 random cases on the PC against a slow reference; it prints the first wrong byte with the tile, the right picture and the names. Then the speed test in the emulator.

### How HASCS III did it (C port of 2012, for orientation; `TextMode = 1` means the big letters)
```c
void RestoreScreen(void)
/* Stellt den normalen Spiel-Bildschirm wieder her */
{
	unsigned x, y;
	FillRectangle(0,  0, 39,  0, &SystemSprite[9]);
	FillRectangle(0, 24, 39, 24, &SystemSprite[9]);
	FillRectangle(0,  1,  0, 24, &SystemSprite[9]);
	FillRectangle(39, 1, 39, 24, &SystemSprite[9]);
	FillRectangle(24, 1, 24, 24, &SystemSprite[9]);
	FillRectangle(25,12, 38, 12, &SystemSprite[9]);
	FillRectangle(25,15, 38, 15, &SystemSprite[9]);
	PrintLevelName(LevelName);
	for (x = 0; x <= MaxSichtmal2; x++)
		for (y = 0; y <= MaxSichtmal2; y++)
			SetOldSprite(x, y);
	PrintCharakter(0); /* gesamten Spieler */
	PrintMenue(); /* Menü ausgeben */
	PrintOutput(); /* Textfenster */
	ScreenReserved = FALSE;
}

void PrintMenue(void)
/* Menü ausgeben */
{
	unsigned i;
	for (i = 0; i <= 6; i++) {
		SetSprite(2 * i + 25, 13, &GegenSprite[128 + 4 * i]);
		SetSprite(2 * i + 26, 13, &GegenSprite[129 + 4 * i]);
		SetSprite(2 * i + 25, 14, &GegenSprite[130 + 4 * i]);
		SetSprite(2 * i + 26, 14, &GegenSprite[131 + 4 * i]);
	}
}

void PrintLevelName(char *s)
{
	unsigned i;
	i = Length(s);
	FillRectangle(1, 0, 23, 0, &SystemSprite[9]);
	TextMode = 1; PrintAt(12 - i / 2, 0, s); TextMode = 0;  
}
```

Start now: write a simple complete version of both functions, run `make pruefe A=rahmen`, then fix what it shows.

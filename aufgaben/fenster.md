## Task: draw the open window

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). On the Atari we draw into a black-and-white screen of 640x400 points: 40 columns and 25 rows of tiles with 16x16 points, counted from 0.
The playing field, the frame, the values and the messages are done (`plattform/welt.c`, `rahmen.c`, `werte.c`, `meldungen.c`). What is missing is the window that lies over them: menus, the backpack, dialogues. The engine paints its content itself into a small picture in memory, the canvas. You bring it to the screen.
File: `plattform/fenster.c`. At the moment both functions there do nothing.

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

/* fenster.c: das offene Fenster (Menüs, Masken, Gespräche), liegt über allen anderen Teilen. Vor jedem Bild einmal FensterBereich, dann die anderen Teile, dann FensterMalen.
   (FensterZeichnen heißt schon eine Funktion von HASCS IV.) */
int FensterBereich(KachelRechteck *r);                  /* 1 und *r gesetzt, wenn ein Fenster offen ist; macht die Teile unter einem verschwundenen Fenster fällig */
void FensterMalen(const AnzeigeZiel *z, int alles);

/* anzeige.c: alles zusammen, aufgerufen vor jedem Warten auf eine Eingabe */
void AnzeigeZeigen(void);
void AnzeigeAlles(void);                                /* beim nächsten Mal alles neu zeichnen */
const AnzeigeZiel *AnzeigeBild(void);
int AnzeigeAufSchirm(void);                             /* ab jetzt auf den echten Bildschirm (nur Atari) */
#endif
```

This is how `anzeige.c` uses your functions, once per picture:
```c
	frei = FensterBereich(&f) ? &f : NULL;
	WeltZeichnen(&Ziel, Alles, frei);          /* the parts do not draw inside `frei` */
	RahmenZeichnen(&Ziel, Alles, frei);
	WerteZeichnen(&Ziel, Alles, frei);
	MeldungenZeichnen(&Ziel, Alles, frei);
	FensterMalen(&Ziel, Alles);
```

### The canvas
`const LeinwandTyp *FensterLeinwand(void)` (Graphics.h) gives the canvas of the open window, NULL if no window is open. You only read it. The fields you need:
- `b`, `h`: width and height in tiles. `ox`, `oy`: the screen tile of its upper left corner. It always lies completely on the screen.
- `pix`: the points, `uint16_t`, point line after point line, `b` words per line, `h * 16` lines. The words already have the byte order of the screen memory: copy them as they are, **without** `htons`, on the PC and on the Atari.
  So the 16 words of canvas tile (x, y) are `pix[(y * 16 + j) * b + x]` for j = 0 to 15; they are not next to each other, so `KachelZeichnen` from kachel.h does not fit here.
- `marke`: if not 0, canvas tiles `markeX1` to `markeX2` (inclusive) in canvas row `markeY` are shown inverted (every point flipped). These three count from the corner of the canvas, not of the screen. If `marke` is 0, ignore them.

The memory of a canvas is freed when its window closes, and the next window can get the same address. Never keep pointers into it between two pictures and do not use the address to recognize a window; copy what you need.

### The functions
`int FensterBereich(KachelRechteck *r)`
- Window open: sets `*r` to the screen tiles it covers (`ox`, `oy` to `ox + b - 1`, `oy + h - 1`) and returns 1. No window: returns 0.
- Draws nothing.
- If the last picture had a window, and some of the tiles it covered are not covered any more (closed, moved, smaller, another window), the old window still stands there on the screen. The four other parts must draw these tiles again: call `WeltVergessen`, `RahmenVergessen`, `WerteVergessen` and `MeldungenVergessen`
  with a rectangle for them. You may simply pass the whole rectangle of the **old** window; tiles that the new window covers may be in it. Tiles that were not under the old window must not be in it.

`void FensterMalen(const AnzeigeZiel *z, int alles)`
- Draws the window, tile by tile, at its place on the screen. No window: draws nothing. Nothing outside the window may be touched.
- Draws only tiles whose points (after inverting) differ from what this function left on this **screen tile**. Tiles that are right already must not be touched at all: the test puts spots on them and looks whether they are still there. This also holds if it is another window now or the window moved:
  if a screen tile was covered in the last picture, is covered now, and has the same 16 words, it is not drawn.
- A screen tile that was not covered by a window in the last picture must be drawn: the other parts have drawn there in the meantime.
- `alles` not 0: draw every tile of the window.

A simple way: a static array with the 16 words that stand on each of the 40x25 screen tiles (32 KB, that is fine) and one byte per tile that says whether they are valid; `FensterBereich` takes the validity away from tiles that are no longer covered. `FensterBereich` is called exactly once before each `FensterMalen`.

`z->zeile` is not always 80. `z->basis + y * 16 * z->zeile + x * 2` is the first byte of screen tile (x, y); this address is even.
The engine already has global names such as `FensterZeichnen`, `Fenster`, `Text` and `Print`; make your own helpers `static` and give them other names.

### Speed on the TT (measured in the emulator, window with 28x21 tiles)
- `alles` 1: at most 12 ms.
- nothing changed: at most 9 ms.
- the marked row moves by one: at most 9.5 ms.

Add `b` to a pointer instead of multiplying in the inner loop. Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer.

### What the check does (`make pruefe A=fenster`, about 20 seconds)
20000 random cases on the PC: windows open, close, move, change size, single points change, the mark moves. It prints the first mistake with the windows before and now. Then the speed test in the emulator.
In the test the four `...Vergessen` functions only take notes.

Start now: write a simple complete version of both functions, run `make pruefe A=fenster`, then fix what it shows.

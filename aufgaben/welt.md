## Task: draw the playing field

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). The PC version draws with SDL; on the Atari we draw into a black-and-white screen of 640x400 points, as the
original games did. You write the part that draws the playing field: 23x23 tiles of 16x16 points. File: `plattform/welt.c`. At the moment both functions there are empty.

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

/* anzeige.c: alles zusammen, aufgerufen vor jedem Warten auf eine Eingabe */
void AnzeigeZeigen(void);
void AnzeigeAlles(void);                                /* beim nächsten Mal alles neu zeichnen */
const AnzeigeZiel *AnzeigeBild(void);
#endif
```

### What to draw
The engine keeps two things per view tile (x, y from 0 to 22), and you read them, you never change them:
- `OldScreen[x][y]` (Global.h): the number of the picture that belongs there.
  Below 256: `FelderSprite[number]`. Below 512: `MonsterSprite[number - 256]`. Below 1024: `SystemSprite[number - 512]`. 1024 and above: `SystemSprite[0]` (since 2026-12-18, patches/25: `FelderSprite[number - 1024]` if that index is below `MaxSprites`, a remembered field). If the index within a bank is not below `MaxSprites` (160), use index 0 of that bank.
- `SichtUmgedrehtAm(x, y)`: not 0 if the tile is shown inverted (every point flipped).

View tile (x, y) is drawn at screen tile (x + 1, y + 1), so its first point line is line (y + 1) * 16 and it starts at byte (x + 1) * 2 of the line.
A picture is `uint16_t[16]`, one word per point line, as a number in the byte order of the machine: the highest bit is the leftmost point. In the screen memory the left 8 points come first, so the high byte has the lower address, on the PC
and on the Atari. `htons()` from `<arpa/inet.h>` does this and costs nothing on the Atari.

### The functions
`WeltZeichnen(z, alles, frei)`
- Draws only tiles whose picture (number or inversion) differs from what this function drew there last. Tiles that did not change must not be touched at all: the test puts spots on them and looks whether they are still there.
- `alles` not 0: treat every tile as changed (the pictures themselves may be different now, or the screen memory is a new one).
- `frei` not NULL: a window covers these screen tiles (x1, y1 to x2, y2 inclusive, counted like the screen tiles above; the rectangle may reach beyond the field). Do not draw tiles inside it. They stay due and are drawn by a later call in which they are not covered,
  also if that call has `alles` 0.

`WeltVergessen(r)`: something else was drawn over these screen tiles. They are due again at the next `WeltZeichnen`, even if their picture did not change.

Nothing outside the field may be written. `z->zeile` is not always 80. You may keep static data in the file (for example what is shown on each tile).

### Speed on the TT (measured in the emulator)
- `alles` 1, all 529 tiles: at most 10 ms.
- nothing changed: at most 4.5 ms. This happens all the time while the game waits.
- nearly all tiles changed (the hero took a step), including the loop of the test that sets the numbers: at most 11 ms.

Division, multiplication and function calls in inner loops are slow on the 68030. `OldScreen` is an array of column pointers. `SichtUmgedrehtAm` is a function in another file; if it is too slow for 529 calls, think about how often you need it.
Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer.

### What the check does (`make pruefe A=welt`, about 20 seconds)
20000 random cases on the PC against a slow reference; it prints the first wrong byte with the tile and what should have happened. Then the speed test in the emulator.

### How HASCS III did it (C port of 2012, for orientation; there `SetSprite(tx, ty, sprite)` drew one tile)
```c
void SetNewSprite(unsigned x, unsigned y)
{
	/* Setzt im Sichtbereich x, y neues Sprite und updated OldScreen */
	unsigned xl, yl, Nummer;

	if (x == MaxSichtweite && y == MaxSichtweite) {
		if (SReitet & Spieler.Status)
			Nummer = 256 + Spieler.ReitTier.Typ;
		else
			Nummer = 512 + Spieler.Sprite;
	} else {
		if (LevelBekannt & SichtBereich[x][y].Spezial) {
			SichtLevelUmrechnung(x, y, &xl, &yl);
			Level[xl][yl].Spezial |= LevelKarte;
			Nummer = SichtBereich[x][y].Feld;
			if (LevelGegenstand & SichtBereich[x][y].Spezial)
				Nummer = 512 + Gegenstand[FindGegenstand(xl, yl)].Sprite;
			if (LevelMonster & SichtBereich[x][y].Spezial) {
				Nummer = FindMonster(xl, yl);
				if (MonsterUnsichtbar & ~Monster[Nummer].Spezial)
					Nummer = 256 + Monster[Nummer].Typ;
			}
		} else
			Nummer = 513; /* SystemSprite[1] */
	}
	if (Nummer != OldScreen[x][y]) {
		if (Nummer < 256) /* Feld */
			SetSprite(x+1, y+1, &FelderSprite[Nummer]);
		else if (Nummer < 512) /* Monster */
			SetSprite(x+1 ,y+1 , &MonsterSprite[Nummer - 256]);
		else if (Nummer < 1024) /* Gegenstand */
			SetSprite(x+1, y+1, &SystemSprite[Nummer - 512]);
		OldScreen[x][y] = Nummer;
	}
}

void SetOldSprite(unsigned x, unsigned y)
/* Setzt im Sichtbereich x, y altes Sprite von OldScreen */
{
	unsigned Nummer;
	Nummer = OldScreen[x][y];
	if (Nummer < 256) /* Feld */
		SetSprite(x+1, y+1, &FelderSprite[Nummer]);
	else if (Nummer < 512) /* Monster */
		SetSprite(x+1 ,y+1, &MonsterSprite[Nummer - 256]);
	else if (Nummer < 1024) /* Gegenstand */
		SetSprite(x+1, y+1, &SystemSprite[Nummer - 512]);
	else
		SetSprite(x+1, y+1, &SystemSprite[0]);
}
```

### The same place in HASCS IV: it only keeps the books now
```c
void SetNewSprite(unsigned x, unsigned y)
{
	/* Setzt im Sichtbereich x, y neues Sprite und updated OldScreen */
	unsigned Nummer, cels[MaxSceneCels], n;
	unsigned char zustand;

	n = SceneCels(x, y, cels, MaxSceneCels, &zustand);
	/* Was der Spieler sieht, hat er gesehen. Hier und nicht in
	   SceneCels: dies ist der Zug, jenes ist das Zeichnen.

	   Auch die Kachel, auf der er steht. Bis vor kurzem bekam sie das
	   Bit nie, weil sie im alten Code den frueheren Zweig nahm; beim
	   Weggehen holte der naechste Zug es nach, also fiel es nicht auf.
	   Mit einem sichtbaren Gedaechtnis waere es ein Loch in der
	   eigenen Karte. */
	if (zustand == SichtSichtbar) {
		unsigned xl, yl;
		SichtLevelUmrechnung(x, y, &xl, &yl);
		if (InWorld(xl, yl))
			Level[xl][yl].Spezial |= LevelKarte;
	}
	/* Gezeichnet wird das oberste -- aber nur, was der Spieler jetzt
	   sieht. Der Mono-Pfad ist der Old-School-Renderer und kennt genau
	   zwei Zustaende: alles Nichtsichtbare ist die Unbekannt-Kachel,
	   auch das Erinnerte. Das gedaempfte Gedaechtnis zeichnet der
	   Kachel-Renderer. */
	Nummer = (zustand == SichtSichtbar && n) ? cels[n - 1] : 513;
	if (Nummer != OldScreen[x][y]) {
		/* Gezeichnet wird die Kachel von der Kachelebene; hier wird
		   nur festgehalten, welches Bild dort steht -- daran haengt,
		   wann eine umgedrehte Kachel zurueckfaellt. */
		UmgedrehtLoeschen(x, y);
		OldScreen[x][y] = Nummer;
		BildGeaendert();
	}
}

int SichtUmgedrehtAm(unsigned vx, unsigned vy)
{
	unsigned char *u = Umgedreht(vx, vy);
	return u && *u;
}

static unsigned char *Umgedreht(unsigned vx, unsigned vy)
{
	if (!SichtUmgedreht || vx >= SichtLichtSpan || vy >= SichtLichtSpan)
		return NULL;
	return &SichtUmgedreht[(size_t)vx * SichtLichtSpan + vy];
}
```

Start now: write a simple complete version of both functions, run `make pruefe A=welt`, then make it fast.

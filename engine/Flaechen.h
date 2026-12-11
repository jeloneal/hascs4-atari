#ifndef HASCS4_FLAECHEN_H
#define HASCS4_FLAECHEN_H

/* Gerechnete Bodenflaechen: Pflaster als Mosaik und Wald als Streuung.
 *
 * Ein Feld Pflaster oder Wald zeigt nicht mehr sein Kachelbild, sondern
 * einen Ausschnitt aus einer Flaeche, die in Weltpixeln (Feld * 48)
 * gerechnet ist -- Steine, die ueber Feldgrenzen laufen, ein Waldrand ohne
 * Kachelraster, Baeume in Lichtungen. Gerechnet wird nur aus einer festen
 * Mischfunktion von Ort und Level: bei jedem Besuch dasselbe Bild, und ein
 * Stueck haengt nicht davon ab, welches Stueck daneben schon gerechnet
 * wurde (die Teilungsprobe). Der Zufall des Spiels wird nie angefasst.
 *
 * Das hier ist der Port des Prototyps tools/sprite-ki/flaechen/flaechen.py
 * und haengt von nichts ab als der C-Bibliothek: keine Textur, kein Level,
 * nur Merkmale je Feld hinein und Palettenindizes heraus. Wer die
 * Merkmale aus dem Level liest und das Ergebnis zeichnet, ist
 * SceneRender.c. */

#define FlaecheKante    48   /* Pixel je Feldkante, wie die Ersatzbilder */

#define FlaecheKeine    0
#define FlaechePflaster 1
#define FlaecheWald     2

/* Welche Fassung des Pflasters (der Schalter, F2): HASCS IV wie bisher,
   Prototyp 1 (klare Bordsteinkante) oder Prototyp 2 (schmale Wege ohne
   Kante, breite Flaechen mit Einfassung). Der Wald ist in P1 und P2
   derselbe. */
#define FlaechenHeute 0
#define FlaechenP1    1
#define FlaechenP2    2

/* Die Gelaendeklassen, die `klasse` traegt -- dieselben Nummern wie
   Gelaende* in Graphics.h (SceneRender.c prueft das beim Uebersetzen). */
#define FlaechenGelaendeLand   0
#define FlaechenGelaendeWasser 1
#define FlaechenGelaendeWiese 2
#define FlaechenGelaendeWeg   3
#define FlaechenGelaendeSand  4
#define FlaechenGelaendeErde  5
#define FlaechenGelaendeWald  6
#define FlaechenGelaendeFels  7

/* Was die Rechnung je Feld wissen muss. */
typedef struct {
	unsigned char art;     /* FlaecheKeine/-Pflaster/-Wald: der Boden des Felds,
	                          auch der Boden unter einem Objekt */
	unsigned char setzen;  /* das Feld selbst ist Wald, kein Objekt: dort darf
	                          ein Baum stehen */
	unsigned char weich;   /* Wiese, Sand, Erde, Wald, eine Flaeche -- oder ein
	                          Objekt, das auf Weichem steht: dort wird gerundet */
	unsigned char weich1;  /* dasselbe ohne die Objekte (Prototyp 1) */
	unsigned char klasse;  /* die Klasse, die das Ufer dem Feld gibt
	                          (UferKlasse; bei einem Objekt die seines
	                          Untergrunds) plus 1 -- 0: fest, rundet nicht */
} FlaechenFeld;

typedef struct {
	int w, h, fx, fy;               /* Groesse und Fusspunkt */
	double schattenX, schattenY;    /* Halbachsen der Schattenellipse */
	double abstand;                 /* Mindestabstand beim Streuen */
	int zeilenZahl;
	const char *const *zeilen;      /* Palettenzeichen, '.' durchsichtig */
} FlaechenStempel;

extern const unsigned char FlaechenPalette[][3];
extern const unsigned FlaechenPalettenZahl;
extern const char FlaechenZeichen[];
extern const FlaechenStempel *const FlaechenBaeume;
extern const unsigned FlaechenBaumZahl;
extern const FlaechenStempel *const FlaechenUnterholz;
extern const unsigned FlaechenUnterholzZahl;

/* Ein gesetzter Stempel: Fusspunkt in Weltpixeln, Liste (0 Baeume,
   1 Unterholz) und Nummer darin. */
typedef struct { int px, py, liste, nr; } FlaechenElement;

typedef struct {
	int x0, y0;        /* Weltfeld links oben, ohne Rand */
	int w, h;          /* Felder */
	int rand;          /* so viele Felder werden ringsum mitgerechnet */
	unsigned level;
	int pflaster;      /* FlaechenP1 oder FlaechenP2 */
	const FlaechenFeld *felder;  /* (w + 2 rand) x (h + 2 rand), zeilenweise */
} FlaechenAuftrag;

typedef struct {
	int w, h;                  /* Pixel des Ausschnitts, ohne Rand */
	unsigned char *boden;      /* Palettenindex, 0: hier liegt die Unterlage */
	unsigned char *schatten;   /* 1: von einem Stempel beschattet */
	unsigned char *stempel;    /* Palettenindex eines Stempels, 0: keiner */
	FlaechenElement *elemente; /* alle gesetzten, auch die im Rand */
	int elementZahl;
	/* Stempelpixel, die ausserhalb der Waldmaske liegen -- muss 0 sein:
	   ein Baum steht ganz im Wald oder gar nicht. */
	long angeschnitten;
	int hatPflaster, hatWald;  /* ob im Ausschnitt etwas gerechnet wurde */
} FlaechenBild;

/* Rechnet den Ausschnitt. 1 bei Erfolg, 0 wenn der Speicher nicht reicht
   (dann ist *b leer). Liest und schreibt nichts Globales. */
int FlaechenRechnen(const FlaechenAuftrag *a, FlaechenBild *b);
void FlaechenBildFrei(FlaechenBild *b);

/* Der Palettenindex eines Zeichens, 0 fuer ein unbekanntes. */
unsigned FlaechenIndex(char c);

/* Eine Stufe dunkler, fuer den Schlagschatten: eine Farbe der Palette
   wird die naechst dunklere ihrer Reihe, jede andere 0,62-fach. */
void FlaechenAbdunkeln(unsigned char *rgb);

#endif

#ifndef FORMULAR_H
#define FORMULAR_H
/* Formulare -- ein Fenster aus seinem Modell, nicht aus dem alten Raster
 * (Lew Palm, 2026-10-17: am Handy war die Charaktererschaffung winzig, die
 * Knoepfe zum Verteilen der Punkte 16 pt gross, und auf 4K riesig).
 *
 * Wer eine Maske hat, beschreibt sie als Formular: ein Kopf, Zeilen mit
 * einem Wert und zwei Knoepfen, Zeilen zum Waehlen, ein Paar, ein Knopf.
 * Gesetzt wird es nach der Breite, die es hat, und nach dem Geraet:
 * jedes Tippziel mindestens so gross, wie ein Finger (44 pt) oder eine
 * Maus (24 pt) es braucht. Jedes Element, das man bedienen kann, traegt
 * die Kachel des alten Schirms, die ein Klick auf es bedeutet -- die
 * Spiellogik dahinter bleibt, wie sie war, Tastatur eingeschlossen, und
 * Kirchners Grafik (F1) zeigt weiter die alte Maske.
 *
 * Modell und Layout hier sind reine Rechnung, ohne SDL; gezeichnet wird
 * in Anzeige.c, in der Schrift und den Farben der Anzeige. */
#include "Layout.h"

typedef enum {
	FormKopf,     /* gross: der Name des Helden */
	FormInfo,     /* text, rechts wert -- "Verbleibende Punkte  25" */
	FormWert,     /* text, wert, [-] [+]; gewaehlt: der Tastaturcursor */
	FormFrage,    /* eine Zeile Text, leise */
	FormWahl,     /* [bild] text, rechts text2; gewaehlt: das Gewaehlte */
	FormPaar,     /* zwei Wahlen nebeneinander; gewaehlt 0 oder 1 */
	FormKnopf,    /* ein breiter Knopf */
	FormKnoepfe,  /* zwei Knoepfe nebeneinander: text und text2 */
	FormZeile,    /* eine Zeile Text; mit text2 rechts ein Wert */
	FormFeld,     /* ein Eingabefeld: text darueber, text2 darin; gewaehlt: wird bearbeitet */
	FormAbstand
} FormArt;

typedef struct { unsigned ax, ay; } FormZiel;   /* Kachel des alten Schirms */

#define FormTextLaenge 128
typedef struct {
	FormArt art;
	char text[FormTextLaenge];
	char text2[FormTextLaenge];   /* Wert, oder die zweite Wahl */
	int bild;                     /* Bildnummer (SceneNumberToBank), -1 fuer keines */
	int seite;                    /* 0 volle Breite, 1 links, 2 rechts daneben */
	int gewaehlt;
	int mittig;                   /* FormZeile: mittig gesetzt (Centered) */
	char marke[4];                /* die Taste, die es waehlt ("1"), oder "" */
	char marke2[4];               /* dieselbe fuer das zweite Ziel (FormKnoepfe) */
	int ziele;                    /* wie viele Ziele es hat (0..2) */
	FormZiel ziel[2];             /* FormWert: [0] minus, [1] plus */
} FormElement;

/* Ein voller Rucksack: Kopf, 20 Dinge und der Bund, die Beschreibung,
   die Knoepfe. Bis 2026-10-17 waren es 20, und ab 14 Dingen fiel weg,
   was hinten stand. */
#define FormMax 40
typedef struct {
	unsigned x1, y1, x2, y2;      /* das Fenster des alten Schirms, das es ersetzt */
	/* Liste und Detail als zwei Flaechen (der Rucksack): die Wahlen der
	   Seite 1 sind die Liste, Seite 2 das Detail. `oben` ist die erste
	   sichtbare Zeile der Liste. */
	int bereiche, oben;
	/* Wie viele Zeilen das Detail hoechstens hat. Ist es gesetzt, hat
	   das Detail diesen Platz, was immer gewaehlt ist: sonst verschob
	   eine Wahl die Liste unter dem Finger, und das Loslassen traf den
	   Nachbarn (Lew Palm, 2026-10-17, der Schluesselbund statt des
	   untersten Dings). */
	int detailFest;
	int n;
	FormElement e[FormMax];
} FormularTyp;

/* Das Formular des offenen Fensters (kopiert), oder keines. */
void FormularZeigen(const FormularTyp *f);
void FormularWeg(void);
const FormularTyp *FormularJetzt(void);

/* Wo ein Element steht, im Formular (0, 0 links oben): seine Zeile, und
   die Rechtecke seiner Ziele. */
typedef struct {
	LayoutRect zeile;
	LayoutRect ziel[2];
	LayoutRect bild;
	float schrift;          /* Hoehe der Schrift dieser Zeile */
} FormPlatz;

/* Die Masse, in Pixeln: u eine Zeile der Anzeige, tipp das kleinste
   Tippziel, breite die Breite des Formulars. Die Hoehe zurueck. */
typedef struct {
	float u, tipp, breite, rand;
	int spalten;            /* Wahl-Listen in so vielen Spalten (1 bis 3) */
	int nebeneinander;      /* Seite 1 und 2 nebeneinander, sonst untereinander */
	int voll;               /* hat die ganze Seite, nicht nur die Welt */
	/* Mit Bereichen: so viele Zeilen der Liste sichtbar, so viele
	   insgesamt; die Breite einer Spalte und des Details; das Detail
	   rechts (breit) oder unten; die Knoepfe untereinander. */
	int sicht, zeilen, breit, knoepfeUntereinander;
	float spalteB, detailB;
	float detailH;                /* so hoch ist das Detail mindestens (detailFest) */
} FormMasse;
float FormularLegen(const FormularTyp *f, FormMasse m, FormPlatz *platz);

/* Wie breit ein Text gesetzt ist (Anzeige.c; `titel` waehlt den Schnitt
   der Knoepfe und Titel): danach misst ein Formular mit Bereichen seine
   Spalten. Ohne Anzeige NULL, dann wird geschaetzt. */
extern float (*FormTextBreite)(int titel, float hoehe, const char *text);

/* Die erste sichtbare Zeile einer Liste, in der `eintrag` (der wievielte
   in der Liste) zu sehen ist -- moeglichst nah an `oben`. */
int FormularObenFuer(int eintrag, int spalten, int sicht, int zeilen, int oben);

/* Wo die Liste eines Formulars mit Bereichen steht (im Formular), und ob
   oben oder unten noch Zeilen sind, die weggescrollt sind. 0 ohne
   Bereiche. */
int FormularListe(const FormularTyp *f, FormMasse m, LayoutRect *liste,
                  int *mehrOben, int *mehrUnten);

/* Die Masse fuer ein Fenster in diesem Layout: ein Finger tippt mit
   44 pt, eine Maus mit 24 pt (ohne Mass: 1,3 Zeilen); breit hoechstens
   18 Zeilen -- breiter stehen die Knoepfe weit weg von ihrem Namen --,
   schmal die ganze Welt mit einem halben Zeilenrand. Passt es nicht in
   die Welt, erst in Spalten, dann kleiner -- aber nie unter eine lesbare
   Schrift (12 pt am Finger, 11 mit der Maus); passt es dann noch nicht,
   bekommt es die ganze Seite (`voll`, Lew Palm, 2026-10-17). */
FormMasse FormularMasse(const LayoutTyp *l);

/* Welches Ziel an (x, y) im Formular liegt: die alte Kachel, oder 0. */
int FormularTreffer(const FormularTyp *f, FormMasse m, float x, float y,
                    FormZiel *ziel);
/* Und umgekehrt: wo das Element mit dieser alten Kachel steht (seine
   Mitte), oder 0. */
int FormularOrt(const FormularTyp *f, FormMasse m, unsigned ax, unsigned ay,
                float *x, float *y);

#endif

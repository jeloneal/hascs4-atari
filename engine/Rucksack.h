#ifndef HASCS4_RUCKSACK_H
#define HASCS4_RUCKSACK_H
/* Der Rucksack, aufgeschlagen (Entwurf "Kirchner", Lew Palm, 2026-10-12,
 * P8; gebaut 2026-10-13).
 *
 * Kirchners Maske war ein festes Fenster fuer zwanzig Plaetze, zwei
 * Spalten zu zehn, auch wenn drei Dinge darin lagen -- unter der neuen
 * Grafik ein grosses leeres Blatt. Das Fenster ist jetzt so gross wie sein
 * Inhalt: nur die belegten Plaetze, eine Spalte bis zehn, darueber zwei.
 * Rechts daneben beschreibt sich, was gewaehlt ist -- Bild, Art und Werte,
 * soweit der Gegenstand erkannt ist; was die Spiele verbergen, verbirgt
 * auch die Beschreibung. Gewaehlt wird mit der Maus (was unter ihr steht)
 * oder mit 8/2/4/6 und den Pfeilen; Return nimmt, was gewaehlt ist, wie
 * ein Klick.
 *
 * Gezeichnet wird in Zellen und Kacheln wie jedes Fenster, damit Kirchners
 * Grafik (F1) dieselbe Maske zeigt; die gewaehlte Zeile traegt die
 * Leinwand als Markierung (FensterMarkieren), nicht als umgedrehte Zellen.
 *
 * Geklickt wird nach Bedeutung: ein Klick im Fenster trifft einen Eintrag
 * oder nichts, ein Klick auf eine Hand der Anzeige ist diese Hand
 * (MausImFenster, MausAnzeigeTeil). Das Fenster reicht mit zwei Spalten
 * ueber die Spalte hinaus, an der im alten Schirm die Anzeige stand, und
 * deren alte Kachelnummern trafen sonst die Beschreibung. */

#include "Global.h"

typedef enum {
	RucksackBenutzen = 0,   /* Klick nimmt in die Hand, rechts legt ab */
	RucksackWaehlen         /* ein Zauber fragt nach einem Gegenstand */
} RucksackZweck;

#define RucksackSpalteBreite 11   /* Kacheln je Spalte der Liste */
#define RucksackBeschreibungBreite 12
#define RucksackBeschreibungZeilen 6
#define RucksackJeSpalte 10

typedef struct {
	unsigned anzahl;              /* Eintraege, der Bund mitgezaehlt */
	unsigned gegenstaende;        /* davon Gegenstaende */
	unsigned platz[MaxRuck + 2];  /* Rucksackplatz je Eintrag, 0 = Bund */
	int bund;                     /* der letzte Eintrag ist der Bund */
	unsigned spalten, zeilen;     /* der Gegenstaende */
	unsigned x1, y1, x2, y2;      /* das Fenster, Kacheln des alten Schirms */
	unsigned listeY;              /* erste Zeile der Liste */
	unsigned beschreibungX;       /* erste Kachel der Beschreibung */
	unsigned fussY;               /* die Zeile mit dem Hinweis */
} RucksackAufbauTyp;

/* Was die Maske zeigt, aus Spieler.Rucksack und dem Schluesselbund. */
void RucksackAufbauen(RucksackAufbauTyp *a);
/* Wo Eintrag e steht: sein Bild auf (tx,ty), der Text danach bis vor die
   naechste Spalte. */
void RucksackEintragKachel(const RucksackAufbauTyp *a, unsigned e,
                           unsigned *tx, unsigned *ty);
/* Der Eintrag auf Kachel (tx,ty), oder -1. */
int RucksackTreffer(const RucksackAufbauTyp *a, unsigned tx, unsigned ty);
/* Die ganze Maske, `wahl` markiert und beschrieben (-1: nichts). */
void RucksackZeichnen(const RucksackAufbauTyp *a, int wahl, RucksackZweck z);

/* Was ueber einen Gegenstand gesagt wird: seine Art ("Waffe,
   zweihaendig") und Zeilen aus Beschriftung und Wert. Unerkannt sagt er
   nur das. Liefert die Zahl der Zeilen. */
typedef struct { char was[24]; char wert[32]; } GegenstandWertTyp;
void GegenstandArt(const GegenstandTyp *g, char *aus, size_t n);
unsigned GegenstandWerte(const GegenstandTyp *g, GegenstandWertTyp *w,
                         unsigned max);

/* Die Maske, bis gewaehlt ist. `platz` ist der Rucksackplatz (0 bei einer
   Hand oder nichts), `knopf` MausLinks oder MausRechts; geliefert wird der
   Gegenstand oder NULL. */
GegenstandTyp *RucksackMaske(RucksackZweck z, unsigned *platz, BITSET *knopf);

/* Welcher Platz gerade gewaehlt ist, solange die Maske offen ist, sonst 0
   (Puppet: rucksack_wahl; der Bund ist MaxRuck + 1). */
extern unsigned RucksackWahl;
/* Die erste sichtbare Zeile der Liste im Formular (0: ganz oben); bleibt
   nach der Maske stehen, bis die naechste aufgeht. */
extern int RucksackOben;

#endif

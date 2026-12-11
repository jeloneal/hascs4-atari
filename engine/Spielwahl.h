#ifndef HASCS4_SPIELWAHL_H
#define HASCS4_SPIELWAHL_H
/* Die Spielwahl, als eigener Schirm in Fensterpixeln (PLAN-UI Schritt 7, L4).
 *
 * Bis zum 2026-10-10 war sie ein Fenster aus Screen.c im alten 640x400-
 * Schirm, englisch beschriftet, in 15 Zeilen je Seite, und jeder Titel nach
 * 22 Zeichen abgeschnitten: "Alien – Die Rückkehr d". Sie ist das Erste, was
 * ein Spieler von HASCS IV sieht.
 *
 * Sie zeichnet das ganze Fenster selbst (VollbildZeichnen). Seit 2026-10-20
 * (Lew Palm: wer die Spiele nicht kennt, soll waehlen koennen) ist sie eine
 * Liste und eine Beschreibung, wie der Rucksack: die Spiele in Gruppen --
 * die grossen Abenteuer, weitere, Fundstuecke (games.json) --, je Spiel
 * Titel, Autor und Jahr, und keine Generation mehr, denn alles laeuft auf
 * HASCS IV. Die Beschreibung des markierten Spiels -- Kurztext, Starthilfe,
 * auf Wunsch Tipps -- steht quer daneben und ist hochkant eine eigene
 * Seite; unten in ihr die Knoepfe: Spielen (je Sprache einer), bei Agent
 * des Herzogs das Hinweisspiel, die Tipps.
 *
 * Bedient wird sie wie das Spiel: 8/2 und die Pfeile waehlen, 9/3 und Bild
 * auf/ab blaettern, 7/1 und Pos1/Ende springen an den Anfang und das Ende,
 * Return oder 5 spielt (ein Spiel in mehreren Sprachen fragt dann in der
 * Liste), Esc beendet; ein Buchstabe springt zum naechsten Titel, der mit
 * ihm beginnt. Eine Ueberschrift waehlt man nicht. Ein Klick oder Tippen
 * waehlt aus, gespielt wird mit dem Knopf; das Rad rollt. Gerollt wird in
 * Bruchteilen von Zeilen, mit der Rolle des Gespraechs (LayoutRolle): das
 * Rad und die Tasten gleiten, ein Finger schiebt die Liste Pixel fuer
 * Pixel (Lew Palm, 2026-10-25: am Handy blaetterte sie um, und dass es
 * weitergeht, sah man nicht). Die unterste Zeile steht angeschnitten da,
 * an einer Kante, hinter der es weitergeht, liegt ein weicher Schatten,
 * und ein schmaler Balken sagt, wo man ist.
 *
 * Was sich ohne Fenster pruefen laesst, ist eine reine Funktion: die Masse
 * aus der Fenstergroesse, was ein Punkt trifft, was eine Taste tut, die
 * Reihenfolge der Zeilen. */

#include <stdio.h>
#include "Layout.h"
#include "GameScanner.h"

typedef struct {
	float zelle;          /* Hoehe einer Schriftzelle; breit ist sie halb */
	LayoutRect kopf;      /* das Band oben */
	LayoutRect liste;     /* wo die Eintraege stehen */
	LayoutRect fuss;      /* die Hinweiszeile unten */
	LayoutRect detail;    /* die Beschreibung: neben der Liste oder an ihrer
	                         Stelle */
	int zweispaltig;      /* 1: quer, Liste und Beschreibung nebeneinander */
	float zeileH;         /* Hoehe eines Eintrags: Titel und Autor */
	float knopfH;         /* Hoehe eines Knopfs in der Beschreibung */
	unsigned sichtbar;    /* so viele Eintraege passen */
	unsigned spalten;     /* so viele Zeichen passen in eine Zeile */
} SpielwahlMasse;

void SpielwahlMessen(SpielwahlMasse *m, float w, float h);

/* Wo Eintrag i steht, wenn die Liste ab Zeile `oben` gezeigt wird
   (Bruchteile sind ein Teil einer Zeile): leer, wenn nichts von ihm in
   der Liste zu sehen ist; ein angeschnittener steht ueber ihren Rand
   hinaus, gezeichnet wird er beschnitten. */
LayoutRect SpielwahlEintrag(const SpielwahlMasse *m, float oben,
                            unsigned i, unsigned anzahl);
/* Wie weit die Liste hoechstens rollt, in Zeilen: bis der letzte Eintrag
   unten buendig steht. */
float SpielwahlMax(const SpielwahlMasse *m, unsigned anzahl);

/* Die n Knoepfe der Beschreibung, von unten nach oben: aus[0] ist der
   unterste (Spielen). */
void SpielwahlKnoepfeLegen(const SpielwahlMasse *m, unsigned n,
                           LayoutRect *aus);

typedef struct {
	unsigned anzahl;      /* Eintraege */
	unsigned markiert;    /* der hervorgehobene */
	unsigned erste;       /* der oberste sichtbare */
	const unsigned char *kopf;  /* kopf[i]: eine Ueberschrift, nicht
	                               waehlbar; NULL: keine */
	float oben;           /* wo die Liste gerade steht, in Zeilen -- was
	                         gezeichnet und getroffen wird */
} SpielwahlListe;

/* Der Eintrag unter dem Punkt, oder -1: nur, was in der Liste zu sehen
   ist, bei l->oben. */
int SpielwahlBei(const SpielwahlMasse *m, const SpielwahlListe *l,
                 float x, float y);

/* Was eine Taste tut. Liefert SpielwahlWeiter (die Liste hat sich
   vielleicht bewegt), SpielwahlGewaehlt (markiert gilt) oder
   SpielwahlAbbruch. titel[i] ist der Text, nach dessen Anfang ein
   Buchstabe sucht (darf NULL sein). */
enum { SpielwahlWeiter, SpielwahlGewaehlt, SpielwahlAbbruch };
int SpielwahlTaste(SpielwahlListe *l, unsigned sichtbar, int taste,
                   const char *const *titel);

/* Das Rad: positiv rollt hinauf. */
void SpielwahlRollen(SpielwahlListe *l, unsigned sichtbar, int rasten);

/* Den markierten Eintrag in den sichtbaren Bereich holen. */
void SpielwahlSichtbarHalten(SpielwahlListe *l, unsigned sichtbar);
/* Wohin die Rolle soll, damit der markierte Eintrag ganz zu sehen ist,
   wenn sie bei `ziel` stuende: unten buendig, oben mit der Ueberschrift
   ueber ihm; steht er schon da, `ziel`. */
float SpielwahlHalten(const SpielwahlMasse *m, const SpielwahlListe *l,
                      float ziel);
/* Die Rolle steht bei `ziel` (Rad, Finger): die Markierung folgt in das,
   was dort ganz zu sehen ist, und `erste` ist der erste ganz sichtbare
   Eintrag. */
void SpielwahlFolgen(const SpielwahlMasse *m, SpielwahlListe *l, float ziel);

/* Ein Text, gekuerzt auf `spalten` Zeichen, mit "…" am Ende, wenn er
   laenger war. */
void SpielwahlKuerzen(const char *s, unsigned spalten, char *aus,
                      unsigned groesse);

/* Die Zeilen der Spielwahl in ihrer Reihenfolge: je Gruppe eine
   Ueberschrift (spiel -1, kopf ihr Text), dann ihre Spiele nach Rang
   (kopf NULL, spiel der Index im Katalog). Ein Spiel mit `unter` steht im
   Editor unter seinem, im Spiel gar nicht; eines ohne Gruppe am Ende der
   weiteren. Die Zahl der Zeilen, hoechstens `max`. */
unsigned SpielwahlOrdnen(const GameCatalog *c, int editor, int *spiel,
                         const char **kopf, unsigned max);

/* Das Titelbild eines Spiels fuer seine Beschreibung: 640x400, ein Bit je
   Punkt, aus dem Verzeichnis des Spiels gelesen, ohne es zu aktivieren,
   und gemerkt. 1 und *punkte, wenn es eins hat. */
int SpielwahlVorschau(const GameEntry *e, const unsigned char **punkte);

/* Die Adresse von HASCS IV im Netz, vor dem Kuerzel eines Spiels. */
extern const char SpielwahlAdresse[];

/* 1 im Editor (hascs4-editor): auch die Unterpunkte sind Zeilen. */
extern int SpielwahlEditor;

/* Was die offene Spielwahl zeigt, wie Puppet es meldet (state.txt):
   fuer Tests, die waehrend einer Wahl hineinsehen. */
void SpielwahlZustand(FILE *f);

/* Die Spielwahl zeigen: der Index des gewaehlten Spiels oder -1, und bei
   einem Spiel in mehreren Sprachen in *lang_out die gewaehlte (der Knopf
   sagt sie, Return fragt in derselben Liste; Esc fuehrt zurueck). */
int SpielwahlZeigen(const GameCatalog *catalog, int *lang_out);

#endif

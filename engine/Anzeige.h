#ifndef HASCS4_ANZEIGE_H
#define HASCS4_ANZEIGE_H

/* Die Anzeige rechts der Welt, als eigene Ebene (PLAN-UI Schritt 7, L2).
 *
 * Bis L1 war sie ein Ausschnitt des alten 640x400-Schirms, hochskaliert in
 * ihr Rechteck. Jetzt wird sie aus dem Spielzustand gezeichnet, in
 * Fensterpixeln: Werte, Ausruestung, Symbolreihe, Meldungen, jedes Stueck
 * an dem Rechteck, das LayoutAnzeigeTeil dafuer nennt -- dieselbe Quelle,
 * aus der ein Klick erfaehrt, was er trifft.
 *
 * Den alten Schirm beschreibt das Spiel nicht mehr (PLAN-UI L5); die
 * Meldungen kommen aus ihrem Modell (MeldungsZeile), auch das, was gerade
 * getippt wird. */

struct SDL_Renderer;
#include "Layout.h"

void AnzeigeZeichnen(struct SDL_Renderer *r, const LayoutTyp *l);
/* Dasselbe, aber aus einem Speicher, solange sich nichts geaendert hat
   (Lew Palm, 2026-10-17, am Handy: die Anzeige kostete jedes Bild 12 ms,
   auch wenn nur das Wasser floss). Neu gesetzt wird sie, wenn ein Bild
   neu aufgebaut wurde (BildStand), das Layout, die Grafik, die Titelmaske
   oder der Knopf unter der Maus anders ist, oder wenn beim letzten Mal
   etwas von der Uhr abhing, dessen Zeit gekommen ist (der Puls der TP,
   der Name eines Knopfs, der Zettel). Mit HASCS_WELTSPEICHER_PRUEFEN
   wird jede Wiederverwendung gegen frisch Gesetztes geprueft. */
void AnzeigeSetzen(struct SDL_Renderer *r, const LayoutTyp *l);
/* An: aus dem Speicher; die Tests schalten ihn ab (test_vor_jedem). */
extern int AnzeigeSpeicherAn;
/* Wo im Fenster die Eingabezeile eines fragenden Gespraechs steht, in
   Fensterpixeln -- gesetzt, wenn die Ansicht sie zeigt (sie folgt dem
   Ende), sonst EingabeZeileGilt 0. Die Seite oeffnet die Tastatur nur bei
   einem Tippen dorthin; ein Tippen auf ein Wort ist die Antwort (Lew
   Palm, 2026-10-26). */
extern float EingabeZeileOrt[4];
extern int EingabeZeileGilt;
/* Wie oft neu gesetzt, wie oft wiederverwendet, wie oft eine Pruefung
   abwich -- fuer Tests und Puppet. */
extern unsigned long AnzeigeSpeicherNeu, AnzeigeSpeicherTreffer,
                     AnzeigeSpeicherAbweichungen;

/* Vor dem Spiel (Titelmaske, Spielstandwahl): die Anzeige zeigt im Kopf
   den Titel des Spiels und darunter nur die Meldungen -- keinen Helden,
   den es noch nicht gibt. Start.c setzt es. */
extern int AnzeigeTitel;
/* Das Titelbild des Spiels (Image.c, TitelbildLaden): 640 x 400 Punkte,
   ein Bit je Punkt wie der Atari-Schirm, gesetzt ist Tinte. Solange
   AnzeigeTitel gilt, steht es in der Welt hinter der Titelmaske. */
extern unsigned char TitelbildPunkte[32000];
extern int TitelbildDa;
extern unsigned long TitelbildStand;   /* zaehlt jedes Laden */
extern unsigned long TitelbildGezeigt; /* wie oft gezeichnet */
extern int TitelbildVorspannAktiv;     /* steht gerade, statt der Welt */

/* Wie oft die Anzeige gezeichnet wurde -- fuer Tests. */
extern unsigned long AnzeigeBilder;
/* Wie oft gesparte Aufstiege (Spieler.Lernen) hinter dem Grad gesetzt
   wurden -- Testnaht. */
extern unsigned long AnzeigeLernenGezeigt;
/* Wie oft ein Teil hervorgehoben stand, mit dem der Held zielt oder
   ablegt (WahlTeil) -- Testnaht. */
extern unsigned long AnzeigeWahlGezeigt;
/* Bilder, die im fliessenden Gespraech als Block gesetzt wurden, und wie
   breit das letzte stand -- Testnaht. */
extern unsigned long FliessBilderGesetzt;
/* Gesetzte Zeilen eines Blocks (FliessArtBlock), fuer Tests. */
extern unsigned long FliessBlockZeilenGesetzt;
extern float FliessBildBreite;
/* Wie oft der Knopf "Weiter" gezeichnet wurde -- Testnaht. */
extern unsigned long WeiterBilder;

/* Die Meldungen, wie sie dastehen: gleiche unmittelbar hintereinander
   einmal, mit ihrer Zahl ("Du kommst nicht voran. (x2)"); leere Zeilen
   nie zusammen -- sie sind Abstand. `zeilen` von der neuesten an; die
   Zahl der Eintraege in `aus` zurueck, hoechstens `max`. */
typedef struct { const char *text; unsigned anzahl; } AnzeigeMeldung;
unsigned MeldungenZusammenfassen(const char *const *zeilen, unsigned n,
                                 AnzeigeMeldung *aus, unsigned max);

/* Was der Knopf `teil` der Symbolreihe (AnzMenue + i) tut, fuer den
   Tooltip; NULL fuer alles andere. */
const char *AnzeigeKnopfName(int teil);
/* Das Warnzeichen einer gefundenen Falle (sprites/symbole/falle.png),
   als Textur dieses Renderers; NULL, wenn es nicht geladen werden kann. */
struct SDL_Texture *AnzeigeFallenSymbol(struct SDL_Renderer *r);
/* Wie oft Kontextknoepfe neu erschienen und aufleuchteten -- die Naht fuer
   Tests: das Leuchten selbst vergeht in einer halben Sekunde. */
extern unsigned long KontextAufleuchten;
/* Welcher Knopf unter der Maus steht und seit wann -- die Anzeige zeigt
   seinen Namen nach einer halben Sekunde. -1 fuer keinen. */
extern int AnzeigeUeber;

/* Ein offenes Textfenster (L3, Schritt 1), Zelle fuer Zelle neu gesetzt an
   der Stelle, die LayoutFenster ihm gibt. Was weder Zeichen noch
   Kachelbild ist, kommt aus den Punkten seiner Leinwand, in den Farben
   des Fensters. */
void FensterZeichnen(struct SDL_Renderer *r, const LayoutTyp *l);
/* Der weiche Schatten an der Kante einer Liste, die dort weitergeht (oben
   oder unten), `h` Pixel tief, in der Tinte (rot, gruen, blau): im
   Rucksack, im Gespraech und in der Spielwahl. */
void KanteSchattieren(struct SDL_Renderer *r, LayoutRect q, int unten, float h,
                      unsigned char rot, unsigned char gruen, unsigned char blau);
extern unsigned long KreuzBilder;   /* gezeichnete Kreuze (ZurueckTaste), fuer Tests */
extern unsigned long FensterBilder;
/* Wie oft ein offenes Fenster ohne Leinwand gesetzt werden sollte. */
extern unsigned long FensterOhneLeinwand;

/* Text in Fensterpixeln, fuer einen Schirm, der keinen alten mehr hat (die
   Spielwahl). Dieselben Zeichen wie die Anzeige: eine Zelle zh/2 breit und
   zh hoch, aus der TrueType-Schrift, unter Kirchners Grafik aus seinem
   Satz. Hoechstens max Zeichen; die Zahl der gesetzten zurueck. */
unsigned SchriftSetzen(struct SDL_Renderer *r, float x, float y, float zh,
                       const char *s, unsigned max,
                       unsigned char rot, unsigned char gruen,
                       unsigned char blau);
/* Dasselbe mit einer Deckkraft (die Schadenszahl blendet aus). */
unsigned SchriftSetzenAlpha(struct SDL_Renderer *r, float x, float y,
                            float zh, const char *s, unsigned max,
                            unsigned char rot, unsigned char gruen,
                            unsigned char blau, unsigned char alpha);

/* Die Zeilen des fliessenden Fensters (Fliesstext, Anzeige.c), in Schrift
   der Zeilenhoehe `zeile` auf `breite` Pixel umbrochen: jede an fn, mit
   ihrer Art, die Zahl zurueck; 0, wenn das offene Fenster nicht fliesst.
   Eine Schmucklinie kommt mit dem Text des Autors und wird beim Setzen so
   oft wiederholt, wie sie in die Zeile passt. Fuer Tests. */
enum { FliessArtText, FliessArtMittig, FliessArtLinie, FliessArtLinieMittig,
       FliessArtAntwort, FliessArtBild, FliessArtBlock };
/* Eine Zeile eines Blocks (FliessArtBlock, FliessAbsatz.block) kommt mit
   ihren Zellen als Text -- ein Zeichen je Zelle -- und steht in einem
   Raster, das der ganze Block teilt: Zelle `von` der Quellzeile beginnt
   `x` Pixel rechts vom Textanfang, jede Zelle ist `zelle` breit, und
   Prosa darin hat hoechstens die Hoehe `schrift`. `spalten` Zellen ist
   der Block breit, `zeileVon` die erste Zelle dieser Zeile. Waehrend fn
   laeuft. */
typedef struct {
	float x, zelle, schrift;
	unsigned von, spalten, zeileVon;
} FliessBlockLage;
const FliessBlockLage *AnzeigeFliessBlock(void);
/* Was auf der Zeile eines Blocks steht, die fn gerade bekommt: Stuecke
   mit Lage (x ab Textanfang, Breite w) und Schrifthoehe h. Ein Bild aus
   Zeichen ist ein Stueck aus Zellen (fest), h ist dann die Hoehe einer
   Zelle. Spalten und Preislisten behalten die Schrift des Textes (hoechstens
   auf 85 % verkleinert); was nicht mehr neben das vorige passt, steht in
   einer Zeile darunter -- wie eine Tabelle am Handy. */
typedef struct {
	const char *text;
	float x, w, h;
	int fest, umgedreht, fuehrer, ziffern;
	float fuehrerVon;           /* Fuehrungspunkte ab hier bis x */
	unsigned zelle0;            /* fest: erste Zelle in der Zeile */
} FliessBlockStueck;
const FliessBlockStueck *AnzeigeFliessBlockStuecke(unsigned *n);
#define FliessBlockMindestens 0.85f
/* Ein Bild (FliessArtBild) kommt einmal, an seiner ersten Zeile, mit
   leerem Text; es belegt so viele Zeilen, wie es gesetzt hoch ist. */
unsigned AnzeigeFliessSatz(float zeile, float breite,
                           void (*fn)(void *ctx, const char *text, int art,
                                      unsigned nr), void *ctx);

/* Der Schnitt fuer die Taste an einem Formularknopf (FormElement.marke):
   Ziffern in den Ziffern der Anzeige, ein Buchstabe in der Textschrift. */
#include "Satz.h"
SatzSchnitt MarkenSchnitt(const char *marke);

#endif

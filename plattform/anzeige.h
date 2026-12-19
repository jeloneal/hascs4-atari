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

/* Welche Kacheln seit dem letzten Bild gezeichnet wurden: jeder Teil setzt hier ein, was er in das Bild schreibt; farbe_anzeige.c setzt nur diese farbig um
   und löscht die Marken danach (statt das ganze Bild mit seiner Kopie zu vergleichen). AnzeigeAllesFaellig: das ganze Bild wurde beschrieben. */
extern unsigned char AnzeigeFaellig[25][40];
#define KachelFaellig(ty, tx) (AnzeigeFaellig[ty][tx] = 1)
void AnzeigeAllesFaellig(void);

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

/* spielwahl.c: SpielwahlZeigen (Spielwahl.h), die Liste der Spiele vor dem Start, als Fenster der Engine */

/* anzeige.c: alles zusammen, aufgerufen vor jedem Warten auf eine Eingabe */
void AnzeigeZeigen(void);
void AnzeigeAlles(void);                                /* beim nächsten Mal alles neu zeichnen */
const AnzeigeZiel *AnzeigeBild(void);
int AnzeigeAufSchirm(void);
void AnzeigeLademeldung(const char *zeile1, const char *zeile2);   /* leerer Schirm mit zwei Zeilen Text in der Mitte, sofort gezeigt (Laden) */
void AnzeigeSpielordner(const char *ordner);           /* das Spiel ist geladen: seine Farben (FARBE.DAT), Ordner mit / am Ende */
const unsigned char *AnzeigePalette(void);              /* die Farben des Spiels im Farbmodus, sonst NULL */
void AnzeigeZeigerZeigen(int x, int y);                /* der Mauszeiger, schwarzweiß oder farbig */
void AnzeigeZeigerWeg(void);
extern int FeldFrage, FeldNah;                         /* auswahl.c: Marken über dem Spielfeld, solange das Spiel nach einem Feld fragt; liegen unter dem Zeiger */
void AuswahlZeigen(int x, int y);
void AuswahlWeg(void);
int AuswahlAnders(int x, int y);                       /* steht der Rahmen um ein anderes Feld als das unter x, y? */
void AnzeigePcFarbe(int ebenen);                        /* nur PC: Farbschirm im Speicher (HASCS_FARBE) */                             /* ab jetzt auf den echten Bildschirm (nur Atari) */
#endif

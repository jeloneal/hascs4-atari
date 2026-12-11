#ifndef KARTE_H
#define KARTE_H

/* Die Karte des Levels, wie der Spieler es kennt.
 *
 * Sie wird nicht mehr aus der Legende des Spiels gestempelt (vier mal vier
 * Pixel je Feld aus SystemSprite[35]), sondern von HASCS IV gezeichnet:
 * eine farbige Zelle je Feld, nach der Art des Bodens, ueber dem
 * Mono-Bild. Die Legenden der Spiele taugen dafuer nicht gleich gut --
 * in Agent des Herzogs haben Wand und Boden dieselbe Tintendichte, sieben
 * von sechzehn Punkten (gemessen 2026-10-06), in HASCS III sechzehn gegen
 * zwei.
 *
 * Gezeigt wird das Level genau einmal, auch ein zyklisches: was ausserhalb
 * liegt, ist Hintergrund. Man zieht die Karte mit gedrueckter Maustaste
 * und zoomt mit dem Rad um die Stelle unter dem Zeiger. */

#include "System.h"

typedef enum {
	KarteUnbekannt = 0,   /* nie gesehen */
	KarteWand,            /* weder begehbar noch durchsichtig */
	KarteBoden,           /* begehbar */
	KarteHindernis,       /* durchsichtig, nicht begehbar: Zaun, Baum */
	KarteWasser,
	KarteLava,
	KarteSumpf,
	KarteAussen           /* ausserhalb des Levels */
} KarteKlasse;

/* Was auf der Karte an (xl, yl) steht. Ausserhalb des Levels KarteAussen,
   ohne LevelKarte KarteUnbekannt. Liest nur. */
KarteKlasse KarteKlasseVon(int xl, int yl);

/* Die Karte zeigen und bedienen, bis der Spieler sie schliesst. */
void KarteZeigen(void);

/* Die Naht fuer Tests und den Puppet: oeffnen und schliessen ohne zu
   warten, ein Ereignis verarbeiten (0 heisst: die Karte schliesst sich),
   und wo ein Feld auf dem Schirm liegt. */
void KarteOeffnen(void);
void KarteSchliessen(void);
int  KarteEreignis(const EingabeTyp *e);
int  KarteOffen(void);

/* Zellgroesse in Fensterpixeln, und die Levelkoordinate am linken und
   oberen Rand des Kartenfensters. Alle Punkte hier sind Fensterpixel
   (PLAN-UI Schritt 7, L4) -- dieselben, in denen Eingabe() die Maus
   liefert, solange die Karte offen ist. */
float KarteZelle(void);
float KarteLinks(void);
float KarteOben(void);

/* Das Kartenfenster, ohne seinen Kopf. */
void KarteFenster(float *x, float *y, float *w, float *h);

/* Wo die Mitte des Feldes (xl, yl) im Fenster liegt. */
void KarteFeldMitte(int xl, int yl, float *px, float *py);

/* Welche Levelkoordinate unter dem Fensterpunkt (px, py) liegt, als
   Gleitkommazahl -- fuer den Test, dass Ziehen und Zoomen den Punkt unter
   dem Zeiger festhalten. */
void KarteSchirmZuLevel(float px, float py, float *xl, float *yl);

/* Die magische Sicht (Vision, Magic.c): die Karte, aber nur das Quadrat
   von n mal n Feldern ab (x0, y0) -- in Koordinaten, die bei einem
   zyklischen Level ueber die Naht reichen duerfen, x0 also auch negativ.
   Ziehen und Zoomen bleiben im Quadrat. KarteSchliessen beendet es. */
void KarteQuadratOeffnen(int x0, int y0, unsigned n);
void KarteQuadratZeigen(int x0, int y0, unsigned n);
extern unsigned KarteQuadrateGezeigt;   /* Testnaht: wie oft gezeigt */

#endif /* KARTE_H */

/* Farbe auf TT (640x480, 16 Farben, 4 Ebenen) und Falcon (640x480, 256 Farben, 8 Ebenen). Der Atari legt Farbbilder in verschränkten Ebenen ab:
   in jeder Punktzeile für je 16 Punkte `ebenen` Worte hintereinander, das erste Wort trägt Bit 0 der Farbnummer, das nächste Bit 1 und so fort; das höchste Bit eines Wortes ist der linke Punkt.
   Das Spielbild entsteht weiter schwarzweiß (anzeige.h); farbe_anzeige.c setzt es Kachel für Kachel auf den Farbschirm. */
#ifndef FARBE_H
#define FARBE_H
#include <stdint.h>

/* Der Farbschirm: basis zeigt auf das erste Byte der ersten Punktzeile des Spielbilds (640x400), die nächste beginnt `zeile` Bytes weiter. basis und zeile sind gerade. ebenen ist 4 oder 8. */
typedef struct { unsigned char *basis; unsigned zeile; int ebenen; } FarbZiel;

/* farbkachel.c */
/* Ein Bild aus 16x16 Farbnummern (Zeile um Zeile, je ein Byte, nur die unteren `ebenen` Bits zählen) in Ebenen umrechnen: planar bekommt 16 Zeilen zu je `ebenen` Worten,
   Wort j * ebenen + e ist Ebene e von Zeile j, in der Bytefolge des Rechners (das höchste Bit ist der linke Punkt). */
void PlanarAusFarben(const unsigned char farben[256], int ebenen, uint16_t *planar);
/* Ein so umgerechnetes Bild auf eine Kachel malen. p: das erste Byte der Kachel im Farbschirm (Kachel tx, ty: basis + ty * 16 * zeile + tx * 2 * ebenen). */
void PlanarZeichnen(unsigned char *p, unsigned zeile, int ebenen, const uint16_t *planar);
/* Eine Schwarzweiß-Kachel (32 Bytes, Zeile um Zeile zwei Bytes, wie im Schwarzweiß-Bild) zweifarbig malen: gesetzte Punkte in Farbe tinte, die anderen in Farbe papier. */
void ZweifarbigZeichnen(unsigned char *p, unsigned zeile, int ebenen, const unsigned char bits[32], unsigned tinte, unsigned papier);

/* farbzeiger.c: der Mauszeiger auf dem Farbschirm, Bild und Maske wie in eingabe.h: wo die Maske gesetzt ist, ein Punkt des Bildes in Farbe 1 (schwarz), sonst in Farbe 0 (weiß); ohne Maske bleibt der Punkt. */
void FarbZeigerZeigen(const FarbZiel *z, int x, int y);       /* Spitze auf Punkt x, y (0-639, 0-399); stand er schon, vorher wegnehmen */
void FarbZeigerWeg(const FarbZiel *z);                        /* wieder hinschreiben, was darunter stand; stand er nicht, nichts */
void FarbZeigerVergessen(void);                               /* der Schirm wurde neu gezeichnet */
#endif

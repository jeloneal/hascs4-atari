#ifndef BILDSCHIRM_H
#define BILDSCHIRM_H
#include "anzeige.h"
int BildschirmAn(AnzeigeZiel *z);     /* 1 und z gesetzt, wenn der Schirm steht; auf dem PC 0 */
void BildschirmAus(void);
/* Farbwahl vor BildschirmAn: 0 nach Monitor und den Dateien SCHWARZ.INF/FARBE16.INF, 1 schwarzweiß, 16 oder 256 Farben (256 nur am Falcon, am TT gibt es 16).
   HASCS4.PRG nimmt sie aus der Kommandozeile (Starter HASCS16.PRG, HASCS256.PRG). Ohne Farbmonitor bleibt es schwarzweiß. */
void BildschirmWahl(int farben);
extern int BildschirmProtokoll;      /* 1: am Falcon BILD.TXT schreiben (Modus, Bildadresse, Farben beim Umschalten), zur Fehlersuche mit NVDI */
void BildschirmPalette(const unsigned char *rgb);   /* im Farbmodus: 16 (TT) oder 256 (Falcon) Farben, je drei Bytes RGB */
/* Im Farbmodus bleibt z das Schwarzweiß-Bild im Speicher, und farbe_anzeige.c setzt es auf den Farbschirm (FarbeAktiv). */
#endif

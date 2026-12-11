/* farbe_anzeige.c: das Schwarzweiß-Bild farbig auf den Farbschirm */
#ifndef FARBE_ANZEIGE_H
#define FARBE_ANZEIGE_H
#include "anzeige.h"
#include "farbe.h"
void FarbeSchirm(const FarbZiel *z);                 /* ab jetzt in Farbe auf diesen Schirm */
int FarbeAktiv(void);
const FarbZiel *FarbeZiel(void);
const unsigned char *FarbeLaden(const char *ordner); /* FARBE16.DAT oder FARBE256.DAT des Spiels (Ordner mit / am Ende); die Palette (16 oder 256 x RGB) oder NULL */
void FarbeFreigeben(void);
void FarbeZeichnen(const AnzeigeZiel *bild, int alles, int spielfeld);    /* spielfeld 0: vor dem Spiel, Bilder nur in Fenstern */
#endif

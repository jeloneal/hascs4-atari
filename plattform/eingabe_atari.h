/* eingabe_atari.c: das nächste Ereignis von Tastatur oder Maus, vorher wird das Bild gezeigt. frist in Millisekunden, -1: ohne. 0 und EingabeEnde, wenn die Frist abläuft.
   Eine Taste setzt TastePfeil, TasteUmschalt, TasteZiffernblock und WaitInputCodepoint; Control-Q beendet das Programm. */
#ifndef EINGABE_ATARI_H
#define EINGABE_ATARI_H
#include "System.h"
int AtariEreignis(EingabeTyp *e, long frist);
unsigned long AtariMs(void);              /* Millisekunden seit dem Einschalten (200-Hz-Takt) */
int AtariKnopfGehalten(void);             /* Knöpfe, die jetzt gedrückt sind: Bit 0 links, Bit 1 rechts */
void AtariEingabeEnde(void);              /* Zeiger des VDI und Grenzen wiederherstellen */
#endif

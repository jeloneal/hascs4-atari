#ifndef HASCS4_CHARAKTER_H
#define HASCS4_CHARAKTER_H

#include "Global.h"

int CreateCharakter(SpielerTyp *Spieler);

/* Draw or erase the keyboard cursor in the attribute mask, on row 0..5.
   Exported so a test can look at what it actually puts on the screen: it
   used to invert the empty tile left of the plus, which is a solid black
   square and reads as a glitch rather than a cursor. */
void DrawChargenCursor(unsigned row, int on);

/* Die beiden Masken der Charaktererschaffung, jede fuer sich zeichenbar.
 *
 * Herausgeloest aus CreateCharakter, und nicht aus Ordnungsliebe: ihr
 * Layout war nicht pruefbar, solange es nur mitten in einer
 * Eingabeschleife entstand. Ein Vergleich um CreateCharakter herum
 * hilft nicht, weil dazwischen RestoreScreen() den ganzen Spielschirm
 * neu malt -- die Aenderungen der Maske gingen darin unter. */
void ChargenMaskeBasiswerte(const char *name, const unsigned *B,
                            unsigned anzB, unsigned VP);
void ChargenMaskeKlasse(const char *name);
/* Dieselben Masken als Formular (Formular.h): sel ist der Tastaturcursor,
   TY die gewaehlte Klasse. */
void ChargenFormBasiswerte(const char *name, const unsigned *B, unsigned anzB,
                           unsigned VP, unsigned sel);
void ChargenFormKlasse(const char *name, unsigned TY, int maennlich);

#endif

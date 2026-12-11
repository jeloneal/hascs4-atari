#ifndef HASCS4_GAME_H
#define HASCS4_GAME_H

#include "Global.h"

void MakeSichtBereich(int Force);
/* erzeugt Sichtbereich und zeigt ihn an */

/* Liefert 0, wenn das Ziel nicht existiert und der Spieler bleibt, wo er
   war (SpielerVersetzen). */
int Teleport(ParameterTyp *p);
/* teleportiert den Spieler samt Reittier */

/* Is the player close enough to the edge of a non-cyclic level to count as
   leaving it? The margin is Rules.OriginalSightMax -- the game's own
   sight range, not the one HASCS IV draws with. */
int AtLevelEdge(void);

/* Die Testtaste t: den Spieler auf die Schirmkachel (tx,ty) versetzen,
   wenn dort ein gezeigtes, begehbares Feld ohne Monster im Level liegt.
   FALSE, und der Spieler bleibt stehen, wenn nicht. */
int KlickTeleport(unsigned tx, unsigned ty);
/* Dasselbe fuer eine Sichtkachel (ein Klick nach Bedeutung, L6). */
int SichtTeleport(unsigned vx, unsigned vy);

void Info(ParameterTyp *p);
/* handle field parameter triggers (FDialog, FSound, FBild) */

/* Was das Feld unter dem Spieler tut (Falle, Teleport, Feldaenderung,
   Text, Bild, Ton) -- der Teil von DoGame nach jedem Schritt. */
void FeldBetreten(void);
void ZugNahrung(void);
void HungerFeldZehren(unsigned feldSpezial);

/* Welches Menuefeld eine Taste im Spiel anspricht (gross geschrieben),
   oder -1: < oder ( Leiter hoch, > oder ) runter, B oder / Besteigen,
   R Rucksack, K Karte, E Rasten, Esc das Systemmenue -- in der
   Reihenfolge, in der HandleClick die Felder versteht. Der Name eines
   Knopfs nennt seine Taste (AnzeigeKnopfName). */
int MenueFeldFuerTaste(char taste);

/* Ein Tastenbefehl im Spiel (Lew Palm, 2026-10-26: das ganze Spiel ohne
   Maus). Er setzt, was DoGame daraus macht: den Klick, den die Taste
   bedeutet (mt, mx, my), und ob sie keinen Zug kostet (keinZug). Was eine
   Wahl braucht (A mit mehreren Figuren, L), setzt das Werkzeug wie ein
   Klick auf seinen Knopf. */
void SpielTaste(char taste, BITSET *mt, unsigned *mx, unsigned *my,
                int *keinZug);

unsigned DoGame();
/* fÃ¼hrt Spiel durch bis Abbruch */

void InitGame(void);

/* One tick of a carried light burning down; LichtDauer 0 means the
   light has no limit and nothing happens. Exported for its test. */
void MinusLicht(GegenstandTyp *Hand);
void RingZehren(void);

#endif

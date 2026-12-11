#ifndef HASCS4_WEG_H
#define HASCS4_WEG_H

#include "compat.h"

/* Klicken und hinlaufen (ROADMAP, Click-to-Move).
 *
 * Ein Linksklick auf ein bekanntes Feld, das nicht neben dem Helden liegt,
 * sucht einen Weg dorthin, und die Spielschleife geht ihn Zug um Zug ab --
 * jeder Schritt ein ganzer Zug, Monster ziehen mit. Findet sich keiner,
 * bleibt es beim Original: ein Schritt in die Richtung des Klicks.
 *
 * Gesucht wird nur ueber Felder, die der Spieler kennt (LevelKarte), und
 * ohne Nebenwirkungen: kein Wurf des Spiels, keine Tuer geoeffnet. Ein
 * Feld mit Gegenstand oder einem Monster, das der Spieler sieht, liegt
 * nicht auf dem Weg (betreten hiesse angreifen oder aufheben), eine
 * geschlossene Tuer schon -- der Schritt dorthin oeffnet sie, wie ein
 * Klick es tut. Sumpf nur, wenn es anders nicht geht.
 *
 * Der Gang endet am Ziel oder, sobald etwas geschieht, das der Spieler
 * sehen sollte: ein Fenster, ein neues Monster im Blick oder eines
 * daneben, Schaden, eine Meldung, ein anderer Ort als erwartet (Falle, Teleport, Level), ein
 * Feld, das nicht mehr frei ist -- und bei jeder Eingabe. */

/* Ein Weg in Levelkoordinaten vom Spieler zu (zx, zy), ohne den Start:
   die Zahl der Schritte, 0 wenn es keinen gibt. Hoechstens `max` Schritte
   werden in wx/wy geschrieben; ein laengerer Weg gilt als keiner. */
unsigned WegSuchen(unsigned zx, unsigned zy, unsigned *wx, unsigned *wy,
                   unsigned max);

/* Ein Klick auf Sichtkachel (vx, vy): 1, wenn dorthin gegangen wird; 0,
   wenn es keinen Weg gibt (dann gilt der Klick des Originals, ein Schritt
   in die Richtung); -1, wenn es nur einen durch Lava, Wasser oder ein
   Hungerfeld gaebe -- dann geht er nicht, und die Meldung sagt warum. */
int WegStarten(unsigned vx, unsigned vy);
/* Der naechste Schritt als Sichtkachel neben dem Spieler, wie ihn ein
   Klick daneben gaebe; 0, wenn der Gang zu Ende ist -- am Ziel oder weil
   etwas geschehen ist. */
int WegWeiter(unsigned *vx, unsigned *vy);
int WegLaeuft(void);
void WegAbbrechen(void);
/* Warum der letzte Gang endete: "angekommen", "Meldung", "Schaden",
   "Monster", "Monster daneben", "Fenster", "Ort", "Level", "Feld",
   "Eingabe", "Klick". */
extern const char *WegGrund;

/* Wie lange zwischen zwei Schritten gewartet wird, damit das Gleiten zu
   sehen ist. */
#define WegTaktMs 110

/* Zwischen zwei Schritten warten, wie die Spielschleife es tut: 1 und der
   naechste Schritt in (mx, my), als Klick daneben; 0, wenn der Gang ohne
   Eingabe zu Ende ist; -1, wenn eine Taste ihn beendet hat -- sie steht
   in ch und gilt, wie sie kam; 2, wenn ein Klick ihn angehalten hat. Der
   Klick ist dann verbraucht: er haelt an, er lenkt nicht um (Lew Palm,
   2026-10-13). */
int WegEingabe(unsigned *mx, unsigned *my, BITSET *mt, char *ch);

#endif

#ifndef HASCS4_SPIELER_H
#define HASCS4_SPIELER_H


#include "Global.h"


void QuickSave(void);
void QuickLoad(void);
/* Laden aus dem Systemmenue: die Figur `name` lesen und ihr Level laden.
   Scheitert es, wird das gemeldet und die bisherige Figur bleibt, auch
   ihr Name. Liefert, ob geladen wurde. */
int SpielstandLaden(const char *name);

int ZaubernGelungen(void);

int RingAnlegen(GegenstandTyp *r);

void RingAblegen(GegenstandTyp *r);

int RuestungAnlegen(GegenstandTyp *r);

void RuestungAblegen(GegenstandTyp *r);

/* Führt die Spieleraktionen durch */
unsigned SpielerBewegung(unsigned x, unsigned y, BITSET t);

/* Puppet mode: direct world-coordinate interactions */
void NahAngriff(unsigned zx, unsigned zy);
void PuppetLevelWechsel(unsigned l);
void DoGegenstand(unsigned x, unsigned y);
void InfoMonster(unsigned mx, unsigned my);
/* Ein Tippen aus der Ferne auf eine Figur, die der Held sieht, die
   friedlich ist und spricht: ansprechen statt hinlaufen (Lew Palm,
   2026-10-23). DoGame fragt es vor WegStarten. */
int FigurAnsprechenStattHinlaufen(unsigned vx, unsigned vy);
/* Ein Tippen auf den Helden (Lew Palm, 2026-10-24): was hier geht -- jede
   offene Tuer daneben schliessen, Falle suchen, warten. Gibt zurueck, was
   SpielerBewegung danach bekommt (der Rechtsklick des Originals auf das
   Feld, oder fuer "Warten" der Klick auf ihn selbst), mit der Sichtkachel
   in vx/vy; 0 fuer nichts. */
BITSET HeldMenue(unsigned *vx, unsigned *vy);
/* Die Tasten des Heldenmenues (Lew Palm, 2026-10-26), jede wie HeldMenue:
   was SpielerBewegung bekommt, mit der Sichtkachel in vx/vy, oder 0.
   TuerSchliessenTaste: die eine offene Tuer daneben, bei mehreren fragt
   das Heldenmenue, ohne eine sagt es das. FalleSuchenFragen: "Wo suchst
   du?" und eine Richtung. AnsprechenTaste: die eine Figur im Blick, die
   redet, auch von weitem und feindlich; zahl sagt, wie viele es sind --
   bei keiner sagt es, dass niemand da ist, bei mehreren ist es 0 und der
   Aufrufer laesst waehlen. */
BITSET TuerSchliessenTaste(unsigned *vx, unsigned *vy);
BITSET FalleSuchenFragen(unsigned *vx, unsigned *vy);
BITSET AnsprechenTaste(unsigned *vx, unsigned *vy, unsigned *zahl);
/* Die Hand, die schiesst (eine Waffe mit Bit 1), die rechte zuerst, und
   ihr Teil der Anzeige; NULL, wenn keine. */
GegenstandTyp *SchussHand(int *teil);
/* Die Ziele des Zielmodus fuer art (ZielSchuss ...): Sichtkacheln dessen,
   was der Held sieht, die beste zuerst -- beim Schuss die feindlichen vor
   den friedlichen, dann nach Entfernung; er selbst nie. Liefert die Zahl. */
unsigned ZieleSammeln(int art, unsigned *vx, unsigned *vy, unsigned max);
/* Ein Ziel waehlen, ohne Maus wie mit ihr: Nummern 1-9 (obere Reihe),
   Tab und Umschalt+Tab, Pfeile und Ziffernblock fuehren das Kreuz (mit
   Umschalt fuenf Felder), Return oder taste nimmt, Esc bricht ab, ein
   Klick nimmt sein Feld. 1 mit der Sichtkachel in vx/vy, sonst 0. Ein
   Schuss beginnt auf dem vorigen Ziel (ZielVergessen loescht es). */
int ZielWaehlen(int art, char taste, unsigned *vx, unsigned *vy);
void ZielVergessen(void);
/* Ein Tippen auf ein Ding in der Hand, am Leib oder am Finger (Lew Palm,
   2026-10-24): was damit geht -- benutzen, in den Rucksack, auf den
   Boden. `teil` ist sein Teil der Anzeige (AnzHandRechts ...), den sie
   hervorhebt, waehrend es zielt oder abgelegt wird. */
void HandMenue(GegenstandTyp *g, int teil);
void Nimm(unsigned number);         /* equip/use backpack slot */
void Benutze(GegenstandTyp *r);     /* use equipped item */
void Wegwerfen(unsigned n);         /* remove backpack slot, shift down */

/* Zeichnet eine Seite der Schluesselbund-Liste (0-basiert) und liefert die
   Zahl der Seiten. Getrennt von der Eingabeschleife, damit ein Test das
   Ergebnis ansehen kann. */
unsigned ZeichneSchluesselbundSeite(unsigned seite);
/* Die Liste, bis ein Klick sie schliesst (aus der Rucksackmaske). */
void ZeigeSchluesselbund(void);

#endif /* HASCS4_SPIELER_H  */

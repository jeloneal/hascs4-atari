#ifndef HASCS4_MONSTER_H
#define HASCS4_MONSTER_H

#include "Global.h"

/* PrÃ¼ft, ob Monster m das Feld x, y betreten kann */
int MonsterFrei(MonsterTyp *m, unsigned xl, unsigned yl);

/* Monster m erhÃ¶ht Damage Schaden */
int HitMonster(MonsterTyp *m, unsigned Damage);
/* Dasselbe, und die Schadenszahl in der Farbe `art` (Global.h, ZahlArt);
   HitMonster ist ein gewoehnlicher Treffer. Ein Schaden von 0 zeigt sich
   als abgehalten. */
int HitMonsterArt(MonsterTyp *m, unsigned Damage, ZahlArt art);

/* Schutzwurf gegen Magie */
int MonsterSchutzwurf(MonsterTyp *m);

/* Monster pariert Angriff */
int MonsterParade(MonsterTyp *m, GegenstandTyp *w, unsigned Treffer);

/* Ist vom Feld Sichbereich[sx, sy] der Spieler zu sehen? */
int MonsterSiehtSpieler(unsigned sx, unsigned sy);

/* fÃ¼hrt Monsterbewegung durch */
void MonsterBewegung(void);

/* Kluge Wegfindung (Lew Palm, 2026-10-08). Ein Monster mit Intelligenz
   ab MonsterKlugAb, das den Spieler verfolgt, folgt einer Entfernungskarte
   um den Spieler statt der Luftlinie; darunter, und bei Intelligenz 0
   (nie gesetzt), laeuft es wie im Original. Ab und zu macht auch ein
   kluges Monster den alten, dummen Schritt -- je klueger, desto seltener.
   Ob, entscheidet eine Pruefsumme aus Monster, Ort und Zug, nie der
   Zufallsgenerator des Spiels: der wuerfelt Kaempfe, und die Wegsuche
   darf seine Folge nicht verschieben. */
#define MonsterKlugAb 4
/* MonsterKlassisch (1: alle wie im Original) steht in Global.h, weil
   das Systemmenue und Puppet ihn lesen, auch wo Monster.c fehlt. */
extern unsigned long MonsterUmwege;     /* dumme Schritte kluger Monster */
extern unsigned long MonsterKlugeSchritte;

/* notwendig zum Erneuern des Sichtbereiches */
void KeineMonsterBewegung(void);


#endif /* HASCS4_MONSTER_H */

#ifndef HASCS4_MONSTERWERTE_H
#define HASCS4_MONSTERWERTE_H

/* Die Werte eines Monsters, die HASCS IV kennt und die alten Spiele nicht
 * (Lew Palm, 2026-10-08). Den Anfang macht die Intelligenz, 1 bis 20; aus
 * ihr folgt, wie klug ein Monster seinen Weg sucht. Weitere Werte kommen
 * als weitere Spalte dazu, nicht als neues Format: ein Level traegt die
 * Anzahl und die Werte, und ein Leser ergaenzt, was eine aeltere Datei
 * noch nicht kannte, aus der Tabelle.
 *
 * Die alten Spiele nennen keine solchen Werte. Fuer sie steht jedes
 * Monster des Korpus in monster/werte.tsv: Spiel (das oberste
 * Verzeichnis, oder * fuer alle), Name, dann ein Wert je Spalte. Die
 * Zeile des Spiels geht der allgemeinen vor -- derselbe Name kann in zwei
 * Spielen etwas anderes sein. Der Lader setzt die Werte beim Laden; das
 * laufende Spiel liest nur das Feld. */

#include "Global.h"

/* Laedt die Tabelle fuer das aktive Spiel (ActiveGameDir), wenn sie nicht
   schon fuer dieses geladen ist. Gibt die Zahl der Zeilen zurueck, die
   fuer das Spiel gelten. */
int MonsterWerteTabelle(const char *pfad);

/* Steht der Name in der Tabelle? Dann der Wert in *out und nicht 0. */
int MonsterWertAusTabelle(const char *name, unsigned wert, unsigned *out);

/* Setzt die Werte eines Monsters, die noch 0 sind, aus der Tabelle; was
   die Tabelle nicht nennt, bekommt MonsterWertVorgabe und wird gezaehlt. */
void MonsterWerteSetzen(MonsterTyp *m);
/* Alle Monster des geladenen Levels und die Vorlagen. */
void MonsterWerteAllerSetzen(void);

/* Wo die Tabelle liegt; Tests setzen eine eigene. */
extern const char *MonsterWertePfad;
/* Namen, die beim Laden ersetzt werden (Spiel oder '*', alt, neu). */
extern const char *MonsterNamenPfad;

#define MonsterIntelligenzVorgabe 5
extern unsigned long MonsterWerteOhneTabelle;

#endif

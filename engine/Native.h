#ifndef NATIVE_H
#define NATIVE_H

#include <stddef.h>

/* The native HASCS IV format.
 *
 * The three old formats are what the loaders read; this is what HASCS IV
 * writes. It is being built from the inside out, and `Rules` comes first on
 * purpose: the plan's reason for writing the native writer before there is
 * anything to read is that it is the test of whether the model is closed. A
 * field that cannot be written and read back fails a test today rather than
 * surfacing in the second year.
 *
 * Every native file carries a magic and a format version in its head, so a
 * reader handed the wrong file **refuses** rather than deciding what the
 * bytes might mean. That is the rule the plan names as the protection for
 * the riskiest step of all -- the level format, which is the only thing here
 * that will ever touch data belonging to a player.
 */

#define NativeMagic   "hascs4"
/* 2: an item carries its resolved ring effect (RingStatus, RingSonder,
   RingWertNr, RingWertUm) beside SpriteBank.
   3: and what it does when used (WirkArt, WirkWert). A reader handed an
   older file refuses it rather than reading the words one place short. */
/* 5: Namen stehen in voller UTF-8-Breite statt in den 21 Bytes des
   Atari-Datensatzes.
   6: ein Spiel bringt alles in HASCS IVs eigener Form mit -- Muster und
   Datentabellen nativ, Dialoge und Inschriften in UTF-8 --, und
   game.json sagt im Feld "format", was davon noch eine Frage an Fmt ist
   (NativeFormatLesen). Ein Spiel der Version 5 lud seine Muster im
   falschen Format, sobald es aus HASCS I kam, und wird neu konvertiert. */
#define NativeVersion 6

/* Das Levelformat zaehlt fuer sich, weil es als einziges Daten eines
   Spielers traegt und deshalb eine aeltere Fassung weiter lesen muss.
   6: ein Monster traegt seine Werte (MonsterWerte.h), als Anzahl und
   Werte -- ein spaeterer Wert verlaengert die Liste, er braucht keine
   neue Version. Eine Datei der Version 5 wird gelesen, und ihre Monster
   bekommen die Werte aus der Tabelle. */
/* 7: und welche Form der Kopf hatte, aus dem LevelSpezial stammt
   (LevelKopfAlt) -- ComputeLevelFlags fragt es, wenn ein Dialog einen
   Kopfwert aendert. Eine Datei der Version 5 oder 6 bekommt die Form,
   die das Spiel im Ganzen hat. */
/* 8: die Gegenstaende sind nach den Regeln vom 2026-10-17 abgeleitet
   (Teleport mit Reichweite, Zaehler und Magie von HASCS I); das Format
   ist das von 7. Eine aeltere Kopie wird beim Laden geheilt
   (AlteGegenstaendeAbgleichen). */
/* 9: HASCS-II-Stab, -Phiole und -Licht stehen in HASCS IVs Feldern
   (Fmt.ItemWorteHascsII); eine aeltere Kopie eines HASCS-II-Spiels wird
   beim Laden umgestellt (AbleitungDreiHeilen). */
#define NativeLevelVersion    9
#define NativeLevelVersionAlt 5   /* die aelteste, die noch gelesen wird */
/* Welche Version SaveLevelNative schreibt -- nur Tests setzen sie
   zurueck, um eine Datei von gestern zu erzeugen. */
extern unsigned NativeLevelSchreibVersion;

/* Write `Rules` to path. Returns non-zero on success.
   The record holds no pointers, which is what makes this possible at all. */
int SaveRulesJSON(const char *path);

/* Read a rules file into `Rules`. Returns non-zero on success, and on
   failure leaves `Rules` exactly as it found it -- a half-filled rule set is
   worse than none, because the game would run by it. */
int LoadRulesJSON(const char *path);

/* Warum das letzte LoadRulesJSON abgelehnt hat, in Worten fuer einen
   Spieler; leer nach einem gelungenen. */
const char *NativeFehlerText(void);

/* --- the native level format ------------------------------------------ */

/* The one part of this that will ever touch data belonging to a player, and
   the reason every file here carries a magic and a version: a level read
   wrong does not crash. The game carries on with plausible nonsense, on a
   level the player has already visited, which is the worst way for a format
   to be wrong.

   Layout, little-endian and written byte by byte so it does not depend on
   this machine:

     "HL4\n"  u16 version
     u16 breite, hoehe            the level's own size, not the capacity
     u16 spezial[10]              raw, exactly as the loaders leave them
     u16 benutzerNummer
     char name[21], sprites[21]
     u16 nGegen, nMonster, nParameter
     tiles, run-length encoded:   u16 runs, then runs x (u16 count, u16
                                  feld, u16 spezial)
     then the entity arrays, field by field

   The grid is run-length encoded because a level is mostly one tile repeated
   and the raw form would be 160 KB of it. Everything else is written out
   name by name, for the same reason Rules is. */
int SaveLevelNative(const char *path);

/* Read one back into the world globals. Returns non-zero on success; on
   failure the world is left as it was found rather than half-filled. */
int LoadLevelNative(const char *path);
/* Ob diese Bytes eine Levelkopie sind, die LoadLevelNative liest (Magic
   und eine Version, die er kennt). */
int NativeLevelLesbar(const void *daten, size_t laenge);
/* Welche Version der zuletzt gelesene Level hatte. */
extern unsigned NativeLevelGelesen;

/* --- Muster und Datentabellen --------------------------------------- */

/* Eine native Musterdatei: dieser Kopf, dann die vier Baenke
   (FelderSprite, MonsterSprite, SystemSprite, GegenSprite) zu je
   MaxSprites Bildern in der Byteform der alten Dateien. Es sind die
   Baenke, wie sie nach dem Laden des alten Spiels im Speicher standen --
   auch die, die HASCS I und II nicht selbst liefern --, sodass ein
   natives Spiel nicht mehr fragt, aus welcher Generation es kommt.
   Der Kopf: "HS4\n", dann Version, Bankzahl und Bilder je Bank als u32
   little-endian. LoadOrSaveSprites (Disk.c) liest und schreibt sie. */
#define NativeMusterMagic     "HS4\n"
#define NativeMusterVersion   1
#define NativeMusterKopfBytes 16
int  NativeMusterKopfPruefen(const unsigned char *kopf, size_t n);
void NativeMusterKopfSchreiben(unsigned char *kopf, size_t n);

/* Die Datentabellen eines Mustersatzes: Felder[], die Monster- und
   Gegenstandsklassen, aus denen der Editor setzt, und die Waffen- und
   Ruestungstabellen von HASCS I -- Feld fuer Feld, mit den
   Entitaetsschreibern des Levelformats. Sie liegt unter dem Namen der
   alten DAT, weil ein Level seinen Satz beim Namen nennt.
   LoadDatNative liefert 1 (gelesen), 0 (keine native Datei -- der alte
   Leser ist dran) oder -1 (eine native Datei, die nicht stimmt). */
int SaveDatNative(const char *dir, const char *name);
int LoadDatNative(const char *dir, const char *name);

/* Was in game.json unter "format" steht, nach Fmt: welche Form die
   Dialoge haben (Zeilen oder Token) und wie die Kopfwoerter der Level
   liegen. Setzt Fmt.Nativ. Liefert 0, wenn das Feld fehlt -- dann ist
   es ein Spiel einer aelteren Fassung und muss neu konvertiert werden. */
int NativeFormatLesen(const char *dir);

/* --- the text table ---------------------------------------------------- */

/* The third thing a native game is made of, after its rules and its levels.
   Where the texts come from is a per-generation question today -- an INI
   file, a plaintext file, or dialog 1000 -- and a native game answers it
   once, by shipping them. */
int SaveTextsJSON(const char *path);
int LoadTextsJSON(const char *path);

/* --- a whole game ------------------------------------------------------ */

/* Write the currently active game out as a native HASCS IV game.
 *
 *   <dir>/game.json     magic, version, title, where the pieces are
 *   <dir>/rules.json    what it plays by
 *   <dir>/texts.json    its text table, shipped rather than derived
 *   <dir>/SYSTEM/       the sprite and data files, copied as they are
 *   <dir>/MAPS/MAP.NNN  every level, in the native level format
 *   <dir>/DIALOGE/      every dialog, decoded to source
 *
 * The directory layout is the one the path globals already expect, because
 * the native format is a statement about what is *in* the files rather than
 * a new protocol for finding them. The sprites and the DAT are assets and
 * are copied verbatim; converting those is not what this is for.
 *
 * Returns non-zero on success. The game must be loaded far enough that its
 * texts are in Text[] -- the caller is the one that knows how they got
 * there. */
int SaveGameNative(const char *dir);

/* Read <dir>/game.json. Returns non-zero and fills the fields it is given
   (any of them may be NULL) when the directory holds a native game. Used by
   the catalogue to recognise one. */
int NativeGameInfo(const char *dir, char *title, size_t titleSize,
                   char *spr, size_t sprSize, char *dat, size_t datSize);

#endif /* NATIVE_H */

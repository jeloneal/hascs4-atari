#ifndef PUPPET_H
#define PUPPET_H

#include <stdio.h>
#include "compat.h"
#include "System.h"

/* Global puppet mode state */
extern int PuppetMode;
extern char PuppetDir[256];
extern unsigned PuppetTimeout; /* seconds, 0 = infinite, default 30 */

/* Was ein Programm ausser dem Spiel in state.txt schreiben will: der
 * Editor setzt es (editor_* -- Level, Modus, Benutzernummer). Puppet.c
 * weiss nicht, was ein Editor ist; es ruft das am Ende des Zustands. */
extern void (*PuppetZustandZusatz)(FILE *f);

/* Initialize puppet directory (create it, set PuppetMode=1). */
void PuppetInit(const char *dir);

/* Clean shutdown. */
void PuppetShutdown(void);

/* Called from WaitInput when PuppetMode is active.
 * Dumps frame PNG, writes state, polls for command file.
 * Sets the WaitInput output parameters.
 * Returns 1 if a command was processed, 0 on timeout/quit, and 2 when
 * real input arrived while it waited for one -- a key or a click, in the
 * browser from a finger or the on-screen keyboard. The caller then takes
 * it the way it would without a puppet. */
int PuppetWaitInput(unsigned *x, unsigned *y, BITSET *b, char *ch,
                    int WarteZeit);

/* Dasselbe fuer Eingabe(): ein rohes Ereignis aus cmd.txt. KEY, CLICK und
 * RCLICK wie gewohnt (ein Klick wird Druck und Loslassen); dazu
 * "DRAG x1 y1 x2 y2" -- anfassen, ziehen, loslassen -- und
 * "WHEEL n x y" -- n Rastungen, positiv hinein. 0 bei Ablauf oder QUIT,
 * 2 bei echter Eingabe wie PuppetWaitInput. */
int PuppetEingabe(EingabeTyp *e);

/* Was der Spieler sieht: das praesentierte Bild, zurueckgelesen -- also
 * samt Kachelebene, Licht und allem, was auf der GPU entsteht. Der einzige
 * Abzug, den es gibt.
 *
 * Daneben stand einmal dump_color_framebuffer_png, das sich aus der
 * Mono-Flaeche und den Farbsprites ein zweites Bild baute und
 * SceneRenderWorld nie rief. Zwei Bilder, von denen nur eines das des
 * Spielers ist -- und das falsche sah aus wie ein Beleg. */
int dump_screen_png(const char *path);

/* Write the state file. Exposed so a test can read it while it is being
   written; the engine calls it only from PuppetWaitInput. */
void PuppetWriteState(void);

/* Reset the internal frame counter (for tests). */
void puppet_frame_reset(void);

#endif /* PUPPET_H */

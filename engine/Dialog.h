#ifndef DIALOG_H
#define DIALOG_H

/*
   Dialogbehandlung von HASCS III

   written by A. Kirchner, Version 0.92  21.08.93
                                   1.20  12.06.94

   Dialogsyntax:
   <Ausgabe-String>                         Textausgabe
   #END                                     Ende
   #INPUT                                   Eingabe
   #GOTO <Var>                              Verzweigung
   #LABEL <Var>                             Sprungmarke
   #IF <Ausdruck> THEN <Kommando>           Bedingungsabfrage
   #WINDOW <Var>, <Var>, <Var>, <Var>       FenstergrÃ¶Ãe (x, y, w, h)
   #LET <Var> = <Ausdruck>                  Zuweisung
   #WAIT <Var>                              Warten (Zeit, Taste)
   #PICTURE <String>                        Bild anzeigen
   #SELECT <Var>, <Var>, <Var>              Objekt(e) selektieren
   #AIM                                     Spielerselektion
   #COPY                                    Objekt(e) kopieren
   #DELETE                                  Objekt(e) lÃ¶schen
*/

#include "Global.h"


#define IniDialog    1000
#define FelderDialog 1001
#define ConfigDialog 1002

extern unsigned DialogErrorCount;

int LoadDialog(unsigned n, int coded);

/* Ob Dialog n die Variable SPIELER.LERNEN benutzt -- als Variable im
   Tokenstrom, nicht als Wort einer Ausgabezeile. Geladen wie DoDialog es
   tut: unverschluesselt, sonst verschluesselt (XDIALOG). */
int DialogBenutztLernen(unsigned n);
/* Ob das aktive Spiel einen Lehrmeister hat: einen Dialog, der einen
   gesparten Aufstieg einloest -- V2-Aktion 17 (DLern) in HASCS I/II,
   SPIELER.LERNEN in HASCS III. Geht jeden Dialog in DiaPath durch. Nur
   dann fragt HASCS IV beim Aufstieg (Lew Palm, 2026-10-15). */
int LehrmeisterImSpiel(void);
/* Welcher Dialog es war (0: keiner) -- fuer Test und Bericht. */
extern unsigned LehrmeisterDialog;

void ExecuteDialog();

/* Translate the program LoadDialog last produced into the common dialog
   form. One instruction per source line, in order, and a block for every
   label.

   A label's block is the line AFTER the `#LABEL n` line, not the label line
   itself: NewLabel remembers the position past the label number and
   ExecuteDialog calls NextLine() after every command, so a jump resumes on
   the following line and anything sharing the label's line is unreachable.
   Nothing in the corpus shares one -- 473 labels across 233 dialogs, checked
   by test_nothing_shares_a_line_with_a_v3_label -- but the translation
   reproduces the rule rather than relying on that.

   The caller owns the result and frees it with IRFree. */
struct DialogProgram *V3DialogToIR(void);

/* Run a translated dialog. ExecuteDialog is this with the prologue and
   epilogue around it. */
void ExecuteDialogIR(struct DialogProgram *p);

/* The token-walking executor this replaced, kept only so one test can put
   the two side by side over the corpus. Nothing in the engine calls it. */
void ExecuteDialogTokens(void);

/* The two halves ExecuteDialog wraps around a run, so a test that drives
   ExecuteDialogIR directly starts and finishes the same way. */
void DialogPrologueForTest(void);
void DialogEpilogueForTest(void);

void DoDialog(unsigned n);

void DoMonsterDialog(unsigned n, MonsterTyp *m);

void DoGegenstandDialog(unsigned n, GegenstandTyp *g);

void DoParameterDialog(unsigned n, ParameterTyp *p);

int SaveDialog(unsigned n, int coded);

/* --- dialogs the loader writes rather than reads ---------------------- */

/* HASCS I keeps rules in code that the later generations keep in dialogs:
   its death and revival, its intro, its ending. The loader writes those out
   as dialog source and registers them under the numbers the engine already
   asks for, so nothing downstream has to know which store a piece of
   narration or a rule came from. The source is copied; the caller keeps
   ownership of what it passes.

   Registered against the *game*, not the cache: ActivateGame clears the
   registry, because a generated dialog states one game's rules and serving
   it to the next is the mistake the dialog cache made with languages. */
void RegisterGeneratedDialog(unsigned n, const char *source);
void ClearGeneratedDialogs(void);
/* The source registered for n, or NULL. For tests and for the loader's own
   "did I already write this one" question. */
const char *GeneratedDialogSource(unsigned n);

void ShowPicture(unsigned n, int New);

/* Oracle test helpers */
unsigned long RawLoadDialog(unsigned n, int coded, char *out, unsigned long max_size);
/* The tokenized program LoadDialog last produced -- what the executor would
   actually run, cache and all. Copies at most max bytes and returns the real
   length. */
unsigned long TestDialogProgram(char *out, unsigned long max);
/* The buffer the executor reads the running program from -- so a test can
   ask whether whoever owns it still does. */
const void *TestDialogPuffer(void);
int TestTokenize(char *input, char *output, unsigned long *out_len);
/* Dasselbe mit einem Ausgabepuffer von out_size Bytes: liefert 0, wenn
   das Programm nicht hineinpasst. */
int TestTokenizeN(char *input, char *output, unsigned long out_size,
                  unsigned long *out_len);

#endif /* DIALOG_H */


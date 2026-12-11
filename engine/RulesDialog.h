#ifndef RULESDIALOG_H
#define RULESDIALOG_H

#include "Global.h"   /* TextRefTyp */

/* The rules the older generations kept in engine code, written out as dialog
   source.

   HASCS III hands death, intro and ending to dialogs; HASCS I had no dialog
   for them and kept them in HASCS.MOD. Under HASCS IV the loader writes what
   `Rules` says into dialog source and registers it under the number the
   engine already asks for, so the running game has one mechanism for all
   three generations -- and so a native HASCS IV game can ship its own rule
   as a dialog rather than as a record the engine has to know about.

   The source is generated from `Rules`, never from the game version: change
   a number in `Rules` and the generated dialog says the new number. */

/* Write the death-and-revival rule in `Rules.Revive` as dialog source.
   Returns the length written, or 0 if it does not fit.

   The contract with the engine is the one HASCS II and III already use:
   the dialog clears `STot` when the character comes back and leaves it set
   when he does not. Everything else it does itself. */
unsigned RulesDeathDialogSource(char *out, unsigned size);

/* Write a piece of narration that lives in an inscription as dialog source.
   HASCS I keeps its intro and its ending there; the later generations keep
   them in dialogs, and this is what makes the two the same thing.
   Returns the length written, or 0 if there is no such inscription. */
unsigned RulesNarrationDialogSource(TextRefTyp t, char *out, unsigned size);

/* Register every dialog this game's rules imply. Called once per game, after
   `Rules` is filled and the paths are set. */
void RegisterRulesDialogs(void);

#endif /* RULESDIALOG_H */

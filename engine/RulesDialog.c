/* The rules the older generations kept in engine code, as dialog source.
 *
 * See RulesDialog.h for why. In short: HASCS III asks a dialog what death
 * means; HASCS I had the answer in HASCS.MOD. Under HASCS IV the loader
 * writes the answer out, so there is one mechanism rather than two.
 *
 * Everything here reads `Rules`, never the game version. A number changed in
 * Rules is a number changed in the generated dialog, which is the property
 * that makes this a conversion rather than a second implementation.
 */
#include "compat.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#include "RulesDialog.h"
#include "Global.h"
#include "Dialog.h"
#include "Disk.h"
#include "System.h"   /* Error */

/* How big a generated source can get. Two inscriptions go into the death
   rule, each up to MaxInschrift + 1 lines of 60 characters plus the "*|"
   marker and a newline, and the rule itself is under a kilobyte of text.
   Stated as a computation rather than a round number, so it follows the
   limit it depends on. */
#define NarrationBytes ((MaxInschrift + 2) * 64)
#define RulesSourceMax (2 * NarrationBytes + 4096)

/* Append to a bounded buffer, reporting overflow once at the end rather than
   truncating in silence. */
typedef struct { char *buf; unsigned size, len; int over; } Sink;

static void Put(Sink *s, const char *text)
{
	unsigned n = (unsigned)strlen(text);
	if (s->len + n + 1 > s->size) { s->over = 1; return; }
	memcpy(s->buf + s->len, text, n);
	s->len += n;
	s->buf[s->len] = '\0';
}

static void PutF(Sink *s, const char *fmt, ...)
{
	char line[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	Put(s, line);
}

/* A piece of narration, inlined as dialog output lines.
 *
 * An output line in dialog source sizes the window -- the tokenizer takes
 * the widest and the count -- which is what DoInschrift did by hand. Lines
 * starting with '*' alone or with '-' are skipped, because that is what
 * DoInschrift does and the ordered output is what gets compared. */
static void PutNarration(Sink *s, TextRefTyp t)
{
	unsigned i;

	if (t.Source != TextInscription) return;
	if (!LoadInschrift(t.Nummer)) return;
	for (i = 1; i <= InschriftZeilenZahl; i++) {
		const char *line = Inschrift[i];
		if (line[0] == '*' && line[1] == '\0') continue;
		if (line[0] == '-') continue;
		/* Every line goes through the literal marker, not just the
		   ones that need it. A rule that fires sometimes is a rule
		   somebody forgets: "# # # # ..." in Der Daemon von Szaranor
		   would read as a command line, and "*" as a comment. */
		Put(s, "*|");
		Put(s, line);
		Put(s, "\n");
	}
}

unsigned RulesDeathDialogSource(char *out, unsigned size)
{
	Sink s;
	const ReviveTyp *r = &Rules.Revive;
	unsigned k;

	s.buf = out; s.size = size; s.len = 0; s.over = 0;
	if (size == 0) return 0;
	out[0] = '\0';

	Put(&s, "* HASCS IV: die Todesregel dieses Spiels, aus Rules.Revive\n"
		"* erzeugt. Der Vertrag ist der, den HASCS II und III schon\n"
		"* benutzen: STot bleibt gesetzt, wenn der Charakter nicht\n"
		"* zurueckkommt, und wird geloescht, wenn er es tut.\n");

	/* Der Preis, und die beiden Bedingungen. */
	PutF(&s, "#LET A := SPIELER.GRAD * %u\n", r->GoldPerGrad);
	Put(&s, "#IF SPIELER.GRAD < 2 THEN GOTO 90\n");
	Put(&s, "#IF SPIELER.GOLD < A THEN GOTO 90\n");

	/* --- Wiederbelebung --- */
	PutNarration(&s, r->ReviveText);
	if (r->XPDivisor > 1) {
		PutF(&s, "#LET SPIELER.EP := SPIELER.EP / %u\n", r->XPDivisor);
		PutF(&s, "#LET SPIELER.EPNEXT := SPIELER.EPNEXT / %u\n",
		     r->XPDivisor);
	}
	Put(&s, "#LET SPIELER.GOLD := SPIELER.GOLD - A\n");
	if (r->GradLoss)
		PutF(&s, "#IF SPIELER.GRAD > %u THEN SPIELER.GRAD :="
			 " SPIELER.GRAD - %u\n", r->GradLoss, r->GradLoss);

	/* Der TPMax-Wurf. Die beiden Arme brauchen einen Sprung: als zwei
	   Bedingungen hintereinander saehe der zweite den schon verringerten
	   Wert und setzte 10 - 5 auf 1. */
	PutF(&s, "#LET B := %d\n", r->TPMaxLoss.Base);
	for (k = 0; k < r->TPMaxLoss.Dice; k++)
		PutF(&s, "#LET B := B + ZUFALL(%u)\n", r->TPMaxLoss.Sides);
	Put(&s, "#IF SPIELER.TPMAX > B THEN GOTO 30\n"
		"#LET SPIELER.TPMAX := 1\n"
		"#GOTO 31\n"
		"#LABEL 30\n"
		"#LET SPIELER.TPMAX := SPIELER.TPMAX - B\n"
		"#LABEL 31\n"
		"#LET SPIELER.TP := SPIELER.TPMAX\n");

	if (r->MinNahrung)
		PutF(&s, "#IF SPIELER.NAHRUNG < %u THEN SPIELER.NAHRUNG :="
			 " %u\n", r->MinNahrung, r->MinNahrung);

	/* Alles ausser dem Geschlecht faellt ab. */
	PutF(&s, "#LET SPIELER.STATUS := SPIELER.STATUS & %u\n",
	     (unsigned)SMann);

	if (r->ClassStatLoss) {
		static const struct { unsigned klasse; const char *attr; }
		Cost[] = {
			{ SKrieger,    "ST" },
			{ SAbenteurer, "GE" },
			{ SMagier,     "IN" },
			{ SPriester,   "ZT" },
		};
		for (k = 0; k < sizeof Cost / sizeof *Cost; k++) {
			unsigned label = 41 + k;
			PutF(&s, "#IF SPIELER.KLASSE & %u = 0 THEN GOTO %u\n",
			     Cost[k].klasse, label);
			PutF(&s, "#IF SPIELER.%s > 1 THEN SPIELER.%s :="
				 " SPIELER.%s - 1\n",
			     Cost[k].attr, Cost[k].attr, Cost[k].attr);
			PutF(&s, "#LABEL %u\n", label);
		}
	}

	/* Zurueck ins Spiel, zuletzt -- dort, wo das Original sein LoadLevel
	   hat. Die Stelle ist nicht kosmetisch: geladen wird, nachdem der
	   Status abgeraeumt ist, und was dabei an Sichtweite uebrig ist
	   entscheidet, welche Felder als bekannt markiert werden.

	   #TELEPORT ist die Klammer um drei Schritte: altes Level sichern,
	   Charakter schreiben, Ziel laden. Das Original stellt sie nicht
	   nebeneinander, sondern sichert ganz am Anfang -- und weil das
	   Sichern eines Levels drei Zufallszahlen fuer seinen Schluessel
	   zieht, kommt der TPMax-Wurf danach aus einer anderen Stelle der
	   Folge. Gemessen: ein Punkt Unterschied, sonst nichts. Das ist die
	   einzige Abweichung, und sie ist in
	   test_the_generated_death_rule_leaves_the_world_the_engine_rule_does
	   festgenagelt. */
	if (r->ToStartField)
		PutF(&s, "#TELEPORT SPIELER.STARTX SPIELER.STARTY %u\n",
		     r->TargetLevel);
	else
		PutF(&s, "#TELEPORT SPIELER.X SPIELER.Y %u\n", r->TargetLevel);
	Put(&s, "#END\n");

	/* --- kein Zurueck --- */
	Put(&s, "#LABEL 90\n");
	PutNarration(&s, r->FinalDeathText);
	Put(&s, "#END\n");

	if (s.over) {
		Error("Todesregel passt nicht in den Puffer", 1);
		return 0;
	}
	return s.len;
}

unsigned RulesNarrationDialogSource(TextRefTyp t, char *out, unsigned size)
{
	Sink s;

	s.buf = out; s.size = size; s.len = 0; s.over = 0;
	if (size == 0) return 0;
	out[0] = '\0';

	Put(&s, "* HASCS IV: eine Inschrift als Dialog.\n");
	PutNarration(&s, t);
	Put(&s, "#END\n");
	if (s.over) {
		/* Not "there is no such inscription" -- this one exists and
		   did not fit, and a silent 0 would lose it without a word. */
		Error("Erzeugter Dialog passt nicht in den Puffer", 1);
		return 0;
	}
	return s.len;
}

/* Turn a TextRef that names an inscription into one that names a generated
   dialog, so the running game asks the same question for every generation. */
static void GenerateNarration(TextRefTyp *ref, unsigned dialogNr)
{
	char source[NarrationBytes + 256];

	if (ref->Source != TextInscription) return;
	if (RulesNarrationDialogSource(*ref, source, sizeof source) == 0)
		return;   /* no such inscription -- leave the ref alone */
	RegisterGeneratedDialog(dialogNr, source);
	ref->Source = TextDialog;
	ref->Nummer = dialogNr;
}

void RegisterRulesDialogs(void)
{
	char source[RulesSourceMax];

	/* Intro and ending: the numbers the later generations already use,
	   so Start.c asks for the same thing whatever it is playing. */
	GenerateNarration(&Rules.IntroText, 0);
	GenerateNarration(&Rules.VictoryText, 998);

	if (!Rules.Revive.Enabled) return;
	if (RulesDeathDialogSource(source, sizeof source) == 0) {
		/* The game would lose its death rule and say nothing. */
		Error("Todesregel konnte nicht erzeugt werden", 1);
		return;
	}
	RegisterGeneratedDialog(Rules.DeathText.Nummer, source);
}

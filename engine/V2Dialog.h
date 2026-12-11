#ifndef V2DIALOG_H
#define V2DIALOG_H

/*
   HASCS I/II Dialog Parser and Executor

   Faithful C port of the Modula-2 dialog system from
   HASCSKOM.MOD and HASCSDIS.MOD (HASCS II v2.04).

   The HASCS II dialog format is a line-based text format with
   46 action codes for game logic. Files come in two variants:
   - Binary (DIALOG.NNN): 4-byte header + ReadBlock-encrypted text
   - Plaintext (T_DIA.NNN / tkom.NNN): raw text

   Both decrypt/parse to the same T_DIA text format.
*/

#define V2_MAX_DIALOG 200

typedef struct {
	unsigned Nummer, next, Aktion;
	unsigned FeldX, FeldY, FeldNummer; /* action params (CASE union in Modula-2) */
	char Text[61 * Utf8ProZeichen + 1];  /* UTF-8, siehe Global.h */
} V2DialogLine;

/* Parse T_DIA text buffer into V2DialogLine array.
   Returns number of lines parsed (0 on failure). */
int ParseV2Dialog(const char *buf, V2DialogLine *lines, int max_lines);

/* Try to load a V2 dialog file (binary or plaintext).
   Returns 1 on success, 0 on failure. */
/* Eine Bitnummer aus einem HASCS-I/II-Dialog in die Zaehlung von HASCS IV.
   Exportiert, damit ein Test sie gegen die beiden Quelltexte halten kann. */
unsigned V2StatusBit(unsigned bit);

/* Wie oft eine Dialogzeile eine Bitnummer genannt hat, die das Statuswort
   nicht fassen kann. Spieler.Status ist ein BITSET, also 32 Bit; Agadan
   TKOM.022 nennt 61. Gezaehlt statt verschwiegen, wie LevelTileFixups eine
   unbrauchbare Kachelnummer zaehlt. */
extern unsigned V2StatusFixups;

/* Wie oft eine Dialogzeile -- HASCS I/II oder ein HASCS-III-#SELECT -- ein
   Feld ausserhalb der Welt, eine Monsternummer ausserhalb von Monster[]
   oder eine Bitnummer jenseits eines 32-Bit-Worts genannt hat. Die Zahlen
   kommen aus Dateien; was sie falsch sagen, wird gezaehlt und nicht als
   Index genommen. */
extern unsigned DialogIndexFixups;

int LoadV2Dialog(unsigned n, V2DialogLine *lines, int *count);

/* How often a dialog file has actually been opened, decrypted and parsed.
   Exposed so a test can tell a cached dialog from a re-read one -- the
   per-move auto-dialog goes through here on every single step. */
extern unsigned long V2DialogFileLoads;

/* How many dialog runs have given up because the dialog would not end.
   Both executors bound themselves by the number of LINES they execute, so
   the two stop in the same place -- and a run that stopped there cannot be
   compared with anything, because where an endless loop is cut is arbitrary.
   Never reset by the engine. */
extern unsigned long DialogsThatWouldNotEnd;

/* The bound both executors use, in lines.
 *
 * It exists so a dialog that cannot end fails fast and loudly instead of
 * looking like a freeze, which argues for a small number rather than a large
 * one: two million lines takes minutes, by which time a player has already
 * decided the game has hung. A hundred thousand trips in well under a second
 * and is still three orders of magnitude above anything a real dialog does --
 * the longest run in the corpus that DOES end is a few hundred lines. */
#define DIALOG_LINE_BUDGET 100000UL

/* Execute a single V2 dialog action. Returns the next dialog line number.
   Exported for oracle testing — normally called only by ExecuteV2Dialog. */
unsigned DoAktion(V2DialogLine *line, unsigned MonsterNummer);

/* Execute a V2 dialog. MonsterNr is the monster number (0 for non-monster dialogs). */
void ExecuteV2Dialog(V2DialogLine *lines, int count, unsigned MonsterNr);

/* Translate the line records into the common dialog program. The caller owns
   the result and frees it with IRFree.

   The line records stay: the actions still read their parameters out of them,
   so an IR_HOST instruction names the action and the index of the line it came
   from. What the translation resolves is everything around that -- where a
   number lands, which lines share one, and the words a prompt will accept. */
struct DialogProgram *V2DialogToIR(const V2DialogLine *lines, int count);

/* Run a translated dialog. ExecuteV2Dialog is this, with the prologue and
   epilogue around it. */
void ExecuteV2DialogIR(struct DialogProgram *p, V2DialogLine *lines, int count,
                       unsigned MonsterNr);

/* The line-walking executor this replaced, kept only so one test can put the
   two side by side over the corpus. Nothing in the engine calls it. */
void ExecuteV2DialogLines(V2DialogLine *lines, int count, unsigned MonsterNr);

/* What ExecuteV2Dialog does around the run, for a test that drives
   ExecuteV2DialogIR directly and has to start and finish the same way. */
void V2DialogPrologueForTest(V2DialogLine *lines, int count);
void V2DialogEpilogueForTest(void);

/* Wie gross das Fenster eines Dialogs wird, in Zeichen und Zeilen, vor
   den Grenzen (hoechstens 60 Spalten, 17 Zeilen). */
void V2FensterMass(const V2DialogLine *lines, int count,
                   unsigned *spalten, unsigned *zeilen);

/* Decrypt an in-memory ReadBlock-encrypted buffer.
   buf contains data_size bytes of ciphertext followed by 5 trailer bytes
   (3-byte seed + 2-byte checksum). Output goes to out (must be >= data_size).
   Returns 1 on success, 0 on checksum failure. */
int ReadBlockBuffer(const unsigned char *buf, unsigned data_size, unsigned char *out);

/* Keyword matching: is user input s1 contained in keyword s2?
   Empty s2 or '*' matches anything. '+' matches empty input.
   Case-insensitive substring search. */
int V2Vergleich(const char *s1, const char *s2);

#endif /* V2DIALOG_H */

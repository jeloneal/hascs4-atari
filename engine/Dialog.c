/* Dialog module */
#include "compat.h"
#include "stdio.h"
#include <stdlib.h>
#include <arpa/inet.h> /* byte order htons() ntohs()*/
#include "Dialog.h"
#include "Charset.h"
/*
   Version 0.1   06.03.93
           0.2   19.03.93 FindLabel
           0.3   25.04.93 InString
           0.4   06.08.93 Fensterausgabe
           0.5   09.08.93 Umstellung auf Befehlsworte, Monster-Variablen
           0.6   10.08.93 Spielervariablen, Bilder, Flags, Feldänderung
           0.7   11.08.93 Umstellung auf Adressen
           0.8   13.08.93 Zufall, Select
           0.9   17.08.93 Aim
           0.91  19.08.93 Copy, Debug
           0.92  20.08.93 Delete
           0.95  21.98.93 CodeDialog
           0.96  24.08.93 Invert, Sound, Output, Gosub, Kommentar
           0.97  27.08.93 Teleport
           0.98  23.10.93 Druckerausgabe
           0.99  23.01.94 Sound
           1.00  24.04.94 Variablenumstellung
           1.10  07.06.94 Stringvariablen, Labelarray
           1.20  12.06.94 Operatoren Priorität, CFG Datei Umstellung
           1.30  13.06.94 Ausdrücke, Call
           2.00  24.06.94 Klammern, Stringterme
           2.01  17.07.94 Levelvariablen
           3.00  19.08.94 lokale Variablen (A-Z), Time, Binäre Suche

           4.00  20.09.94 Megamax Umstellung, Tokenisierung
*/

#include "Global.h"
#include "Graphics.h"
#include "Output.h"
#include "System.h"
#include "Disk.h"
#include "Game.h"
#include "Image.h"
#include "Sound.h"
#include "V2Dialog.h"
#include <dirent.h>
#include <ctype.h>
#include <strings.h>
#include "DialogIR.h"
#include "GameScanner.h"
#include "Spieler.h"

/* In a HASCS III dialog a designator argument is either a level coordinate
 * or a mode selector >= 60000. This is the boundary between the two -- a
 * fact about the token encoding, not about how large a world may be, so it
 * stays a constant while the world's capacity does not. */
#define V3KoordMax 199


/* Definitions of the globals Dialog.h declares.
 * Every header declares these extern; this is where they live. */
unsigned DialogErrorCount;


#define MaxCommand (sizeof XCommand / sizeof *XCommand - 1) /* last valid index */
#define MaxOperator (sizeof Operator / sizeof *Operator - 1) /* last valid index */
#define MaxVariable (sizeof Variable / sizeof *Variable - 1) /* last valid index */

#define MaxGosub 10     /* Gosub Ebenen */
#define MaxZeilen 25    /* Textzeilen */
#define MaxLabel 50     /* Labels */

#define TraceDebug 0
#define VarDebug 1
#define TokenDebug 2
#define NoText 3
#define NoWait 4

#define TextEndeToken 0
#define NumberToken 1     /* Konstante */
#define VariableToken 2   /* Variable */
#define StringToken 3     /* Zeichenkette */
#define OperatorToken 4   /* Operator */
#define KommaToken 5      /* Komma */
#define ByteToken 6       /* Konstante <256 */
#define CommandToken 7    /* Befehl */
#define KlammerAufToken 8
#define KlammerZuToken 9
#define ZeilenEndeToken 10
#define AusgabeToken 11

/* Achtzig *Zeichen*, nicht achtzig Bytes.
 *
 * Das war dasselbe, solange eine Zeile in der Codepage des ST stand. Seit
 * die Quelle UTF-8 ist, braucht ein Zeichen bis zu drei Bytes, und eine
 * Zeile aus achtundfuenfzig griechischen Alphas -- so zieht Allein in
 * Eritra seinen Rand -- passt nicht mehr in achtzig. Sie kam um die
 * Haelfte gekuerzt und mit einem halben Zeichen am Ende heraus. */
typedef char String80Type[80 * Utf8ProZeichen + 1];
typedef unsigned *CardPtr;
typedef String80Type *StringPtr;
/*typedef unsigned CharSet[(1 << CHAR_BIT) / sizeof (unsigned)];*/
typedef char *CharSet;
#ifndef SOUND_H
typedef char *CharPtr;
#endif

typedef void (*ActionProc)(CharPtr *);
typedef struct {
	char name[21];
	ActionProc action;
} CommandType;
typedef struct {
	char name[3];
	unsigned operation;
} OperatorType;
typedef struct {
	char name[21];
	void *loc;
	unsigned number;
	unsigned type;
} VariableType;
typedef struct {
	unsigned LabelNumber;
	void *LabelAddress;
} LabelType;

static unsigned fx, fy, fw, fh/*, i*/; /* Fensterausmaße in Sprites */
static unsigned ZeilenAus, ZeilenPos = 1, Redraw,
    DialogBreite, DialogHoehe, DialogNummer = 9999,
    x, y, w, h;
static unsigned long DialogLaenge;
static CharPtr DialogBuffer; /* Dialogpuffer */
static int Continue, OpenWindow; /* Dialogausführung */
static String80Type ein;
static unsigned long DebugLevel;
static CharSet VarSet = "abcdefghijklmnopqrstuvwxyz"
		 "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
		 ".0123456789",
	OpSet = ":=+-|&<>*/~#",
	NumberSet = "0123456789";

static MonsterTyp *SelectedMonster = NULL;
static GegenstandTyp *SelectedGegenstand = NULL;
static ParameterTyp *SelectedParameter = NULL;

static LabelType ReturnAddress[MaxGosub+1]; /* GOSUB Stack */
static unsigned ReturnLevel;

static LabelType Labels[MaxLabel+1]; /* Label Adressen */

/* Where a line asked to go next, for whoever is deciding that.
 *
 * Goto, Gosub and Return move the token pointer themselves, which is all the
 * token-walking executor needs. The translated one owns the control flow
 * instead, so those three also leave their intent here and it reads it after
 * every line. Both are written on every jump, so the two executors can run
 * the same commands without either of them knowing which is in charge. */
#define V3_JUMP_NONE 0
#define V3_JUMP_GOTO 1
#define V3_JUMP_GOSUB 2
#define V3_JUMP_RETURN 3
static unsigned V3Jump;
static unsigned V3JumpLabel;
/* The program being run, when one is. Its block table is what makes a jump a
   lookup: FindLabel used to scan the whole buffer for every label it had not
   seen before, and cache at most MaxLabel of them. */
static const DialogProgram *V3Active;
static unsigned LabelAnzahl;

static String80Type DialogText[MaxZeilen + 1]; /* Texte für Hyperclick */

static unsigned LocalVar[26];

static void Nothing(CharPtr *p), Goto(CharPtr *p), Input(CharPtr *p),
	End(CharPtr *p), Label(CharPtr *p), Window(CharPtr *p),
	If(CharPtr *p), IfInput(CharPtr *p), Picture(CharPtr *p), Wait(CharPtr *p),
	Select(CharPtr *p), XCopy(CharPtr *p), Aim(CharPtr *p),
	XTeleport(CharPtr *p), Delete(CharPtr *p), Sound(CharPtr *p),
	Invert(CharPtr *p), Output(CharPtr *p), Gosub(CharPtr *p),
	Return(CharPtr *p), Call(CharPtr *p);

static CommandType XCommand[] = {
	/* Kommandos */
	{"", Nothing},
	{"GOTO", Goto},
	{"INPUT", Input},
	{"END", End},
	{"LABEL", Label},
	{"WINDOW", Window},
	{"IF", If},
	{"LET", Nothing},
	{"PICTURE", Picture},
	{"WAIT", Wait},
	{"SELECT", Select},
	{"THEN", Nothing},
	{"COPY", XCopy},
	{"AIM", Aim},
	{"TELEPORT", XTeleport},
	{"DELETE", Delete},
	{"SOUND", Sound},
	{"INVERT", Invert},
	{"OUTPUT", Output},
	{"GOSUB", Gosub},
	{"RETURN", Return},
	{"CALL", Call},
	{"IFINPUT", IfInput},
};

static OperatorType Operator[] = {
	{"", 0}, /* Dummy for start index 1 */

	/* Operatoren */
	{":=", 1},
	{"+", 2},
	{"-", 3},
	{"|", 4},
	{"&", 5},
	{"=", 6},
	{"<", 7},
	{">", 8},
	{"#", 9},
	{"*", 10},
	{"/", 11},
	{"<=", 12},
	{">=", 13},
	{"~", 14},
};


static VariableType Variable[] = {
	{"DUMMY", NULL, 0, NumberToken}, /* Dummy for start index 1 */

	/* Variablen */
	{"SPIELER.TP", &Spieler.TP, 0, NumberToken},
	{"SPIELER.GOLD", &Spieler.Gold, 0, NumberToken},
	{"SPIELER.NAHRUNG", &Spieler.Nahrung, 0, NumberToken},
	{"SPIELER.GRAD", &Spieler.Grad, 0, NumberToken},
	{"SPIELER.ST", &Spieler.St, 0, NumberToken},
	{"SPIELER.KO", &Spieler.Ko, 0, NumberToken},
	{"SPIELER.GE", &Spieler.Ge, 0, NumberToken},
	{"SPIELER.IN", &Spieler.In, 0, NumberToken},
	{"SPIELER.ZT", &Spieler.Zt, 0, NumberToken},
	{"SPIELER.CH", &Spieler.Ch, 0, NumberToken},
	{"SPIELER.MUSTER", &Spieler.Sprite, 0, NumberToken},
	{"SPIELER.SICHTWEITE", &Spieler.Sichtweite, 0, NumberToken},
	{"SPIELER.LEVEL", &Spieler.LevelNumber, 0, NumberToken},
	{"SPIELER.X", &Spieler.x, 0, NumberToken},
	{"SPIELER.Y", &Spieler.y, 0, NumberToken},
	{"SPIELER.STATUS", &Spieler.Status, 0, NumberToken},
	{"SPIELER.KLASSE", &Spieler.Typ, 0, NumberToken},
	{"SPIELER.EP", &Spieler.EP, 0, NumberToken},
	{"SPIELER.ZUEGE", &Spieler.Moves, 0, NumberToken},
	{"SPIELER.LERNEN", &Spieler.Lernen, 0, NumberToken},
	{"SPIELER.TPMAX", &Spieler.TPMax, 0, NumberToken},
	{"SPIELER.PERMANENT", &Spieler.Permanent, 0, NumberToken},
	{"SPIELER.NAME", &Spieler.Name, 0, StringToken},

	{"SPIELER.RECHTEHAND", NULL, 60001, NumberToken},
	{"SPIELER.LINKEHAND", NULL, 60002, NumberToken},
	{"SPIELER.RUESTUNG", NULL,  60003, NumberToken},
	{"SPIELER.RING", NULL, 60004, NumberToken},
	{"SPIELER.REITTIER", NULL, 60005, NumberToken},
	{"SPIELER.RUCKSACK", NULL, 60000, NumberToken},
	{"MONSTER", NULL, 60006, NumberToken},
	{"GEGENSTAND", NULL, 60007, NumberToken},
	{"PARAMETER", NULL, 60008, NumberToken},

	{"SCHALTER", NULL, 50, NumberToken},
	{"ZUFALL", NULL, 51, NumberToken},
	{"FELD", NULL, 52, NumberToken},
	{"EINGABE", &ein, 0, StringToken}, /* Eingabezeichenkette */

	{"MONSTER.STATUS", NULL, 1, NumberToken},
	{"MONSTER.DIALOG", NULL, 2, NumberToken},
	{"MONSTER.TP", NULL, 3, NumberToken},
	{"MONSTER.X", NULL, 4, NumberToken},
	{"MONSTER.Y", NULL, 5, NumberToken},
	{"MONSTER.SPEZIAL", NULL, 6, NumberToken},
	{"MONSTER.TYP", NULL, 7, NumberToken},
	{"MONSTER.NAME", NULL, 8, StringToken},

	{"GEGENSTAND.MUSTER", NULL, 11, NumberToken},
	{"GEGENSTAND.SPEZIAL", NULL, 12, NumberToken},
	{"GEGENSTAND.TYP", NULL, 13, NumberToken},
	{"GEGENSTAND.PAR1", NULL, 14, NumberToken},
	{"GEGENSTAND.PAR2", NULL, 15, NumberToken},
	{"GEGENSTAND.PAR3", NULL, 16, NumberToken},
	{"GEGENSTAND.FLAGS", NULL, 17, NumberToken},
	{"GEGENSTAND.DIALOG", NULL, 18, NumberToken},
	{"GEGENSTAND.NAME", NULL, 19, StringToken},

	{"PARAMETER.ART", NULL, 21, NumberToken},
	{"PARAMETER.PAR1", NULL, 22, NumberToken},
	{"PARAMETER.PAR2", NULL, 23, NumberToken},
	{"PARAMETER.PAR3", NULL, 24, NumberToken},
	{"PARAMETER.PAR4", NULL, 25, NumberToken},
	{"PARAMETER.PAR5", NULL, 26, NumberToken},
	{"PARAMETER.PAR6", NULL, 27, NumberToken},
	{"REDRAW", &Redraw, 0, NumberToken},
	{"DEBUG", &DebugLevel, 0, NumberToken},

	{"LEVEL.BREITE", &LevelBreite, 0, NumberToken},
	{"LEVEL.HOEHE", &LevelHoehe, 0, NumberToken},
	/* Das Licht des Levels: im Original liest SetLightRange und
	   MonsterSiehtSpieler genau diese Variable (HASCSGLO.I:390,
	   HASCSMON.I:280), im Port LvlBaseSight. Gaia schaltet damit das
	   Licht in der Burg ein (Dialog 104, 112, 301, 302). */
	{"LEVEL.SICHTWEITE", &LvlBaseSight, 0, NumberToken},
	{"LEVEL.FLAGS", &LevelFlags, 0, NumberToken},
	{"LEVEL.DIALOG", &LevelDialog, 0, NumberToken},
	{"LEVEL.MAXMONSTER", &LevelMaxMonster, 0, NumberToken},
	{"LEVEL.NAME", &LevelName, 0, StringToken},

	{"FELD.NAME", NULL, 31, StringToken},
	{"FELD.SPEZIAL", NULL, 32, NumberToken},
	{"TEXT.STRING", NULL, 33, StringToken},
	{"TEXT.SOUND", NULL, 34, NumberToken},

	{"DIALOGPFAD", &DiaPath, 0, StringToken},
	{"KARTENPFAD", &MapPath, 0, StringToken},
	{"SPIELERPFAD", &PlaPath, 0, StringToken},
	{"SYSTEMPFAD", &PrgPath, 0, StringToken},
	{"SOUNDPFAD", &SoundPath, 0, StringToken},
	{"TEXTEDITOR", &TextEditor, 0, StringToken},
	{"INIDATEI", &IniFile, 0, StringToken},

	{"TIME", NULL, 60, NumberToken},

	{"A", &LocalVar[0], 0, NumberToken},
	{"B", &LocalVar[1], 0, NumberToken},
	{"C", &LocalVar[2], 0, NumberToken},
	{"D", &LocalVar[3], 0, NumberToken},
	{"E", &LocalVar[4], 0, NumberToken},
	{"F", &LocalVar[5], 0, NumberToken},
	{"G", &LocalVar[6], 0, NumberToken},
	{"H", &LocalVar[7], 0, NumberToken},
	{"I", &LocalVar[8], 0, NumberToken},
	{"J", &LocalVar[9], 0, NumberToken},
	{"K", &LocalVar[10], 0, NumberToken},
	{"L", &LocalVar[11], 0, NumberToken},
	{"M", &LocalVar[12], 0, NumberToken},
	{"N", &LocalVar[13], 0, NumberToken},
	{"O", &LocalVar[14], 0, NumberToken},
	{"P", &LocalVar[15], 0, NumberToken},
	{"Q", &LocalVar[16], 0, NumberToken},
	{"R", &LocalVar[17], 0, NumberToken},
	{"S", &LocalVar[18], 0, NumberToken},
	{"T", &LocalVar[19], 0, NumberToken},
	{"U", &LocalVar[20], 0, NumberToken},
	{"V", &LocalVar[21], 0, NumberToken},
	{"W", &LocalVar[22], 0, NumberToken},
	{"X", &LocalVar[23], 0, NumberToken},
	{"Y", &LocalVar[24], 0, NumberToken},
	{"Z", &LocalVar[25], 0, NumberToken},

	{"MONSTER.TREFFERWURF", NULL, 101, NumberToken},
	{"MONSTER.SCHADEN", NULL, 102, NumberToken},
	{"MONSTER.BONUS", NULL, 103, NumberToken},

	{"GEGENSTAND.X", NULL, 111, NumberToken},
	{"GEGENSTAND.Y", NULL, 112, NumberToken},

	{"PARAMETER.X", NULL, 121, NumberToken},
	{"PARAMETER.Y", NULL, 122, NumberToken},

	/* HASCS IV. The older generations kept these rules in code, so no
	   original dialog names these fields; a generated one has to.
	   **Appended, never inserted**: an index that moves retokenizes every
	   dialog in the corpus, and the byte-for-byte oracle comparison over
	   233 of them is what would notice.

	   EPNEXT reads and writes the low 32 bits of an unsigned long, the
	   same way SPIELER.EP and SPIELER.ZUEGE always have. */
	{"SPIELER.EPNEXT", &Spieler.EPnext, 0, NumberToken},
	{"SPIELER.STARTX", &Spieler.StartX, 0, NumberToken},
	{"SPIELER.STARTY", &Spieler.StartY, 0, NumberToken},
};

/* Forward Deklarationen ************************************************/

static unsigned GetNumber(CharPtr *p);

static void *GetItem(unsigned n, CharPtr *p, unsigned *r,
		     char *s, size_t ssize);
static unsigned EvalTerm(CharPtr *p, unsigned n);
static void EvalString(CharPtr *p, char *s, size_t ssize);
static void NewLabel(unsigned l, CharPtr p);

/* Hilfprozeduren *******************************************************/

static void DialogFehler(char *s, char *q, unsigned c)
{
	char err[256], num[256];
	DialogErrorCount++;
	if (!ShowError) return; /* suppress error in silent mode */
	err[0] = '\0';
	if (DialogNummer < 1000) {
		CardToString(DialogNummer, 1, num);
		Concat(err, "Dialog ", num);
		Concat(err, err, ": ");
	}
	Concat(err, err, s); Concat(err, err, q);
	if (c != 65535) {
		CardToString(c, 1, num);
		Concat(err, err, num);
	}
	Error(err, 3);
}

static unsigned Max(unsigned x, unsigned y)
{
	if (x > y) return x; else return y;
}

static unsigned Min(unsigned x, unsigned y)
{
	if (x < y) return x; else return y;
}

static unsigned GetToken(CharPtr *ref_p, unsigned *ref_n, char *s)
{
#define p (*ref_p)
#define n (*ref_n)
	unsigned i, t;

	t = *p;
	switch (t) {
	case OperatorToken:
	case VariableToken:
	case CommandToken:
		p++;
		n = *p++;
		break;
	case ByteToken:
		p++;
		n = *p++;
		t = NumberToken;
		break;
	case NumberToken:
		p++;
		n = *p++;
		n = n * 256 + *p++;
		break;
	case StringToken:
		p++;
		n = *p++;
		if (n > 0)
			for (i = 0; i <= n -1; i++)
				s[i] = *p++;
		s[n] = '\0';
		break;
	case KlammerAufToken:
	case KlammerZuToken:
	case KommaToken:
		p++;
		break;
	case AusgabeToken:
		i = 0; p++;
		while (*p >= ' ')
			s[i++] = *p++;
		s[i] = '\0';
		break;
	}
	return t;
#undef p
#undef n
}

static int NextLine(CharPtr *ref_p)
{
#define p (*ref_p)
    unsigned t, i;
    String80Type s;

    do {
        t = GetToken(&p, &i, s);
        if (t == TextEndeToken)
            return 0;
    } while (t != ZeilenEndeToken);
    p++;
    return *p != TextEndeToken;
#undef p
}


/* q fasst qsize Bytes. Weder diese Grenze noch die des Wortpuffers s
   kannte der Tokenizer (Review M18): ein Token kostet zwei Bytes, auch wo
   die Quelle eines hat, und ein Wort von 5000 Zeichen ging auf den
   Stapel. Was nicht passt, ist ein Fehler im Dialog, kein Ueberlauf. */
static int LastLine(CharPtr *ref_p, unsigned *Line)
{
#define p (*ref_p)
	while (*p >= ' ') p++;
	while (*p != '\0' && *p != 10) p++;
	if (*p == 10) p++;
	(*Line)++;
	return *p == '\0';
#undef p
}

static void GetLine(CharPtr *ref_p, char *s, unsigned slen)
{
#define p (*ref_p)
	unsigned i;
	for (i = 0; i < slen; i++) {
		if (*p < ' ') { s[i] = '\0'; return; }
		s[i] = *p++;
	}
	s[slen - 1] = '\0';
#undef p
}

/* Ein Zeichen ins Wort, solange s Platz hat (80 * Utf8ProZeichen
   Bytes und die Null; in GetToken ist s ein Zeiger, sizeof sagt dort
   nichts); sonst ist das Wort zu lang, und der Rest wird nur noch
   ueberlesen. */
#define WORT(c) do { if (i < 80 * Utf8ProZeichen) s[i++] = (c); \
	     else *zulang = 1; } while (0)
/* Hiess GetToken, als es in Tokenize verschachtelt war, und verdeckte
   dort das GetToken der Dateiebene, das Zeilen des fertigen Programms
   liest. Dieses liest ein Wort der Quelle. */
static unsigned TokenWort(CharPtr *ref_p, char *s, int *zulang)
{
#define p (*ref_p)
	unsigned i = 0, t = 0;
	while (*p == ' ' || *p == 8) p++;
	if (INSet(*p,OpSet)) { /* Operator */
		t = OperatorToken;
		while (INSet(*p,OpSet))
			{ WORT(*p); p++; }
	} else if (*p == '"') { /* String */
		t = StringToken;
		p++;
		while (*p >= ' ' && *p != '"')
			{ WORT(*p); p++; }
		if (*p == '"') p++;
	} else if (INSet(*p,NumberSet)) {
		t = NumberToken;
		while (INSet(*p,NumberSet))
			{ WORT(*p); p++; }
	} else if (*p == ',') {
		t = KommaToken;
		{ WORT(*p); p++; }
	} else if (*p == '(') {
		t = KlammerAufToken;
		{ WORT(*p); p++; }
	} else if (*p == ')') {
		t = KlammerZuToken;
		{ WORT(*p); p++; }
	} else if (INSet(*p,VarSet)) {
		t = VariableToken;
		while (INSet(*p,VarSet))
			{ WORT(*p); p++; }
	}
	s[i] = '\0';
	return t;
#undef p
}

static unsigned FindOperator(char *s, int *ok)
{
	unsigned i;
	for (i = 1; i <= MaxOperator; i++)
		if (COMPARE(Operator[i].name, s))
			return Operator[i].operation;

	DialogFehler("Unbekannter Operator ", s, 65535);
	*ok = 0;
	return 0; /* Unbekannter Operator */
}

static unsigned FindVariable(char *s, unsigned *t, int *ok)
{
	unsigned i;
	for (i = 1; i <= MaxCommand; i++)
		if (COMPARE(XCommand[i].name, s)) {
			*t = CommandToken;
			return i;
		}
	for (i = 1; i <= MaxVariable; i++)
		if (COMPARE(Variable[i].name, s)) {
			*t = VariableToken;
			return i;
		}
	/* A lone "." is trailing punctuation (e.g. "#TELEPORT 36 90 1.")
	 * The original interpreter consumed only needed args per line and
	 * never saw trailing punctuation.  Skip it silently. */
	if (Compare(s, ".")) {
		*t = ZeilenEndeToken; /* signal: skip */
		return 0;
	}
	DialogFehler("Unbekannte/r Variable/Befehl: ", s, 65535);
	*ok = 0;
	return 0;
}

static int Tokenize(CharPtr p, CharPtr q, unsigned long qsize,
		    unsigned long *ref_l)
{
#define l (*ref_l)
	unsigned t, n, i, Line;
	char s[80 * Utf8ProZeichen + 1];
	int ok = 1, label = 0, ende, ifinput_mode, voll = 0, zulang = 0;
	CharPtr start;
	const CharPtr qend = q + qsize;

	/* Ein Byte in den Ausgabepuffer, solange er Platz hat. Makros statt
	   Funktionen, weil sie q, voll und ok von Tokenize fortschreiben; das
	   Argument wird genau einmal ausgewertet, auch bei vollem Puffer --
	   OutC(*p++) rueckt p immer weiter, wie der Aufruf es tat. */
#define Out(a) do { unsigned out_ = (a); \
		if (q >= qend) { voll = 1; ok = 0; } else *q++ = out_ % 256; \
	} while (0)
#define OutC(a) do { char out_ = (a); \
		if (q >= qend) { voll = 1; ok = 0; } else *q++ = out_; \
	} while (0)

	DialogBreite = 0; DialogHoehe = 0; Line = 1; LabelAnzahl = 0;
	ok = 1; label = 0; start = q;
	do {
		if (*p == '#') { /* Kommando */
			p++;
			ifinput_mode = 0;
			t = TokenWort(&p, s, &zulang);
			while (t != 0) {
				switch (t) {
				case OperatorToken :
					n = FindOperator(s, &ok);
					Out(t); Out(n);
					break;
				case VariableToken:
					if (ifinput_mode) {
						if (COMPARE(s, "THEN")) {
							/* THEN ends literal mode,
							 * resume normal tokenization */
							ifinput_mode = 0;
							n = FindVariable(s, &t, &ok);
							Out(t); Out(n);
						} else {
							/* Store literal pattern
							 * as StringToken */
							n = LENGTH(s);
							Out(StringToken); Out(n);
							for (i = 0; i <= n - 1; i++)
								OutC(s[i]);
						}
					} else {
						n = FindVariable(s, &t, &ok);
						if (t == ZeilenEndeToken)
							break; /* trailing punct */
						if (!COMPARE(s, "LET")) {
							Out(t); Out(n);
							label = t == CommandToken
								&& n == 4;
						}
						/* #OUTPUT: read rest of line
						 * as a single StringToken */
						if (t == CommandToken
						    && COMPARE(s, "OUTPUT")) {
							while (*p == ' ') p++;
							n = 0;
							while (p[n] >= ' ') n++;
							if (n > 0) {
								Out(StringToken);
								Out(n);
								for (i = 0;
								     i < n; i++)
									OutC(*p++);
							}
						}
						/* #IFINPUT: switch to literal
						 * string mode until THEN */
						if (t == CommandToken
						    && COMPARE(s, "IFINPUT")) {
							ifinput_mode = 1;
						}
					}
					break;
				case KommaToken:
				case KlammerAufToken:
				case KlammerZuToken:
					Out(t);
					break;
				case NumberToken:
					n = StringToCard(s);
					if (n < 256) {
						Out(ByteToken); Out(n);
					} else if (n > 65535) {
						/* The encoding is two bytes, so
						   n/256 has to fit in one. It
						   used to be written anyway:
						   70000 came back as 4464,
						   with nothing said. */
						DialogFehler("Zahl zu gross: ",
							     s, 65535);
						ok = 0;
					} else  {
						Out(t); Out(n / 256);
						Out(n % 256);
					}
					if (label) {
						label = 0;
						NewLabel(n, q);
					}
					break;
				case StringToken:
					n = LENGTH(s);
					Out(t); Out(n);
					if (n > 0)
						for (i = 0; i <= n - 1; i++)
							OutC(s[i]);
				}
				t = TokenWort(&p, s, &zulang);
			}
			if (zulang) {
				DialogFehler("Wort zu lang in Zeile ", "", Line);
				ok = 0;
			}
			ende = LastLine(&p, &Line);
			if (!ende) Out(ZeilenEndeToken); /* LF */
		} else if (*p !=  '*') { /* Ausgabezeile */
			GetLine(&p, s, sizeof s);
			n = LENGTH(s);
			Out(AusgabeToken);
			if (n > 0)
				for (i = 0; i <= n - 1 ; i++)
					OutC(s[i]);

			/* Wie breit die Zeile ist, zaehlt in Zeichen; wie
			   viele Bytes sie belegt, in Bytes. Seit die Quelle
			   UTF-8 ist, sind das zwei Zahlen, und die Breite des
			   Fensters ist die erste. */
			{
				unsigned br = (unsigned)Utf8Length(s);
				if (br > DialogBreite) DialogBreite = br;
			}
			DialogHoehe++;
			ende = LastLine(&p, &Line);
			if (!ende) Out(ZeilenEndeToken); /* LF */
		} else if (p[1] == '|') {
			/* "*|" marks the rest of the line as literal output.
			   A plain line already is output, so this is only for
			   text that starts with '#' or '*' and would otherwise
			   read as a command or a comment -- which is what
			   narration lifted out of an inscription does: Der
			   Daemon von Szaranor draws its border with
			   "# # # # ...". Sized like any other output line, so
			   the window comes out the same. */
			p += 2;
			GetLine(&p, s, sizeof s);
			n = LENGTH(s);
			Out(AusgabeToken);
			if (n > 0)
				for (i = 0; i <= n - 1 ; i++)
					OutC(s[i]);
			{
				unsigned br = (unsigned)Utf8Length(s);
				if (br > DialogBreite) DialogBreite = br;
			}
			DialogHoehe++;
			ende = LastLine(&p, &Line);
			if (!ende) Out(ZeilenEndeToken); /* LF */
		} else /* Kommentar */
			ende = LastLine(&p, &Line);
	} while (!ende && ok);
	Out(0); /* Endekennzeichnung */
	if (voll)
		DialogFehler("Programm groesser als sein Puffer", "", 65535);
	l = q - start;
	return ok;
#undef WORT
#undef l
#undef Out
#undef OutC
}

/************************************************************************/

static void *GetLabel(unsigned l)
{
	unsigned i = 1;
	while (i <= LabelAnzahl) {
		if (Labels[i].LabelNumber == l)
			return Labels[i].LabelAddress;
		i++;
	}
	return NULL;
}

static void NewLabel(unsigned l, CharPtr p)
{
	if (LabelAnzahl < MaxLabel) {
		LabelAnzahl++;
		Labels[LabelAnzahl].LabelNumber = l;
		Labels[LabelAnzahl].LabelAddress = p;
	}
}

static int FindLabel(CharPtr *ref_p, unsigned l)
{
#define p (*ref_p)
	unsigned cmd, t; String80Type s;

	p = GetLabel(l); /* Schon in Liste? */
	if (p != NULL) return 1;
	p = DialogBuffer;
	do {
		t = GetToken(&p, &cmd, s);
		if (t == CommandToken && cmd == 4) /* Label */
			if (GetNumber(&p) == l) {/* Label gefunden */
				NewLabel(l, p);
				return 1;
			}
	} while (NextLine(&p));
	DialogFehler("Label nicht gefunden ", "", l);
	return 0;
#undef p
}



/* Variablenbearbeitung *************************************************/

static unsigned GetVariable(CharPtr *ref_p, unsigned *ref_c,
			    char *s, size_t ssize)
{
#define p (*ref_p)
#define c (*ref_c)
	unsigned type, i, r;
	char q[80 * Utf8ProZeichen + 1];
	/*CharPtr v;*/

	c = 0;

	type = GetToken(&p, &i, q);
	switch (type) {
	case VariableToken:
		/*v =*/ GetItem(i, &p, &r, q, sizeof q);
		c = r;
		AssignN(s, ssize, q);
		return Variable[i].type;
	case KlammerAufToken: /* ( */
		type = GetVariable(&p, &i, q, sizeof q);
		switch (type) {
		case StringToken:
			EvalString(&p, q, sizeof q);
			AssignN(s, ssize, q);
			break;
		case NumberToken:
			c = EvalTerm(&p, i);
		}
		break;
	case StringToken:
		AssignN(s, ssize, q);
		break;
	case NumberToken:
		c = i;
		/* FALLTHROUGH */
	case ZeilenEndeToken:
		break;
	default:
		DialogFehler("Fehlerhafter Ausdruck!", "", 65535);
	}
	return type;
#undef c
#undef p
}


static unsigned GetNumber(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned c, t;
	String80Type s;

	t = GetVariable(&p, &c, s, sizeof s);
	if (t == StringToken) {
		c = StringToCard(s);
		t = NumberToken;
	}
	if (t == NumberToken)
	       return EvalTerm(&p, c);
	else
	       return 0;
#undef p
}

/* Ein Argument -- und die Auskunft, ob es geklammert kam.
 *
 * Kirchners GetArgument verlangt eine Klammer. Das ausgelieferte Binary
 * nimmt auch die Leerzeichen-Schreibweise ("feld 54 26" statt
 * "feld(54, 26)"), und der Port hat sie nachgeruestet -- aber nur fuer
 * das erste Argument, und bei der *letzten* Koordinate ist der
 * Unterschied nicht mehr gleichgueltig:
 *
 *   geklammert:  der Ausdruck endet an ',' oder ')', und EvalTerm
 *                verbraucht beides als Trenner.
 *   ohne:        was nach der Zahl kommt, ist schon die Zuweisung --
 *                und EvalTerm frisst ':=' als Operator 1 weiter.
 *
 * "#LET feld 54 26 := 159" lieferte deshalb 159 als y-Koordinate. Die
 * liegt ausserhalb des Levels, aber innerhalb des allozierten Rasters,
 * also schlug InWorld nicht an; Let schrieb den alten Wert einer Kachel
 * ausserhalb des Levels auf sich selbst zurueck. Kein Fehler, keine
 * Wirkung -- der Altar in Das Grab von Manuleos bewegte sich nicht, und
 * vier weitere Dialoge desselben Spiels ebenso wenig. Die anderen drei
 * HASCS-III-Spiele schreiben geklammert und waren nie betroffen.
 *
 * Ein Argument ohne Klammer ist ein einzelner Operand: eine Zahl oder
 * eine Variable, nie ein Ausdruck. Dass es nur Zahlen nahm, kostete den
 * Spieler in Das Grab von Manuleos sein Gold: die Goldtuer (Dialog 19)
 * bucht es ab und schreibt dann "#LET feld monster.x monster.y := 115"
 * -- der Dialog brach mit "Klammer auf '(' erwartet" ab, und die Tuer
 * blieb zu. Dialog 3 fragt "feld schalter 19 schalter 20" ebenso. */
static unsigned NackterOperand(unsigned t, unsigned n, CharPtr *ref_p)
{
	String80Type s;
	unsigned r;
	if (t == NumberToken)
		return n;
	if (t == VariableToken && Variable[n].type == NumberToken) {
		GetItem(n, ref_p, &r, s, sizeof s);
		return r;
	}
	return ~0u;
}

static unsigned GetArgumentForm(CharPtr *ref_p, int *geklammert)
{
#define p (*ref_p)
	String80Type s;
	unsigned n;
	unsigned t = GetToken(&p, &n, s);
	*geklammert = 0;
	if (t == KlammerAufToken) {
		*geklammert = 1;
		return GetNumber(&p);
	}
	/* Space syntax: a bare operand (e.g. "zufall 5" vs "zufall(5)") */
	if (t == NumberToken || (t == VariableToken && Variable[n].type == NumberToken))
		return NackterOperand(t, n, &p);
	DialogFehler("Klammer auf '(' erwartet", "", 65535);
	Continue = 0;
	return 0;
#undef p
}

static unsigned GetArgument(CharPtr *ref_p)
{
	int geklammert;
	return GetArgumentForm(ref_p, &geklammert);
}

/* Eine weitere Koordinate in der Leerzeichen-Schreibweise: ein nackter
   Operand und kein Ausdruck, denn was danach kommt, gehoert schon zur
   Zuweisung. */
static unsigned GetWeiteresArgument(CharPtr *ref_p)
{
#define p (*ref_p)
	String80Type s;
	unsigned n, t = GetToken(&p, &n, s);
	if (t == NumberToken || (t == VariableToken && Variable[n].type == NumberToken))
		return NackterOperand(t, n, &p);
	DialogFehler("Zahl erwartet", "", 65535);
	Continue = 0;
	return 0;
#undef p
}

static void GetString(CharPtr *ref_p, char *s, size_t ssize)
{
#define p (*ref_p)
	unsigned c;
	if (GetVariable(&p, &c, s, ssize) == NumberToken)
		CardToString(c, 1, s);
	EvalString(&p, s, ssize);
#undef p
}

static void *GetAddress(CharPtr *ref_p, unsigned *ref_t, unsigned *ref_c,
			char *s, size_t ssize)
{
#define p (*ref_p)
#define t (*ref_t)
#define c (*ref_c)
	void *v;
	unsigned i, k;
	char q[80];

	t = GetToken(&p, &i, s);
	if (t == VariableToken) {
		v = GetItem(i, &p, &c, s, ssize);
		if (v != NULL) {
			t = GetToken(&p, &k, q); /* Komma überlesen */
			t = Variable[i].type;
			return v;
		}
	}
	DialogFehler("Variable erwartet ", s, 65535);
	Continue = 0;
	return NULL;
#undef p
#undef t
#undef c
}

static unsigned FindText(unsigned n)
{
	unsigned i;

	for (i = 1; i <= AnzahlTexte; i++)
		if (Text[i].Nummer == n)
			return i;
	if (AnzahlTexte >= MaxText) {
		DialogFehler("Text-Tabelle voll", "", 65535);
		return AnzahlTexte; /* return last valid slot */
	}
	Text[++AnzahlTexte].Nummer = n;
	return AnzahlTexte;
}

static void *GetItem(unsigned n, CharPtr *ref_p, unsigned *ref_r,
		     char *s, size_t ssize)
{
#define p (*ref_p)
#define r (*ref_r)
	unsigned x, y; String80Type *str; CardPtr v;
	v = NULL;
	r = 0;
	if  (Variable[n].loc != NULL)
		v = Variable[n].loc;
	else if (Variable[n].number < 10
	      || (Variable[n].number >= 100 && Variable[n].number < 110))
	{
		if (SelectedMonster) /* Monster */
			switch (Variable[n].number) {
			case 1: v = &SelectedMonster->Status; break;
			case 2: v = &SelectedMonster->Sprich; break;
			case 3: v = &SelectedMonster->TP; break;
			case 4: v = &SelectedMonster->x; break;
			case 5: v = &SelectedMonster->y; break;
			case 6: v = &SelectedMonster->Spezial; break;
			case 7: v = &SelectedMonster->Typ; break;
			case 8: v = (CardPtr)&SelectedMonster->Name; break;
			case 101: v = &SelectedMonster->Trefferwurf; break;
			case 102: v = &SelectedMonster->Schaden; break;
			case 103: v = &SelectedMonster->Bonus; break;
			}
	} else if (Variable[n].number < 20
	      || (Variable[n].number >= 110 && Variable[n].number < 120))
	{
		if (SelectedGegenstand)
			switch (Variable[n].number) {
			case 11 : v = &SelectedGegenstand->Sprite; break;
			case 12 : v = &SelectedGegenstand->Spezial; break;
			case 13 : v = &SelectedGegenstand->KennNummer; break;
			case 14 : v = &SelectedGegenstand->Ring; break;
			case 15 : v = &SelectedGegenstand->RingWirkung; break;
			case 16 : v = &SelectedGegenstand->RingDauer; break;
			case 17 : v = &SelectedGegenstand->Flags; break;
			case 18 : v = &SelectedGegenstand->Dialog; break;
			case 19 : v = (CardPtr)&SelectedGegenstand->Name; break;
			case 111: v = &SelectedGegenstand->x; break;
			case 112: v = &SelectedGegenstand->y; break;
			}
	} else if (Variable[n].number < 30
	      || (Variable[n].number >= 120 && Variable[n].number < 130))
	{
		if (SelectedParameter)
			switch (Variable[n].number) {
			case 21 : v = &SelectedParameter->Art; break;
			case 22 : v = &SelectedParameter->xhoch; break;
			case 23 : v = &SelectedParameter->yhoch; break;
			case 24 : v = &SelectedParameter->Levelhoch; break;
			case 25 : v = &SelectedParameter->xrunter; break;
			case 26 : v = &SelectedParameter->yrunter; break;
			case 27 : v = &SelectedParameter->Levelrunter; break;
			case 121: v = &SelectedParameter->x; break;
			case 122: v = &SelectedParameter->y; break;
		}

	} else if (Variable[n].number >= 60000) {
		r = Variable[n].number;
	} else {
		switch (Variable[n].number) {
		case 31:
			x = GetArgument(&p);
			if (x < MaxSprites)
				v = (CardPtr)&Felder[x].Name;
			break;
		case 32:
			x = GetArgument(&p);
			if (x < MaxSprites)
				v = &Felder[x].Spezial;
			break;
		case 33:
			x = GetArgument(&p);
			v = (CardPtr)&Text[FindText(x)].String;
			break;
		case 34:
			x = GetArgument(&p);
			v = &Text[FindText(x)].Sample;
			break;
		case 50:
			x = GetArgument(&p);
			if (x >= 1 && x <= MaxFlags)
				v = &Spieler.Flags[x];
			break;
		case 51:
			r = Zufall(GetArgument(&p));
			break;
		case 52: {
			int geklammert;
			x = GetArgumentForm(&p, &geklammert);
			/* Die zweite Koordinate in derselben Schreibweise
			   wie die erste -- siehe GetArgumentForm. */
			y = geklammert ? GetNumber(&p)
			               : GetWeiteresArgument(&p);
			if (InWorld(x, y))
				v = &Level[x][y].Feld;
			else
				DialogFehler("FELD Koordinaten ungueltig", "", 65535);
			break;
		}
		case 60:
			r = GetTime() % 65536;
			break;
		}
	}
	if (v) {
		if (Variable[n].type == NumberToken)
			r = *v;
		else if (Variable[n].type == StringToken) {
			str = (String80Type *)v;
			AssignN(s, ssize, *str);
		}
	}
	return v;
#undef r
#undef p
}

/* Zahlausdruck auswerten ***********************************************/

static unsigned EvalTerm(CharPtr *ref_p, unsigned n)
{
#define p (*ref_p)
	unsigned v, op; String80Type h;
	CharPtr save;

	for (;;) {
		save = p;
		unsigned tok = GetToken(&p, &op, h);
		if (tok == KommaToken || tok == KlammerZuToken)
			break; /* comma/closing-paren consumed as separator */
		if (tok != OperatorToken) {
			p = save; /* push back non-operator token */
			break;
		}
		if (GetVariable(&p, &v, h, sizeof h) == StringToken)
			v = StringToCard(h);

		switch (op) {
		case  1 : n = v; break; /* Zuweisung */
		case  2 : n += v; break; /* Addition */
		case  3 : if (n > v) n -= v; else n = 0; break; /* Subtraktion */
		case  4 : n = n | v; break; /* Vereinigungsmenge */
		case  5 : n = n & v; break; /* Schnittmenge */
		case  6 : n = n == v; break; /* Gleichheit */
		case  7 : n = n < v; break;
		case  8 : n = n > v; break;
		case  9 : n = n != v; break;
		case 10 : n = n * v; break; /* Multiplikation */
		case 11 : if (v != 0) n = n / v; break; /* Division */
		case 12 : n = n <= v; break;
		case 13 : n = n >= v; break;
		case 14 : n = n & ~v; break;/* Mengendifferenz */
		}
	}
	return n;
#undef p
}

/* Zeichenkettenausdruck auswerten **************************************/

static void EvalString(CharPtr *ref_p, char *s, size_t ssize)
{
#define p (*ref_p)
	unsigned /*t,*/ op, c; String80Type h;

	while (GetToken(&p, &op, h) == OperatorToken) {
		if (GetVariable(&p, &c, h, sizeof h) == NumberToken)
			CardToString(c, 1, h);

		switch (op) {
		case  1: AssignN(s, ssize, h); break; /* = */
		case  2: ConcatN(s, ssize, s, h); break; /* sp */
		case  4: if (COMPARE(s, "1") || COMPARE(h, "1"))
				AssignN(s, ssize, "1");
			else
				AssignN(s, ssize, "0");
			break;
		case  5: if (COMPARE(s, "1") && COMPARE(h, "1"))
				AssignN(s, ssize, "1");
			else
				AssignN(s, ssize, "0");
			break;
		case  6: if (COMPARE(s, h)) AssignN(s, ssize, "1"); else AssignN(s, ssize, "0"); break;
		case  9: if (!COMPARE(s, h))
				AssignN(s, ssize, "1"); else AssignN(s, ssize, "0");
			break;
		case 12: if (InString(s, h)) AssignN(s, ssize, "1"); else AssignN(s, ssize, "0"); break;
		case 13: if (InString(h, s)) AssignN(s, ssize, "1"); else AssignN(s, ssize, "0"); break;
		default: {
			/* Numeric operators on string values: convert to numbers,
			 * apply operator, convert result back to string.
			 * Used by dialogs that compare eingabe (StringToken)
			 * with numeric values, e.g. "#IF eingabe > schalter 20" */
			unsigned sn = StringToCard(s), hn = StringToCard(h);
			switch (op) {
			case  3: sn = sn > hn ? sn - hn : 0; break;
			case  7: sn = sn < hn; break;
			case  8: sn = sn > hn; break;
			case 10: sn = sn * hn; break;
			case 11: sn = hn != 0 ? sn / hn : 0; break;
			case 12: sn = sn <= hn; break;
			case 13: sn = sn >= hn; break;
			case 14: sn = sn & ~hn; break;
			default:
				DialogFehler("Falscher Operator in Stringausdruck!", "", 65535);
			}
			CardToString(sn, 1, s);
			break;
		}
		}
	}
#undef p
}

/* Textzeile aus-/eingeben **********************************************/

static void OpenScreen(int MinW, int MinH)
{
	unsigned i;
	if  (w == 0 || h == 0) {/* Breite defaultmäßig ermitteln */
		w = Max(Min(DialogBreite, 76), Min(80, MinW));
		h = Max(Min(DialogHoehe, 23), Min(25, MinH));
	}
	w = Min(80, w); h = Min(25, h);
	if (x == 0 || y == 0
		|| x + w > 79 ||  y + h > 24) /* zentrieren */
	{
		x = (40 - w / 2) / 2 * 2;
		y = (12 - h / 2);
	}
	fw = (w + 1) / 2; fh = h; fx = x / 2; fy = y;
	if (fx >= 1 && fy >= 1 && fx+fw < 40 && fy+fh < 25) {
		ReserveScreen(fx - 1, fy - 1, fx + fw, fy + fh);
		GespraechFensterMerken(w);
	} else
		FillRectangle(0, 0, 39, 24, &SystemSprite[0]);

	ZeilenAus = 0;
	ZeilenPos = 0;
	for (i = 1; i <= MaxZeilen; i++) *DialogText[i] = *"";
	OpenWindow = 0;
}

static void Ausgabe(char *s)
{
	unsigned i;
	if (OpenWindow)
		OpenScreen(0, 0);

	if (ZeilenAus == h) {
		unsigned max_pos = DialogHistoryCount > (unsigned)h
			? DialogHistoryCount - h : 0;
		int r = DialogViewport(fx - 1, fy - 1, fx + fw,
				       x, h, max_pos, DV_MODE_SEITE);
		ZeilenAus = r == 1 ? h - 1 : 0;
	}
	ZeilenAus++; /* Ausgegebene Zeilen */
	if (ZeilenPos < h)
		ZeilenPos++;
	else {
		ScrollUp(fx, fy, fw, fh);
		for (i = 2 ; i <= ZeilenPos; i++)
			Assign(DialogText[i-1], DialogText[i]);
	}
	PrintAt(x, y + ZeilenPos - 1, s);
	DialogHistoryPush(s);
	Assign(DialogText[ZeilenPos], s);
}

/* Kommandos  ***********************************************************/

static void Label(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned label;

	label = GetNumber(&p);
	NewLabel(label, p);
#undef p
}

static void Goto(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned label;

	label = GetNumber(&p);
	V3Jump = V3_JUMP_GOTO; V3JumpLabel = label;
	/* Only the token walker needs the pointer moved, and only it needs
	   the scan that moves it. */
	if (!V3Active)
		Continue = FindLabel(&p, label);
#undef p
}

static void Gosub(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned label;

	label = GetNumber(&p);
	if (ReturnLevel < MaxGosub) {
		V3Jump = V3_JUMP_GOSUB; V3JumpLabel = label;
		ReturnAddress[++ReturnLevel].LabelAddress = p;
		if (!V3Active)
			Continue = FindLabel(&p, label);
	} else {
		DialogFehler("Zuviele verschachtelte GOSUB", "", 65535);
		Continue = 0;
	}
#undef p
}

static void Return(CharPtr *ref_p)
{
#define p (*ref_p)
	if (ReturnLevel > 0) {
		V3Jump = V3_JUMP_RETURN;
		p = ReturnAddress[ReturnLevel--].LabelAddress;
	}
	else {
		DialogFehler("RETURN ohne GOSUB", "", 65535);
		Continue = 0;
	}
#undef p
}

static void End(CharPtr *ref_p)
{
#define p (*ref_p)
	Continue = 0;
#undef p
}

static void GetWord(unsigned mx, unsigned my, char *s)
{
	/* Ermittelt das Dialogwort an Bildschirmposition mx, my */
	unsigned i;

	my = my / 16; mx = mx / 8;
	if (my < y || my >= y + h
		|| mx < x || mx >= x + w)
		return;
	my = my - y + 1; mx = mx - x;
	if (mx >= LENGTH(DialogText[my])) return;
	while (mx > 0 && DialogText[my][mx] >= '0')
		mx--;
	if (DialogText[my][mx] < '0') mx++;
	i = 0;
	while (DialogText[my][mx] >= '0')
		s[i++] = DialogText[my][mx++];
	s[i] = '\0';
}

static void Input(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned i, mx, my;
	BITSET mb;

	if  (OpenWindow)
		OpenScreen(20, 1);

	*ein = *"";
	if (ZeilenPos < h)
		ZeilenPos++;
	else {
		ScrollUp(fx, fy, fw, fh);
		for (i = 2; i <= ZeilenPos; i++)
			Assign(DialogText[i-1], DialogText[i]);

		*DialogText[ZeilenPos] = *"";
	}
	GotoXY(x, y + ZeilenPos - 1);
	InputClick(ein, w - 1, &mx, &my, &mb);
	if (mb) {
		if (!(GespraechImFenster() && GespraechWortBei
		      && GespraechWortBei(ein, sizeof ein)))
			GetWord(mx, my, ein);
		PrintAt(x, y + ZeilenPos - 1, ein);
	}
	Assign(DialogText[ZeilenPos], ein);
	DialogHistoryPushAntwort(ein);
	ZeilenAus = 0;
#undef p
}

static void Aim(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned /*i,*/ x, y, qx, qy, mode, type;
	CardPtr varx, vary;
	char s[80];

	varx = GetAddress(&p, &type, &x, s, sizeof s);
	vary = GetAddress(&p, &type, &y, s, sizeof s);
	/* GetAddress says so, stops the dialog and returns NULL when the
	   designator is not a writable variable -- aiming into MONSTER.X with
	   no monster selected, for one. Writing through it anyway is how
	   running Das Grab von Manuleos dialog 4 from outside a game became a
	   SIGSEGV. There is also nothing to wait for a click about. */
	if (varx == NULL || vary == NULL)
		return;
	mode = GetNumber(&p);
	if (ZeilenAus > 0) {
		WaitKey(); ZeilenAus = 0;
	}
	if (!OpenWindow) { /* Dialogfenster löschen */
		RestoreScreen();
		OpenWindow = 1;
	}
	/* Das Ziel ueber den Zielmodus (Lew Palm, 2026-10-26: ohne Maus):
	   Nummer, Tab, Pfeile, Return -- und ein Klick nimmt sein Feld wie
	   vorher. Esc ist, was im Original jede Taste war: der Held selbst. */
	if (ZielWaehlen(mode == 1 ? ZielSchuss : ZielAnsehen, 0, &x, &y))
	{
		if (mode == 1) {
			qx = MaxSichtweite; qy = MaxSichtweite;
			if (MakeShoot(&qx, &qy, x, y, 30, 1)) {/* getroffen */
				x = qx; y = qy;
			}
		}
		SichtLevelUmrechnung(x, y, &x, &y);
	} else {
		x = Spieler.x; y = Spieler.y;
	}
	*varx = x; *vary = y;
#undef p
}


static void Nothing(CharPtr *ref_p)
{
#define p (*ref_p)
#undef p
}

static void Window(CharPtr *ref_p)
{
#define p (*ref_p)
	if (ZeilenAus > 0) {
		unsigned max_pos = DialogHistoryCount > (unsigned)h
			? DialogHistoryCount - h : 0;
		while (DialogViewport(fx - 1, fy - 1, fx + fw,
				      x, h, max_pos, DV_MODE_WAIT))
			;
		ZeilenAus = 0;
	}
	if (!OpenWindow) {
		RestoreScreen();
		OpenWindow = 1;
	}
	x = GetNumber(&p);
	y = GetNumber(&p);
	w = GetNumber(&p);
	h = GetNumber(&p);
#undef p
}

static void Output(CharPtr *ref_p)
{
#define p (*ref_p)
	String80Type s;

	if (ZeilenAus > 0) {
		unsigned max_pos = DialogHistoryCount > (unsigned)h
			? DialogHistoryCount - h : 0;
		while (DialogViewport(fx - 1, fy - 1, fx + fw,
				      x, h, max_pos, DV_MODE_WAIT))
			;
		ZeilenAus = 0;
	}
	if (!OpenWindow) {/* Dialogfenster löschen */
		RestoreScreen();
		OpenWindow = 1;
	}
	GetString(&p, s, sizeof s);
	OutputText(s);
#undef p
}

static void Invert(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned x, y;

	x = GetNumber(&p);
	y = GetNumber(&p);
	if (LevelSichtUmrechnung(x, y, &x, &y))
		InvertSicht(x, y);
#undef p
}

static void Picture(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned n;
	n = GetNumber(&p); /* Bildnummer */
	ShowPicture(n, 0);
#undef p
}

void ShowPicture(unsigned n, int New)
{
	unsigned ys, ws, hs, i, PicW, PicH;
	if (!LoadImageN(n, &PicW, &PicH))
		return;
	DialogHistoryBildMerken();
	if (New) {
		OpenWindow = 1;
		DialogBreite = 0; DialogHoehe = 0; x = 0; w = 0;
	}
	if (OpenWindow)
		OpenScreen((PicW + 8) / 8, (PicH + 16) / 16);
	ys = 0;
	ws = Min(PicW, 8 * w);
	DialogHistoryPicH = PicH;
	do {
		if (ZeilenAus == h) {
			unsigned max_pos = DialogHistoryCount > (unsigned)h
				? DialogHistoryCount - h : 0;
			int r = DialogViewport(fx - 1, fy - 1, fx + fw,
					       x, h, max_pos, DV_MODE_WAIT);
			ZeilenAus = r ? h - 1 : 0;
		}
		if (ZeilenPos < h)
			ZeilenPos++;
		else {
			ScrollUp(fx, fy, fw, fh);
			for (i = 2; i <= ZeilenPos; i++)
				Assign(DialogText[i-1], DialogText[i]);
		}
		*DialogText[ZeilenPos] = *"";
		hs = Min(PicH - ys, 16);
		/*System.*/Copy(4, 0, ys, ws, hs,
			8 * x, 16 * (ZeilenPos + y - 1));
		DialogHistoryPushPic(ys, ws);
		ZeilenAus++;
		ys += 16;
	} while (ys < PicH);
	if (New) {
		if (ZeilenAus > 0) {
			unsigned max_pos = DialogHistoryCount > (unsigned)h
				? DialogHistoryCount - h : 0;
			DialogViewport(fx - 1, fy - 1, fx + fw,
				       x, h, max_pos, DV_MODE_ALL);
		}
		RestoreScreen();
	}
}


static void Let(CharPtr *ref_p, unsigned i)
{
#define p (*ref_p)
	CardPtr var;
	unsigned /*type,*/ value;
	String80Type s;
	StringPtr str;

	var = GetItem(i, &p, &value, s, sizeof s);
	if (var)
		switch (Variable[i].type) {
		case NumberToken:
			*var = EvalTerm(&p, value);
			break;
		case StringToken:
			str = (StringPtr)var; EvalString(&p, s, sizeof s);
			Assign(*str, s);
			break;
		}
#undef p
}


static void If(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned cmd, c, type;
	String80Type h;

	type = GetVariable(&p, &c, h, sizeof h);
	if (type == NumberToken) {
		if (EvalTerm(&p, c) == 0) return;
	} else if (type == StringToken) {
		EvalString(&p, h, sizeof h);
		if (!COMPARE(h, "1")) return;
	}
	type = GetToken(&p, &cmd, h);
	/* Skip THEN keyword — it's a no-op placeholder between
	 * the condition and the actual command to execute.
	 * E.g. "#IF spieler.status & 1 = 0 THEN GOTO 10" */
	if (type == CommandToken && XCommand[cmd].action == Nothing
	    && cmd != 0)
		type = GetToken(&p, &cmd, h);
	if (type == VariableToken)
		Let(&p, cmd);
	else if (type == CommandToken)
		XCommand[cmd].action(&p);
#undef p
}

/* Ob die Antwort des Spielers ein Muster von #IFINPUT enthaelt -- wie
   bei HASCS I und II zeichenweise, ohne Gross- und Kleinschreibung und
   ohne Akzente (Utf8StichwortIn). InString, das Kirchners Vergleich
   Byte fuer Byte nachbildet, bleibt fuer die Zeichenkettenvariablen. */
static int AntwortEnthaelt(char *muster, char *antwort)
{
	if (Compare(muster, "*")) return !Compare(antwort, "");
	return Utf8StichwortIn(antwort, muster);
}

static void IfInput(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned cmd, c, type;
	String80Type h;
	int matched = 0;

	if (*ein == '\0') return; /* no input -> always false */

	/* Read first pattern */
	type = GetVariable(&p, &c, h, sizeof h);
	if (type == StringToken && AntwortEnthaelt(h, ein)) matched = 1;

	/* Read | pattern pairs */
	for (;;) {
		unsigned op;
		type = GetToken(&p, &op, h);
		if (type != OperatorToken || op != 4) break; /* not | */
		type = GetVariable(&p, &c, h, sizeof h);
		if (type == StringToken && AntwortEnthaelt(h, ein)) matched = 1;
	}

	/* type is now the token after patterns (should be THEN) */
	if (!matched) return;

	/* Execute command after THEN */
	type = GetToken(&p, &cmd, h);
	if (type == VariableToken)
		Let(&p, cmd);
	else if (type == CommandToken)
		XCommand[cmd].action(&p);
#undef p
}


static void Sound(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned n, mode; SoundType snd; /*String80Type s;*/

	n = GetNumber(&p);
	mode = GetNumber(&p);
	switch (mode) {
	/* 1 laedt nur vor, gespielt wird spaeter -- wie im Original
	   (HASCSIII/250295/DIALOG.I:1083, IF LoadSound(n, snd) THEN END). */
	case 1: (void)LoadSound(n, &snd); break;
	case 2: LoopSoundN(n); break;
	default:
		PlaySoundN(n); break;
	}
#undef p
}

static void Wait(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned t;

	t = GetNumber(&p);
	if (t == 0) {
		WaitKey();
		ZeilenAus = 0;
	} else
		WaitTime(t * 100);
#undef p
}

static void Select(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned x, y, i;

	x = GetNumber(&p);
	if (x <= V3KoordMax) { /* Level or 2-param mode */
		y = GetNumber(&p);
		if (y >= 60000) {
			/* 2-parameter form: #SELECT index, 60007
			 * y is the mode selector, x is the index parameter.
			 * Reinterpret: swap into the mode-switch path. */
			i = y; /* mode */
			/* For 60007: select Gegenstand by index */
			if (i == 60007) {
				SelectedGegenstand = NULL;
				if (x >= 1 && x <= AnzahlGegen)
					SelectedGegenstand = &Gegenstand[x];
			} else if (i == 60006) {
				SelectedMonster = NULL;
				if (x >= 1 && x <= AnzahlMonster)
					SelectedMonster = &Monster[x];
			} else if (i == 60008) {
				SelectedParameter = NULL;
				if (x >= 1 && x <= AnzahlParameter)
					SelectedParameter = &Parameter[x];
			}
			goto select_done;
		}
		i = GetNumber(&p);
		/* x ist gegen die Kodierung geprueft, y gar nicht: Level[x][y]
		   mit y >= CapHoehe ist eine Kachel der naechsten Spalte. Ein
		   Feld ausserhalb der Welt traegt nichts, also wird nichts
		   ausgewaehlt (Review M5). */
		if (i >= 60006 && i <= 60008 && !InWorld(x, y)) {
			DialogIndexFixups++;
			if (i == 60006) SelectedMonster = NULL;
			else if (i == 60007) SelectedGegenstand = NULL;
			else SelectedParameter = NULL;
		} else if (i == 60006) {
			SelectedMonster = NULL;
			if (LevelMonster & Level[x][y].Spezial)
				SelectedMonster = &Monster[FindMonster(x,y)];
		} else if (i == 60007) {
			SelectedGegenstand = NULL;
			if (LevelGegenstand & Level[x][y].Spezial)/* im Level */
				SelectedGegenstand = &Gegenstand[FindGegenstand(x,y)];
		} else if (i == 60008) {
			SelectedParameter = NULL;
			if (LevelParameter & Level[x][y].Spezial)
				SelectedParameter = &Parameter[FindParameter(x,y)];
		} else
			x = i;
	}
	if (x < 60000) return;
	switch (x - 60000) {
	case 0: i = GetNumber(&p);
		SelectedGegenstand = NULL;
		if (i >= 1 && i <= MaxRuck)
			SelectedGegenstand = &Spieler.Rucksack[i];
		break;
	case 1: SelectedGegenstand = &Spieler.rechteHand; break;
	case 2: SelectedGegenstand = &Spieler.linkeHand; break;
	case 3: SelectedGegenstand = &Spieler.Ruestung; break;
	case 4: SelectedGegenstand = &Spieler.Ring; break;
	case 5:	SelectedMonster = NULL;
		if (SReitet & Spieler.Status)
			SelectedMonster = &Spieler.ReitTier;
		break;
	case 6:	i = GetNumber(&p); /* ( schon durch letztes GetNumber */
		SelectedMonster = NULL;
		if (i >= 1 && i <= AnzahlMonster)
			SelectedMonster = &Monster[i];
		break;
	case 7: i = GetNumber(&p);
		SelectedGegenstand = NULL;
		if (i >= 1 && i <= AnzahlGegen)
			SelectedGegenstand = &Gegenstand[i];
		break;
	case 8: i = GetNumber(&p);
		SelectedParameter = NULL;
		if (i >= 1 && i <= AnzahlParameter)
			SelectedParameter = &Parameter[i];
		break;
	}
select_done: ;
#undef p
}

static void XCopy(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned i, x, y;

	x = GetNumber(&p);
	if (x <= V3KoordMax) {/* Level */
		y = GetNumber(&p);
		if (y >= 60000) {
			/* 2-parameter form: #COPY x, 60001
			 * y is the destination, not a coordinate. */
			x = y;
			goto copy_dispatch;
		}
		i = GetNumber(&p);
		if (i == 60006 && SelectedMonster)
			NewMonster(x, y, SelectedMonster);
		else if (i == 60007 && SelectedGegenstand)
			NewGegenstand(x, y, SelectedGegenstand);
		else if (i == 60008 && SelectedParameter)
			NewParameter(x, y, SelectedParameter);
		else
			x = i; /* vielleicht doch für den Spieler? */

	}
copy_dispatch:
	if (x == 60000) { /* Rucksack */
		i = GetNumber(&p);
		if (i >= 1 && i <= MaxRuck && SelectedGegenstand)
			Spieler.Rucksack[i] = *SelectedGegenstand;
	} else {
		if (x == 60001 && SelectedGegenstand)
			Spieler.rechteHand = *SelectedGegenstand;
		else if (x == 60002 && SelectedGegenstand)
			Spieler.linkeHand = *SelectedGegenstand;
		else if  (x == 60003 && SelectedGegenstand)
			Spieler.Ruestung = *SelectedGegenstand;
		else if (x == 60004 && SelectedGegenstand)
			Spieler.Ring = *SelectedGegenstand;
		else if (x == 60005 && SelectedMonster)
			Spieler.ReitTier = *SelectedMonster;
	}
#undef p
}

static void Delete(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned x, y, i;

	x = GetNumber(&p);

	if (x <= V3KoordMax) { /* Level */
		y = GetNumber(&p);
		i = GetNumber(&p);
		if (i == 60006) DeleteMonster(x, y);
		else if (i == 60007) DeleteGegenstand(x, y);
		else if (i == 60008) DeleteParameter(x, y);
		else
			x = i;
	}
	if (x == 60000) {/* Rucksack */
		i = GetNumber(&p);
		if (i >= 1 && i <= MaxRuck)
			Spieler.Rucksack[i].KennNummer = 0;
	} else {
		if (x == 60001)
			Spieler.rechteHand.KennNummer = 0;
		else if (x == 60002)
			Spieler.linkeHand.KennNummer = 0;
		else if (x == 60003)
			Spieler.Ruestung.KennNummer = 0;
		else if (x == 60004)
			Spieler.Ring.KennNummer = 0;
		else if (x == 60005) {
			Spieler.ReitTier.Typ = 0; Spieler.Status &= ~SReitet;
		}
	}
#undef p
}


static void XTeleport(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned x, y, l;

	x = GetNumber(&p);
	y = GetNumber(&p);
	l = GetNumber(&p);
	if (l) {
		/* Ein Ziel ausserhalb -- als Nummer oder als Stelle im
		   Ziellevel -- laesst den Spieler, wo er war, auch im alten
		   Level (Lew Palm, 2026-10-09). SpielerVersetzen meldet es,
		   und fuer den Dialog ist es ein Fehler wie jeder andere. */
		if (!SpielerVersetzen(l, x, y, "#TELEPORT"))
			DialogErrorCount++;
	} else {
		Spieler.LevelNumber = 0;
	}
	Redraw = 1; /* Levelausschnitt neu zeichnen */
#undef p
}

static void Call(CharPtr *ref_p)
{
#define p (*ref_p)
#undef p
}


/* Dialog ausführen *****************************************************/

/* What a run sets up before the first line. */
static void DialogPrologue(void)
{
	Continue = 1;
	DialogHistoryClear();
	OpenWindow = 1;
	x = 0; w = 0;
	Redraw = 0;
	ReturnLevel = 0; /* noch kein GOSUB */
	ZeilenAus = 0;
	DebugLevel = 0;
	LabelAnzahl = 0;
	V3Jump = V3_JUMP_NONE;
}

/* What a run does once it has stopped: the last page of the window, the
   screen underneath, and the map if something moved it. */
static void DialogEpilogue(void)
{
	if (!OpenWindow) {
		if (ZeilenAus > 0 && !DialogAbbruch) {
			unsigned max_pos = DialogHistoryCount > (unsigned)h
				? DialogHistoryCount - h : 0;
			DialogViewport(fx - 1, fy - 1, fx + fw,
				       x, h, max_pos, DV_MODE_ALL);
		}
		RestoreScreen();
	}
	if (Redraw == 1) {
		MakeSichtBereich(1);
		BildGeaendert();
	}
}

/* One source line: read its first token and do what it says. Both executors
   share this, so the only thing they can disagree about is which line comes
   next -- which is the whole question the translation answers. */
static void DialogLine(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned cmd, token;
	String80Type s;

	token = GetToken(&p, &cmd, s);
	if (DebugLevel != 0) {
		switch (token) {
		case VariableToken: Assign(s, Variable[cmd].name); break;
		case CommandToken: Assign(s, XCommand[cmd].name); break;
		}
		WaitTime(0);
		Error(s, 2);
		Continue = 2;
	}
	switch (token) {
	case VariableToken:
		Let(&p, cmd); break;
	case CommandToken:
		XCommand[cmd].action(&p); break;
	case AusgabeToken: Ausgabe(s); break;/* Zeichenkette ausgeben */
	default:
		DialogFehler("Befehl erwartet", "", 65535);
		Continue = 0;
	}
#undef p
}

/* A dialog is a program with jumps, so it can cycle -- and one that waits
   for input inside the cycle does so for ever without ever looking busy.
   Stopping loudly is the lesser fault: playtest treats any FEHLER line as a
   failure, so this cannot pass unnoticed. */
static void DialogReportBudget(unsigned long used)
{
	if (used < DIALOG_LINE_BUDGET) return;
	DialogErrorCount++;
	DialogsThatWouldNotEnd++;
	fprintf(stderr, "FEHLER: Dialog %u laeuft nicht zu Ende (%lu Zeilen)\n",
		DialogNummer, used);
}


/* ===== Translation into the common dialog program ===================== */

/*
 * A HASCS III dialog is a token stream walked a line at a time, and that is
 * what the translation keeps: one IR_HOST per source line, carrying the
 * offset of that line's first token. The tokens stay where they are, so the
 * 21 command implementations and everything Batch 7 checked about the
 * tokenizer are untouched. What the translation resolves is the thing around
 * them -- where a label is, which FindLabel used to answer by scanning the
 * whole buffer on every branch it had not seen before.
 *
 * A label's block is the line AFTER the `#LABEL n` line. NewLabel remembers
 * the position past the label number and ExecuteDialog calls NextLine()
 * after every command, so a jump resumes on the following line; anything
 * sharing the label's line is unreachable. Nothing in the corpus shares one,
 * but the rule is reproduced rather than assumed.
 */
DialogProgram *V3DialogToIR(void)
{
	DialogProgram *p;
	CharPtr at, lineStart;
	unsigned cmd, token;
	String80Type s;
	int labelHere = 0;
	unsigned labelNumber = 0;

	if (!DialogBuffer) return NULL;
	p = IRNew();
	if (!p) return NULL;
	p->dialogNumber = DialogNummer;

	at = DialogBuffer;
	for (;;) {
		lineStart = at;
		/* A label registers the line that follows it, so the block is
		   recorded before the next line's instruction is emitted. */
		if (labelHere) {
			IRAddBlock(p, labelNumber, p->ncode);
			labelHere = 0;
		}
		token = GetToken(&at, &cmd, s);
		if (token == CommandToken && cmd == 4) {   /* #LABEL */
			labelNumber = GetNumber(&at);
			labelHere = 1;
		} else if (token == CommandToken && cmd == 22) {  /* #IFINPUT */
			/* Its patterns are string tokens separated by '|',
			   and they are the only description anywhere of what
			   this dialog will accept. Carried along as a keyword
			   set so a test can type them -- the HASCS I/II side
			   has had that since its prompts became MATCH
			   instructions, and without it every dialog that asks
			   a question has to be skipped. */
			unsigned ids[32], nids = 0;
			CharPtr scan = at;
			for (;;) {
				unsigned t2, c2;
				String80Type q;
				t2 = GetToken(&scan, &c2, q);
				if (t2 == StringToken) {
					if (nids < 32)
						ids[nids++] = IRAddString(p, q);
				} else if (t2 == OperatorToken && c2 == 4) {
					continue;     /* the | between them */
				} else break;
			}
			if (nids) IRAddKeywordSet(p, ids, nids);
		}
		IREmit(p, IR_HOST, 0,
		       (unsigned)(size_t)(lineStart - (CharPtr)DialogBuffer), 0);
		at = lineStart;
		if (!NextLine(&at)) break;
	}
	/* A label on the last line has nowhere to go, which is the same
	   nowhere the token executor reaches by running off the end. */
	if (labelHere)
		IRAddBlock(p, labelNumber, p->ncode);
	return p;
}

void ExecuteDialogIR(DialogProgram *p)
{
	unsigned pc, ret[MaxGosub + 1], retLevel = 0;
	unsigned long fuel = 0;

	if (!p || p->ncode == 0) return;
	V3Active = p;
	for (pc = 0; Continue && !DialogAbbruch && pc < p->ncode && fuel++ < DIALOG_LINE_BUDGET; ) {
		CharPtr line = (CharPtr)DialogBuffer + p->code[pc].b;
		unsigned target;

		p->code[pc].flags |= IR_FLAG_RAN;

		V3Jump = V3_JUMP_NONE;
		DialogLine(&line);
		if (!Continue) break;

		switch (V3Jump) {
		case V3_JUMP_GOTO:
		case V3_JUMP_GOSUB:
			if (V3Jump == V3_JUMP_GOSUB) {
				if (retLevel >= MaxGosub) {
					DialogFehler("Zuviele verschachtelte "
						     "GOSUB", "", 65535);
					Continue = 0;
					break;
				}
				ret[++retLevel] = pc + 1;
			}
			target = IRFindBlock(p, V3JumpLabel);
			if (target == IR_NO_BLOCK) {
				/* The same words FindLabel used, because this
				   is the same failure. */
				DialogFehler("Label nicht gefunden ", "",
					     V3JumpLabel);
				Continue = 0;
				break;
			}
			pc = target;
			break;
		case V3_JUMP_RETURN:
			if (retLevel == 0) { Continue = 0; break; }
			pc = ret[retLevel--];
			break;
		default:
			pc++;
			break;
		}
	}
	V3Active = NULL;
	DialogReportBudget(fuel);
}

void DialogPrologueForTest(void) { DialogPrologue(); }
void DialogEpilogueForTest(void) { DialogEpilogue(); }

void ExecuteDialog(void)
{
	DialogProgram *p;

	DialogPrologue();
	p = V3DialogToIR();
	if (p) {
		ExecuteDialogIR(p);
		IRFree(p);
	}
	DialogEpilogue();
}

void ExecuteDialogTokens(void)
{
	CharPtr p;
	unsigned long fuel = 0;

	DialogPrologue();
	p = DialogBuffer; /* Start am Pufferanfang */

	/* The same bound the HASCS I/II executor has. A dialog is a program
	   with jumps, so it can cycle -- and one that waits for input inside
	   the cycle does so for ever without ever looking busy. Stopping
	   loudly is the lesser fault: playtest treats any FEHLER line as a
	   failure, so this cannot pass unnoticed. */
	while (Continue && !DialogAbbruch && fuel++ < DIALOG_LINE_BUDGET) {
		DialogLine(&p);
		Continue = Continue && NextLine(&p);
		/* XXX should NextLine always be invoked? even if Continue
		 * is 0? --rtc */
	} /* while (Continue) */

	DialogReportBudget(fuel);
	DialogEpilogue();
}


/* Dialog laden *********************************************************/

static void MakeFileName(int c, unsigned n, char *s, size_t ssize)
{
	unsigned i;

	AssignN(s, ssize, "");
	if (n == IniDialog) {
		if (c) AssignN(s, ssize, "X");
		ConcatN(s, ssize, s, IniFile);
		ConcatN(s, ssize, PrgPath, s);
	} else if (n == FelderDialog) {
		if (c) AssignN(s, ssize, "X");
		ConcatN(s, ssize, s, LevelSprites);
		ConcatN(s, ssize, s, ".DAT");
		ConcatN(s, ssize, PrgPath, s);
	} else if (n == ConfigDialog)
		AssignN(s, ssize, /*System.*/Command);
	else if (n < 1000) {
		extern char DialogPrefix[20];
		char tmp[40], found[256];
		if (c) {
			snprintf(tmp, sizeof tmp, "X%s.000", DialogPrefix);
		} else {
			snprintf(tmp, sizeof tmp, "%s.000", DialogPrefix);
		}
		/* Set the NNN digits */
		i = strlen(tmp) - 3;
		tmp[i]   = n / 100 + '0';
		tmp[i+1] = n % 100 / 10 + '0';
		tmp[i+2] = n % 10 + '0';
		/* Case-insensitive lookup (Atari ST filenames have mixed case) */
		if (FindFileCI(DiaPath, tmp, found))
			ConcatN(s, ssize, DiaPath, found);
		else
			ConcatN(s, ssize, DiaPath, tmp); /* fallback to constructed name */
	}
}

static void OldCodeDialog(int code, unsigned long l, CharPtr p)
{
	unsigned long i;
	if (code >= 0)
		SetzeZufall(code);
	else
		SetzeZufall(1);

	/* "FOR i := 0 TO l-1" hiess mit vorzeichenlosem l == 0 vier
	   Milliarden Schritte ueber einen leeren Puffer -- eine leere
	   XDIALOG-Datei reichte (Review N23). */
	for (i = 0; i < l; i++)
		*p++ ^= Zufall(256) - 1;

	SetzeZufall(0L);
}
/* Hier standen OldSaveDialog, OldLoadDialog, V1LoadOrSaveDialog und
   V2LoadOrSaveDialog: Kirchners Werkzeug, Dialoge zwischen kodierter und
   Klartextform umzuschreiben, ohne einen Aufrufer im Baum. Zwei davon
   holten ihren Puffer mit einer Laenge, die erst der danach gelesene
   Kopf setzte (Review N23). Die Lesepfade, die das Spiel braucht --
   LoadDialog, RawLoadDialog, LoadV2Dialog --, stehen woanders. */

/* --- dialogs the loader writes rather than reads ---------------------- */

/* Small and fixed on purpose: what gets generated is the handful of rules
   the older generations kept in code, not content. Overflowing it is a
   programming error, and one that has to be seen rather than absorbed. */
#define MaxGenerated 8

static struct { unsigned number; char *source; } Generated[MaxGenerated];
static unsigned GeneratedCount;

void ClearGeneratedDialogs(void)
{
	unsigned i;
	for (i = 0; i < GeneratedCount; i++) {
		free(Generated[i].source);
		Generated[i].source = NULL;
	}
	GeneratedCount = 0;
	/* The cache may hold a tokenized copy of one of them under its
	   number. Nothing else would evict it, and the next game must not be
	   served the last one's rules. */
	CacheNewGeneration();
}

const char *GeneratedDialogSource(unsigned n)
{
	unsigned i;
	for (i = 0; i < GeneratedCount; i++)
		if (Generated[i].number == n)
			return Generated[i].source;
	return NULL;
}

/* The cache id a dialog is stored under. LoadDialog computes it, and so must
   anything that has to drop what LoadDialog left there. */
#define DialogCacheId(n) ((n) + 1)

/* Wie gross das Programm aus einer Quelle von n Bytes werden kann. Ein
   Quellbyte wird hoechstens zu drei Programmbytes -- ein einbuchstabiges
   Muster in #IFINPUT ist StringToken, Laenge, Zeichen --, alles andere zu
   hoechstens zwei; dazu die Endmarke. */
static unsigned long TokenPufferFuer(unsigned long n)
{
	return 3 * n + 16;
}

void RegisterGeneratedDialog(unsigned n, const char *source)
{
	unsigned i;
	char *copy;

	if (!source) return;
	copy = malloc(strlen(source) + 1);
	if (!copy) { Error("Kein Speicher fuer erzeugten Dialog", 0); return; }
	strcpy(copy, source);

	for (i = 0; i < GeneratedCount; i++)
		if (Generated[i].number == n) {
			free(Generated[i].source);
			Generated[i].source = copy;
			/* The registry is not the only place this dialog
			   lives: once it has run, a tokenized copy sits in
			   the cache under its number, and LoadDialog answers
			   from there before it ever looks here. Writing a new
			   source without dropping that copy runs the old rule
			   for ever, and says nothing about it. */
			{
				unsigned c = GetCache(DialogCacheId(n));
				if (c) FreeCache(c);
			}
			return;
		}
	if (GeneratedCount >= MaxGenerated) {
		free(copy);
		Error("Zu viele erzeugte Dialoge", 0);
		return;
	}
	Generated[GeneratedCount].number = n;
	Generated[GeneratedCount].source = copy;
	GeneratedCount++;
}

int LoadDialog(unsigned n, int coded)
{
	char s[DateiPfadLaenge];
	int f; /* Filehandle */
	unsigned id, i;
	const char *gen;

	DialogNummer = n;
	id = DialogCacheId(n); i = GetCache(id);
	if (i) {
		DialogBreite = Cache[i].CacheInfo1;
		DialogHoehe  = Cache[i].CacheInfo2;
		DialogBuffer = Cache[i].CacheBuffer;
		/* The length belongs with the buffer. It used to be left at
		   whatever the last real load set, so anything asking how long
		   the current program is got the previous one's answer -- and
		   the allocation is bigger than the program, so the buffer
		   size is not the answer either. */
		DialogLaenge = (unsigned long)Cache[i].CachePayload;
		return 1;
	}

	/* A generated dialog has no file. Tokenizing its source is the same
	   step the file path takes after reading and decoding, so from here
	   on the two are indistinguishable -- including to the translator
	   and to everything that reads DialogBreite/DialogHoehe. */
	gen = GeneratedDialogSource(n);
	if (gen) {
		DialogLaenge = (unsigned long)strlen(gen) + 1;
		DialogBuffer = GetBuffer(DialogLaenge);
		memcpy(DialogBuffer, gen, (size_t)DialogLaenge);
		i = NewCache(id, TokenPufferFuer(DialogLaenge));
		if (!Tokenize(DialogBuffer, Cache[i].CacheBuffer,
			      TokenPufferFuer(DialogLaenge), &DialogLaenge)) {
			FreeCache(i);
			return 0;
		}
		Cache[i].CacheInfo1 = DialogBreite;
		Cache[i].CacheInfo2 = DialogHoehe;
		Cache[i].CachePayload = (int)DialogLaenge;
		DialogBuffer = Cache[i].CacheBuffer;
		return 1;
	}

	MakeFileName(coded, n, s, sizeof s);
	DialogLaenge = FileLength(s);
	if (FileError) return 0;

	DialogBuffer = GetBuffer(DialogLaenge);
	f = OpenFile(s);
	if (FileError) return 0;
	ReadFile(f, DialogLaenge, DialogBuffer);
	if (FileError) { CloseFile(f); return 0; }
	CloseFile(f);

	if (coded)
		OldCodeDialog(BenutzerNummer, DialogLaenge, DialogBuffer);

	/* Aus der Codepage des ST in die Sprache der Engine -- hier, wo die
	   Quelle gelesen wird, und nicht spaeter im Tokenstrom, in dem ein
	   hohes Byte auch ein Token sein kann.
	   Ohne diesen Schritt kam das Intro von Das Grab von Manuleos als
	   "gro?er Magier" auf den Schirm: ein rohes 0x9E steht in keiner
	   Tabelle, und GlyphFor macht daraus ein Fragezeichen. Ein erzeugter
	   Dialog geht diesen Weg nicht -- der ist schon UTF-8. */
	{
		char *utf8 = Allocate((size_t)DialogLaenge * Utf8ProZeichen + 16);
		unsigned long neu;
		if (!utf8) return 0;
		/* Ein natives Spiel liefert seine Dialoge schon in UTF-8; ein
		   zweites Mal gewandelt, wird aus jedem Umlaut zwei Zeichen. */
		if (Fmt.Nativ) {
			memcpy(utf8, DialogBuffer, (size_t)DialogLaenge);
			neu = DialogLaenge;
		} else
			neu = (unsigned long)AtariToUtf8N(DialogBuffer,
							  (size_t)DialogLaenge, utf8,
							  (size_t)DialogLaenge
							  * Utf8ProZeichen + 15);
		utf8[neu] = '\0';
		DialogLaenge = neu;
		i = NewCache(id, TokenPufferFuer(DialogLaenge));
		if (!Tokenize(utf8, Cache[i].CacheBuffer,
			      TokenPufferFuer(DialogLaenge), &DialogLaenge)) {
			Deallocate((void **)&utf8);
			FreeCache(i);
			return 0;
		} /* Syntaxfehler */
		Deallocate((void **)&utf8);
	}
	Cache[i].CacheInfo1 = DialogBreite;
	Cache[i].CacheInfo2 = DialogHoehe;
	Cache[i].CachePayload = (int)DialogLaenge;
	DialogBuffer = Cache[i].CacheBuffer;
	return 1;
}

/* How many entries the variable table has, so an audit can say what an index
   out of range would mean. */
unsigned VariableTableSize(void)
{
	return (unsigned)(sizeof Variable / sizeof Variable[0]);
}

unsigned long TestDialogProgram(char *out, unsigned long max)
{
	unsigned long n = DialogLaenge;
	if (out && DialogBuffer)
		memcpy(out, DialogBuffer, n < max ? (size_t)n : (size_t)max);
	return n;
}

const void *TestDialogPuffer(void)
{
	return DialogBuffer;
}

int SaveDialog(unsigned n, int coded)
{
	char s[DateiPfadLaenge];
	int f;
	unsigned long l;
	BITSET *p;

	MakeFileName(!coded, n, s, sizeof s);
	l = FileLength(s); if (l == 0) return 0;
	p = GetBuffer(l);
	f = OpenFile(s); ReadFile(f, l, p); CloseFile(f);
	OldCodeDialog(BenutzerNummer, l, (CharPtr)p);
	MakeFileName(coded, n, s, sizeof s);
	f = CreateFile(s); WriteFile(f, l, p); CloseFile(f);
	return !FileError;
}


/* Dialog ausführen *****************************************************/

/* Wer einen HASCS-I/II-Dialog spricht, als die Zahl, die das Original
   DoDialog mitgibt (HASCSKOM.MOD:808): 0 fuer eine Platte und den Level
   (HASCSGAM.MOD:314, :513), i fuer Monster[i] (HASCSMON.MOD:130), 1000
   und 1001 fuer die rechte und linke Hand (HASCSSPI.MOD:905-907).

   Sie wurde aus SelectedMonster abgeleitet, das nur DoMonsterDialog setzt
   und niemand zuruecksetzt: nach einem Monstergespraech trug jeder
   Plattendialog die Nummer dieses Monsters, und DNeuDialog, DStatus und
   DMonsterGeht trafen das Wesen statt der Platte (Review M19). Jetzt sagt
   der Einstieg, wer spricht, und gilt fuer genau diesen Aufruf. Die
   HASCS-III-Auswahl (#SELECT) bleibt, wie sie im Original ist. */
static void DialogAusfuehrenEinmal(unsigned n, unsigned sprecher);

/* Ein abgebrochenes Gespraech endet ganz: auch der Dialog, der diesen
   aufgerufen hat, hoert auf; erst wenn der aeusserste zurueck ist, gilt
   der Abbruch nicht mehr. */
static void DialogAusfuehren(unsigned n, unsigned sprecher)
{
	static int tiefe;
	if (tiefe++ == 0) DialogAbbruch = 0;
	DialogAusfuehrenEinmal(n, sprecher);
	if (--tiefe == 0) DialogAbbruch = 0;
}

static void DialogAusfuehrenEinmal(unsigned n, unsigned sprecher)
{
	/* Line-record dialogs (HASCS I/II) go to the V2 executor -- unless the
	   loader wrote this one, in which case it wins over a file of the same
	   number. That is the point of generating it: HASCS I ships a
	   DIALOG.000 that draws an empty window, and the intro it should have
	   drawn lives in an inscription. */
	if (!Fmt.TokenizedDialogs && !GeneratedDialogSource(n)) {
		V2DialogLine v2lines[V2_MAX_DIALOG];
		int v2count = 0;
		if (LoadV2Dialog(n, v2lines, &v2count)) {
			ExecuteV2Dialog(v2lines, v2count, sprecher);
			return;
		}
	}

	/* HASCS III path (or V2 fallback failed) */
	if (!LoadDialog(n, 0)) {     /* uncoded HASCS III */
		FileError = FALSE;
		if (!LoadDialog(n, 1)) { /* coded HASCS III */
			DialogFehler("Dialog nicht geladen", "", 65535);
			return;
		}
	}
	ExecuteDialog();
}

int DialogBenutztLernen(unsigned n)
{
	static char wort[1024];
	unsigned idx = 0, i, t, w;
	CharPtr p, ende;
	for (i = 1; i <= MaxVariable; i++)
		if (strcmp(Variable[i].name, "SPIELER.LERNEN") == 0) idx = i;
	if (idx == 0) return 0;
	/* Wer nur nachsieht, laedt zur Probe: dass ein Dialog sich nicht
	   laden laesst, ist hier eine Antwort, kein Fehler. */
	if (!LoadDialog(n, 0)) {
		FileError = FALSE;
		if (!LoadDialog(n, 1)) { FileError = FALSE; return 0; }
	}
	p = DialogBuffer;
	ende = DialogBuffer + DialogLaenge;
	while (p && p < ende) {
		CharPtr vorher = p;
		t = GetToken(&p, &w, wort);
		if (t == TextEndeToken) break;
		if (t == VariableToken && w == idx) return 1;
		/* Ein Zeilenende ruecken weder GetToken noch NextLine selbst
		   ueber; und was GetToken nicht kennt, wird uebersprungen. */
		if (p == vorher) p++;
	}
	return 0;
}

/* Die Nummern der Dialogdateien in DiaPath: PRAEFIX.NNN, wobei PRAEFIX das
   des Spiels ist (DIALOG, T_DIA, TKOM) oder XDIALOG. Ein BILD.NNN daneben
   ist kein Dialog. */
static int DialogDateiNummer(const char *name)
{
	const char *punkt = strrchr(name, '.');
	size_t l;
	if (!punkt || strlen(punkt) != 4 || !isdigit((unsigned char)punkt[1])
	    || !isdigit((unsigned char)punkt[2]) || !isdigit((unsigned char)punkt[3]))
		return -1;
	l = (size_t)(punkt - name);
	if ((l == strlen(DialogPrefix) && strncasecmp(name, DialogPrefix, l) == 0)
	    || (l == 6 && strncasecmp(name, "DIALOG", 6) == 0)
	    || (l == 7 && strncasecmp(name, "XDIALOG", 7) == 0))
		return atoi(punkt + 1);
	return -1;
}

unsigned LehrmeisterDialog;

int LehrmeisterImSpiel(void)
{
	static V2DialogLine zeilen[V2_MAX_DIALOG];
	static unsigned char gesehen[1000];
	DIR *d = opendir(DiaPath);
	struct dirent *e;
	int da = 0, alt = ShowError;
	if (!d) return 0;
	memset(gesehen, 0, sizeof gesehen);
	LehrmeisterDialog = 0;
	ShowError = FALSE;
	while (!da && (e = readdir(d)) != NULL) {
		int n = DialogDateiNummer(e->d_name), anzahl = 0, k;
		if (n < 0 || n >= 1000 || gesehen[n]) continue;
		gesehen[n] = 1;
		if (!Fmt.TokenizedDialogs) {
			if (LoadV2Dialog((unsigned)n, zeilen, &anzahl))
				for (k = 0; k < anzahl; k++)
					if (zeilen[k].Aktion == 17) da = 1;   /* DLern */
		} else
			da = DialogBenutztLernen((unsigned)n);
		if (da) LehrmeisterDialog = (unsigned)n;
		FileError = FALSE;   /* zur Probe geladen, siehe oben */
	}
	closedir(d);
	ShowError = alt;
	return da;
}

void DoDialog(unsigned n)
{
	DialogAusfuehren(n, 0);
}

void DoMonsterDialog(unsigned n, MonsterTyp *ref_m)
{
#define m (*ref_m)
	unsigned i, mnr = 0;
	char vorName[sizeof GespraechName];
	int vorBild = GespraechBild;
	SelectedMonster = &m;
	for (i = 1; i <= AnzahlMonster; i++)
		if (&Monster[i] == &m) { mnr = i; break; }
	/* Die Titelzeile des Fensters: mit wem man spricht. Wie es vorher
	   war, kommt zurueck -- ein Dialog kann einen anderen rufen. */
	snprintf(vorName, sizeof vorName, "%s", GespraechName);
	GespraechSetzen(m.Name, (int)(256 + m.Typ));
	DialogAusfuehren(n, mnr);
	GespraechSetzen(vorName, vorBild);
#undef m
}

void DoGegenstandDialog(unsigned n, GegenstandTyp *ref_g)
{
#define g (*ref_g)
	SelectedGegenstand = &g;
	DialogAusfuehren(n, &g == &Spieler.rechteHand ? 1000
			  : &g == &Spieler.linkeHand ? 1001 : 0);
#undef g
}

void DoParameterDialog(unsigned n, ParameterTyp *ref_p)
{
#define p (*ref_p)
	SelectedParameter = &p;
	DialogAusfuehren(n, 0);
#undef p
}

/************************************************************************/

/* Oracle test helpers — load raw dialog text without tokenizing,
 * and expose the static Tokenize() for direct comparison. */

unsigned long RawLoadDialog(unsigned n, int coded, char *out, unsigned long max_size)
{
	char s[DateiPfadLaenge];
	int f;
	unsigned long len;

	MakeFileName(coded, n, s, sizeof s);
	len = FileLength(s);
	if (FileError || len == 0 || len > max_size) { FileError = FALSE; return 0; }

	f = OpenFile(s);
	if (FileError) { FileError = FALSE; return 0; }
	ReadFile(f, len, out);
	if (FileError) { CloseFile(f); FileError = FALSE; return 0; }
	CloseFile(f);

	if (coded)
		OldCodeDialog(BenutzerNummer, len, out);

	out[len] = '\0';
	return len;
}

int TestTokenize(char *input, char *output, unsigned long *out_len)
{
	LabelAnzahl = 0;
	DialogBreite = 0;
	DialogHoehe = 0;
	/* ohne Grenze, wie bisher: der Aufrufer kennt seinen Puffer */
	return Tokenize(input, output, (unsigned long)1 << 30, out_len);
}

int TestTokenizeN(char *input, char *output, unsigned long out_size,
                  unsigned long *out_len)
{
	LabelAnzahl = 0;
	DialogBreite = 0;
	DialogHoehe = 0;
	return Tokenize(input, output, out_size, out_len);
}

/* V2Dialog — HASCS I/II Dialog Parser and Executor
 *
 * Faithful C port of the Modula-2 dialog system from
 * HASCSKOM.MOD and HASCSDIS.MOD (HASCS II v2.04).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "compat.h"
#include "Charset.h"
#include "V2Dialog.h"
#include "DialogIR.h"
#include "Dialog.h"
#include "Global.h"
#include "Graphics.h"
#include "Output.h"
#include "System.h"
#include "Spieler.h"
#include "Disk.h"
#include "Game.h"
#include "Image.h"
#include "GameScanner.h"

/* Dialog action codes — from HASCSGLO.DEF */
#define DStatus         1
#define DFeldAenderung  2
#define DSchluessel     3
#define DNeuDialog      4
#define DGegenEins      5
#define DMinusGold      6
#define DPlusGold       7
#define DMonsterGeht    8
#define DGegenMehr      9
#define DBasisMax       10
#define DMinusEP        11
#define DBasiswert      12
#define DTeleport       13
#define DNimmGegen      14
#define DTestGegen      15
#define DTestFeld       16
#define DLern           17
#define DBasisMin       18
#define DTestKlasse     19
#define DTestRucksack   20
#define DTestFlag       21
#define DSetFlag        22
#define DParameter      23
#define DSpielerStatus  24
#define DSpielerLevel   25
#define DSpielerXY      26
#define DPlusEP         27
#define DTypStatus      28
#define DSpielerGenus   29
#define DSpielerTP      30
#define DSpielerNahrung 31
#define DZufall         32
#define DSpielerZuege   33
#define DSpeichern      34
#define DLevelDialog    35
#define DGegenTest      36
#define DBitFlag        37
#define DLevelParameter 38
#define DGegenHand      39
#define DSpielerSprite  40
#define DMonsterStats   41
#define DBild           42
#define DProgram        43
#define DBeritten       44
#define DZielMonster    45
#define DWait           46
#define DCheckSum       100


/* ===== ReadBlockBuffer — in-memory ReadBlock decryption ===== */
/* Uses shared PseudoZufall/ZufallsZahl from Disk.c */

int ReadBlockBuffer(const unsigned char *buf, unsigned data_size, unsigned char *out)
{
	unsigned i;
	unsigned long pruef, test;

	if (data_size == 0) return 1;

	/* Extract 3-byte seed from trailer */
	ZufallsZahl = (unsigned long)buf[data_size] * 65536 +
		(unsigned long)buf[data_size + 1] * 256 +
		(unsigned long)buf[data_size + 2];

	/* Extract 2-byte checksum from trailer */
	test = (unsigned long)buf[data_size + 3] * 256 +
		(unsigned long)buf[data_size + 4];

	/* Decrypt */
	pruef = 0;
	for (i = 0; i < data_size; i++) {
		out[i] = ((unsigned)buf[i] + 256 - PseudoZufall(256)) % 256;
		pruef = (pruef * 3 + (unsigned long)out[i]) % 65536;
	}

	return (test == pruef) ? 1 : 0;
}


/* ===== V2 Dialog Parser — port of FillDialog from HASCSDIS.MOD ===== */

static void FillCard(const char **pp, unsigned *c)
{
	const char *p = *pp;
	*c = 0;
	while (*p == ' ') p++;
	while (*p >= '0' && *p <= '9') {
		*c = 10 * (*c) + (*p - '0');
		p++;
	}
	*pp = p;
}

static void FillString(const char **pp, char *s, int maxlen)
{
	const char *p = *pp;
	int i = 0;
	while (*p == ' ') p++;
	while (*p >= ' ' && i < maxlen - 1) {
		s[i++] = *p++;
	}
	s[i] = '\0';
	/* Skip to end of line */
	while (*p >= ' ') p++;
	/* Skip newlines/control chars */
	while (*p != '\0' && *p < ' ') p++;
	*pp = p;
}

static void ReadLine(const char **pp)
{
	const char *p = *pp;
	while (*p >= ' ') p++;
	while (*p != '\0' && *p < ' ') p++;
	*pp = p;
}

int ParseV2Dialog(const char *buf, V2DialogLine *lines, int max_lines)
{
	const char *p = buf;
	int i = 0;
	unsigned nr;

	while (i < max_lines - 1 && *p != '\0') {
		FillCard(&p, &nr);
		if (nr != 0) {
			lines[i].Nummer = nr;
			FillCard(&p, &lines[i].next);
			FillCard(&p, &lines[i].Aktion);
			FillCard(&p, &lines[i].FeldX);
			FillCard(&p, &lines[i].FeldY);
			FillCard(&p, &lines[i].FeldNummer);
			FillString(&p, lines[i].Text, sizeof lines[i].Text);
			/* Ein natives Spiel schreibt seine Dialoge in UTF-8, und
			   jeden Text hinter ein '^', wie HASCS I es in seinen
			   Binaerdialogen tut: FillString ueberspringt fuehrende
			   Leerzeichen, und mit ihnen ruecken die Titeltafeln von
			   HASCS I ihre Zeilen ein. */
			if (Fmt.Nativ) {
				if (lines[i].Text[0] == '^')
					memmove(lines[i].Text, lines[i].Text + 1,
						strlen(lines[i].Text));
			} else
				AtariToUtf8InPlace(lines[i].Text, sizeof lines[i].Text);
			i++;
		} else {
			ReadLine(&p);
		}
	}

	/* Sentinel */
	if (i < max_lines)
		lines[i].Nummer = 0;

	return i;
}


/* ===== V2 Dialog Loading ===== */

unsigned long V2DialogFileLoads;
unsigned long DialogsThatWouldNotEnd;
unsigned V2StatusFixups;
unsigned DialogIndexFixups;

/* Parsed dialogs live in the same cache as everything else, in an id range of
   their own: pictures are n + 1024 and HASCS III programs are n + 1, so
   n + 4096 cannot meet either. The generation the cache stamps on an entry is
   what keeps one game's dialog 3 away from another's. */
#define V2_CACHE_ID(n) ((unsigned)(n) + 4096)

static int LoadV2DialogFromFile(unsigned n, V2DialogLine *lines, int *count);

/* Eine Bitnummer aus einem HASCS-I/II-Dialog in die Zaehlung von HASCS IV.
 *
 * Die beiden Generationen nummerieren den Spielerstatus vollstaendig
 * verschieden -- HASCS_II.204/HASCSGLO.DEF:68-77 gegen
 * HASCSIII/250295/HASCSGLO.D:71-83 -- und Aktion 24 traegt eine Nummer,
 * keine Maske. Ungewandelt toetet ein Dialog niemanden, sondern gibt ihm
 * ein Schild.
 *
 * SNormal hat in HASCS III kein Gegenstueck; HASCS IV haelt es oberhalb
 * der sechzehn Bits frei, damit ein Dialog, der es setzt oder abfragt,
 * nicht auf etwas anderes zeigt. */
/* Was in HASCS I und II nicht zum Statuswort gehoerte, sondern eigene
 * Felder waren (`reitet, maennlich : BOOLEAN`, HASCS_II.204/HASCSGLO.DEF:297)
 * -- HASCS IV haelt es als Bits im selben Wort. Wo ein Dialog das Wort
 * neu setzt (`Status := {}; INCL(...)`, Aktion 24 und 30), bleibt es. */
#define V2EigeneFelder (SReitet | SMann)

unsigned V2StatusBit(unsigned bit)
{
	static const unsigned nach[10] = {
		12,  /* STot */
		16,  /* SNormal */
		 0,  /* SSchild */
		 5,  /* SUnsichtbar */
		 7,  /* SVersteinert */
		 8,  /* SKraft */
		 9,  /* SBetrunken */
		10,  /* SLicht */
		11,  /* SMagisch */
		13,  /* SAusruhen */
	};
	if (!Fmt.StatusBitsV2 || bit >= 10)
		return bit;
	return nach[bit];
}

int LoadV2Dialog(unsigned n, V2DialogLine *lines, int *count)
{
	unsigned i;
	size_t bytes;

	i = GetCache(V2_CACHE_ID(n));
	if (i) {
		*count = Cache[i].CacheInfo1;
		memcpy(lines, Cache[i].CacheBuffer,
		       (size_t)*count * sizeof(V2DialogLine));
		return 1;
	}

	if (!LoadV2DialogFromFile(n, lines, count) || *count <= 0)
		return 0;

	/* Uebersetzt wird hier und nicht in ParseV2Dialog: der Parser wird
	   Feld fuer Feld gegen Kirchners FillDialog geprueft und muss lesen,
	   was dasteht. Was die Nummer *bedeutet*, ist eine Frage an das
	   Format, und die beantwortet der Lader -- einmal, vor dem Cache. */
	{
		int k;
		for (k = 0; k < *count; k++)
			if (lines[k].Aktion == DSpielerStatus)
				lines[k].FeldX = V2StatusBit(lines[k].FeldX);
	}

	bytes = (size_t)*count * sizeof(V2DialogLine);
	i = NewCache(V2_CACHE_ID(n), bytes);
	if (i) {
		memcpy(Cache[i].CacheBuffer, lines, bytes);
		Cache[i].CacheInfo1 = *count;
		Cache[i].CachePayload = (int)bytes;
	}
	return 1;
}

static int LoadV2DialogFromFile(unsigned n, V2DialogLine *lines, int *count)
{
	char path[DateiPfadLaenge];
	FILE *f;
	long file_size;
	unsigned char *raw;

	/* Build filename: DiaPath + DialogPrefix + .NNN */
	snprintf(path, sizeof path, "%s%s.%03u", DiaPath, DialogPrefix, n);

	f = fopen(path, "rb");
	if (!f) return 0;
	V2DialogFileLoads++;

	fseek(f, 0, SEEK_END);
	file_size = ftell(f);
	fseek(f, 0, SEEK_SET);

	if (file_size <= 0) {
		fclose(f);
		return 0;
	}

	raw = Allocate(file_size + 1);
	if (!raw) {
		fclose(f);
		return 0;
	}

	fread(raw, 1, file_size, f);
	fclose(f);

	/* Detect format: HASCS II ReadBlock binary if first 2 bytes + 9 == file_size */
	if (file_size >= 9) {
		unsigned data_size = raw[0] * 256 + raw[1];
		if (data_size + 9 == (unsigned)file_size) {
			/* Binary format: 2 bytes data_size + 2 bytes dialog number +
			   data_size bytes ciphertext + 5 bytes trailer */
			unsigned char *decrypted = Allocate(data_size + 1);
			if (!decrypted) {
				Deallocate((void **)&raw);
				return 0;
			}
			int ok = ReadBlockBuffer(raw + 4, data_size, decrypted);
			Deallocate((void **)&raw);
			if (!ok) {
				Deallocate((void **)&decrypted);
				return 0;
			}
			decrypted[data_size] = '\0';
			*count = ParseV2Dialog((char *)decrypted, lines, V2_MAX_DIALOG);
			Deallocate((void **)&decrypted);
			return (*count > 0) ? 1 : 0;
		}
	}

	/* Detect HASCS I V1 binary format: 4-byte header + count*74 byte records.
	 * Record layout (74 bytes, per HASCSKOM.DEF DialogString):
	 *   [Nummer:2BE][Text:62][a1:2BE][a2:2BE][a3:2BE][a4:2BE][next:2BE]
	 * where a1=action, a2/a3/a4=params, next=jump target.
	 * Some HASCS II games (Vartoria) also use V1 binary dialog files. */
	if (file_size >= 4) {
		unsigned rec_count = raw[0] * 256 + raw[1];
		if (rec_count > 0 && rec_count < V2_MAX_DIALOG
		    && (unsigned)file_size == 4 + rec_count * 74) {
			/* V1 XOR-decrypt the record data (offset 4 onward) */
			V1DecodeBuffer(0, file_size - 4, (char *)(raw + 4));
			int i = 0;
			for (unsigned r = 0; r < rec_count && i < V2_MAX_DIALOG - 1; r++) {
				unsigned char *rec = raw + 4 + r * 74;
				unsigned nr = rec[0] * 256 + rec[1];
				if (nr == 0) continue; /* sentinel */
				lines[i].Nummer     = nr;
				lines[i].Aktion     = rec[64] * 256 + rec[65];
				lines[i].FeldX      = rec[66] * 256 + rec[67];
				lines[i].FeldY      = rec[68] * 256 + rec[69];
				lines[i].FeldNummer = rec[70] * 256 + rec[71];
				lines[i].next       = rec[72] * 256 + rec[73];
				/* V1 action 9 = Teleport; remap to V2's DTeleport (13) */
				if (lines[i].Aktion == 9)
					lines[i].Aktion = 13;
				/* Text at bytes 2..63 (62 bytes), strip leading '^' */
				int src = 2;
				if (rec[src] == '^') src++;
				int j = 0;
				while (src < 64 && rec[src] != '\0'
				       && j < (int)sizeof(lines[0].Text) - 1)
					lines[i].Text[j++] = rec[src++];
				lines[i].Text[j] = '\0';
				/* Aus der Codepage des ST in die Sprache der
				   Engine. Jeder Lader tut das; dieser hier tat
				   es nicht, und ein rohes 0x9E ist als UTF-8
				   kein Zeichen -- Vartorias "Verlaßt" kam als
				   "Verla?t" auf den Schirm. */
				AtariToUtf8InPlace(lines[i].Text,
				                   sizeof lines[i].Text);
				i++;
			}
			if (i < V2_MAX_DIALOG)
				lines[i].Nummer = 0; /* sentinel */
			Deallocate((void **)&raw);
			*count = i;

			/* V1 binary dialogs with all next=0 are sequential text
			 * displays (like inscriptions). Flatten them: deduplicate
			 * Nummern (to avoid keyword input), renumber sequentially,
			 * and chain via next links.
			 * Example: Vartoria dialog 0 — intro text with 26 lines,
			 * all next=0, meant to display as scrolling text. */
			{
				int all_zero = 1;
				for (int k = 0; k < i; k++)
					if (lines[k].next != 0) { all_zero = 0; break; }
				if (all_zero && i > 1) {
					/* Deduplicate: keep only first of each Nummer */
					int out = 0;
					for (int k = 0; k < i; k++) {
						int dup = 0;
						for (int m = 0; m < out; m++)
							if (lines[m].Nummer == lines[k].Nummer)
								{ dup = 1; break; }
						if (!dup) {
							if (out != k)
								lines[out] = lines[k];
							out++;
						}
					}
					i = out;
					/* Renumber 1..N and chain sequentially */
					for (int k = 0; k < i; k++) {
						lines[k].Nummer = k + 1;
						lines[k].next = (k + 1 < i) ? k + 2 : 0;
						lines[k].Aktion = 0;
					}
					if (i < V2_MAX_DIALOG)
						lines[i].Nummer = 0;
					*count = i;
				}
			}

			return (i > 0) ? 1 : 0;
		}
	}

	/* Plaintext format */
	raw[file_size] = '\0';
	*count = ParseV2Dialog((char *)raw, lines, V2_MAX_DIALOG);
	Deallocate((void **)&raw);

	/* V1 plaintext field order is [Aktion][FeldX][FeldY][FeldNummer][next],
	 * but ParseV2Dialog reads V2 order [next][Aktion][FeldX][FeldY][FeldNummer].
	 * Rotate the five fields back to V1 meaning. */
	if (Fmt.V1PlaintextFieldOrder) {
		for (int i = 0; i < *count; i++) {
			unsigned a = lines[i].next;       /* actually V1 Aktion */
			unsigned fx = lines[i].Aktion;    /* actually V1 FeldX */
			unsigned fy = lines[i].FeldX;     /* actually V1 FeldY */
			unsigned fn = lines[i].FeldY;     /* actually V1 FeldNummer */
			unsigned nx = lines[i].FeldNummer; /* actually V1 next */
			lines[i].Aktion     = (a == 9) ? 13 : a; /* remap Teleport */
			lines[i].FeldX      = fx;
			lines[i].FeldY      = fy;
			lines[i].FeldNummer = fn;
			lines[i].next       = nx;
		}
	}

	return (*count > 0) ? 1 : 0;
}


/* ===== V2 Keyword Matching — port of Vergleich from HASCSKOM.MOD ===== */

int V2Vergleich(const char *s1, const char *s2)
{
	int len2;

	/* Get length of s2 */
	len2 = 0;
	while (s2[len2] != '\0') len2++;

	/* Empty input = dialog abort? */
	if (s1[0] == '\0')
		return (s2[0] == '+') ? 1 : 0;

	/* Empty keyword or '*' matches anything */
	if (len2 == 0 || s2[0] == '*')
		return 1;

	/* Substring search: is s2 anywhere in s1? (case-insensitive) */
	/* Zeichenweise, nicht byteweise: seit die Texte UTF-8 tragen, ist ein
	   Umlaut zwei Bytes, und cap() auf einem einzelnen Byte kann "ae" und
	   "AE" nicht mehr gleichsetzen. Fuer ein Stichwort, das der Spieler
	   eintippt, ist genau das der Unterschied zwischen Treffer und
	   Nichttreffer. */
	return Utf8StichwortIn(s1, s2) ? 1 : 0;
}


/* ===== V2 Dialog Execution — port of MakeDialog/Aktion from HASCSKOM.MOD ===== */

/* Compare items by KennNummer + Name — port of GleichGegen */
static int GleichGegen(GegenstandTyp *a, GegenstandTyp *b)
{
	int i;
	if (a->KennNummer == b->KennNummer) {
		if (a->Name[0] == '\0') return 1; /* matches anything */
		i = 0;
		while (a->Name[i] == b->Name[i]) {
			if (a->Name[i] == '\0') return 1;
			i++;
		}
	}
	return 0;
}

/* Dialog display state */
int V2Display;       /* TRUE = window not yet opened */
int V2PlayerRedraw;
int V2ScreenRedraw;
unsigned V2EPkte;
static unsigned V2Counter;
static int V2Ungelesen;  /* eine volle Seite, die nicht gewartet hat */
static unsigned V2LinesMax;

/* Window geometry */
static unsigned V2Zeilen, V2Spalten;
static unsigned V2x1, V2y1, V2xl, V2yl;
static unsigned V2xOff, V2yOff;
static unsigned V2RahmenX, V2RahmenY;

void V2FensterMass(const V2DialogLine *lines, int count,
                   unsigned *spalten, unsigned *zeilen)
{
	unsigned l, z = 0, s = 0;
	int i;
	*spalten = 0; *zeilen = 0;
	for (i = 0; i < count; i++) {
		if (lines[i].Nummer == 0) break;
		if (lines[i].Aktion == DBild) {
			z = lines[i].FeldY / 16; /* Height */
			s = lines[i].FeldX / 8;  /* Width — using FeldX for BildNummer's Breite */
		} else if (lines[i].Text[0] != '-' && lines[i].Text[0] != '*') {
			/* Zeichen, nicht Bytes (Review N20): das Original
			   zaehlte Bytes einer Ein-Byte-Codepage, hier ist ein
			   Umlaut zwei, und das Fenster wurde zu breit. */
			l = Utf8Length(lines[i].Text);
			if (*spalten < l) *spalten = l;
			(*zeilen)++;
		}
	}
	if (z > *zeilen) *zeilen = z;
	if (s > *spalten) *spalten = s;
}

static void V2OpenDisplay(V2DialogLine *lines, int count)
{

	V2Display = FALSE;
	V2FensterMass(lines, count, &V2Spalten, &V2Zeilen);
	if (V2Zeilen > 17) V2Zeilen = 17;
	if (V2Spalten > 60) V2Spalten = 60;
	if (V2Spalten == 0) V2Spalten = 40; /* default */
	if (V2Zeilen == 0) V2Zeilen = 5;    /* default */

	V2RahmenY = 11 - (V2Zeilen - 1) / 2;
	V2RahmenX = 18 - (V2Spalten - 1) / 4;
	V2x1 = (V2RahmenX * 2 + 2) * 8;
	V2y1 = (V2RahmenY + 1) * 16;
	V2xl = V2Spalten * 8;
	V2yl = (V2Zeilen - 1) * 16;
	V2xOff = V2RahmenX * 2 + 2;
	V2yOff = V2RahmenY + V2Zeilen;

	V2Counter = 0;
	V2LinesMax = V2Zeilen;

	ReserveScreen(V2RahmenX, V2RahmenY,
	              V2RahmenX + (V2Spalten - 1) / 2 + 2,
	              V2RahmenY + (V2Zeilen - 1) + 2);
	GespraechFensterMerken(V2Spalten);
}

static void V2ClearDisplayLine(void)
{
	FillRectangle(V2RahmenX + 1, V2RahmenY + V2Zeilen,
	              V2RahmenX + (V2Spalten - 1) / 2 + 1,
	              V2RahmenY + V2Zeilen, &SystemSprite[0]);
}

static void V2ZeileGezaehlt(void);

static void V2PrintString(V2DialogLine *lines, int count, const char *s)
{
	if (s[0] == '-') return;

	/* 61 Zeichen, wie das Feld des Originals; nach Bytes geschnitten
	   halbierte das einen Umlaut am Rand (Review N20). */
	char buf[61 * Utf8ProZeichen + 1];
	Utf8CopyChars(buf, sizeof buf, s, 61);

	if (buf[0] == '^')
		buf[0] = ' ';

	if (V2Display)
		V2OpenDisplay(lines, count);

	if (V2yl > 0)
		Copy(3, V2x1, V2y1 + 16, V2xl, V2yl, V2x1, V2y1);

	V2ClearDisplayLine();
	PrintAt(V2xOff, V2yOff, buf);
	DialogHistoryPush(buf);
	V2ZeileGezaehlt();
}

/* Eine Zeile mehr im Fenster -- Text oder ein Streifen eines Bildes.
   Ist die Seite voll, wartet das Gespraech, wo das Ungelesene nicht mehr
   passt. */
static void V2ZeileGezaehlt(void)
{
	V2Counter++;
	if (V2Counter == V2LinesMax) {
		unsigned max_pos = DialogHistoryCount > V2LinesMax
			? DialogHistoryCount - V2LinesMax : 0;
		int r = DialogViewport(V2RahmenX, V2RahmenY,
		               V2RahmenX + (V2Spalten - 1) / 2 + 2,
		               V2xOff, V2LinesMax, max_pos, DV_MODE_SEITE);
		/* Wheel-down: advance one line only (next line triggers
		 * another page boundary).  RETURN: full page. Hat die Seite
		 * nicht gewartet, ist sie ungelesen: sonst schloss eine
		 * Inschrift, die das Fenster genau fuellt, ohne zu warten
		 * (V2DialogEpilogue; Rhoden, 2026-10-25). */
		V2Ungelesen = r == DV_NICHT_GEWARTET;
		V2Counter = r == 1 ? V2LinesMax - 1 : 0;
	}
}

static void V2InputText(V2DialogLine *lines, int count, char *eingabe, int maxlen)
{
	unsigned i;

	if (V2Display)
		V2OpenDisplay(lines, count);

	if (V2yl > 0)
		Copy(3, V2x1, V2y1 + 16, V2xl, V2yl, V2x1, V2y1);

	GotoXY(V2xOff, V2yOff);
	for (i = 1; i <= V2Spalten; i++)
		Print(" ");

	eingabe[0] = '\0';
	i = V2Spalten - 1;
	if (i >= 50) i = 49;
	GotoXY(V2xOff, V2yOff);
	/* Die Groesse muss der Aufrufer nennen: `eingabe` ist hier ein
	   Zeiger, und DESTSIZE verweigert den zu Recht (Pitfall 18). */
	InputStringN(eingabe, (size_t)maxlen, i);
	DialogHistoryPushAntwort(eingabe);
	V2Counter = 0;
	V2Ungelesen = 0;
}


/* ===== Action Handler — port of Aktion from HASCSKOM.MOD ===== */

/* Context for the current dialog execution (needed by DBild inside DoAktion) */
/* Ein Feld, eine Monsternummer, eine Bitnummer aus einer Dialogzeile.
 *
 * Die Zahlen sind Woerter aus einer Datei, und das Original nimmt sie
 * ungeprueft als Index (HASCSKOM.MOD:301-345). Hier ist Level[x] ein
 * Zeiger aus einer Spaltentabelle -- Level[65535] liegt dahinter -- und
 * `1 << 40` ist undefiniert. Was die Datei falsch sagt, wird gezaehlt
 * und gilt als "nichts da": ein Feld ausserhalb der Welt traegt keinen
 * Gegenstand und keinen Parameter, ein Bit, das es nicht gibt, ist nicht
 * gesetzt. Review M5. */
static BITSET DialogFeldSpezial(unsigned x, unsigned y)
{
	if (!InWorld(x, y)) {
		DialogIndexFixups++;
		return 0;
	}
	return Level[x][y].Spezial;
}

static int DialogMonsterIndex(unsigned n)
{
	if (n >= 1 && n <= MaxMonster) return 1;
	DialogIndexFixups++;
	return 0;
}

/* Die Maske eines Bits in einem 32-Bit-Wort; 0 fuer eins, das es nicht
   gibt. */
static BITSET DialogBit(unsigned n)
{
	if (n < 8 * sizeof (BITSET)) return (BITSET)1u << n;
	DialogIndexFixups++;
	return 0;
}

static V2DialogLine *CurrentLines;
static int CurrentCount;

unsigned DoAktion(V2DialogLine *line, unsigned MonsterNummer)
{
	unsigned zurueck = line->next;
	unsigned j, k, t;
	GegenstandTyp r;
	BITSET h;

	switch (line->Aktion) {
	case 0: /* no action */
		break;

	case DStatus:
		if (MonsterNummer > 0 && MonsterNummer <= MaxMonster) {
			Monster[MonsterNummer].Status = line->FeldX; /* NeuerStatus */
			if (line->FeldX == 0) {
				Level[Monster[MonsterNummer].x][Monster[MonsterNummer].y].Spezial
					&= ~LevelMonster;
			}
		}
		break;

	case DMonsterStats:
		if (MonsterNummer > 0 && MonsterNummer <= MaxMonster) {
			if (line->FeldX != 1000) { /* NeuerStatus */
				Monster[MonsterNummer].Status = line->FeldX;
				if (line->FeldX == 0) {
					Level[Monster[MonsterNummer].x][Monster[MonsterNummer].y].Spezial
						&= ~LevelMonster;
				}
			}
			if (line->FeldY != 1000) { /* NeuerSpezial */
				Monster[MonsterNummer].Spezial = line->FeldY;
			}
			if (line->FeldNummer < 1000) { /* NeueTP */
				Monster[MonsterNummer].TP = line->FeldNummer;
			} else if (line->FeldNummer > 1000) {
				t = line->FeldNummer - 1000;
				if (t > Monster[MonsterNummer].TP)
					Monster[MonsterNummer].Status = 0;
				else
					Monster[MonsterNummer].TP -= t;
			}
		}
		break;

	case DFeldAenderung:
		V2ScreenRedraw = TRUE;
		FeldWechseln(line->FeldX, line->FeldY, line->FeldNummer);
		break;

	case DParameter:
		if (LevelParameter & DialogFeldSpezial(line->FeldX, line->FeldY)) {
			j = FindParameter(line->FeldX, line->FeldY);
			t = Parameter[j].Art;
			Parameter[j].Art = line->FeldNummer;
			if (t == FLicht) {
				SetOneLight(Parameter[j].x, Parameter[j].y,
				            Parameter[j].Weite, FALSE);
				SetLightLevel(FALSE);
			} else if (line->FeldNummer == FLicht) {
				SetOneLight(Parameter[j].x, Parameter[j].y,
				            Parameter[j].Weite, TRUE);
			}
		}
		break;

	case DSchluessel:
		V2PlayerRedraw = TRUE;
		/* HASCS II has SchluesselBund — C struct uses Rucksack instead.
		   Key items go into the Rucksack as GSchluessel items. */
		/* An den Schluesselbund, nicht in den Rucksack -- siehe
		   Global.h. Mit Entdoppeln, wie das Original es tut: es
		   durchsucht den Bund und fuegt nur hinzu, was noch nicht da
		   ist (HASCSKOM.MOD:58-71), sodass zweimal reden nicht zwei
		   Schluessel ergibt. */
		{
			GegenstandTyp k;
			memset(&k, 0, sizeof k);
			k.KennNummer      = GSchluessel;
			k.SchluesselX     = line->FeldX;
			k.SchluesselY     = line->FeldY;
			k.SchluesselLevel = line->FeldNummer;
			SchluesselGestalt(&k);
			SchluesselAufnehmen(&k, TRUE);
		}
		break;

	case DNeuDialog:
		if (MonsterNummer == 0) {
			j = FindParameter(Spieler.x, Spieler.y);
			if (j > 0) Parameter[j].Nummer = line->FeldX;
		} else if (MonsterNummer == 1000) {
			Spieler.rechteHand.DialogNr = line->FeldX;
		} else if (MonsterNummer == 1001) {
			Spieler.linkeHand.DialogNr = line->FeldX;
		} else if (DialogMonsterIndex(MonsterNummer)) {
			Monster[MonsterNummer].Sprich = line->FeldX;
		}
		break;

	case DGegenEins:
	case DGegenMehr:
		V2ScreenRedraw = TRUE;
		V2PlayerRedraw = TRUE;
		if (LevelGegenstand & DialogFeldSpezial(line->FeldX, line->FeldY)) {
			NimmGegenstand(line->FeldX, line->FeldY,
			               line->Aktion == DGegenEins, &r);
		} else {
			zurueck = line->FeldNummer; /* KeinGegen */
		}
		break;

	case DGegenHand:
		if (LevelGegenstand & DialogFeldSpezial(line->FeldX, line->FeldY)) {
			r = Gegenstand[FindGegenstand(line->FeldX, line->FeldY)];
			if (Spieler.rechteHand.KennNummer == 0) {
				V2PlayerRedraw = TRUE;
				Spieler.rechteHand = r;
			} else if (Spieler.linkeHand.KennNummer == 0) {
				V2PlayerRedraw = TRUE;
				Spieler.linkeHand = r;
			}
			if (!V2PlayerRedraw)
				zurueck = line->FeldNummer; /* KeinGegen */
		} else {
			zurueck = line->FeldNummer;
		}
		break;

	case DGegenTest:
		if (!(LevelGegenstand & DialogFeldSpezial(line->FeldX, line->FeldY)))
			zurueck = line->FeldNummer;
		break;

	case DMinusGold:
		V2PlayerRedraw = TRUE;
		if (Spieler.Gold >= line->FeldX) /* MinusGold */
			Spieler.Gold -= line->FeldX;
		else
			zurueck = line->FeldY; /* KeinGold */
		break;

	case DPlusGold:
		V2PlayerRedraw = TRUE;
		Spieler.Gold += line->FeldX; /* PlusGold */
		break;

	case DMonsterGeht:
		/* Auch die Hand eines Gegenstandsdialogs (1000, 1001) ist eine
		   Nummer ungleich 0, aber kein Monster. */
		if (MonsterNummer == 0 || !DialogMonsterIndex(MonsterNummer))
			break;
		if (!InWorld(line->FeldX, line->FeldY)) {
			DialogIndexFixups++;
			break;
		}
		{
			MonsterTyp *m = &Monster[MonsterNummer];
			if (InWorld(m->x, m->y))
				Level[m->x][m->y].Spezial &= ~LevelMonster;
			Monster[MonsterNummer].x = line->FeldX;
			Monster[MonsterNummer].y = line->FeldY;
			Level[line->FeldX][line->FeldY].Spezial |= LevelMonster;
			V2ScreenRedraw = TRUE;
		}
		break;

	case DBasiswert:
		V2PlayerRedraw = TRUE;
		if (line->FeldNummer == 0) /* BasisOP: 0=add, 1=subtract */
			ChangeBasiswert(line->FeldX, (int)line->FeldY);
		else if (line->FeldNummer == 1)
			ChangeBasiswert(line->FeldX, -(int)line->FeldY);
		break;

	case DBasisMax:
		if (GetBasiswert(line->FeldX) > line->FeldY) /* BasisTest > BasisMax */
			zurueck = line->FeldNummer; /* BasisZuviel */
		break;

	case DBasisMin:
		if (GetBasiswert(line->FeldX) < line->FeldY)
			zurueck = line->FeldNummer;
		break;

	case DMinusEP:
		V2PlayerRedraw = TRUE;
		if (Spieler.EP >= (unsigned long)line->FeldX)
			Spieler.EP -= line->FeldX;
		else
			zurueck = line->FeldY; /* KeinEP */
		break;

	case DTeleport: {
		ParameterTyp tp;
		V2ScreenRedraw = TRUE;
		memset(&tp, 0, sizeof tp);
		tp.Art = FTeleport;
		tp.ZielX = line->FeldX;
		tp.ZielY = line->FeldY;
		tp.ZielLevel = line->FeldNummer;
		/* Ein Ziel ausserhalb laesst den Spieler stehen und ist ein
		   Fehler des Dialogs (Lew Palm, 2026-10-09). */
		if (!Teleport(&tp))
			DialogErrorCount++;
		break;
	}

	case DNimmGegen:
	case DTestGegen: {
		if (line->Aktion == DNimmGegen)
			V2PlayerRedraw = TRUE;

		if (line->FeldX == 1000) {
			memset(&r, 0, sizeof r);
			r.KennNummer = line->FeldY;
		} else {
			if (LevelGegenstand & DialogFeldSpezial(line->FeldX, line->FeldY))
				r = Gegenstand[FindGegenstand(line->FeldX, line->FeldY)];
			else {
				memset(&r, 0, sizeof r);
			}
		}

		zurueck = line->FeldNummer; /* KeinGegen (default) */

		if (GleichGegen(&r, &Spieler.rechteHand)) {
			zurueck = line->next;
			if (line->Aktion == DNimmGegen) {
				Spieler.rechteHand.KennNummer = 0;
				if (r.KennNummer == GLicht)
					Spieler.Sichtweite = SetLightRange();
			}
		} else if (GleichGegen(&r, &Spieler.linkeHand)) {
			zurueck = line->next;
			if (line->Aktion == DNimmGegen) {
				Spieler.linkeHand.KennNummer = 0;
				if (r.KennNummer == GLicht)
					Spieler.Sichtweite = SetLightRange();
			}
		} else if (GleichGegen(&r, &Spieler.Ruestung)) {
			zurueck = line->next;
			if (line->Aktion == DNimmGegen) {
				Spieler.Ruestung.KennNummer = 0;
				if (r.KennNummer == GLicht)
					Spieler.Sichtweite = SetLightRange();
			}
		} else if (GleichGegen(&r, &Spieler.Ring)) {
			zurueck = line->next;
			if (line->Aktion == DNimmGegen) {
				Spieler.Ring.KennNummer = 0;
				if (r.KennNummer == GLicht)
					Spieler.Sichtweite = SetLightRange();
			}
		}
		break;
	}

	case DLern:
		V2PlayerRedraw = TRUE;
		if (Spieler.Lernen > 0) {
			Spieler.Lernen--;
			t = Zufall(7) + 3;
			Spieler.TPMax += t;
			Spieler.TP += t;
			Spieler.Grad++;
			zurueck = line->next;
		} else {
			zurueck = line->FeldX; /* KeineMoeglichkeit */
		}
		break;

	case DTestKlasse:
		if (!(DialogBit(line->FeldX) & Spieler.Typ))
			zurueck = line->FeldY; /* AndereKlasse */
		break;

	case DTestRucksack:
		/* Ueber die Plaetze gezaehlt. Mit AnzGegenstaende gerechnet kam
		   immer "reichlich Platz" heraus, weil der Zaehler nicht
		   mitwaechst. */
		if (RucksackFreieAnzahl() < line->FeldX) /* FreieEintraege */
			zurueck = line->FeldY; /* NichtFrei */
		break;

	case DTestFlag:
		if (line->FeldX > 0 && line->FeldX <= MaxFlags) {
			if (Spieler.Flags[line->FeldX] > line->FeldY) /* FlagMax */
				zurueck = line->FeldNummer; /* FlagZuviel */
		}
		break;

	case DSetFlag:
		if (line->FeldX > 0 && line->FeldX <= MaxFlags) {
			switch (line->FeldNummer) { /* FlagZuviel = operation */
			case 0: Spieler.Flags[line->FeldX] = line->FeldY; break;
			case 1: Spieler.Flags[line->FeldX] += line->FeldY; break;
			case 2: Spieler.Flags[line->FeldX] -= line->FeldY; break;
			case 3:
				h = Spieler.Flags[line->FeldX];
				h |= DialogBit(line->FeldY);
				Spieler.Flags[line->FeldX] = h;
				break;
			case 4:
				h = Spieler.Flags[line->FeldX];
				h &= ~DialogBit(line->FeldY);
				Spieler.Flags[line->FeldX] = h;
				break;
			}
		} else if (line->FeldX == 0) {
			for (j = 1; j <= MaxFlags; j++)
				Spieler.Flags[j] = 0;
		}
		break;

	case DSpielerStatus: {
		/* Die Bitnummer kommt aus einer Datei, das Statuswort ist ein
		   BITSET mit 32 Bit, und `1 << 61` ist undefiniert -- auf
		   x86-64 wird daraus `1 << 29`, ein Bit, das niemand gemeint
		   hat. Kein Spiel im Korpus tut das heute (74 Zeilen mit
		   Aktion 24 in 23 Spielen, keine ueber Bit 31), aber die Zahl
		   kommt aus einer Datei. Was sie falsch sagt, wird gezaehlt
		   und nicht ausgefuehrt. */
		unsigned maske;
		if (line->FeldX >= 8 * sizeof (BITSET)) {
			V2StatusFixups++;
			break;
		}
		maske = 1u << line->FeldX;
		switch (line->FeldY) { /* SStatusOP */
		/* `Status := {}; INCL(Status, n)` -- das Statuswort von
		   HASCS I und II. Reiten und Geschlecht waren dort eigene
		   Felder (HASCS_II.204/HASCSGLO.DEF:297), HASCS IV haelt sie
		   als Bits im selben Wort: sie bleiben. Sonst warf die
		   Strahlung in Ueber Nedimor den Reiter im Meer vom Aquamel,
		   und er ertrank (Lew Palm, 2026-10-13). */
		case 0: Spieler.Status = (Spieler.Status & V2EigeneFelder) | maske;
			break;
		case 1: Spieler.Status |= maske; break;
		case 2: Spieler.Status &= ~maske; break;
		case 3:
			if (!(maske & Spieler.Status))
				zurueck = line->FeldNummer;
			break;
		case 4:
			if (maske & Spieler.Status)
				zurueck = line->FeldNummer;
			break;
		}
		break;
	}

	case DSpielerLevel:
		if (Spieler.LevelNumber != line->FeldX)
			zurueck = line->FeldY; /* AnderesLevel */
		break;

	case DSpielerXY:
		if (Spieler.x != line->FeldX || Spieler.y != line->FeldY)
			zurueck = line->FeldNummer; /* AndereXY */
		break;

	case DPlusEP:
		V2EPkte += line->FeldX;
		break;

	case DTypStatus:
		V2ScreenRedraw = TRUE;
		for (j = 1; j <= AnzahlMonster; j++) {
			if (line->FeldX == Monster[j].Typ || line->FeldX == 1000) {
				if (line->FeldY == Monster[j].Status || line->FeldY == 1000) {
					Monster[j].Status = line->FeldNummer;
					if (line->FeldNummer == 0) {
						Level[Monster[j].x][Monster[j].y].Spezial
							&= ~LevelMonster;
					}
				}
			}
		}
		break;

	case DSpielerGenus:
		if (!(Spieler.Status & SMann))
			zurueck = line->FeldX; /* weiblich */
		break;

	case DSpielerTP:
		V2PlayerRedraw = TRUE;
		switch (line->FeldY) { /* TrefferpunkteOP */
		case 0: Spieler.TP = line->FeldX; break;
		case 1:
			Spieler.TP += line->FeldX;
			if (Spieler.TP > Spieler.TPMax)
				Spieler.TP = Spieler.TPMax;
			break;
		case 2:
			if (Spieler.TP < line->FeldX) {
				/* Status := {STot}, und wieder bleiben Reiten und
				   Geschlecht (V2EigeneFelder). */
				Spieler.Status &= V2EigeneFelder;
				Spieler.Status |= STot;
				Spieler.TP = 0;
			} else {
				Spieler.TP -= line->FeldX;
				Spieler.Status &= ~SAusruhen;
			}
			break;
		}
		break;

	case DSpielerNahrung:
		V2PlayerRedraw = TRUE;
		switch (line->FeldY) { /* NahrungOP */
		case 0: Spieler.Nahrung = line->FeldX; break;
		case 1:
			Spieler.Nahrung += line->FeldX;
			if (Spieler.Nahrung > 200) Spieler.Nahrung = 200;
			break;
		case 2:
			if (line->FeldX > Spieler.Nahrung)
				Spieler.Nahrung = 0;
			else
				Spieler.Nahrung -= line->FeldX;
			break;
		}
		break;

	case DZufall:
		if (Zufall(line->FeldX) > line->FeldY) /* MaxWert, MaxChance */
			zurueck = line->FeldNummer; /* ZufallZuviel */
		break;

	case DSpielerZuege:
		switch (line->FeldY) { /* ZugOP */
		case 0:
			if ((unsigned long)line->FeldX != Spieler.Moves)
				zurueck = line->FeldNummer;
			break;
		case 1:
			if ((unsigned long)line->FeldX >= Spieler.Moves)
				zurueck = line->FeldNummer;
			break;
		case 2:
			if ((unsigned long)line->FeldX <= Spieler.Moves)
				zurueck = line->FeldNummer;
			break;
		case 3:
			if (Spieler.Moves % (2 * (unsigned long)line->FeldX) >
			    (unsigned long)line->FeldX)
				zurueck = line->FeldNummer;
			break;
		case 4:
			Spieler.Moves = (unsigned long)line->FeldX;
			break;
		}
		break;

	case DSpeichern:
		SaveLevel(Spieler.LevelNumber);
		LoadOrSavePlayer(FALSE);
		break;

	case DLevelDialog:
		/* Original M2: IF (LevelSpezial[9] = altDialog) OR (1000 = altDialog)
		 *              THEN LevelSpezial[9] := neuDialog END;
		 * Which word holds the per-move dialog differs by format:
		 * LevelSpezial[2] (LevelDialog) or [9] (LevelV2AutoDialog),
		 * which is what Fmt.AutoDialogSlot names. */
		if (Fmt.SpezialV3Layout) {
			if (LevelDialog == line->FeldX || 1000 == line->FeldX)
				LevelDialog = line->FeldY;
		} else {
			if (LevelV2AutoDialog == line->FeldX || 1000 == line->FeldX) {
				LevelV2AutoDialog = line->FeldY;
				LevelSpezial[Fmt.AutoDialogSlot] = line->FeldY;
				LvlAutoDialogNr = line->FeldY;
			}
		}
		break;

	case DBitFlag:
		if (line->FeldX > 0 && line->FeldX <= MaxFlags) {
			if (DialogBit(line->FeldY) & Spieler.Flags[line->FeldX])
				zurueck = line->FeldNummer;
		}
		break;

	case DLevelParameter:
		/* Original M2: LevelSpezial[LevelPar] := neuLevelPar;
		 * Write into the array, then let ComputeLevelFlags derive the
		 * named globals from it.
		 *
		 * It used to derive them here by hand, with HASCS III index
		 * meanings — in code that only ever runs for HASCS I and II.
		 * LevelMaxMonster := LevelSpezial[3] is the clearest case: for
		 * V1/V2 that index is the non-cyclic flag and the monster limit
		 * lives in [7]. Any dialog firing this action, on any index,
		 * replaced the limit with a 0 or a 1. The flags derived from
		 * [3]-[6] were not refreshed at all. */
		if (line->FeldX <= 9)
			LevelSpezial[line->FeldX] = line->FeldY;
		LevelFlags      = LevelSpezial[0];
		LevelSichtweite = LevelSpezial[1];
		LevelDialog     = LevelSpezial[2];
		LevelV2AutoDialog = LevelSpezial[9];
		ComputeLevelFlags();
		if (line->FeldX == 2) { /* base sight range changed */
			V2ScreenRedraw = TRUE;
			Spieler.Sichtweite = SetLightRange();
		}
		break;

	case DSpielerSprite:
		if (line->FeldX != 1000) {
			Spieler.Sprite = line->FeldX;
			V2PlayerRedraw = TRUE;
			V2ScreenRedraw = TRUE;
		}
		if (line->FeldY != 1000 && DialogBit(line->FeldY)) {
			BITSET b = DialogBit(line->FeldY);
			switch (line->FeldNummer) {
			case 0: Spieler.Typ = b; break;
			case 1: Spieler.Typ |= b; break;
			case 2: Spieler.Typ &= ~b; break;
			}
		}
		break;

	case DBild: {
		unsigned PicW, PicH;
		if (LoadImageN(line->FeldX, &PicW, &PicH)) {
			/* Wie ShowPicture: das Bild kommt ins Protokoll des
			   Gespraechs, aus dem das Fenster gesetzt wird, Streifen
			   fuer Streifen, und jeder Streifen zaehlt wie eine Zeile.
			   Bis 2026-10-26 ging es nur in den alten Schirm, und
			   seit das Fenster aus dem Protokoll kommt, sah man
			   nichts -- Rhodùns Landkarte "tat nichts" (Lew Palm). */
			DialogHistoryBildMerken();
			DialogHistoryPicH = PicH;
			if (V2Display)
				V2OpenDisplay(CurrentLines, CurrentCount);
			unsigned rows = (PicH + 15) / 16;
			unsigned ws = PicW;
			if (ws > V2xl) ws = V2xl;
			unsigned ys = 0;
			for (j = 1; j <= rows; j++) {
				if (V2yl > 0)
					Copy(3, V2x1, V2y1 + 16, V2xl, V2yl, V2x1, V2y1);
				V2ClearDisplayLine();
				k = PicH - ys;
				if (k > 16) k = 16;
				Copy(4, 0, ys, ws, k, V2xOff * 8, V2yOff * 16);
				DialogHistoryPushPic(ys, ws);
				V2ZeileGezaehlt();
				ys += 16;
			}
		}
		break;
	}

	case DCheckSum:
		/* CheckSum matching — rarely used */
		if (line->FeldX != CheckSum)
			zurueck = line->FeldY;
		break;

	case DProgram:
		/* Das Original startete hier ein Atari-Programm (Pexec,
		   HASCSKOM.MOD:658-676). Der Port gab den Text an system(),
		   und damit konnte ein Dialog eines fremden Spiels jeden
		   Shell-Befehl ausfuehren -- der Name geht ungefiltert an die
		   Shell, ${IFS} setzt das Leerzeichen dort selbst ein. Kein
		   Dialog des Korpus benutzt die Aktion. Entschieden von Lew
		   Palm am 2026-10-10: nichts wird gestartet, es wird gemeldet,
		   und der Schalter bekommt, was Pexec fuer ein fehlendes
		   Programm liefert -- EFILNF, -33, als CARDINAL 65503
		   (j := CARDINAL(LoadAndRun(...)), Zeile 673). */
		Error("Dialog will ein Programm starten -- HASCS IV fuehrt keine aus", 1);
		if (line->FeldX > 0 && line->FeldX <= MaxFlags)
			Spieler.Flags[line->FeldX] = 65503u;
		break;

	case DBeritten:
		/* SReitet bit check — C struct uses Status flags */
		if (!(Spieler.Status & SReitet))
			zurueck = line->FeldY;
		break;

	case DZielMonster:
		/* The window closes and the text goes to the text window, as
		   in the original (HASCS_II.204/HASCSKOM.MOD:683).  With par 0
		   that is all, and the dialog goes on with the next line: DIM
		   -- Die Meister der Dimensionen ends its window this way in
		   its introduction (test_wer_aktion_45_benutzt).  With par 1
		   or 2 the original waits for a click on a monster or an item;
		   that is a placeholder which always takes the failure path,
		   decided so (Lew Palm, 2026-10-09) because the original is
		   broken itself -- with par 1 it looks the clicked monster up
		   with FindMonster(x, y), and Aktion never assigns x and y
		   (HASCSKOM.MOD:698).  The decision rested on "no dialog of
		   the corpus uses action 45", which was wrong for par 0 and
		   is still true for 1 and 2. */
		if (!V2Display) {
			RestoreScreen();
			V2Display = TRUE;
		}
		if (line->Text[0] != '-')
			OutputText(line->Text);
		if (line->FeldX == 1 || line->FeldX == 2)
			zurueck = line->FeldY;
		break;

	case DWait:
		if (line->FeldX == 0)
			WaitKey();
		else if (line->FeldX == 1)
			WaitTime(line->FeldY);
		break;

	default:
		break;
	}

	return zurueck;
}

/* What both executors do once the dialog has run out: the last page of the
   scroll-back, the screen underneath, the character panel, the map and any
   experience the run handed out. */
static void V2DialogEpilogue(void)
{
	/* Nur, wenn das Fenster noch offen ist: hat der Dialog es selbst
	   geschlossen (Aktion 45), gibt es keine Seite mehr, in die die
	   letzte gehoerte. Sie landete sonst mitten in der Welt (DIM). */
	if ((V2Counter != 0 || V2Ungelesen) && !V2Display && !DialogAbbruch) {
		unsigned max_pos = DialogHistoryCount > V2LinesMax
			? DialogHistoryCount - V2LinesMax : 0;
		/* Final page: use ALL mode so wheel-down doesn't close */
		DialogViewport(V2RahmenX, V2RahmenY,
		               V2RahmenX + (V2Spalten - 1) / 2 + 2,
		               V2xOff, V2LinesMax, max_pos, DV_MODE_ALL);
	}

	if (!V2Display)
		RestoreScreen();

	if (V2PlayerRedraw)
		BildGeaendert();

	if (V2ScreenRedraw) {
		MakeSichtBereich(TRUE);
		BildGeaendert();
		SetOldSprite(MaxSichtweite, MaxSichtweite);
	}

	if (V2EPkte > 0)
		Erfahrung(V2EPkte);
}

void ExecuteV2DialogLines(V2DialogLine *lines, int count, unsigned MonsterNr)
{
	unsigned n;
	/* The same bound the IR executor has, in the same unit: lines. A
	   dialog's control flow is dynamic, so it can cycle; this one used to
	   do so for ever and in silence, which is how a corpus sweep came to
	   hang instead of fail. */
	unsigned long fuel = 0;
	int i, j;
	/* 51 Zeichen, in UTF-8 gerechnet: sonst endet die Eingabe an
	   der Byte-Grenze, lange bevor die Zeichengrenze erreicht ist. */
	char eingabe[52 * Utf8ProZeichen], s[62];
	int gefunden;

	V2Display = TRUE;
	V2PlayerRedraw = FALSE;
	V2ScreenRedraw = FALSE;
	V2EPkte = 0;
	V2Counter = 0;
	V2Ungelesen = 0;
	DialogHistoryClear();

	CurrentLines = lines;
	CurrentCount = count;

	n = lines[0].Nummer; /* Start at first parsed line's number (Modula-2: Dialog[1].Nummer) */

	while (n != 0 && !DialogAbbruch && fuel++ < DIALOG_LINE_BUDGET) {
		/* Find first line with Nummer == n */
		i = -1;
		for (int k = 0; k < count; k++) {
			if (lines[k].Nummer == n) {
				i = k;
				break;
			}
		}
		if (i < 0) { n = 0; break; }

		/* Check for a second line with same Nummer (keyword input mode) */
		j = -1;
		for (int k = i + 1; k < count; k++) {
			if (lines[k].Nummer == n) {
				j = k;
				break;
			}
		}

		if (j >= 0) {
			/* KEYWORD INPUT MODE: multiple lines share same Nummer */
			V2InputText(lines, count, eingabe, sizeof eingabe);

			gefunden = 0;
			int match_idx = i;
			/* Iterate all lines with this Nummer */
			for (int k = i; k < count && !gefunden; k++) {
				if (lines[k].Nummer != n) continue;

				/* Try pipe-separated keywords in Text */
				int t = 0;
				const char *txt = lines[k].Text;
				do {
					int p = 0;
					while (txt[p + t] != '\0' && txt[p + t] != '|') {
						s[p] = txt[p + t];
						p++;
					}
					s[p] = '\0';
					t += p;
					if (txt[t] == '|') t++;

					gefunden = V2Vergleich(eingabe, s);
					/* Dieselbe Bedingung wie V2KeywordSetFor, und
					   in derselben Reihenfolge: bei leerem Text ist
					   t == 0, und txt[t - 1] laege vor dem Text
					   (Review M20). Den Ausgang entschied das Byte
					   nie -- txt[0] ist dann '\0' --, gelesen wurde
					   es trotzdem. */
				} while (!gefunden && t != 0 && txt[t - 1] != '\0'
					 && txt[t] != '\0');

				if (gefunden)
					match_idx = k;
			}

			if (gefunden)
				n = DoAktion(&lines[match_idx], MonsterNr);
			else
				n = 0;
		} else {
			/* SINGLE LINE MODE: display text + execute action */
			if (lines[i].Aktion != DZielMonster)
				V2PrintString(lines, count, lines[i].Text);

			n = DoAktion(&lines[i], MonsterNr);
		}
	}

	if (fuel >= DIALOG_LINE_BUDGET) {
		DialogErrorCount++;
		DialogsThatWouldNotEnd++;
		fprintf(stderr, "FEHLER: Dialog ab Zeile %u laeuft nicht zu "
			"Ende (%lu Zeilen)\n", lines[0].Nummer, fuel);
	}

	V2DialogEpilogue();
}

/* ===== Translation into the common dialog program ===================== */

/*
 * A HASCS I/II dialog is a set of numbered lines. One line per number is a
 * straight run; several lines sharing a number is a keyword prompt, and they
 * need not be next to each other in the file. Both shapes become the same
 * kind of block, and the numbers become block ids that IR_DISPATCH looks up.
 *
 * The jump at the end of a block stays dynamic on purpose. DoAktion decides
 * between `next`, a failure target and "stop" while it runs, so there is no
 * single target to resolve -- what the translation removes is the linear scan
 * for the line carrying that number, which used to happen on every branch.
 */

/*
 * Split a keyword line on '|' the way the line executor does -- which is not
 * the same as splitting it the obvious way.
 *
 * Its loop tests a word, then continues only while there is text left after
 * the separator it just stepped over. So "JA|" offers one keyword and NOT the
 * empty string after the trailing bar, while "JA||NEIN" offers three, the
 * middle one empty. That matters because V2Vergleich treats an empty keyword
 * as matching anything: emitting the trailing one makes a prompt accept every
 * answer. Das Taschentuch dialog 149 asks for a translation with the keywords
 * "Willigen|fuehrt|", and the obvious split made a wrong answer right.
 *
 * Found by test_v2_ir_and_line_executors_agree over the whole corpus, which
 * is the one thing in the tree that could have found it.
 */
static unsigned V2KeywordSetFor(DialogProgram *p, const char *text)
{
	unsigned ids[32], n = 0;
	size_t t = 0;

	for (;;) {
		char word[62];
		size_t len = 0;
		while (text[t + len] != '\0' && text[t + len] != '|'
		    && len + 1 < sizeof word)
			len++;
		memcpy(word, text + t, len);
		word[len] = '\0';
		t += len;
		if (text[t] == '|') t++;
		if (n < sizeof ids / sizeof ids[0])
			ids[n++] = IRAddString(p, word);
		/* The line executor's own condition, and the whole point of
		   copying it: t == 0 means the text was empty and the single
		   empty keyword has already been offered. */
		if (t == 0 || text[t - 1] == '\0' || text[t] == '\0')
			break;
	}
	return IRAddKeywordSet(p, ids, n);
}

DialogProgram *V2DialogToIR(const V2DialogLine *lines, int count)
{
	DialogProgram *p;
	int i, k;
	unsigned char *done;

	if (!lines || count <= 0) return NULL;
	p = IRNew();
	if (!p) return NULL;
	done = calloc((size_t)count, 1);
	if (!done) { IRFree(p); return NULL; }

	for (i = 0; i < count; i++) {
		unsigned nr = lines[i].Nummer;
		int shared = 0;
		if (done[i]) continue;

		for (k = i + 1; k < count; k++)
			if (lines[k].Nummer == nr) { shared = 1; break; }

		IRAddBlock(p, nr, p->ncode);

		if (!shared) {
			done[i] = 1;
			/* DZielMonster puts its own prompt on the screen; the
			   line's text is the monster list, not something to
			   print first. */
			if (lines[i].Aktion != DZielMonster)
				IREmit(p, IR_TEXT,
				       IRAddString(p, lines[i].Text), 0, 0);
			IREmit(p, IR_HOST, lines[i].Aktion, (unsigned)i, 0);
			IREmit(p, IR_DISPATCH, 0, 0, 0);
			continue;
		}

		/* A prompt: read a word, then try each sharing line's keywords
		   in file order. Nothing matching ends the dialog, which is
		   what the line executor did by setting the next number to 0. */
		{
			unsigned matchAt[V2_MAX_DIALOG];
			int members[V2_MAX_DIALOG], nmembers = 0;
			IREmit(p, IR_INPUT, 0, 0, 0);
			for (k = i; k < count; k++) {
				if (lines[k].Nummer != nr) continue;
				if (nmembers >= V2_MAX_DIALOG) break;
				done[k] = 1;
				members[nmembers] = k;
				matchAt[nmembers] = IREmit(p, IR_MATCH,
					V2KeywordSetFor(p, lines[k].Text), 0, 0);
				nmembers++;
			}
			IREmit(p, IR_END, 0, 0, 0);
			for (k = 0; k < nmembers; k++) {
				p->code[matchAt[k]].b = (uint16_t)p->ncode;
				IREmit(p, IR_HOST, lines[members[k]].Aktion,
				       (unsigned)members[k], 0);
				IREmit(p, IR_DISPATCH, 0, 0, 0);
			}
		}
	}
	free(done);
	return p;
}

void ExecuteV2DialogIR(DialogProgram *p, V2DialogLine *lines, int count,
		       unsigned MonsterNr)
{
	char eingabe[52 * Utf8ProZeichen];
	unsigned pc, next = 0;
	unsigned long fuel, steps;

	if (!p || p->ncode == 0) return;
	pc = IRFindBlock(p, lines[0].Nummer);
	if (pc == IR_NO_BLOCK) return;

	/* A dialog is a program with dynamic jumps, so it can loop. The bound
	   is counted in LINES, not instructions: one line becomes about three
	   instructions, so counting those would let this stop at a third of
	   the point the line executor stops at -- which is exactly what a
	   full-corpus comparison of the two found, as three dialogs of Agent
	   des Herzogs handing out precisely three times the gold. IR_HOST is
	   emitted once per line, so counting it is counting lines. */
	/* The line budget only advances on IR_HOST, and every cycle a
	   translated dialog can make passes through one -- DISPATCH is always
	   emitted right after a HOST. `steps` is the backstop for a future
	   translator that emits a cycle without one: generous enough never to
	   be the bound that fires in practice, and close enough to stop a spin
	   dead. */
	fuel = 0;
	steps = 0;
	while (pc < p->ncode && !DialogAbbruch && fuel < DIALOG_LINE_BUDGET
	    && steps++ < DIALOG_LINE_BUDGET * 8) {
		const IRInstr *in = &p->code[pc];
		p->code[pc].flags |= IR_FLAG_RAN;
		switch (in->op) {
		case IR_TEXT:
			V2PrintString(lines, count, IRString(p, in->a));
			pc++;
			break;
		case IR_INPUT:
			V2InputText(lines, count, eingabe, sizeof eingabe);
			pc++;
			break;
		case IR_MATCH: {
			unsigned w, nw = IRKeywordCount(p, in->a), hit = 0;
			for (w = 0; w < nw && !hit; w++)
				hit = V2Vergleich(eingabe, IRKeyword(p, in->a, w));
			pc = hit ? in->b : pc + 1;
			break;
		}
		case IR_HOST:
			next = DoAktion(&lines[in->b], MonsterNr);
			fuel++;
			pc++;
			break;
		case IR_DISPATCH:
			if (next == 0) return;
			pc = IRFindBlock(p, next);
			if (pc == IR_NO_BLOCK) return;
			break;
		case IR_JUMP:
			pc = in->a;
			break;
		case IR_END:
			return;
		case IR_NOP:
		default:
			pc++;
			break;
		}
	}
	if (fuel >= DIALOG_LINE_BUDGET || steps >= DIALOG_LINE_BUDGET * 8) {
		/* The line executor could loop for ever too, and said nothing
		   while it did. Stopping loudly is the lesser fault: playtest
		   treats any FEHLER line as a failure, so this cannot pass
		   unnoticed. */
		DialogErrorCount++;
		DialogsThatWouldNotEnd++;
		fprintf(stderr, "FEHLER: Dialog ab Zeile %u laeuft nicht zu "
			"Ende (%lu Zeilen)\n", lines[0].Nummer, fuel);
	}
}

void V2DialogEpilogueForTest(void) { V2DialogEpilogue(); }

/* What a run sets up before the first line. Both executors use it, and so
   does a test that drives ExecuteV2DialogIR directly -- without it the
   second run of a comparison starts on the first one's leftovers. */
static void V2DialogPrologue(V2DialogLine *lines, int count)
{
	V2Display = TRUE;
	V2PlayerRedraw = FALSE;
	V2ScreenRedraw = FALSE;
	V2EPkte = 0;
	V2Counter = 0;
	V2Ungelesen = 0;
	DialogHistoryClear();

	CurrentLines = lines;
	CurrentCount = count;
}

void V2DialogPrologueForTest(V2DialogLine *lines, int count)
{
	V2DialogPrologue(lines, count);
}

void ExecuteV2Dialog(V2DialogLine *lines, int count, unsigned MonsterNr)
{
	DialogProgram *p;

	V2DialogPrologue(lines, count);

	p = V2DialogToIR(lines, count);
	if (p) {
		ExecuteV2DialogIR(p, lines, count, MonsterNr);
		IRFree(p);
	}

	V2DialogEpilogue();
}



/* Output — text output, #NNN# resolution, string helpers */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include "Charset.h"
#include "Output.h"

#include "Graphics.h"
#include "Layout.h"
#include "System.h"
#include "Sound.h"

/* Definitions of the globals Output.h declares.
 * Every header declares these extern; this is where they live. */
void (*PrintChar)(unsigned);
unsigned TextMode;
TextTyp Text[MaxText+1];
unsigned AnzahlTexte;
unsigned UnresolvedTextCount;
/* Wie viele Meldungen ins Textfenster gingen -- wer wissen will, ob seit
   einem Zeitpunkt etwas gemeldet wurde (ein Gang, Weg.c), vergleicht. */
unsigned long MeldungenGeschrieben;
unsigned MaxX;
int DialogInputActive;
int CharakterMaskeAktiv;
int EditorMaskeAktiv;
int SpielEnde;
char DialogHistory[DIALOG_HISTORY_MAX][60 * Utf8ProZeichen + 1];
unsigned char DialogHistoryIsPic[DIALOG_HISTORY_MAX];
unsigned DialogHistoryPicSrcY[DIALOG_HISTORY_MAX];
unsigned DialogHistoryPicWs[DIALOG_HISTORY_MAX];
unsigned DialogHistoryPicH;
DialogBildTyp DialogBilder[DialogBilderMax];
unsigned DialogBilderZahl;
unsigned char DialogHistoryBild[DIALOG_HISTORY_MAX];
static unsigned DialogBildJetzt;
unsigned DialogHistoryCount;
unsigned char DialogHistoryAntwort[DIALOG_HISTORY_MAX];
unsigned char DialogHistorySpalten[DIALOG_HISTORY_MAX];
unsigned long GespraechNummer;
unsigned long GespraechFenster;
unsigned GespraechGelesen;
unsigned GespraechSpalten;
int (*GespraechWortBei)(char *aus, unsigned groesse);
static int GespraechFragt;
static char GespraechEingabeText[256];
int ScrollUpRequested;
int ScrollDownRequested;
unsigned DialogViewportCallCount;
int DialogAbbruch;
char GespraechName[48];
int GespraechBild = -1;

void GespraechSetzen(const char *name, int bild)
{
	snprintf(GespraechName, sizeof GespraechName, "%s", name ? name : "");
	GespraechBild = bild;
	LayoutGespraechKopf(bild >= 0 || GespraechName[0]);
}

/* Textausgabe für HASCS */

/* Das Textausgabe*fenster*, nicht das Zeichenraster des Schirms -- das
   heisst TextRasterBreite/TextRasterHoehe und steht im Layout-Block in
   Graphics.h. Die vier hier sind eine Stelle im Bild, keine Eigenschaft
   des Bildschirms. */
#define TextX 50 /* Koordinaten des Textausgabebereiches */
#define TextY 16
#define TextZeilen 8
#define TextSpalten 28

/* TextSpalten characters plus the terminator. It used to be exactly
   TextSpalten, so a line filled to the full width wrote its NUL one byte
   past the end — into the next line of the array. */
typedef char TextString[TextSpalten * Utf8ProZeichen + 1];
typedef const char *CharSet;

static void (*CharOut)(unsigned);  /* ein Codepoint, kein Byte */
static void (*StringOut)(char *);

static unsigned cx, cy; /* Cursorposition */

static TextString TextFenster[TextZeilen+1]; /* letzte = "" */
/* Je Zeile: ist sie die Fortsetzung der vorigen, weil Print eine zu lange
   Meldung an Kirchners Breite umgebrochen hat? (MeldungsZeileFortsetzung) */
static unsigned char Fortsetzung[TextZeilen+1];
/* Je Zeile: soll die Anzeige sie mittig setzen, in ihrer eigenen Breite?
   (OutputMittig) Mit Leerzeichen zentrieren reicht nur bis zwanzig
   Zeichen; was Print umbricht, setzte die Anzeige linksbuendig. */
static unsigned char Mittig[TextZeilen+1];
static int MittigAusgabe;
static int TextFensterAusgabe;

/* Die Eingabe, die gerade in der letzten Zeile des Textfensters getippt
   wird (PLAN-UI L5): MeldungsZeile setzt die Zeile aus ihr zusammen, und
   die Anzeige liest nicht mehr die Zeichen des alten Schirms. */
static int EingabeHier;
static char EingabeText[256];

/* Steht der Cursor in der letzten Zeile des Textfensters? Dort echot eine
   Eingabe nach einer Meldung. */
static int CursorImTextfenster(void)
{
	return cy == TextY + TextZeilen - 1 && cx >= TextX && cx < TextX + TextSpalten;
}

static void EingabeMerken(const char *s, unsigned bytes)
{
	if (GespraechFragt)
		snprintf(GespraechEingabeText, sizeof GespraechEingabeText, "%.*s",
		         (int)bytes, s);
	if (!EingabeHier) return;
	snprintf(EingabeText, sizeof EingabeText, "%.*s", (int)bytes, s);
}

/* Fertig getippt: was dasteht, gehoert zur Zeile -- im Schirm bleibt es
   stehen, bis sie weiterrollt, also auch im Modell. */
static void EingabeAbschliessen(void)
{
	if (EingabeHier)
		ConcatN(TextFenster[TextZeilen-1], sizeof TextFenster[0],
		        TextFenster[TextZeilen-1], EingabeText);
	EingabeHier = 0;
	EingabeText[0] = '\0';
}

/* Gehoert diese Ausgabe ins alte Textfenster, das das Spiel nicht mehr
   zeigt? Die Meldungen setzt die Anzeige aus ihrem Modell (TextFenster,
   MeldungsZeile); gezeichnet wird das Textfenster nur noch, wo der alte
   Schirm beschrieben wird -- im Editor. Liegt ein Fenster darueber, hiess
   es frueher sogar: die Zeichen einer Meldung landeten in dem Fenster. */
static int TextfensterVerworfen(void)
{
	return !AltschirmBeschreiben && (TextFensterAusgabe || EingabeHier);
}

static char out[256], hilf[256];

static CharSet Cut;

/* Ein Zeichen auf den Schirm, als Unicode-Codepoint.
 *
 * Intern traegt die Engine UTF-8, und der Codepoint geht unveraendert
 * weiter. Was daraus ein Bitmuster macht, ist die Sache von GlyphFor
 * (Graphics.c); hier steht keine Codepage mehr. */
static void BWOut(unsigned cp)
{
	unsigned n;
	if (TextMode == 0) {
		if (cp != '\010') {
			if (cx < MaxX) {
				/* Der Codepoint geht durch. Was daraus ein
				   Bitmuster macht, steht in GlyphFor
				   (Graphics.c) -- eine Stelle, und mit einer
				   Schrift, die Codepoints kennt, braucht sie
				   keine Codepage mehr. */
				if (TextfensterVerworfen())
					BildGeaendert();   /* die Anzeige zeigt es */
				else
					SetChar(cx, cy, cp);
				cx++;
			}
		} else if (cx > 0)
			cx--;
	} else if (TextMode == 1) {
		/* Der Grossschrift-Satz bildet die Umlaute von Hand auf drei
		   Sprites ab; frueher stand hier das Atari-Byte, jetzt der
		   Codepoint. */
		if (cp < 0x80) cp = (unsigned)CAP((char)cp);
		if (cp >= 'A' && cp <= 'Z')
			n = 80 + cp - 'A';
		else if (cp == ' ')
			n = 0;
		else if (cp == 0x00C4 || cp == 0x00E4)   /* Ae ae */
			n = 106;
		else if (cp == 0x00D6 || cp == 0x00F6)   /* Oe oe */
			n = 107;
		else if (cp == 0x00DC || cp == 0x00FC)   /* Ue ue */
			n = 108;
		else if (cp == '_')
			n = 1;
		else
			n = 0;
		if (cp != '\010') {
			if (TextfensterVerworfen())
				BildGeaendert();
			else if (cx < 40 && cy < 25)
				SetSprite(cx, cy, &SystemSprite[n]);
			cx++;
		} else if (cx > 0)
			cx--;
	}
}

static void BWStringOut(char *s)
{
	unsigned i = 0;
	while (i <= HIGH(s) && s[i] != '\0') {
		size_t len;
		CharOut(Utf8Codepoint(s + i, &len));
		i += (unsigned)len;
	}
}

void Cls()
{
	/* Bildschirm löschen */
	unsigned x, y;
	cx = 0; cy = 0;
	for (x = 0; x <= 39; x++)
		for (y = 0; y <= 24; y++)
			SetSprite(x, y, &SystemSprite[0]);
}


void GotoXY(unsigned x, unsigned y)
/* Cursorpositionierung */
{
	cx = x; cy = y;
}

void GetXY(unsigned *ref_x, unsigned *ref_y)
/* Cursorposition holen */
{
#define x (*ref_x)
#define y (*ref_y)
	x = cx; y = cy;
#undef x
#undef y
}

/* Is this the engine's own text reference, #NNN#?
 *
 * Print substitutes whenever the string starts with a hash, and FindString
 * reads digits from position 1 -- of which a row of hashes has none. The
 * number then comes out 0, and text 0 is the Krieger class name in every
 * HASCS I game (LoadDefaultTexts). The lookup *succeeds*, so nothing is
 * reported and UnresolvedTextCount stays 0: that is why every suite was
 * green while Expedition nach Vartoria's newspaper printed "Krieger" where
 * its headline and its closing rule belong.
 *
 * A line of narration is allowed to begin with a hash. A reference is
 * digits between two of them, and nothing else is one. */
static int IsTextReference(const char *s)
{
	unsigned i = 1;
	if (s[0] != '#') return FALSE;
	if (s[1] < '0' || s[1] > '9') return FALSE;
	while (s[i + 1] >= '0' && s[i + 1] <= '9') i++;
	return s[i + 1] == '#';
}

/* Einen Text aufloesen: "#NNN#" durch den Eintrag der Texttabelle
 * ersetzen, alles andere unveraendert durchreichen.
 *
 * Stand als geschachtelte Funktion in Print und wurde fuer PrintLabelAt
 * herausgezogen -- eine Beschriftung muss man messen koennen, bevor man
 * sie hinschreibt, und dafuer muss sie aufgeloest sein. Der
 * Klang eines Eintrags gehoert zur Aufloesung: die Texttabelle stellt sich
 * eine Zeile mit Sample als "sprich das" vor, nicht als "zeichne das".
 */
/* HASCS IVs eigene Texte, je Nummer, in der Bedeutung, in der die Engine
 * sie verlangt (vorher in LoadDefaultTexts, Disk.c). Zwei Leser: ein Spiel
 * ohne eigene Tabelle bekommt sie ganz (LoadDefaultTexts), und eine Nummer,
 * die die Tabelle eines Spiels nicht hat, kommt von hier (Aufloesen) --
 * sonst stand sie roh da: "Wohin gehst Du...#532#" in Ueber Nedimor
 * (Lew Palm, 2026-10-14). Die Tabelle des Spiels geht immer vor.
 *
 * A label that something is printed straight after keeps its trailing space,
 * as the original's own text files do -- without it the player reads
 * "Du findest:Nahrung 30". See test_description_labels_match_the_originals
 * _spacing, which checks those against Das Grab's plaintext TOMB.INI.
 * The HUD labels (#400#-#404#) are not in that set: the port places them with
 * PrintAt at fixed columns, so their spacing is ours to choose. */
static const struct { unsigned nr; const char *s; } StandardTexte[] = {
	/* Character classes */
	{0, "Krieger"}, {1, "Abenteurer"}, {2, "Magier"},
	{3, "Priester"}, {4, "Amazone"},
	/* Attribute names (max 10 chars for stat panel) */
	/* Ausgeschrieben: die Anzeige setzt eine Beschriftung bis vor
	   ihren Wert, und unter F1 kuerzt LabelKuerzen sie auf die
	   Zellen -- wieder zu "Konstitut." (Lew Palm, 2026-10-13). */
	{10, "Stärke"}, {11, "Geschick"}, {12, "Konstitution"},
	{13, "Intelligenz"}, {14, "Zaubertalent"}, {15, "Charisma"},
	/* Title lines (empty — game title shown via BigText) */
	{100, ""}, {101, ""}, {102, ""},
	{103, ""}, {104, ""}, {105, ""},
	/* Character creation / menu */
	{106, "Dein Name:"}, {109, ""},
	{111, "     Neues Spiel"}, {112, "  Spiel fortsetzen"},
	{113, "   Alter Charakter"}, {114, "        Ende"},
	{120, ""}, {121, ""}, {122, ""}, {123, ""}, {124, ""},
	/* Save confirmation */
	{130, "      Dein Charakter wird"}, {131, ""},
	{132, "         abgespeichert."}, {133, ""},
	/* HASCS III nennt so das "Zurueck" seines Systemmenues (Rules.MenuBack);
	   die anderen Generationen bekommen es woertlich. */
	{134, "Zurück"},
	/* Character creation stats/class */
	{200, "Verbleibende Punkte:"},
	{201, "           weiter..."},
	{210, "Charakterklasse:"},
	{211, "           Auf geht's..."},
	{212, "männlich"}, {213, "weiblich"},
	/* Traps */
	{300, "Eine Falle!"}, {301, " Kein Schaden!"},
	{302, " Punkt Schaden!"}, {303, " Punkte Schaden!"},
	/* Teleport */
	{310, "Du betrittst:"},
	/* General */
	{320, " geht aus!"}, {321, " Trefferpunkte!"},
	{322, "Du findest: "},
	{333, "Mehr Nahrung kannst Du nicht tragen!"},
	{334, "Schlüsselbund voll!"},
	{335, "Rucksack voll!"},
	{336, "Hunger!"}, {337, "...aufgewacht!"},
	{338, "ausgebrannt!"}, {339, "Du schwimmst:"},
	{340, " TP Schaden."},
	/* Status display */
	{400, "EP"}, {401, " Grad"}, {402, "TP"}, {403, " von"},
	{404, "Nahrung"}, {405, "Gold"},
	{406, "Schlüssel"}, {407, ""}, {408, ""}, {409, ""},
	{410, ""}, {411, "FP"},
	/* Items */
	/* Kirchners HASCS I schreibt fuer alle vier "???"; das
	   "Undefinierbar" stand hier, weil Das Taschentuch es so nennt.
	   UnbekannteNamenSetzen gibt ihnen Namen. */
	{420, " ???"}, {421, " ???"}, {422, " ???"},
	{423, " ???"}, {424, "+"}, {425, "-"},
	{426, " Gold"}, {427, " Nahrung"},
	/* Action menu */
	{440, "    Treppe rauf"}, {441, "   Treppe runter"},
	{442, "   Auf/Absteigen"},
	{443, " Tür (ab)schließen"},
	{444, "     Rucksack"}, {445, "    Falle suchen"},
	{446, "    Info/Suchen"}, {447, "     Ansprechen"},
	{448, "      Ausruhen"},
	/* Experience */
	{450, "Sofort steigern ?"}, {451, "JA"}, {452, "NEIN"},
	{453, "Du hast Grad"}, {454, " erreicht! TP +"},
	{455, " +"},
	/* Backpack */
	{500, "        Rucksack"},
	/* Attack */
	{510, " KO"}, {511, "Du triffst! "},
	{512, " Schadenspunkte."}, {513, "Deine Waffe zerbricht!"},
	{514, "Du schlägst daneben."},
	/* Ladders */
	{520, "Du steigst rauf..."}, {521, "Du steigst runter..."},
	{522, "ok"}, {523, "Geht hier leider etwas schlecht..."},
	/* Combat punctuation and parry, HASCS III wording */
	{304, "! "}, {515, " pariert!"},
	/* Mount */
	{530, "Wohin..."}, {531, "ok"},
	/* Generic refusals — HASCS III wording (TOMB.INI #532#/#533#).
	   HASCS I has no riding, so clicking the mount icon lands here. */
	{532, "Unmöglich!"}, {533, "Mißlungen!"},
	/* Lock door */
	{540, "Welche Tür..."}, {541, "abgeschlossen!"},
	{542, "kein Schlüssel!"}, {543, "geschlossen!"},
	/* Door */
	{550, "Du öffnest die Tür."},
	{560, "Du schließt die Tür auf."},
	{561, "Abgeschlossen! Kein Schlüssel paßt!"},
	/* Search trap */
	{570, "Wo suchst Du..."}, {571, "Falle!"},
	{572, "Entschärft!"}, {573, "nichts gefunden!"},
	/* Talk */
	{580, "Wen ansprechen..."}, {581, " hört nicht!"},
	/* Rest */
	{590, "Du ruhst Dich aus..."},
	{591, "Zu wenig Nahrung zum Ausruhen!"},
	/* Ranged combat */
	{600, "Wohin..."}, {601, "Deine Waffe zerbricht!"},
	/* Spell failure */
	{610, "Anwendung mißlingt!"},
	/* Wand */
	{620, " wird getroffen!"}, {621, " schläft ein!"},
	{622, " flieht!"}, {623, " wird versetzt!"},
	{624, "Wohin zielst Du ..."},
	{625, "keine Wirkung!"}, {626, " Schadenspunkte!"},
	{627, " verwandelt sich!"}, {628, " wird verzaubert!"},
	/* Scroll */
	{630, "Was willst Du erkennen..."},
	{631, "Du erkennst: "},
	{632, "Ein lauter Schrei ertönt!"},
	{633, "Du wirst teleportiert!"},
	{634, "Ein magisches Schild umgibt Dich!"},
	{635, "Dein Blick wird erhellt!"},
	{636, "Dein Blick verdüstert sich!"},
	{637, "Du wirst stärker!"},
	{638, "Du wirst geschickter!"},
	{639, "Du wirst ausdauernder!"},
	{640, "Du blickst langsam durch!"},
	{641, "Du merkst nichts!"},
	{642, "Du bannst die Flüche!"},
	{643, "Du wirst schöner!"},
	{644, "Welche Tür..."}, {645, "ok"},
	{646, "Was willst Du verzaubern..."},
	{647, "Du verzauberst:"},
	/* Potion */
	{650, "Du fühlst Dich besser!"},
	{651, "Du wirst unsichtbar!"},
	{652, "Du versteinerst!"},
	{653, "Du fühlst Dich stark!"},
	{654, "Eine schwarze Wolke breitet sich aus!"},
	{655, "Du fühlst Dich etwas benebelt!"},
	{656, "Igitt! Gift!"},
	/* Use item */
	{660, "Der Ring brennt aus!"},
	{661, "Du fühlst Dich leicht!"},
	{662, "Alles so langsam um Dich!"},
	{663, "Ein magischer Schutzwall baut sich auf!"},
	{664, "Du fühlst Dich zum Zaubern geboren!"},
	{665, "Du hörst Dich nicht mehr gehen!"},
	{666, "Der Zauberstab zerfällt!"},
	{667, "Keine Fernkampfwaffe!"},
	{668, "Du fühlst Dich kalt!"},
	{669, "Du ziehst den Ring an!"},
	/* Drop item */
	{670, "Dein Rucksack ist voll!"},
	{671, "Das kannst Du nicht ablegen!"},
	/* Monster info */
	{680, "Du siehst: "}, {681, " (aggressiv)"},
	{682, " (höflich)"}, {683, " (verschreckt)"},
	{684, " (zurückhaltend)"},
	/* Item/field info */
	{695, "Du siehst: "}, {700, "Du siehst: "},
	{705, "Du findest nichts!"},
	/* Take item */
	{710, "Willst Du zwei Rüstungen anziehen?"},
	{711, "Du kannst nur einen Ring anziehen!"},
	{712, "Keine Hand mehr frei!"},
	{713, "Dafür müssen beide Hände frei sein!"},
	/* Backpack management */
	{720, "Wohin ablegen..."}, {721, "ok"}, {722, "geht nicht!"},
	/* Movement */
	{730, "Du kommst nicht voran."},
	{731, "Du kommst nur langsam voran."},
	/* Monster combat */
	/* "trifft! " mit Leerzeichen, wie Kirchners HASCS I
	   (HASCSMON.MOD:121) und die Texttabellen der Spiele: dahinter
	   kommt die Zahl, und ohne stand "trifft!8 Schadenspunkte". */
	{801, " trifft! Pariert!"}, {802, " trifft! "},
	{803, " Schadenspunkte"},
	{804, "Deine Rüstung löst sich auf!"},
	{805, " trifft. Kein Schaden!"},
	{806, " trifft nicht!"},
	{807, "Deine Abwehrwaffe löst sich auf!"},
};

unsigned StandardTexteZahl(void)
{
	return sizeof StandardTexte / sizeof StandardTexte[0];
}

unsigned StandardTextBei(unsigned i, const char **s)
{
	*s = StandardTexte[i].s;
	return StandardTexte[i].nr;
}

const char *StandardText(unsigned nr)
{
	unsigned i;
	for (i = 0; i < StandardTexteZahl(); i++)
		if (StandardTexte[i].nr == nr) return StandardTexte[i].s;
	return NULL;
}

static void Aufloesen(const char *s, char *r, size_t size, int laut)
{
	unsigned i, n;

	if (!IsTextReference((char *)s)) { AssignN(r, size, (char *)s); return; }
	i = 1; n = 0;
	while (s[i] != '\0' && s[i] <= '9' && s[i] >= '0') {
		n = n * 10 + s[i] - '0';
		i++;
	}
	for (i = 1; i <= AnzahlTexte; i++)
		if (n == Text[i].Nummer) {
			AssignN(r, size, Text[i].String);
			if (laut && Text[i].Sample != 0)
				PlaySoundN(Text[i].Sample);
			return;
		}
	/* Die Tabelle des Spiels hat sie nicht: HASCS IVs eigene. */
	{
		const char *v = StandardText(n);
		if (v) { AssignN(r, size, (char *)v); return; }
	}
	/* Still heisst auch: ohne Meldung. Die Anzeige fragt in jedem Bild,
	   und eine fehlende Nummer meldet der Weg, der sie in den alten
	   Schirm schreibt, schon einmal je Aufbau. */
	if (laut) {
		UnresolvedTextCount++;
		fprintf(stderr, "FEHLER: Text #%u# nicht gefunden! "
			"(AnzahlTexte=%u)\n", n, AnzahlTexte);
	}
	AssignN(r, size, (char *)s);
}

void TextAufloesen(const char *s, char *r, size_t size)
{
	Aufloesen(s, r, size, 1);
}

static int NurPlatzhalter(const char *s)
{
	while (*s == ' ' || *s == '?') s++;
	return *s == '\0';
}

int TexteEnglisch;

void UnbekannteNamenSetzen(int englisch)
{
	static const char *const de[4] = {
		"Unbekannter Ring", "Unbekannter Stab",
		"Unbekannte Rolle", "Unbekannte Phiole" };
	static const char *const en[4] = {
		"Unknown ring", "Unknown wand", "Unknown scroll", "Unknown potion" };
	unsigned k, i;
	TexteEnglisch = englisch;
	for (k = 0; k < 4; k++) {
		const char *name = englisch ? en[k] : de[k];
		for (i = 1; i <= AnzahlTexte && Text[i].Nummer != 420 + k; i++) ;
		if (i > AnzahlTexte) {
			if (AnzahlTexte >= MaxText) continue;
			i = ++AnzahlTexte;
			memset(&Text[i], 0, sizeof Text[i]);
			Text[i].Nummer = 420 + k;
		} else if (!NurPlatzhalter(Text[i].String))
			continue;
		snprintf(Text[i].String, sizeof Text[i].String, "%s", name);
	}
}

TextKorrekturTyp TextKorrekturen[TextKorrekturMax];
unsigned TextKorrekturZahl;

/* Text `nr` der Tabelle setzen, ob es ihn gibt oder nicht. */
void TextSetzen(unsigned nr, const char *s)
{
	unsigned i;
	for (i = 1; i <= AnzahlTexte && Text[i].Nummer != nr; i++) ;
	if (i > AnzahlTexte) {
		if (AnzahlTexte >= MaxText) return;
		i = ++AnzahlTexte;
		memset(&Text[i], 0, sizeof Text[i]);
		Text[i].Nummer = nr;
	}
	snprintf(Text[i].String, sizeof Text[i].String, "%s", s);
}

void TextNachschlagen(const char *s, char *r, size_t size)
{
	Aufloesen(s, r, size, 0);
}

/* Eine Beschriftung, die in ihre Spalte passt.
 *
 * Die Beschriftung kommt aus der Texttabelle des *Spiels* und ist fuer das
 * Layout von dessen eigener Engine geschrieben; HASCS IV zeichnet sie an
 * seinen Spalten. Passt sie nicht, lief sie bisher bis an den Wert und
 * stand als "Intelligenz10" auf dem Schirm -- gemessen in 14 der 27
 * Spiele, Das Taschentuch nennt einen Basiswert "Fingerfertigkeit", also
 * sechzehn Zeichen fuer zehn Spalten.
 *
 * Gekuerzt wird nach *Zeichen*, nicht nach Bytes: seit UTF-8 ist ein
 * Umlaut zwei davon, und ein halb abgeschnittener waere kein Zeichen mehr
 * (Pitfall 57 eine Etage tiefer).
 */
void LabelKuerzen(const char *aufgeloest, unsigned breite, char *kurz, size_t size)
{
	char a[256];
	AssignN(a, sizeof a, (char *)aufgeloest);
	/* Leerzeichen am Ende zaehlen nicht mit.
	 *
	 * Eine Beschriftung traegt oft Polsterung fuer das Layout der Engine,
	 * fuer die sie geschrieben wurde -- Pitfall 4 haelt genau das fuer
	 * "#404#" fest. Wer die Polsterung mitmisst, kuerzt ein Wort, das
	 * laengst passt, und setzt einen Abkuerzungspunkt dahinter: auf dem
	 * Schirm stand "Staerke   ." Der Wert steht ohnehin per GotoXY an
	 * seiner Spalte, die Polsterung hat hier also keine Aufgabe. */
	{
		size_t e = strlen(a);
		while (e > 0 && a[e - 1] == ' ') a[--e] = '\0';
	}
	if (Utf8Length(a) <= breite) {
		AssignN(kurz, size, a);
		return;
	}
	/* Gekuerzt, und mit einem Punkt als Zeichen dafuer -- sonst steht ein
	   mitten im Wort abgehacktes "Konstituti" da und sieht nach einem
	   Fehler aus statt nach einer Abkuerzung. Es ist dieselbe Schreibweise,
	   die die Vorgabetexte dieses Ports ohnehin benutzen ("Konstitut.",
	   "Zaubertal."), und fuer Agent des Herzogs faellt sie damit genau
	   darauf zusammen. */
	if (breite == 0) { if (size) kurz[0] = '\0'; return; }
	Utf8CopyChars(kurz, size, a, breite - 1);
	ConcatN(kurz, size, kurz, ".");
}

/* Wie viele Bytes die ersten `zeichen` Zeichen von s belegen. */
static unsigned Utf8BytesFuer(const char *s, unsigned zeichen)
{
	unsigned b = 0;
	while (zeichen > 0 && s[b]) {
		size_t len;
		Utf8Codepoint(s + b, &len);
		b += len;
		zeichen--;
	}
	return b;
}

void Print(char *s)
{
	unsigned i, l; int zulang;

	/* String ausgeben */

	TextAufloesen(s, out, sizeof out);

	if (TextFensterAusgabe) { /* mit Wortumbruch */
		/* In Zeichen gezaehlt, nicht in Bytes (Review N21): ein Umlaut
		   ist in UTF-8 zwei Bytes, und der Umbruch kam zu frueh; der
		   harte Schnitt fiel mitten in eine Folge. i ist der Byteplatz
		   des ersten Zeichens, das nicht mehr passt -- die Trennzeichen
		   in Cut sind ASCII, also liegt jeder Halt dazwischen auf einer
		   Zeichengrenze. */
		do {
			l = Utf8Length(TextFenster[TextZeilen-1]);
			zulang = l + Utf8Length(out) > TextSpalten;
			if (zulang) {
				i = Utf8BytesFuer(out, TextSpalten - l);
				while (i > 0 && !INSet(out[i],Cut))
					i--;
				if (i == 0 && l == 0) i = Utf8BytesFuer(out, TextSpalten);
				Split(out, hilf, out, i);
			}
			Concat(TextFenster[TextZeilen-1], TextFenster[TextZeilen-1], out);
			StringOut(out);
			if (zulang) {
				EndOutput(); BeginOutput();
				Fortsetzung[TextZeilen-1] = 1;
				Assign(out, hilf);
			}
		} while (zulang);
	} else
		StringOut(out);

}


void PrintAt(unsigned x, unsigned y, char *s)
{
	GotoXY(x,y); Print(s);
}


void CardToString(unsigned c, unsigned l, char *s)
{
	unsigned i, k, j;
	for (i = 0; i <= l-1; i++)
		s[i] = ' ';
	k = l-1;
	j = c;
	do {
		k++;
		l = k;
		c = j;
		do {
			l--;
			s[l] = c % 10 + '0';
			c = c / 10;
		} while (c != 0 && l != 0);
	} while (c != 0);
	s[k] = '\0';
}


unsigned StringToCard(char *s)
{
	unsigned i, c;
	i = 0;
	c = 0;
	while (s[i] >= '0' && s[i] <= '9') {
		c = 10 * c + (s[i] - '0');
		i++;
	}
	return c;
}


/* CARDINAL Zahl mit der Länge l ausgeben */
void PrintCard(unsigned c, unsigned l)
{
	char s[21];
	CardToString(c, l, s); Print(s);
}


/* Kirchners PrintLongCard (HASCSOUT.MOD:222-238) teilt ab 65535 in
   "x DIV 10000" und vier aufgefuellte Stellen, weil sein PrintCard nur
   16 Bit kann. Bei unteren Stellen 0000 schrieb er eine Null zu viel
   (70000 als 700000), und mit z < 4 lief z-4 hier unter null (Review N2).
   Gemeint war immer: x rechtsbuendig in z Stellen, wie PrintCard. */
void LongCardToString(unsigned long x, unsigned z, char *s, size_t gr)
{
	snprintf(s, gr, "%*lu", (int)z, x);
}

void PrintLongCard(unsigned long x, unsigned z)
{
	char s[64];
	LongCardToString(x, z, s, sizeof s);
	Print(s);
}


/* Eine Eingabezeile in UTF-8 -- drei Handgriffe, die InputString und
   InputClick teilen, weil sie sonst getrennt auseinanderlaufen.

   Gezaehlt wird zweierlei: Bytes im Puffer und Zeichen auf dem Schirm.
   Das war dasselbe, solange ein getipptes Zeichen ein Byte war. Seit die
   Engine UTF-8 spricht, sind es zwei Zahlen -- und wer das eine Byte
   ablegt, das WaitInput liefert, schreibt Latin-1: "j?ger" stand auf dem
   Schirm, und ein Dialog haette sein Stichwort nicht wiedererkannt. */
static void EingabeEcho(const char *s, unsigned *bytes, unsigned *zeichen,
                        unsigned max)
{
	size_t len;
	*bytes = 0; *zeichen = 0;
	while (s[*bytes] && *zeichen < max) {
		unsigned cp = Utf8Codepoint(s + *bytes, &len);
		if (len == 0) break;
		CharOut(cp);
		*bytes += (unsigned)len;
		(*zeichen)++;
	}
}

/* Der Codepoint des zuletzt gedrueckten Zeichens: jenseits von ASCII legt
   WaitInput ihn daneben, darunter steht alles Noetige im Byte. */
static unsigned EingabeCodepoint(char ch)
{
	return WaitInputCodepoint ? WaitInputCodepoint : (unsigned char)ch;
}

/* Haengt einen Codepoint als UTF-8 an; TRUE, wenn er gepasst hat. */
static int EingabeAnhaengen(char *s, size_t groesse, unsigned *bytes,
                            unsigned *zeichen, unsigned max, unsigned cp)
{
	char puf[8];
	size_t n;
	if (*zeichen >= max) return FALSE;
	Utf8Aus(cp, puf, sizeof puf);
	n = strlen(puf);
	if (*bytes + n + 1 > groesse) return FALSE;
	memcpy(s + *bytes, puf, n);
	*bytes += (unsigned)n;
	(*zeichen)++;
	s[*bytes] = '\0';
	return TRUE;
}

/* Nimmt ein ganzes Zeichen zurueck, nicht ein Byte -- ein halb
   geloeschter Umlaut hinterlaesst einen kaputten String. */
static void EingabeZurueck(char *s, unsigned *bytes, unsigned *zeichen)
{
	if (*bytes == 0) return;
	do {
		(*bytes)--;
	} while (*bytes > 0 && ((unsigned char)s[*bytes] & 0xC0) == 0x80);
	s[*bytes] = '\0';
	if (*zeichen) (*zeichen)--;
}

void InputStringN(char *s, size_t groesse, unsigned l)
{
	/* String einlesen mit maximal l Zeichen */
	unsigned b_n, z_n, x, y; char ch; BITSET b;

	/* Wer draussen zusieht, muss wissen, dass hier gefragt wird. Jede
	   Stichwortabfrage eines HASCS-I/II-Dialogs laeuft hier durch
	   (V2Dialog.c:593); ohne die Fahne meldete die Puppet-Telemetrie
	   "game_mode=game", waehrend der Cursor im Eingabefeld stand, und ein
	   Treiber, der auf dialog_input wartet, tippte seinen naechsten
	   Tastendruck in die Frage. Das Geschwister InputClickN tut es seit
	   jeher. Fallgrube 26 in anderer Kleidung. */
	DialogInputActive = 1;
	BildschirmTastatur(1);
	EingabeHier = CursorImTextfenster();
	GespraechFragt = GespraechImFenster();
	GespraechEingabeText[0] = '\0';
	EingabeEcho(s, &b_n, &z_n, l);
	EingabeMerken(s, b_n);
	CharOut('_');
	CharOut('\010');
	do {
		int kreuz;
		ZurueckAnbieten(1);
		WaitInput(&x, &y, &b, &ch, -1);
		kreuz = ZurueckKreuzSichtbar();
		ZurueckAnbieten(0);
		/* Das Kreuz bricht das Gespraech ab, und ein Tippen schickt die
		   Antwort nicht ab -- am Handy oeffnet erst ein Tippen die
		   Tastatur (Lew Palm, 2026-10-17). Mit der Maus wie immer. */
		if (!b && ch == ZurueckTaste) {
			DialogAbbruch = 1;
			b_n = 0;
			break;
		}
		/* Ein angetipptes Wort im Gespraech ist die Antwort, wie bei
		   HASCS III (InputClickN, GetWord) -- quer am Handy laesst die
		   Tastatur kaum Platz, und die Stichworte stehen meist im Text
		   (Lew Palm, 2026-10-26). */
		if (b && GespraechFragt && GespraechWortBei) {
			char wort[128];
			size_t n;
			if (GespraechWortBei(wort, sizeof wort)) {
				snprintf(s, groesse, "%s", wort);
				n = strlen(s);
				b_n = (unsigned)n;
				break;
			}
		}
		if (b && kreuz) { b = 0; continue; }
		if (ch >= 32) {
			if (EingabeAnhaengen(s, groesse, &b_n, &z_n, l,
					     EingabeCodepoint(ch))) {
				CharOut(EingabeCodepoint(ch));
				CharOut('_');
				CharOut('\010');
			}
		} else if (ch == '\010' && z_n > 0) { /* Backspace */
			CharOut(' '); CharOut('\010'); CharOut('\010');
			CharOut('_'); CharOut('\010');
			EingabeZurueck(s, &b_n, &z_n);
		} else if (ch == '\033') /* Escape */
			while (z_n > 0) {
				CharOut(' '); CharOut('\010'); CharOut('\010');
				CharOut('_'); CharOut('\010');
				EingabeZurueck(s, &b_n, &z_n);
			}
		EingabeMerken(s, b_n);
	} while (ch != '\015' && MausLinks & ~b); /* CR */
	CharOut(' '); CharOut('\010');
	s[b_n] = '\0';
	EingabeMerken(s, b_n);
	EingabeAbschliessen();
	GespraechFragt = 0;
	DialogInputActive = 0;
	BildschirmTastatur(0);
}


void InputClickN(char *s, size_t groesse, unsigned l,
                 unsigned *ref_x, unsigned *ref_y, BITSET *ref_b)
{
#define x (*ref_x)
#define y (*ref_y)
#define b (*ref_b)
	/* String einlesen mit maximal l Zeichen */
	unsigned b_n, z_n; char ch;

	DialogInputActive = 1;
	BildschirmTastatur(1);
	EingabeHier = CursorImTextfenster();
	GespraechFragt = GespraechImFenster();
	GespraechEingabeText[0] = '\0';
	EingabeEcho(s, &b_n, &z_n, l);
	EingabeMerken(s, b_n);
	CharOut('_');
	CharOut('\010');
	do {
		ZurueckAnbieten(1);
		WaitInput(&x, &y, &b, &ch, -1);
		ZurueckAnbieten(0);
		/* Ein Tippen auf ein Wort ist hier die Antwort (GetWord, Dialog.c),
		   das bleibt; das Kreuz bricht das Gespraech ab. */
		if (!b && ch == ZurueckTaste) {
			DialogAbbruch = 1;
			b_n = 0;
			break;
		}
		if (ch >= 32) {
			if (EingabeAnhaengen(s, groesse, &b_n, &z_n, l,
					     EingabeCodepoint(ch))) {
				CharOut(EingabeCodepoint(ch));
				CharOut('_');
				CharOut('\010');
			}
		} else if (ch == '\010' && z_n > 0) { /* Backspace */
			CharOut(' '); CharOut('\010'); CharOut('\010');
			CharOut('_'); CharOut('\010');
			EingabeZurueck(s, &b_n, &z_n);
		} else if (ch == '\033') /* Escape */
			while (z_n > 0) {
				CharOut(' '); CharOut('\010'); CharOut('\010');
				CharOut('_'); CharOut('\010');
				EingabeZurueck(s, &b_n, &z_n);
			}
		EingabeMerken(s, b_n);
	} while (ch != '\015' && b == 0); /* CR */
	CharOut(' '); CharOut('\010');
	s[b_n] = '\0';
	EingabeMerken(s, b_n);
	EingabeAbschliessen();
	GespraechFragt = 0;
	DialogInputActive = 0;
	BildschirmTastatur(0);
#undef x
#undef y
#undef z
}

void InputCard(unsigned *ref_c, unsigned l)
{
#define c (*ref_c)
	char s[21];
	CardToString(c, 1, s);
	InputString(s, l);
	c = StringToCard(s);
#undef c
}

/* Textfenster Routinen *********************************************/

/* Der Verlauf hinter dem Textfenster: ein Ring der zuletzt
   herausgefallenen Zeilen. */
#define VerlaufMax 64
static TextString Verlauf[VerlaufMax];
static unsigned VerlaufNeu, VerlaufAnz;
static unsigned char VerlaufFort[VerlaufMax];
static unsigned char VerlaufMittig[VerlaufMax];

unsigned MeldungVerlaufAnzahl(void) { return VerlaufAnz; }

const char *MeldungVerlaufZeile(unsigned i)
{
	if (i >= VerlaufAnz) return "";
	return Verlauf[(VerlaufNeu + VerlaufMax - 1 - i) % VerlaufMax];
}

void MeldungVerlaufLeeren(void) { VerlaufAnz = 0; VerlaufNeu = 0; }

int MeldungsZeileFortsetzung(unsigned line)
{
	return line < TextZeilen && Fortsetzung[line];
}

int MeldungsZeileMittig(unsigned line)
{
	return line < TextZeilen && Mittig[line];
}

int MeldungVerlaufMittig(unsigned i)
{
	if (i >= VerlaufAnz) return 0;
	return VerlaufMittig[(VerlaufNeu + VerlaufMax - 1 - i) % VerlaufMax];
}

int MeldungVerlaufFortsetzung(unsigned i)
{
	if (i >= VerlaufAnz) return 0;
	return VerlaufFort[(VerlaufNeu + VerlaufMax - 1 - i) % VerlaufMax];
}

void MeldungenLeeren(void)
{
	unsigned j;
	for (j = 0; j <= TextZeilen; j++) {
		TextFenster[j][0] = '\0'; Fortsetzung[j] = 0; Mittig[j] = 0;
	}
	MeldungVerlaufLeeren();
	BildGeaendert();
}


void BeginOutput(void)
{
	/* Bereitet Ausgabe im Textfenster vor */
	unsigned /*i,*/ j;
	MeldungenGeschrieben++;
	/* Die oberste Zeile faellt heraus -- in den Verlauf, wenn sie etwas
	   sagte. Die leeren Zeilen eines frischen Fensters sind keine
	   Meldungen. */
	if (TextFenster[0][0]) {
		snprintf(Verlauf[VerlaufNeu], sizeof Verlauf[0], "%s", TextFenster[0]);
		VerlaufFort[VerlaufNeu] = Fortsetzung[0];
		VerlaufMittig[VerlaufNeu] = Mittig[0];
		VerlaufNeu = (VerlaufNeu + 1) % VerlaufMax;
		if (VerlaufAnz < VerlaufMax) VerlaufAnz++;
	}
	for (j = 0; j <= TextZeilen - 1; j++) { /* Textbereich hochschieben */
		Assign(TextFenster[j], TextFenster[j+1]);
		Fortsetzung[j] = Fortsetzung[j+1];
		Mittig[j] = Mittig[j+1];
	}
	Fortsetzung[TextZeilen] = 0;   /* die neue Zeile beginnt eine Meldung */
	Mittig[TextZeilen] = 0;
	Mittig[TextZeilen-1] = (unsigned char)MittigAusgabe;
	if (AltschirmBeschreiben)
		ScrollUp(TextX / 2, TextY, TextSpalten / 2, TextZeilen);
	else
		BildGeaendert();
	GotoXY(TextX, TextY + TextZeilen - 1); /* Cursor auf Anfang letzte Zeile */
	TextFensterAusgabe = TRUE;
}

void EndOutput(void)
/* Schließt Ausgabe im Textfenster ab */
{
	TextFensterAusgabe = FALSE;
}

void OutputText(char *s)
{
	BeginOutput();
	Print(s);
	EndOutput();
}

void OutputMittig(char *s)
{
	MittigAusgabe = 1;
	OutputText(s);
	MittigAusgabe = 0;
}



/* Sonstiges und Stringfunktionen ***********************************/

int Compare(char *s, char *p)
{
	unsigned i;
	for (i = 0; i <= HIGH(s); i++) {
		if (i > HIGH(p)) return s[i] == '\0';
		if (s[i] != p[i]) return FALSE;
		if (s[i] == '\0') return TRUE;
	}
	if (HIGH(s) == HIGH(p)) return TRUE;
	return p[HIGH(s)+1] == '\0';
}

int COMPARE(char *s, char *p)
{
	unsigned i;
	for (i = 0; i <= HIGH(s); i++) {
		if (i > HIGH(p)) return s[i] == '\0';
		if (CAP(s[i]) != CAP(p[i])) return FALSE;
		if (s[i] == '\0') return TRUE;
	}
	if (HIGH(s) == HIGH(p)) return TRUE;
	return p[HIGH(s)+1] == '\0';
}

int SMALLER(char *s, char *p)
{
	/* Liefert s < p */
	unsigned i;
	for (i = 0; i <= HIGH(s); i++) {
		if (i > HIGH(p))
			return FALSE;
		else if (cap(s[i]) != cap(p[i]))
			return cap(s[i]) < cap(p[i]);
		else if (s[i] == '\0')
			return FALSE;
	}
	return TRUE;
}

unsigned Length(char *s)
{
	unsigned i;
	for (i = 0; i <= HIGH(s); i++)
		if (s[i] == '\0') return i;
	return HIGH(s)+1;
}

/*
 * Modula-2's Assign and Concat, bounded by the destination for real.
 *
 * The originals are bounded by HIGH(s), which this port cannot compute from a
 * char* and therefore hardcodes to 1024. Every caller passing anything smaller
 * was one long string away from writing past it. The callers go through the
 * Assign/Concat macros in Output.h now, which pass the destination's
 * size and refuse to compile if the destination is a pointer.
 *
 * Truncation is silent, as it is in Modula-2: assigning into a too-short
 * ARRAY OF CHAR keeps what fits.
 */
void AssignN(char *s, size_t ssize, const char *p)
{
	size_t n;

	if (ssize == 0)
		return;
	n = strnlen(p, ssize - 1);
	/* memmove, not snprintf: source and destination are allowed to overlap,
	   and several callers rely on it. */
	memmove(s, p, n);
	s[n] = '\0';
}

void ConcatN(char *s, size_t ssize, const char *p, const char *r)
{
	size_t plen, rlen;

	if (ssize == 0)
		return;
	plen = strnlen(p, ssize - 1);
	rlen = strnlen(r, ssize - 1 - plen);

	/* The tail moves first, and that order is the whole point: r is allowed
	   to be s itself. Concat(s, PrgPath, s) -- prepend a path to what is
	   already there -- is a common shape in this engine, and writing the
	   head first would destroy r before it was read. The stack temporaries
	   this replaced existed for exactly that, and cost 3 KB per call. */
	memmove(s + plen, r, rlen);
	memmove(s, p, plen);
	s[plen + rlen] = '\0';
}

/*
 * Modula-2's Split: p := s[0..i-1], r := s[i..], both bounded by their own
 * size. It used to copy the source into a 1024-byte stack buffer with a plain
 * strcpy first, which is the overflow this whole exercise is about.
 *
 * The destination p may alias s -- the one caller does exactly that,
 * Split(out, hilf, out, i) -- so r is filled first, while s is still intact.
 * r may not alias s.
 */
void SplitN(char *p, size_t psize, char *r, size_t rsize,
	    const char *s, unsigned i)
{
	size_t len = strlen(s);
	size_t tail = (i < len) ? len - i : 0;

	if (rsize > 0) {
		if (tail > rsize - 1) tail = rsize - 1;
		memmove(r, s + (i < len ? i : len), tail);
		r[tail] = '\0';
	}
	if (psize > 0) {
		size_t head = (i < len) ? i : len;
		if (head > psize - 1) head = psize - 1;
		memmove(p, s, head);
		p[head] = '\0';
	}
}

unsigned FindC(char *s, char c)
{
	unsigned i;
	for (i = 0; i <= HIGH(s); i++) {
		if (s[i] == c)
			return i;
		if (s[i] == '\0')
			return 0;
	}
	return 0;
}

int InString(char *s1, char *s2)
{
	/* s1 in s2 */
	unsigned i, j;
	if (Compare(s1, "*"))
		return !Compare(s2, "");
	i = 0; j = 0;
	if (s1[0] == '\0') return TRUE;
	while (s2[i] != '\0') {
		if (cap(s2[i]) == cap(s1[j])) {
			j++; i++;
			if (s1[j] == '\0')
				return TRUE;
		} else if (j != 0)
			j = 0;
		else {
			i++; j = 0;
		}
	}
	return FALSE;
}

char cap(char ch)
{
	if (ch >= 'a' && ch <= 'z')
		return ch - 'a' + 'A';
	/* Umlaute stehen hier nicht mehr: sie sind als UTF-8 zwei Bytes,
	   und ein Byte laesst sich nicht gross schreiben. Wer sie braucht,
	   nimmt CapCodepoint bzw. Utf8CapEqual aus Charset.h. */
	else return ch;
}

/* Ein Text als Spalte fester Breite: auf `breite` Zeichen gekuerzt und
   mit Leerzeichen auf `breite` Zeichen aufgefuellt.

   Gezaehlt wird in Zeichen, denn darum geht es -- "%-22.22s" zaehlt Bytes
   und schneidet einen Umlaut mitten entzwei, was als Fragezeichen auf dem
   Schirm ankommt und die Spalte dahinter verrutschen laesst. */
void SpalteAusZeichen(const char *text, unsigned breite, char *aus,
                      size_t groesse)
{
	size_t len;
	unsigned n;
	if (!aus || groesse == 0) return;
	aus[0] = '\0';
	if (!text) text = "";
	Utf8CopyChars(aus, groesse, text, breite);
	n = (unsigned)Utf8Length(aus);
	len = strlen(aus);
	while (n < breite && len + 1 < groesse) {
		aus[len++] = ' ';
		n++;
	}
	aus[len] = '\0';
}

unsigned TitelUmbrechen(const char *titel, char *aus[], unsigned zeilen,
                        unsigned breite, size_t groesse)
{
	unsigned n = 0;
	const char *p = titel;

	if (!titel || !aus || zeilen == 0) return 0;
	while (*p == ' ') p++;

	while (*p && n < zeilen) {
		const char *anfang = p, *bruch = NULL, *q = p;
		size_t zeichen = 0, len;

		/* So weit gehen, wie die Zeile traegt, und sich das letzte
		   Leerzeichen darin merken. */
		while (*q && zeichen < breite) {
			Utf8Codepoint(q, &len);
			if (*q == ' ') bruch = q;
			q += len;
			zeichen++;
		}
		if (*q == '\0')
			bruch = q;                     /* der Rest passt */
		else if (*q == ' ')
			bruch = q;                     /* genau an der Grenze */
		else if (bruch == NULL)
			bruch = q;                     /* ein Wort ohne Luecke */

		/* Die Zeile setzen und zentrieren -- in Zeichen. */
		{
			char roh[256];
			size_t rl = (size_t)(bruch - anfang);
			size_t zl, pad, i;
			if (rl >= sizeof roh) rl = sizeof roh - 1;
			memcpy(roh, anfang, rl);
			roh[rl] = '\0';
			while (rl && roh[rl-1] == ' ') roh[--rl] = '\0';
			zl = Utf8Length(roh);
			pad = zl < breite ? (breite - zl) / 2 : 0;
			if (pad + 1 >= groesse) pad = 0;
			for (i = 0; i < pad; i++) aus[n][i] = ' ';
			snprintf(aus[n] + pad, groesse - pad, "%s", roh);
		}
		n++;

		p = bruch;
		while (*p == ' ') p++;
	}
	return n;
}

int StringToInt(char *s)
{
	unsigned i;
	int f, z;
	z = 0;
	f = 1;
	for (i = 0; i <= HIGH(s); i++)
		if (s[i] == '-' && f == 1) /* ein Minuszeichen */
			f = -1;
		else if (s[i] >= '0' && s[i] <= '9')
			z = z * 10 + (int)(s[i] - '0');
		else if (s[i] != ' ')
			return z * f;
	return z * f;
}

void AssignC(char *s, char c)
{
	s[0] = c;
	if (HIGH(s) >= 1)
		s[1] = '\0';
}

void TextFensterLage(unsigned *x, unsigned *y, unsigned *spalten, unsigned *zeilen)
{
	*x = TextX; *y = TextY; *spalten = TextSpalten; *zeilen = TextZeilen;
}

void MeldungsZeile(unsigned line, char *buf, unsigned bufsize)
{
	if (bufsize == 0) return;
	GetTextWindowLine(line, buf, bufsize);
	if (EingabeHier && line == TextZeilen - 1) {
		size_t n = strlen(buf);
		snprintf(buf + n, bufsize - n, "%s_", EingabeText);
	}
}

void GetTextWindowLine(unsigned line, char *buf, unsigned bufsize)
{
	if (line >= TextZeilen || bufsize == 0) {
		if (bufsize > 0) buf[0] = '\0';
		return;
	}
	strncpy(buf, TextFenster[line], bufsize - 1);
	buf[bufsize - 1] = '\0';
}

int ResolveTextId(unsigned n, char *buf, unsigned bufsize)
{
	for (unsigned i = 1; i <= AnzahlTexte; i++) {
		if (Text[i].Nummer == n) {
			strncpy(buf, Text[i].String, bufsize - 1);
			buf[bufsize - 1] = '\0';
			return 1;
		}
	}
	return 0;
}

/* Dialog scroll-back history *******************************************/

void DialogHistoryClear(void)
{
	DialogHistoryCount = 0;
	DialogHistoryPicH = 0;
	while (DialogBilderZahl > 0) {
		DialogBilderZahl--;
		free(DialogBilder[DialogBilderZahl].punkte);
		DialogBilder[DialogBilderZahl].punkte = NULL;
	}
	DialogBildJetzt = 0;
	GespraechNummer++;
	GespraechFenster = 0;
	GespraechGelesen = 0;
	GespraechSpalten = 0;
}

void GespraechFensterMerken(unsigned spalten)
{
	GespraechFenster = FensterGeoeffnet;
	GespraechSpalten = spalten;
}

int GespraechImFenster(void)
{
	return GespraechFenster != 0 && GespraechFenster == FensterGeoeffnet;
}

const char *GespraechEingabe(void)
{
	return GespraechFragt && GespraechImFenster() ? GespraechEingabeText : NULL;
}

static void HistoryZeile(const char *line, int antwort)
{
	if (DialogHistoryCount < DIALOG_HISTORY_MAX) {
		/* 60 Zeichen, nicht 60 Bytes: ein Schnitt nach Bytes trennt
		   einen Umlaut entzwei. */
		Utf8CopyChars(DialogHistory[DialogHistoryCount],
		              sizeof DialogHistory[DialogHistoryCount],
		              line, 60);
		DialogHistoryIsPic[DialogHistoryCount] = 0;
		DialogHistoryAntwort[DialogHistoryCount] = (unsigned char)antwort;
		DialogHistorySpalten[DialogHistoryCount] =
			(unsigned char)(GespraechSpalten > 255 ? 255 : GespraechSpalten);
		DialogHistoryCount++;
	}
}

void DialogHistoryPush(const char *line)
{
	HistoryZeile(line, 0);
}

void DialogHistoryPushAntwort(const char *line)
{
	/* Eine leere Antwort hat nichts gesagt. */
	if (line && line[0]) HistoryZeile(line, 1);
}

void DialogHistoryPushPic(unsigned srcY, unsigned ws)
{
	if (DialogHistoryCount < DIALOG_HISTORY_MAX) {
		DialogHistory[DialogHistoryCount][0] = '\0';
		DialogHistoryIsPic[DialogHistoryCount] = 1;
		DialogHistoryAntwort[DialogHistoryCount] = 0;
		DialogHistorySpalten[DialogHistoryCount] =
			(unsigned char)(GespraechSpalten > 255 ? 255 : GespraechSpalten);
		DialogHistoryPicSrcY[DialogHistoryCount] = srcY;
		DialogHistoryPicWs[DialogHistoryCount] = ws;
		DialogHistoryBild[DialogHistoryCount] = (unsigned char)DialogBildJetzt;
		DialogHistoryCount++;
	}
}

void DialogHistoryBildMerken(void)
{
	unsigned w, h, zeile;
	const unsigned char *p = BildPunkte(&w, &h, &zeile);
	DialogBildTyp *bild;
	DialogBildJetzt = 0;
	if (!p || w == 0 || h == 0 || DialogBilderZahl >= DialogBilderMax) return;
	bild = &DialogBilder[DialogBilderZahl];
	bild->punkte = malloc((size_t)zeile * h);
	if (!bild->punkte) return;
	memcpy(bild->punkte, p, (size_t)zeile * h);
	bild->w = w; bild->h = h; bild->zeile = zeile;
	DialogBildJetzt = ++DialogBilderZahl;
}

static void ClearDialogRows(unsigned rx, unsigned ry, unsigned rx2,
                            unsigned zeilen)
{
	unsigned row, col;
	for (row = 1; row <= zeilen; row++)
		for (col = rx + 1; col <= rx2 - 1; col++)
			SetSprite(col, ry + row, &SystemSprite[0]);
}

void DialogViewportRender(unsigned rx, unsigned ry, unsigned rx2,
                          unsigned xOff, unsigned zeilen, unsigned pos)
{
	ClearDialogRows(rx, ry, rx2, zeilen);
	unsigned end = pos + zeilen;
	if (end > DialogHistoryCount) end = DialogHistoryCount;
	for (unsigned i = pos; i < end; i++) {
		unsigned row = ry + 1 + (i - pos);
		if (DialogHistoryIsPic[i]) {
			unsigned srcY = DialogHistoryPicSrcY[i];
			unsigned ws = DialogHistoryPicWs[i];
			unsigned rem = DialogHistoryPicH > srcY
				? DialogHistoryPicH - srcY : 0;
			unsigned hs = rem < 16 ? rem : 16;
			if (hs > 0)
				Copy(4, 0, srcY, ws, hs,
				     8 * xOff, 16 * row);
		} else {
			PrintAt(xOff, row, DialogHistory[i]);
		}
	}
}

/* Liest der Spieler gerade ein Gespraech in der neuen Ansicht -- das
   Fenster gehoert dem laufenden Gespraech und fliesst? */
static int GespraechAnsicht(void)
{
	LayoutTyp l;
	if (!NeueGrafik || !GespraechImFenster()) return 0;
	LayoutJetzt(&l);
	return l.fensterFliess;
}

/* Warten im Gespraech (Lew Palm, 2026-10-22): wie eine Webseite. Das Rad
   und ein Finger scrollen in Zeilen -- eine Rastung der Maus drei --, 8
   und 2 eine Zeile, 9 und 3 eine Seite; Scrollen schliesst nie etwas.
   Return, Leertaste, ein Tippen gehen weiter, aber erst, wenn das Ende zu
   sehen ist: vorher blaettern sie eine Seite. Gezeigt wird ab dem ersten
   ungelesenen Absatz; passt alles Ungelesene, steht es unten. Eine volle
   Seite (DV_MODE_SEITE) wartet nur, wenn es nicht mehr passt. */
/* Ein wartendes Gespraech nimmt den Finger Pixel fuer Pixel. */
static const WischZiel GespraechWisch = {
	LayoutGespraechSchieben, LayoutGespraechOben, LayoutGespraechZeile
};

static int GespraechWarten(int mode)
{
	unsigned mx, my;
	BITSET mb;
	char ch;
	LayoutTyp l;
	LayoutGespraechZeigen(GespraechGelesen);
	LayoutJetzt(&l);
	if (mode == DV_MODE_SEITE && LayoutGespraechAmEnde()) return DV_NICHT_GEWARTET;
	WischenAnbieten(&GespraechWisch);
	for (;;) {
		int kreuz;
		RadWecktWarten = 1;
		ZurueckAnbieten(1);
		/* Am Ende eines Gespraechs "Fertig", sonst "Weiter" (Lew Palm,
		   2026-10-24: am Handy sah man nur das Kreuz und brach ab). */
		WeiterAnbieten(mode == DV_MODE_ALL ? 2 : 1);
		WaitInput(&mx, &my, &mb, &ch, -1);
		kreuz = ZurueckKreuzSichtbar();
		ZurueckAnbieten(0);
		WeiterAnbieten(0);
		RadWecktWarten = 0;
		if (mb && kreuz && mode == DV_MODE_ALL) continue;
		if (!mb && ch == ZurueckTaste) {
			if (mode != DV_MODE_ALL) DialogAbbruch = 1;
			ScrollUpRequested = ScrollDownRequested = 0;
			GespraechGelesen = DialogHistoryCount;
			WischenAnbieten(NULL);
			return 0;
		}
		if (ScrollUpRequested || ScrollDownRequested) {
			int n = ScrollDownRequested - ScrollUpRequested;
			ScrollUpRequested = ScrollDownRequested = 0;
			LayoutGespraechScrollen((float)n * (MausZeigt ? 3.0f : 1.0f));
			continue;
		}
		if (!mb && (ch == '8' || ch == '2')) {
			LayoutGespraechScrollen(ch == '2' ? 1.0f : -1.0f);
			continue;
		}
		if (!mb && (ch == '9' || ch == '3')) {
			float seite = LayoutGespraechSeite() - 1.0f;
			LayoutGespraechScrollen(ch == '3' ? (seite < 1.0f ? 1.0f : seite)
			                                  : -(seite < 1.0f ? 1.0f : seite));
			continue;
		}
		LayoutJetzt(&l);
		if (!LayoutGespraechAmEnde()) {
			float seite = LayoutGespraechSeite() - 1.0f;
			LayoutGespraechScrollen(seite < 1.0f ? 1.0f : seite);
			continue;
		}
		GespraechGelesen = DialogHistoryCount;
		WischenAnbieten(NULL);
		return 0;
	}
}

int DialogViewport(unsigned rx, unsigned ry, unsigned rx2,
                   unsigned xOff, unsigned zeilen,
                   unsigned start_pos, int mode)
{
	unsigned mx, my;
	BITSET mb;
	char ch;
	unsigned max_pos = DialogHistoryCount > zeilen
		? DialogHistoryCount - zeilen : 0;
	unsigned pos = start_pos > max_pos ? max_pos : start_pos;

	DialogViewportCallCount++;
	ScrollUpRequested = 0;
	ScrollDownRequested = 0;
	ResetMouseButtons = 1;

	if (GespraechAnsicht()) return GespraechWarten(mode);
	if (mode == DV_MODE_SEITE) mode = DV_MODE_WAIT;

	/* In WAIT mode at the current position, skip the initial render —
	 * the screen already shows the correct content (including any
	 * pictures that DialogHistory can't reproduce). */
	if (mode == DV_MODE_ALL || pos < max_pos)
		DialogViewportRender(rx, ry, rx2, xOff, zeilen, pos);

	for (;;) {
		int kreuz;
		RadWecktWarten = 1;
		ZurueckAnbieten(1);
		WaitInput(&mx, &my, &mb, &ch, -1);
		kreuz = ZurueckKreuzSichtbar();
		ZurueckAnbieten(0);
		RadWecktWarten = 0;

		/* Am Handy schliesst nur das Kreuz (Lew Palm, 2026-10-17): ein
		   Tippen irgendwohin schloss den Dialog aus Versehen. Mitten im
		   Dialog (eine Seite ist voll) heisst ein Tippen weiter, und das
		   bleibt; ohne Kreuz -- zu klein, oder eine Maus -- schliesst
		   auch am Ende der Klick. */
		if (mb && kreuz && mode == DV_MODE_ALL) continue;

		/* Zurueck schliesst, statt zu blaettern (ZurueckTaste); mitten
		   im Dialog bricht es das Gespraech ab. */
		if (!mb && ch == ZurueckTaste) {
			if (mode == DV_MODE_WAIT) DialogAbbruch = 1;
			ScrollUpRequested = ScrollDownRequested = 0;
			if (mode != DV_MODE_ALL && pos < max_pos)
				DialogViewportRender(rx, ry, rx2, xOff, zeilen, max_pos);
			return 0;
		}

		/* Scrollen scrollt und schliesst nie (Lew Palm, 2026-10-17:
		   am Handy wischt man durch den Text). Ueber das Ende hinaus
		   zeigt es im Wartemodus die naechste Zeile des Dialogs --
		   weiterlesen, nicht schliessen; das tut nur Return oder ein
		   Klick. Die Schritte kommen gezaehlt (ein Finger schickt
		   viele). */
		if (ScrollUpRequested || ScrollDownRequested) {
			int n = ScrollDownRequested - ScrollUpRequested;
			unsigned alt = pos;
			ScrollUpRequested = ScrollDownRequested = 0;
			if (n < 0) {
				pos = pos > (unsigned)(-n) ? pos - (unsigned)(-n) : 0;
			} else if (n > 0) {
				int weiter = pos + (unsigned)n > max_pos;
				pos = weiter ? max_pos : pos + (unsigned)n;
				if (weiter && mode == DV_MODE_WAIT) {
					if (pos != alt)
						DialogViewportRender(rx, ry, rx2, xOff, zeilen, pos);
					return 1;
				}
			}
			if (pos != alt)
				DialogViewportRender(rx, ry, rx2, xOff, zeilen, pos);
			continue;
		}

		/* Non-wheel input (RETURN, click, key) */
		if (mode == DV_MODE_ALL) {
			if (pos >= max_pos)
				return 0;
			pos += zeilen;
			if (pos > max_pos) pos = max_pos;
			DialogViewportRender(rx, ry, rx2, xOff, zeilen, pos);
		} else {
			/* DV_MODE_WAIT: restore current view if scrolled back */
			if (pos < max_pos)
				DialogViewportRender(rx, ry, rx2, xOff, zeilen, max_pos);
			return 0;
		}
	}
}

void InitOutput(void)
{ /* Initialisierung */
	TextFensterAusgabe = FALSE;
	*TextFenster[TextZeilen] = *"";
	TextMode = 0;
	AnzahlTexte = 0;
	GotoXY(0, 0);
	CharOut = BWOut;
	StringOut = BWStringOut;
	PrintChar = BWOut;
	Cut = "' :.,\\/";
	MaxX = 80;
}

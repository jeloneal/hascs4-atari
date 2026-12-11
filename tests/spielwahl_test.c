/* Prüfung von plattform/spielwahl.c: zufällige Kataloge und Tastenfolgen. Der Test bringt die Eingabe selbst mit (statt eingabe_skript.c)
   und sieht bei jedem Warten in die Leinwand des Fensters: Steht das markierte Spiel in der markierten Zeile? */
#include <arpa/inet.h>
#define TEIL_EIGEN
#include "teil_test.h"
#include "GameScanner.h"
#include "Spielwahl.h"
#include "Output.h"

/* ---- Ersatz für plattform/eingabe_skript.c */
char WaitInputNachgereicht; unsigned WaitInputCodepoint; int TastePfeil, TasteUmschalt, TasteZiffernblock, ResetMouseButtons;
static unsigned long Uhr = 1000;
unsigned long long SDL_GetTicks(void) { return Uhr++; }
unsigned long GetTime() { return 1; }
void SkriptOeffnen(const char *d) { (void)d; }
static void Warte(unsigned *x, unsigned *y, BITSET *b, char *ch);
#ifdef __MINT__
static long Zeitpunkt, Summe, Start, Zuletzt; static int Mess, Wartete;
#endif
void WaitInput(unsigned *x, unsigned *y, BITSET *b, char *ch, int w) { WaitInputCodepoint = 0; *x = *y = 0; *b = 0; *ch = 0; if (w >= 0) { Uhr += w; return; } Warte(x, y, b, ch); }
void WaitInputMitKlick(unsigned *x, unsigned *y, BITSET *b, char *ch, int w) { WaitInput(x, y, b, ch, w); }
void WaitKey(void) { unsigned x, y; BITSET b; char ch; WaitInput(&x, &y, &b, &ch, -1); }
void WaitTime(unsigned t) { Uhr += t; }
void EingabeBis(EingabeTyp *e, unsigned long long bis) { unsigned x, y; BITSET b; char ch; memset(e, 0, sizeof *e); if (bis) { e->Art = EingabeEnde; return; } Warte(&x, &y, &b, &ch); e->Art = EingabeTaste; e->Taste = (unsigned char)ch; }
void Eingabe(EingabeTyp *e) { EingabeBis(e, 0); }
int MausWeltKlick(unsigned *vx, unsigned *vy) { (void)vx; (void)vy; return 0; }
int MausImFenster(int bewegung) { (void)bewegung; return -1; }
int MausAnzeigeTeil(int bewegung) { (void)bewegung; return -1; }

/* ---- Katalog und erwartetes Verhalten */
static GameCatalog Kat;
static const char *const KopfText[4] = { "", "Die gro\xc3\x9f" "en Abenteuer", "Weitere Abenteuer", "Fundst\xc3\xbc" "cke" };
static const char *const Silbe[] = { "ka", "Ra", "dor", "Tem", "pel", "des", " ", " ", "Grab", "von", "Ma", "nu", "le", "os", "Fl\xc3\xbc" "ch", "\xc3\x84" "gis", "ber", "-", "II", "3", "Sch\xc3\xb6" "n", "Zw", "Lo", "ri" };
static const char *const Sprache[] = { "Deutsch", "English", "Fran\xc3\xa7" "ais", "Nederlands" };
static int Reihe[MAX_GAMES + 4], Zahl, Spiele, SpielZeile[MAX_GAMES];      /* Reihe: Katalogindex oder -1 für eine Überschrift; SpielZeile: Zeile des k-ten Spiels */
static int Grp(const GameEntry *e) { return e->gruppe < 1 || e->gruppe > 3 ? 2 : e->gruppe; }
static int Rg(const GameEntry *e) { return e->rang > 0 ? e->rang : 0xFFFF; }
static void Ordnen(void)
{
	int g, i, k, a;
	Zahl = Spiele = 0;
	for (g = 1; g <= 3; g++) {
		a = Zahl + 1;
		for (i = 0; i < Kat.count; i++) {
			const GameEntry *e = &Kat.games[i];
			if (e->unter[0] || Grp(e) != g) continue;
			if (Zahl + 1 == a) Reihe[Zahl++] = -1;
			for (k = Zahl++; k > a && (Rg(e) < Rg(&Kat.games[Reihe[k - 1]]) || (Rg(e) == Rg(&Kat.games[Reihe[k - 1]]) && strcmp(e->title, Kat.games[Reihe[k - 1]].title) < 0)); k--) Reihe[k] = Reihe[k - 1];
			Reihe[k] = i;
		}
	}
	for (i = 0; i < Zahl; i++) if (Reihe[i] >= 0) SpielZeile[Spiele++] = i;
}
static void Katalog(void)
{
	int i, k, n = Z(9) ? 1 + Z(MAX_GAMES) : Z(3);
	memset(&Kat, 0, sizeof Kat); Kat.count = n;
	for (i = 0; i < n; i++) {
		GameEntry *e = &Kat.games[i]; int doppelt;
		do {
			unsigned s = 1 + Z(Z(4) ? 5 : 16); e->title[0] = 0;
			while (s-- && strlen(e->title) < 70) strcat(e->title, Silbe[Z(sizeof Silbe / sizeof *Silbe)]);
			if (e->title[0] == ' ') e->title[0] = 'X';
			for (doppelt = 0, k = 0; k < i; k++) doppelt |= !strcmp(Kat.games[k].title, e->title);
		} while (doppelt);
		snprintf(e->dir_name, sizeof e->dir_name, "SPIEL%d", i);
		e->gruppe = Z(6); e->rang = Z(3) ? (int)Z(6) : 0; e->einstieg = Z(8) == 0; if (Z(7) == 0 && i) snprintf(e->unter, sizeof e->unter, "SPIEL0");
		e->num_languages = Z(3) ? Z(2) : 2 + Z(3);
		{ int s0 = (int)Z(4); for (k = 0; k < e->num_languages; k++) { int s = (s0 + k) % 4; snprintf(e->languages[k].display_name, sizeof e->languages[k].display_name, "%s", Sprache[s]); snprintf(e->languages[k].lang_code, sizeof e->languages[k].lang_code, "s%d", s); } }
	}
	Ordnen();
}

static char Tasten[64]; static int TastenZahl, Gelesen, Fehler, Stufe, Mark, MarkSprache, Ende, ErgSpiel, ErgSprache; static char ZeilenText[3000];
/* Was nach den Tasten bis jetzt zu sehen sein muss: Stufe 0 die Liste mit dem Spiel Mark (0 bis Spiele-1), Stufe 1 die Sprachen, Ende 1: zurückgegeben */
static void Taste(char ch)
{
	if (Stufe == 0) {
		int s = Mark, k;
		if (ch == 27) { Ende = 1; ErgSpiel = -1; ErgSprache = 0; return; }
		if (ch == '2') s++; else if (ch == '8') s--; else if (ch == '3') s += 10; else if (ch == '9') s -= 10; else if (ch == '1') s = Spiele - 1; else if (ch == '7') s = 0;
		else if (ch == 13 || ch == '5') { const GameEntry *e = &Kat.games[Reihe[SpielZeile[Mark]]]; if (e->num_languages <= 1) { Ende = 1; ErgSpiel = Reihe[SpielZeile[Mark]]; ErgSprache = 0; } else { Stufe = 1; MarkSprache = 0; } return; }
		else if ((ch | 32) >= 'a' && (ch | 32) <= 'z')
			for (k = 1; k <= Spiele; k++) { int t = (Mark + k) % Spiele; if ((Kat.games[Reihe[SpielZeile[t]]].title[0] | 32) == (ch | 32)) { s = t; break; } }
		Mark = s < 0 ? 0 : s > Spiele - 1 ? Spiele - 1 : s;
	} else {
		const GameEntry *e = &Kat.games[Reihe[SpielZeile[Mark]]];
		if (ch == 27) Stufe = 0;
		else if (ch == 13 || ch == '5') { Ende = 1; ErgSpiel = Reihe[SpielZeile[Mark]]; ErgSprache = MarkSprache; }
		else if (ch == '2' && MarkSprache < e->num_languages - 1) MarkSprache++;
		else if (ch == '8' && MarkSprache > 0) MarkSprache--;
	}
}

/* Steht in Zelle zx1..zx2, Zeile zy der Leinwand der Text t (die ersten n Zeichen) zusammenhängend? */
static int TextDa(const LeinwandTyp *l, unsigned zx1, unsigned zx2, unsigned zy, const char *t, unsigned n)
{
	unsigned cp[80], k = 0, zh = LeinwandZellenY(l), zx, j;
	while (*t && k < n) { size_t g; cp[k++] = Utf8Codepoint(t, &g); t += g; }
	if (zy >= zh) return 0;
	for (zx = zx1; zx + k <= zx2 + 1; zx++) {
		for (j = 0; j < k; j++) { unsigned c = l->text[(zx + j) * zh + zy]; if ((c ? c : ' ') != cp[j]) break; }
		if (j == k) return 1;
	}
	return 0;
}
static void Zeile(const LeinwandTyp *l, unsigned zy, char *p)
{
	unsigned zx, zh = LeinwandZellenY(l);
	for (zx = 0; zx < LeinwandZellenX(l) && zy < zh; zx++) { unsigned c = l->text[zx * zh + zy]; if (!c) c = ' '; if (c < 128) *p++ = (char)c; else p += Utf8Aus(c, p, 8); }
	*p = 0;
}
static void Melden(const char *was)
{
	const LeinwandTyp *l = FensterLeinwand(); int i, k; char *p = ZeilenText;
	Fehler = 1;
	printf("DIFF %s\n  Tasten bisher:", was);
	for (i = 0; i < Gelesen; i++) { char c = Tasten[i]; if (c == 13) printf(" Return"); else if (c == 27) printf(" Esc"); else printf(" %c", c); }
	printf("\n  Katalog (%d Spiele), in der Reihenfolge der Liste:\n", Kat.count);
	for (i = 0; i < Zahl; i++) {
		if (Reihe[i] < 0) { int g = Grp(&Kat.games[Reihe[i + 1]]); printf("    [%s]\n", KopfText[g]); continue; }
		{ const GameEntry *e = &Kat.games[Reihe[i]]; printf("    %2d '%s' gruppe=%d rang=%d%s", Reihe[i], e->title, e->gruppe, e->rang, e->einstieg ? " einstieg" : ""); for (k = 0; k < e->num_languages; k++) printf(" %s", e->languages[k].display_name); printf("%s\n", Stufe == 0 && SpielZeile[Mark] == i ? "   <- muss markiert sein" : ""); }
	}
	for (i = 0; i < Kat.count; i++) if (Kat.games[i].unter[0]) printf("    %2d '%s' unter=SPIEL0 (darf nicht in der Liste stehen)\n", i, Kat.games[i].title);
	if (Stufe == 1) printf("  Sprachwahl, markiert sein muss: %s\n", Kat.games[Reihe[SpielZeile[Mark]]].languages[MarkSprache].display_name);
	if (l) {
		printf("  Fenster (%u,%u) %ux%u Kacheln, marke=%d Kacheln %u bis %u in Zeile %u; Text der Leinwand:\n", l->ox, l->oy, l->b, l->h, l->marke, l->markeX1, l->markeX2, l->markeY);
		for (i = 0; i < (int)LeinwandZellenY(l); i++) { Zeile(l, (unsigned)i, p); printf("   %2d|%s|%s\n", i, p, l->marke && (unsigned)i == l->markeY ? " <- markiert" : ""); }
	}
}
static void Warte(unsigned *x, unsigned *y, BITSET *b, char *ch)
{
	const LeinwandTyp *l = FensterLeinwand();
	(void)x; (void)y; (void)b;
#ifdef __MINT__
	if (Mess) { long jetzt = Supexec(Hz); if (!Wartete++) Zeitpunkt = jetzt - Start; else if (Wartete <= 61) Summe += jetzt - Zuletzt; }
#endif
	if (Fehler) { *ch = 27; return; }
	if (Ende && !Spiele) { Melden("Kein Spiel steht in der Liste: SpielwahlZeigen muss sofort -1 liefern, ohne zu warten."); *ch = 27; return; }
	if (Ende) { Melden(ErgSpiel < 0 ? "Nach dieser Taste muss SpielwahlZeigen -1 liefern (Esc)." : "Nach dieser Taste muss SpielwahlZeigen das Spiel liefern, es wartet aber auf eine weitere Taste."); *ch = 27; return; }
	if (!l) { Melden("Beim Warten auf eine Taste ist kein Fenster offen (ReserveScreen)."); *ch = 27; return; }
	if (!l->marke) { Melden("Beim Warten ist keine Zeile markiert (FensterMarkieren)."); *ch = 27; return; }
	{
		unsigned zx1 = l->markeX1 * ZeichenJeKachelX, zx2 = (l->markeX2 + 1) * ZeichenJeKachelX - 1, zy = l->markeY * ZeichenJeKachelY;
		if (Stufe == 0) {
			int z = SpielZeile[Mark]; const GameEntry *e = &Kat.games[Reihe[z]];
			if (!TextDa(l, zx1, zx2, zy, e->title, 40)) { Melden("Die markierte Zeile zeigt nicht das markierte Spiel (die ersten 40 Zeichen seines Titels)."); *ch = 27; return; }
			if (Reihe[z - 1] < 0 && (zy == 0 || !TextDa(l, 0, LeinwandZellenX(l) - 1, zy - 1, KopfText[Grp(e)], 40))) { Melden("Das markierte Spiel ist das erste seiner Gruppe: direkt darueber muss die Ueberschrift der Gruppe stehen."); *ch = 27; return; }
		} else if (!TextDa(l, zx1, zx2, zy, Kat.games[Reihe[SpielZeile[Mark]]].languages[MarkSprache].display_name, 40)) { Melden("Sprachwahl: die markierte Zeile zeigt nicht die markierte Sprache."); *ch = 27; return; }
	}
	*ch = Gelesen < TastenZahl ? Tasten[Gelesen] : 27; if (Gelesen < (int)sizeof Tasten) Tasten[Gelesen] = *ch; Gelesen++;
	if (Gelesen > 63) { Melden("Zu viele Tasten: kehrt SpielwahlZeigen nach Esc nicht zurueck?"); *ch = 27; return; }
	Taste(*ch);
#ifdef __MINT__
	if (Mess) Zuletzt = Supexec(Hz);
#endif
}

static int Test(int faelle)
{
	static const char Vorrat[] = "22222888883391713555\033\033xqeEkKrRfFtTsS ";
	int nr, i, erg, sprache;
	InitOutput();                     /* Print und PrintAt brauchen sie, wie im Spiel */
	for (nr = 0; nr < faelle && !Fehler; nr++) {
		Katalog(); Gelesen = 0; Ende = Stufe = 0; Mark = 0;
		for (i = 0; i < Spiele; i++) if (Kat.games[Reihe[SpielZeile[i]]].einstieg) { Mark = i; break; }
		TastenZahl = (int)Z(30); for (i = 0; i < TastenZahl; i++) Tasten[i] = Z(5) ? Vorrat[Z(sizeof Vorrat - 1)] : 13;
		if (!Spiele) { Ende = 1; ErgSpiel = -1; ErgSprache = 0; }
		sprache = -7; erg = SpielwahlZeigen(&Kat, &sprache);
		if (Fehler) break;
		if (!Ende) { Melden("SpielwahlZeigen kehrt zurueck, obwohl noch keine Taste die Wahl beendet hat."); break; }
		if (erg != ErgSpiel || (erg >= 0 && sprache != ErgSprache)) { char m[200]; snprintf(m, sizeof m, "SpielwahlZeigen liefert %d (Sprache %d), richtig ist %d (Sprache %d).", erg, sprache, ErgSpiel, ErgSprache); Melden(m); break; }
		if (FensterLeinwand()) { Melden("Nach der Wahl ist das Fenster noch offen (ClearScreenNoGame)."); break; }
	}
	printf("Zufallsfaelle: %d geprueft, %d verschieden\n", nr, Fehler);
	return Fehler;
}
#ifdef __MINT__
/* Zwölf Spiele, eins mit zwei Sprachen. start: bis zum ersten Warten. taste: je Taste 2 oder 8 bis zum nächsten Warten. */
static void Zeiten(FILE *f)
{
	static char t[64]; int i, erg, sprache; long start;
	Fehler = 0; S = 99; do Katalog(); while (Kat.count != MAX_GAMES || Spiele < MAX_GAMES - 3);
	for (i = 0; i < 60; i++) t[i] = i % 30 < 15 ? '2' : '8';
	t[60] = 27; memcpy(Tasten, t, 61); TastenZahl = 61; Gelesen = 0; Ende = Stufe = 0; Mark = 0;
	for (i = 0; i < Spiele; i++) if (Kat.games[Reihe[SpielZeile[i]]].einstieg) { Mark = i; break; }
	Mess = 1; Wartete = 0; Start = Supexec(Hz); Zeitpunkt = 0; Summe = 0; erg = SpielwahlZeigen(&Kat, &sprache); Mess = 0; (void)erg; (void)start;
	if (Fehler) { fprintf(f, "Fehler beim Messen\n"); return; }
	fprintf(f, "ZEIT start: %ld us\nZEIT taste: %ld us\n", Zeitpunkt * 5000, Summe * 5000 / 60);
}
#endif

/* Prüfung von plattform/werte.c */
#define TEIL_NAME "Werte"
#define TEIL_ZEICHNEN WerteZeichnen
#define TEIL_VERGESSEN WerteVergessen
#include "zellen_test.h"

static const char *const Zeichen[] = { "a", "e", "n", "r", "s", "T", "K", "i", "o", " ", "-", "7", "!", "\xc3\xa4", "\xc3\xb6", "\xc3\xbc", "\xc3\x9c", "\xc3\x9f", "\xc3\xa9", "#" };
static void Wort(char *z, unsigned max) { unsigned n = Z(max + 1); *z = 0; while (n--) strcat(z, Z(4) ? Zeichen[Z(10)] : Zeichen[Z(19)]); }
static void Paar(unsigned sp, unsigned zy, int nr, unsigned lb, unsigned ws, unsigned long wert, unsigned wb)
{
	char a[20], t[256], k[256]; sprintf(a, "#%d#", nr); TextNachschlagen(a, t, sizeof t); LabelKuerzen(t, lb, k, sizeof k); SollText(50 + sp, zy, k, 78);
	sprintf(k, "%*lu", (int)wb, wert); SollText(50 + ws, zy, k, 78);
}
static void TeilSoll(void)
{
	unsigned x, y, i; const unsigned wert[6] = { Spieler.St, Spieler.Ge, Spieler.Ko, Spieler.In, Spieler.Zt, Spieler.Ch }; GegenstandTyp *g[4]; static const int sym[4] = { 43, 44, 41, 42 }; char t[256];
	for (x = 50; x < 78; x++) for (y = 1; y <= 11; y++) SollZeichen(x, y, ' ');
	if (AnzeigeTitel) return;
	for (i = 0; i < 6; i++) if (i < 5 || Rules.HasCharisma) Paar(i % 2 ? 14 : 0, 1 + i / 2, 10 + (int)i, 10, i % 2 ? 25 : 11, wert[i], 2);
	for (x = 25; x < 39; x++) { SollKachel(x, 4, SystemSprite[45], "SystemSprite[45]"); SollKachel(x, 7, SystemSprite[45], "SystemSprite[45]"); }
	Paar(0, 5, 400, 2, 3, Spieler.EP, 6); Paar(9, 5, 401, 5, 14, Spieler.Grad, 2); Paar(17, 5, 404, 7, 25, Spieler.Nahrung, 3);
	Paar(0, 6, 402, 2, 3, Spieler.TP, 4); Paar(7, 6, 403, 4, 11, Spieler.TPMax, 3); Paar(15, 6, 405, 7, 23, Spieler.Gold, 5);
	g[0] = &Spieler.rechteHand; g[1] = &Spieler.linkeHand; g[2] = &Spieler.Ruestung; g[3] = &Spieler.Ring;
	for (i = 0; i < 4; i++) { char w[24]; sprintf(w, "SystemSprite[%d]", sym[i]); SollKachel(25, 8 + i, SystemSprite[sym[i]], w); if (!g[i]->KennNummer) continue; SollKachel(27, 8 + i, *GetItemSprite(g[i]), "GetItemSprite()"); GegenstandText(g[i], t, sizeof t); SollText(57, 8 + i, t, 78); }
}
static void Ding(GegenstandTyp *g) { memset(g, 0, sizeof *g); g->KennNummer = Z(13); if (Z(12)) Wort(g->Name, Z(5) ? 12 : 20); g->Flags = Z(8); g->Sprite = Z(20) ? Z(160) : Z(400); g->SpriteBank = Z(3) == 0; g->Par1 = Z(300); g->Par2 = Z(9); g->Par3 = Z(3) ? Z(120) : 0; }
static void TeilAendern(int nr, int alles)
{
	unsigned k; int alle = nr % 50 == 0;
	if (alles) {                                          /* Texte und Regeln wechseln nur zusammen mit alles */
		static const int tn[] = { 10, 11, 12, 13, 14, 15, 400, 401, 402, 403, 404, 405, 420, 421, 422, 423, 424, 425 }; char t[200];
		for (k = 0; k < sizeof tn / sizeof *tn; k++) { Wort(t, tn[k] >= 424 ? 1 : tn[k] >= 420 ? 18 : 15); if (Z(3) == 0) strcat(t, "   "); TextSetzen(tn[k], t); }
		Rules.HasCharisma = (int)Z(2); Rules.RingZehrtProzent = Z(2) ? 10 : 1;
	}
	for (k = alle ? 40 : Z(4); k; k--) switch (Z(14)) {
		case 0: Spieler.St = Z(40); break; case 1: Spieler.Ge = Z(120); break; case 2: Spieler.Ko = Z(40); break; case 3: Spieler.In = Z(40); break; case 4: Spieler.Zt = Z(40); break; case 5: Spieler.Ch = Z(40); break;
		case 6: Spieler.EP = Z(2) ? Z(3000) : 1000UL * Z(9000); break; case 7: Spieler.Grad = Z(120); break; case 8: Spieler.Nahrung = Z(300); break; case 9: Spieler.TP = Z(1100); break; case 10: Spieler.TPMax = Z(1100); break; case 11: Spieler.Gold = Z(2) ? Z(900) : Z(120000); break;
		default: Ding(Z(2) ? (Z(2) ? &Spieler.rechteHand : &Spieler.linkeHand) : (Z(2) ? &Spieler.Ruestung : &Spieler.Ring));
	}
	if (Z(4) == 0) Spieler.rechteHand.Par3 = Z(30);       /* eine Anwendung weniger: nur die Zahl hinter dem Namen ändert sich */
	if (Z(30) == 0) AnzeigeTitel = !AnzeigeTitel;
}
static void TeilText(char *p)
{
	char a[256], b[256]; GegenstandText(&Spieler.rechteHand, a, sizeof a); GegenstandText(&Spieler.linkeHand, b, sizeof b);
	sprintf(p, "  St %u Ge %u Ko %u In %u Zt %u Ch %u (HasCharisma=%d) EP %lu Grad %u Nahrung %u TP %u TPMax %u Gold %u AnzeigeTitel=%d\n  rechteHand '%s' (KennNummer %u), linkeHand '%s' (KennNummer %u), Ruestung KennNummer %u, Ring KennNummer %u", Spieler.St, Spieler.Ge, Spieler.Ko, Spieler.In, Spieler.Zt, Spieler.Ch, Rules.HasCharisma,
		(unsigned long)Spieler.EP, Spieler.Grad, Spieler.Nahrung, Spieler.TP, Spieler.TPMax, Spieler.Gold, AnzeigeTitel, a, Spieler.rechteHand.KennNummer, b, Spieler.linkeHand.KennNummer, Spieler.Ruestung.KennNummer, Spieler.Ring.KennNummer);
}
#ifdef __MINT__
static void Zeiten(FILE *f)
{
	int i; static const char *const lt[12] = { "St\xc3\xa4rke", "Geschick", "Konstitution", "Intelligenz", "Zaubertalent", "Charisma", "EP", " Grad", "TP", " von", "Nahrung", "Gold" };
	for (i = 0; i < 12; i++) TextSetzen(i < 6 ? 10 + i : 394 + i, lt[i]);
	AnzeigeTitel = 0; Rules.HasCharisma = 1; Spieler.St = 12; Spieler.Ge = 9; Spieler.Ko = 11; Spieler.In = 8; Spieler.Zt = 7; Spieler.Ch = 10; Spieler.EP = 1234; Spieler.Grad = 3; Spieler.Nahrung = 88; Spieler.TP = 20; Spieler.TPMax = 31; Spieler.Gold = 450;
	for (i = 0; i < 4; i++) { GegenstandTyp *g = i == 0 ? &Spieler.rechteHand : i == 1 ? &Spieler.linkeHand : i == 2 ? &Spieler.Ruestung : &Spieler.Ring; memset(g, 0, sizeof *g); g->KennNummer = i == 3 ? GRing : i == 2 ? GRuestung : GWaffe; strcpy(g->Name, "Langschwert"); g->Flags = GErkannt; g->Sprite = 60; g->Par3 = 5; }
	WerteZeichnen(&T, 1, NULL);
	MESSEN(f, "alles", 40, WerteZeichnen(&T, 1, NULL))
	MESSEN(f, "nichts", 2000, WerteZeichnen(&T, 0, NULL))
	MESSEN(f, "tp", 100, (Spieler.TP = 20 + (i_ & 7), WerteZeichnen(&T, 0, NULL)))
}
#endif

/* Charakter module */
#include "compat.h"
#include <stdio.h>
#include <string.h>
#include "Charakter.h"

/* Erschaffung eines neuen Charakters */

#include "Graphics.h"
#include "System.h"
#include "Global.h"
#include "Output.h"
#include "Disk.h"
#include "GameScanner.h"
#include "Charset.h"
#include "Formular.h"


/* Create a V1 weapon item from V1Waffen[idx].
 * Sets Sprite = KennNummer for V1 icon display (FelderSprite[KennNummer]).
 * Sets GErkannt so weapon name and stats are visible. */
static void V1MakeWeapon(GegenstandTyp *g, unsigned idx)
{
	memset(g, 0, sizeof *g);
	g->KennNummer = GWaffe;
	g->Sprite = GWaffe;
	g->SpriteBank = SpriteBankFelder;
	g->Flags = GErkannt;
	if (idx < 100) {
		strncpy(g->Name, V1Waffen[idx].Name, sizeof g->Name - 1);
		g->WaffenSchaden = V1Waffen[idx].Schaden;
		g->WaffenBonus = V1Waffen[idx].Bonus;
		g->Spezial = V1Waffen[idx].Spezial;
	}
}

/* Create a V1 armor item from V1Ruestungen[idx].
 * Sets Sprite = KennNummer for V1 icon display (FelderSprite[KennNummer]).
 * Sets GErkannt so armor name and stats are visible. */
static void V1MakeArmor(GegenstandTyp *g, unsigned idx)
{
	memset(g, 0, sizeof *g);
	g->KennNummer = GRuestung;
	g->Sprite = GRuestung;
	g->SpriteBank = SpriteBankFelder;
	g->Flags = GErkannt;
	if (idx < 100) {
		strncpy(g->Name, V1Ruestungen[idx].Name, sizeof g->Name - 1);
		g->RuestSchutz = V1Ruestungen[idx].Schutz;
	}
}

/* The keyboard cursor in the attribute mask.
 *
 * Keyboard navigation here is this port's own addition -- the original mask
 * was mouse-only -- and it marked the current row by inverting the empty
 * tile left of the plus. An empty tile inverted is a solid black square,
 * and that is what a player sees: not a cursor, a hole in the dialog. It
 * was reported as a graphics bug, which is the right reading.
 *
 * Then a ">" in a text cell, which set in Garamond read as a stray
 * character (Rat der Weisen, 2026-10-13). It is the pointer the class mask
 * points with now, system image 7, and the empty paper when it moves on. */
void DrawChargenCursor(unsigned row, int on)
{
	SetSprite(MaskeCursorKachel, MaskeZeileWerte + row,
	          &SystemSprite[on ? 7 : 0]);
}

/* Die Beschriftung des Knopfes unten, mittig ueber ihm. Sie kommt aus
   der Texttabelle des Spiels und ist dort mit Leerzeichen fuer Kirchners
   Zeilen aufgefuellt (Pitfall 4): an ihrer Spalte gedruckt stand sie
   schief im Knopf, sobald die Schrift nicht mehr Zelle fuer Zelle lief
   (Rat der Weisen, 2026-10-13). */
static void KnopfBeschriften(const char *nummer)
{
	char t[128], *a = t;
	size_t n;
	unsigned von = MaskeInnenKachel * ZeichenJeKachelX;
	unsigned breite = (MaskeSymbolKachel2 - MaskeInnenKachel + 1)
	                * ZeichenJeKachelX;
	TextAufloesen(nummer, t, sizeof t);
	while (*a == ' ') a++;
	n = strlen(a);
	while (n > 0 && a[n - 1] == ' ') a[--n] = '\0';
	n = Utf8Length(a);
	if (n < breite) von += (unsigned)(breite - n) / 2;
	PrintAt(von, MaskeZeileWeiter, a);
}

/* Die Maske der Basiswerte.
 *
 * Herausgeloest aus CreateCharakter, damit ihr Layout ueberhaupt
 * pruefbar wird: entstand sie nur mitten in der Eingabeschleife, gab es
 * keinen Zeitpunkt, an dem man sie allein betrachten konnte -- und ein
 * Vergleich um CreateCharakter herum geht nicht, weil dazwischen
 * RestoreScreen() den ganzen Spielschirm neu malt.
 *
 * Der Startwert kommt jetzt aus B[] statt als " 4" im Text zu stehen.
 * Das ist dasselbe Bild, solange B[] mit 4 beginnt, und es ist die
 * Zahl, die auch jede spaetere Aenderung schreibt. */
void ChargenMaskeBasiswerte(const char *name, const unsigned *B,
                            unsigned anzB, unsigned VP)
{
	unsigned i;

	ReserveScreen(MaskeX1, MaskeY1, MaskeX2, MaskeY2);

	TextMode = 1;
	PrintAt(MaskeInnenKachel, MaskeZeileName, (char *)name);
	TextMode = 0;
	PrintAt(MaskeInnenText, MaskeZeilePunkte, "#200#"); PrintCard(VP, 6);
	PrintAt(MaskeInnenText, MaskeZeileWerte + 0, "#10#"); /* Basiswerte */
	PrintAt(MaskeInnenText, MaskeZeileWerte + 1, "#11#");
	PrintAt(MaskeInnenText, MaskeZeileWerte + 2, "#12#");
	PrintAt(MaskeInnenText, MaskeZeileWerte + 3, "#13#");
	PrintAt(MaskeInnenText, MaskeZeileWerte + 4, "#14#");
	if (Rules.HasCharisma)
		PrintAt(MaskeInnenText, MaskeZeileWerte + 5, "#15#");
	KnopfBeschriften("#201#");
	DOutlineBar(MaskeInnenKachel, MaskeZeileWeiter,
	            MaskeSymbolKachel2, MaskeZeileWeiter);

	for (i = 0; i < anzB; i++) {
		GotoXY(MaskeWertText, MaskeZeileWerte + i); PrintCard(B[i], 2);
		SetSprite(MaskeSymbolKachel,  MaskeZeileWerte + i, &SystemSprite[2]);
		SetSprite(MaskeSymbolKachel2, MaskeZeileWerte + i, &SystemSprite[3]);
	}
}

/* Die Maske fuer Klasse und Geschlecht, aus demselben Grund eigen.
   Die beiden Pfeile stehen auf dem Anfangszustand -- Klasse 0 und
   maennlich --, den CreateCharakter unmittelbar danach setzt. */
void ChargenMaskeKlasse(const char *name)
{
	ReserveScreen(MaskeX1, MaskeY1, MaskeX2, MaskeY2);

	TextMode = 1;
	PrintAt(MaskeInnenKachel, MaskeZeileName, (char *)name);
	TextMode = 0;
	PrintAt(MaskeInnenText, MaskeZeileFrage, "#210#");
	{
		unsigned k;
		static const char *klassen[5] = {"#0#","#1#","#2#","#3#","#4#"};
		/* Die Symbole stehen in einer Spalte vor ihrem Namen. In der
		   Vorlage standen sie abwechselnd in zwei Spalten weit rechts,
		   und neben einem gesetzten Namen las sich das Zickzack als
		   Fehler (Lew Palm, Rat der Weisen, 2026-10-13). */
		for (k = 0; k < 5; k++) {
			PrintAt(MaskeLabelText, MaskeZeileKlasse + k,
			        (char *)klassen[k]);
			SetSprite(MaskeKlassenKachel, MaskeZeileKlasse + k,
			          &SystemSprite[10 + k]);
		}
	}
	PrintAt(MaskeLabelText, MaskeZeileGenus, "#212#");
	PrintAt(MaskeGenusText, MaskeZeileGenus, "#213#");
	KnopfBeschriften("#211#");
	DOutlineBar(MaskeInnenKachel, MaskeZeileWeiter,
	            MaskeSymbolKachel2, MaskeZeileWeiter);

	SetSprite(MaskeInnenKachel, MaskeZeileKlasse, &SystemSprite[7]);
	SetSprite(MaskeInnenKachel, MaskeZeileGenus,  &SystemSprite[7]);
}

/* Die Anzeige neben der Maske zeigt den Helden, der gerade entsteht
   (PLAN-UI L4, 2026-10-08): jeder verteilte Punkt steht sofort in
   Spieler. Am Ende werden die Werte ohnehin von hier uebernommen,
   ohne Wurf dazwischen -- das Ergebnis aendert sich nicht. */
/* Die Masken als Formular (Formular.h, Lew Palm 2026-10-17): unter der
   neuen Grafik werden sie danach gesetzt -- am Handy gross genug fuer
   einen Finger, auf 4K nicht riesig. Jedes Element traegt die Kachel,
   die ein Klick auf es in der alten Maske getroffen haette; die Schleifen
   unten bleiben, wie sie waren. Die alte Maske wird weiter gezeichnet:
   Kirchners Grafik (F1) zeigt sie. */
static FormElement *FormNeu(FormularTyp *f, FormArt art, const char *text)
{
	FormElement *e = &f->e[f->n < FormMax ? f->n++ : FormMax - 1];
	char t[FormTextLaenge], *a = t;
	size_t n;
	memset(e, 0, sizeof *e);
	e->art = art;
	e->bild = -1;
	if (text) {
		TextAufloesen(text, t, sizeof t);
		while (*a == ' ') a++;
		n = strlen(a);
		while (n > 0 && a[n - 1] == ' ') a[--n] = '\0';
		snprintf(e->text, sizeof e->text, "%s", a);
	}
	return e;
}

static void FormZielSetzen(FormElement *e, int k, unsigned ax, unsigned ay)
{
	e->ziel[k].ax = ax;
	e->ziel[k].ay = ay;
	if (e->ziele < k + 1) e->ziele = k + 1;
}

static void FormAnfang(FormularTyp *f, const char *name)
{
	memset(f, 0, sizeof *f);
	f->x1 = MaskeX1; f->y1 = MaskeY1; f->x2 = MaskeX2; f->y2 = MaskeY2;
	snprintf(FormNeu(f, FormKopf, NULL)->text, FormTextLaenge, "%s", name);
}

void ChargenFormBasiswerte(const char *name, const unsigned *B, unsigned anzB,
                           unsigned VP, unsigned sel)
{
	static const char *wert[6] = { "#10#", "#11#", "#12#", "#13#", "#14#", "#15#" };
	FormularTyp f;
	FormElement *e;
	unsigned i;
	FormAnfang(&f, name);
	e = FormNeu(&f, FormInfo, "#200#");
	snprintf(e->text2, sizeof e->text2, "%u", VP);
	FormNeu(&f, FormAbstand, NULL);
	for (i = 0; i < anzB && i < 6; i++) {
		e = FormNeu(&f, FormWert, wert[i]);
		snprintf(e->text2, sizeof e->text2, "%u", B[i]);
		e->gewaehlt = i == sel;
		FormZielSetzen(e, 0, MaskeSymbolKachel2, MaskeZeileWerte + i);
		FormZielSetzen(e, 1, MaskeSymbolKachel, MaskeZeileWerte + i);
	}
	FormNeu(&f, FormAbstand, NULL);
	FormZielSetzen(FormNeu(&f, FormKnopf, "#201#"), 0, MaskeGenusKachel, MaskeZeileWeiter);
	FormularZeigen(&f);
	BildGeaendert();
}

void ChargenFormKlasse(const char *name, unsigned TY, int maennlich)
{
	static const char *klassen[5] = { "#0#", "#1#", "#2#", "#3#", "#4#" };
	FormularTyp f;
	FormElement *e;
	unsigned k;
	FormAnfang(&f, name);
	FormNeu(&f, FormFrage, "#210#");
	for (k = 0; k < 5; k++) {
		e = FormNeu(&f, FormWahl, klassen[k]);
		e->bild = 512 + 10 + (int)k;          /* Systembank */
		e->gewaehlt = k == TY;
		FormZielSetzen(e, 0, MaskeInnenKachel, MaskeZeileKlasse + k);
	}
	FormNeu(&f, FormAbstand, NULL);
	e = FormNeu(&f, FormPaar, "#212#");
	{
		char t[FormTextLaenge], *a = t;
		size_t n;
		TextAufloesen("#213#", t, sizeof t);
		while (*a == ' ') a++;
		n = strlen(a);
		while (n > 0 && a[n - 1] == ' ') a[--n] = '\0';
		snprintf(e->text2, sizeof e->text2, "%s", a);
	}
	e->gewaehlt = maennlich ? 0 : 1;
	FormZielSetzen(e, 0, MaskeInnenKachel, MaskeZeileGenus);
	FormZielSetzen(e, 1, MaskeGenusKachel, MaskeZeileGenus);
	FormNeu(&f, FormAbstand, NULL);
	FormZielSetzen(FormNeu(&f, FormKnopf, "#211#"), 0, MaskeGenusKachel, MaskeZeileWeiter);
	FormularZeigen(&f);
	BildGeaendert();
}

static void Uebernehmen(SpielerTyp *sp, const unsigned *B)
{
	sp->St = B[0]; sp->Ge = B[1]; sp->Ko = B[2];
	sp->In = B[3]; sp->Zt = B[4];
	sp->Ch = Rules.HasCharisma ? B[5] : 0;
}

static void Erhoehe(SpielerTyp *sp, unsigned *B, unsigned *VP, unsigned i)
{
	if (B[i] < 14 && *VP > 0) {
		B[i]++; (*VP)--; Uebernehmen(sp, B);
		GotoXY(MaskeWertText, MaskeZeileWerte + i); PrintCard(B[i], 2);
		PrintAt(MaskeInnenText, MaskeZeilePunkte, "#200#"); PrintCard(*VP, 6);
	}
}

static void Vermindere(SpielerTyp *sp, unsigned *B, unsigned *VP, unsigned i)
{
	if (B[i] > 4) {
		B[i]--; (*VP)++; Uebernehmen(sp, B);
		GotoXY(MaskeWertText, MaskeZeileWerte + i); PrintCard(B[i], 2);
		PrintAt(MaskeInnenText, MaskeZeilePunkte, "#200#"); PrintCard(*VP, 6);
	}
}

int CreateCharakter(SpielerTyp *ref_Spieler)
{
#define Spieler (*ref_Spieler)
	unsigned mx, my, i, VP, TY;
	BITSET mb;
	unsigned B[6]; /* Basiswerte */
	unsigned anzB;
	char ch;
	int genus;

	CharakterMaskeAktiv = 1;

	/* Wie viele Eigenschaften und wie viele Punkte, steht in Rules.
	   HASCS I hat fuenf und 25 (HASCSCHA.MOD:50), HASCS II und III
	   sechs und 30 (HASCSCHA.MOD:46, HASCSCHA.I:47). HASCS IV gab
	   jedem Spiel sechs -- und damit einem HASCS-I-Helden nicht nur
	   eine Eigenschaft zu viel, sondern fuenf Punkte, die das
	   Original nicht hergibt. */
	/* Ein genullter Regelsatz heisst: dieses Spiel wurde nie aktiviert.
	   Daraus eine Maske mit null Punkten zu bauen, waere eine Figur,
	   die niemand gewollt hat -- also lieber laut scheitern, wie
	   FmtInit es bei einem genullten Fmt tut. */
	if (Rules.StartPunkte == 0)
		Error("Charaktererschaffung ohne Regelsatz", 0);
	anzB = Rules.HasCharisma ? 6 : 5;
	for (i = 0; i < anzB; i++) { B[i] = 4; } VP = Rules.StartPunkte;
	Uebernehmen(ref_Spieler, B);

	ChargenMaskeBasiswerte(Spieler.Name, B, anzB, VP);

	{
	unsigned sel = 0; /* Tastaturcursor: 0..anzB-1, Zeilen y=9.. */
	DrawChargenCursor(sel, 1);

	do {
		ChargenFormBasiswerte(Spieler.Name, B, anzB, VP, sel);
		WaitInput(&mx ,&my , &mb , &ch, -1);
		mx = mx / 16; my = my / 16;
		/* Nur die Zeilen, die es gibt: ohne Charisma sind es fuenf. */
		/* Geklickt wird, wo gezeichnet wurde -- dieselben Namen wie
		   in ChargenMaskeBasiswerte. Bisher stand die Geometrie hier
		   ein zweites Mal, und zwei Kopien koennen auseinanderlaufen,
		   ohne dass etwas scheitert. */
		if (my >= MaskeZeileWerte && my < MaskeZeileWerte + anzB
		 && (1<<0) & mb) {
			if (mx == MaskeSymbolKachel2)
				Vermindere(ref_Spieler, B, &VP, my - MaskeZeileWerte);
			else if (mx == MaskeSymbolKachel)
				Erhoehe(ref_Spieler, B, &VP, my - MaskeZeileWerte);
		} else if (ch == '+' || ch == '=' || ch == '6') {   /* = ist + ohne Umschalt */
			Erhoehe(ref_Spieler, B, &VP, sel);
		} else if (ch == '-' || ch == '4') {
			Vermindere(ref_Spieler, B, &VP, sel);
		} else if (ch == '8') {
			DrawChargenCursor(sel, 0);
			sel = (sel == 0) ? anzB - 1 : sel - 1;
			DrawChargenCursor(sel, 1);
		} else if (ch == '2') {
			DrawChargenCursor(sel, 0);
			sel = (sel + 1 >= anzB) ? 0 : sel + 1;
			DrawChargenCursor(sel, 1);
		} else if (ch == '\015') {
			mx = MaskeGenusKachel; my = MaskeZeileWeiter; /* Weiter */
		}
	} while (my != MaskeZeileWeiter || mx < MaskeInnenKachel
	      || mx > MaskeSymbolKachel2); /* Weiter... */
	}

	RestoreScreen();
	ChargenMaskeKlasse(Spieler.Name);
	TY = 0;
	genus = TRUE;

	do {
		ChargenFormKlasse(Spieler.Name, TY, genus);
		WaitInput(&mx, &my, &mb, &ch, -1);
		mx = mx / 16; my = my / 16;
		if (mx >= MaskeInnenKachel && mx <= MaskeSymbolKachel2
		 && (1<<0) & mb)
			if (my >= MaskeZeileKlasse && my <= MaskeZeileKlasse + 4) {
				SetSprite(MaskeInnenKachel, MaskeZeileKlasse + TY, &SystemSprite[0]);
				TY = my - MaskeZeileKlasse;
				SetSprite(MaskeInnenKachel, MaskeZeileKlasse + TY, &SystemSprite[7]);
			}
		if (my == MaskeZeileGenus && (1<<0) & mb) {
			if (mx < MaskeGenusKachel) {
				SetSprite(MaskeGenusKachel, MaskeZeileGenus, &SystemSprite[0]);
				SetSprite(MaskeInnenKachel, MaskeZeileGenus, &SystemSprite[7]);
				genus = TRUE;
			} else {
				SetSprite(MaskeGenusKachel, MaskeZeileGenus, &SystemSprite[7]);
				SetSprite(MaskeInnenKachel, MaskeZeileGenus, &SystemSprite[0]);
				genus = FALSE;
			}
		}
		/* Keyboard: 1-5 select class */
		if (ch >= '1' && ch <= '5' && !TastePfeil) {
			SetSprite(MaskeInnenKachel, MaskeZeileKlasse + TY, &SystemSprite[0]);
			TY = ch - '1';
			SetSprite(MaskeInnenKachel, MaskeZeileKlasse + TY, &SystemSprite[7]);
		}
		/* Die Pfeile, wie bei den Punkten davor (Lew Palm, 2026-10-27):
		   hoch und runter die Klasse, rundherum; links und rechts das
		   Geschlecht, wie es auf der Maske steht. */
		if (TastePfeil && (ch == '8' || ch == '2')) {
			SetSprite(MaskeInnenKachel, MaskeZeileKlasse + TY, &SystemSprite[0]);
			TY = ch == '8' ? (TY + 4) % 5 : (TY + 1) % 5;
			SetSprite(MaskeInnenKachel, MaskeZeileKlasse + TY, &SystemSprite[7]);
		}
		if (TastePfeil && ch == '4') ch = 'm';
		if (TastePfeil && ch == '6') ch = 'f';
		/* Keyboard: m=male, f=female */
		if (ch == 'm') {
			SetSprite(MaskeGenusKachel, MaskeZeileGenus, &SystemSprite[0]);
			SetSprite(MaskeInnenKachel, MaskeZeileGenus, &SystemSprite[7]);
			genus = TRUE;
		} else if (ch == 'f') {
			SetSprite(MaskeGenusKachel, MaskeZeileGenus, &SystemSprite[7]);
			SetSprite(MaskeInnenKachel, MaskeZeileGenus, &SystemSprite[0]);
			genus = FALSE;
		}
		/* Keyboard: RETURN = confirm */
		if (ch == '\015') {
			mx = MaskeGenusKachel; my = MaskeZeileWeiter;
		}
	} while (my != MaskeZeileWeiter || mx < MaskeInnenKachel
	      || mx > MaskeSymbolKachel2); /* Weiter... */

	FormularWeg();
	RestoreScreen();

	for (i = 1; i <= MaxRuck; i++) { Spieler.Rucksack[i].KennNummer = 0; }
	/* Und der Schluesselbund: `Schluessel := 0` (HASCS_II.204/HASCSCHA.MOD:132,
	   HASCS_I.2_0/HASCSCHA.MOD:112). Er liegt neben dem Spielersatz und
	   wurde nur beim Spielwechsel geleert -- eine neue Figur oeffnete die
	   Tueren der vorigen. */
	SchluesselBundLeeren();

	Spieler.St = B[0]; Spieler.Ge = B[1]; Spieler.Ko = B[2];
	Spieler.In = B[3]; Spieler.Zt = B[4];
	/* Ohne Charisma bleibt es null -- was es in einem Spiel ohne
	   die Eigenschaft auch bedeutet. */
	Spieler.Ch = Rules.HasCharisma ? B[5] : 0;
	/* Wer nach den Boni wuerfelt, wuerfelt nur dann: HASCS I wirft TPMax
	   einmal, nach den Klassenboni (HASCS_I.2_0/HASCSCHA.MOD:88-110). Ein
	   Wurf davor verschob jeden Wurf danach. */
	if (!Rules.RerollTPMaxAfterBonus) {
		Spieler.TPMax = Zufall(6) + Spieler.Ko;
		Spieler.TP = Spieler.TPMax;
	}
	Spieler.Status = 0; Spieler.Permanent = STot|SAusruhen|SReitet|SMann;
	if (genus) Spieler.Status |= SMann;
	Spieler.Gold = 0;
	/* HASCS I: original HASCSCHA.MOD:111 sets Nahrung := 100 */
	Spieler.Nahrung = Rules.StartNahrung;
	Spieler.AnzGegenstaende = 0;
	Spieler.LevelNumber = 1;
	Spieler.Lernen = 0;
	Spieler.Typ = 1 << TY;
	Spieler.Sprite = 10+TY;
	Spieler.EP = 0; Spieler.EPnext = 100; Spieler.Moves = 0;
	memset(&Spieler.Ruestung, 0, sizeof Spieler.Ruestung);
	memset(&Spieler.Ring, 0, sizeof Spieler.Ring);
	memset(&Spieler.linkeHand, 0, sizeof Spieler.linkeHand);
	memset(&Spieler.rechteHand, 0, sizeof Spieler.rechteHand);

	if (Rules.ClassStart[TY < MaxClasses ? TY : 0].ItemCount
	 || Rules.ClassStart[TY < MaxClasses ? TY : 0].RollCount
	 || Rules.StartGrad) {
		/* The class bonuses and the starting kit, from Rules.
		 * Original: HASCSCHA.MOD:87-117. The original also sets
		 * Ruestung.KennNummer and Ring.KennNummer as V1 slot markers,
		 * but in this port those block equipping a real item
		 * (RuestungAnlegen checks KennNummer == 0), so they stay out.
		 *
		 * The rolls run in the order the record lists them, because
		 * they share the PRNG with everything around them. */
		const ClassStartTyp *cs =
			&Rules.ClassStart[TY < MaxClasses ? TY : 0];
		unsigned k;

		Spieler.Grad = Rules.StartGrad;

		for (k = 0; k < cs->RollCount && k < MaxClassRolls; k++) {
			unsigned roll = (unsigned)cs->Roll[k].Roll.Base;
			unsigned n;
			for (n = 0; n < cs->Roll[k].Roll.Dice; n++)
				roll += Zufall(cs->Roll[k].Roll.Sides);
			switch (cs->Roll[k].Stat) {
			case StatSt: Spieler.St += roll; break;
			case StatGe: Spieler.Ge += roll; break;
			case StatKo: Spieler.Ko += roll; break;
			case StatIn: Spieler.In += roll; break;
			case StatZt: Spieler.Zt += roll; break;
			case StatCh: Spieler.Ch += roll; break;
			}
		}

		for (k = 0; k < cs->ItemCount && k < MaxStartItems; k++) {
			GegenstandTyp *g = &Spieler.Rucksack[k + 1];
			const StartItemTyp *it = &cs->Item[k];
			switch (it->Kind) {
			case GWaffe:
				V1MakeWeapon(g, it->Par1);
				if (it->Par2) g->WaffenBonus = it->Par2;
				break;
			case GRuestung:
				V1MakeArmor(g, it->Par1);
				break;
			default:
				/* wand, scroll, potion: kind and its own words */
				memset(g, 0, sizeof *g);
				g->KennNummer = it->Kind;
				g->Sprite     = it->Kind;
				g->SpriteBank = SpriteBankFelder;
				g->Par1       = it->Par1;
				g->Par2       = it->Par2;
				/* Aus den rohen Worten die Wirkung, wie der
				   Lader es fuer jeden Gegenstand im Level tut.
				   Ohne das tat der Starttrank nichts (Lew Palm,
				   2026-10-07), und Stab und Pergament ebenso. */
				GegenstandAufloesen(g);
				break;
			}
			/* Ein Name, den das Spiel dem Stueck gibt (games.json), mit
			   den Werten von eben. */
			if (it->Name[0])
				snprintf(g->Name, sizeof g->Name, "%s", it->Name);
		}

		/* Count what actually landed there rather than assuming. */
		Spieler.AnzGegenstaende = 0;
		for (i = 1; i <= MaxRuck; i++)
			if (Spieler.Rucksack[i].KennNummer != 0)
				Spieler.AnzGegenstaende++;

	} else {
		Spieler.Grad = 0;
	}
	if (Rules.RerollTPMaxAfterBonus) {
		Spieler.TPMax = Zufall(6) + Spieler.Ko;
		Spieler.TP = Spieler.TPMax;
	}
	for (i = 1; i <= MaxFlags; i++)
		Spieler.Flags[i] = 0;
	memset(Spieler.OldLevels, 0, sizeof Spieler.OldLevels);
	CharakterMaskeAktiv = 0;
	FormularWeg();
	return TRUE;
#undef Spieler
}


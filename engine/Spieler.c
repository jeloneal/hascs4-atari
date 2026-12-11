/* Spieler — player actions, combat, save/load menu */
#include <stdio.h>
#include "Version.h"
#include "compat.h"
#include "Spieler.h"
#include "Austausch.h"
#include "Rucksack.h"

#include "System.h"
#include "Graphics.h"
#include "Global.h"
#include "Disk.h"
#include "Output.h"
#include "Magic.h"
#include "Monster.h"
#include "Dialog.h"
#include "Screen.h"
#include "Sound.h"
#include "GameScanner.h"
#include "Game.h"
#include "Karte.h"
#include "SceneRender.h"

static unsigned Rueckgabe;


static int SpielerFrei(unsigned x, unsigned y);

static void Minus(unsigned *ref_x, unsigned y)
{
#define x (*ref_x)
	if (y > x)
		x = 0;
	else {
		x = x - y;
	}
#undef x
}

/* Bis 2026-10-09 (Review N1) wurde ein gescheitertes Laden hier still
   verworfen: FileError geloescht, kein Wort an den Spieler, und die Figur
   trug den Namen des Spielstands, der sich nicht lesen liess -- das
   naechste Speichern haette ihn ueberschrieben. LoadPlayerJSON laesst die
   Figur bei einer Weigerung stehen; den Namen setzt erst dieser Aufruf,
   also setzt er ihn auch zurueck. */
int SpielstandLaden(const char *name)
{
	String20Typ alt;
	Assign(alt, Spieler.Name);
	/* Truncation is the intent: the field holds 20 characters. */
	snprintf(Spieler.Name, sizeof Spieler.Name, "%.*s",
		 (int)(sizeof Spieler.Name - 1), name);
	FileError = FALSE;
	LoadOrSavePlayer(TRUE);
	if (FileError) {
		fprintf(stderr, "Spielstand '%s' nicht lesbar\n", name);
		Assign(Spieler.Name, alt);
		OutputText("Ladefehler!");
		FileError = FALSE;   /* gemeldet, die alte Figur spielt weiter */
		return FALSE;
	}
	LoadLevel(Spieler.LevelNumber);
	BildGeaendert();
	GespeichertePositionPruefen();
	return TRUE;
}

static void SpielSpeichern(void);
static void SpeichernMelden(void);

static int DiskScreen()
{
	unsigned sound, hunger, grafik, voll, export, load, save, quit, x;

	/* HASCS I/II games use text IDs #130#-#135# for save confirmation,
	   not menu labels. Use hardcoded German text for those games. */
	char *txt_load  = Rules.MenuLoad;
	char *txt_save  = Rules.MenuSave;
	char *txt_quit  = Rules.MenuQuit;
	char *txt_back  = Rules.MenuBack;
	/* The sound toggle is this port's own addition -- the original menu has
	   five entries (130 load, 131 save, 132 quit, 133 print dialogs, 134
	   back) and no sound switch. #135# is therefore defined by no game in
	   any of the three generations, and asking for it drew an empty,
	   inverted black bar where the label belongs. The word is the same in
	   German and English, so one literal serves every version. */
	char *txt_sound = Rules.MenuSound;

	/* Eine Zeile hoeher und eine laenger als frueher, damit der Schalter
	   oben Platz hat und Laden, Speichern, Beenden und Zurueck auf
	   denselben Kacheln bleiben -- Zurueck auf 15,15. */
	NewScreen(8, 3, 24, 21, " HASCS IV ");
	/* Wo "Kluge Monster" stand (die Monster sind immer klug, Lew Palm
	   2026-10-17), steht der Hunger (Lew Palm, 2026-10-16): an wie im
	   Original, aus kostet ein Zug keine Nahrung. Ein Literal, kein Spiel
	   kennt eine Nummer dafuer (Fallgrube 28); das Wort ist in beiden
	   Sprachen dasselbe. */
	hunger = AddObject(2, 2, 20, 1, "     Hunger", BigText|Outlined|Selectable);
	if (Hunger) SetFlagSelected(hunger, 1);
	sound = AddObject(2, 4, 20, 1, txt_sound, BigText|Outlined|Selectable);
	if (SoundAusgabe) SetFlagSelected(sound, 1);
	load = AddObject(2, 6, 20, 1, txt_load, BigText|Outlined|Exit);
	save = 0;
	if (LvlCanSave)
		save = AddObject(2, 8, 20, 1, txt_save, BigText|Outlined|Exit);
	quit = AddObject(2, 10, 20, 1, txt_quit, BigText|Outlined|Exit);
	ScreenZurueck(AddObject(2, 12, 20, 1, txt_back, BigText|Outlined|Exit));
	/* Kirchners Grafik (F1, im Spiel o) auch ohne Tastatur: am Handy
	   gibt es kein F1 (Lew Palm, 2026-10-17). An heisst die neue. Ein
	   Literal, wie die beiden Schalter darueber -- kein Spiel kennt
	   eine Nummer dafuer (Fallgrube 28). */
	grafik = AddObject(2, 14, 20, 1,
			   TexteEnglisch ? "  New graphics" : "   Neue Grafik",
			   BigText|Outlined|Selectable);
	if (NeueGrafik) SetFlagSelected(grafik, 1);
	/* Vollbild, am Desktop und im Browser (Lew Palm, 2026-10-17): am
	   Handy gibt es kein F11. */
	voll = AddObject(2, 16, 20, 1,
			 TexteEnglisch ? "   Full screen" : "     Vollbild",
			 BigText|Outlined|Selectable);
	if (VollbildAn()) SetFlagSelected(voll, 1);
	/* Welche Fassung das ist, klein unter den Knoepfen -- wer einen
	   Fehler meldet, nennt sie (Version.h). */
	/* Die Spielstaende als Datei (Lew Palm, 2026-10-15): hier nur
	   hinaus -- hinein kommen sie in der Titelmaske, bevor ein Held
	   laeuft. Es speichert vorher, damit der Stand von jetzt mitgeht. */
	export = AddObject(2, 18, 20, 1, TexteEnglisch ? "      Export" : "    Exportieren",
	                   BigText|Outlined|Exit);
	AddObject(2, 19, 20, 1, (char *)HascsVersion(), Centered);
	DrawScreen();
	x = HandleScreen();
	SoundAusgabe = GetFlagSelected(sound) != 0;
	Hunger = GetFlagSelected(hunger) != 0;
	if ((GetFlagSelected(grafik) != 0) != (NeueGrafik != 0))
		GrafikUmschalten();
	VollbildSchalten(GetFlagSelected(voll) != 0);
	if (x == load) {
		char selected[22];
		if (ShowSaveBrowser(FALSE, selected, sizeof selected)
		    && SpielstandLaden(selected))
			Rueckgabe = 3;
	} else if (x == save) {
		SpielSpeichern();
		SpeichernMelden();
	} else if (x == export) {
		if (LvlCanSave) {
			SpielSpeichern();
			if (FileError) SpeichernMelden();
		}
		SpielstaendeExportieren();
	}
	RestoreScreen();
	return x == quit;
}


/* Fuer Puppet (TELEPORT x y level): ein anderes Level laden, wie ein
   Teleport aus einem Dialog es tut, nur ohne den Spieler zu speichern. */
void PuppetLevelWechsel(unsigned l)
{
	if (l == 0 || l == Spieler.LevelNumber) return;
	if (!LevelNummerGueltig(l, "Puppet TELEPORT")) return;
	SaveLevel(Spieler.LevelNumber);
	Spieler.LevelNumber = l;
	LoadLevel(Spieler.LevelNumber);
	Spieler.Sichtweite = SetLightRange();
	BildGeaendert();
}

/* Was ein Speichern dem Spieler sagt, ueber jeden Weg: ein Fehler, oder
   gespeichert -- und im Browser ohne Speicher, dass es nur bis zum
   Schliessen der Seite haelt (SpielstaendeFluechtig). Das Systemmenue
   sagte bis 2026-10-18 gar nichts, auch keinen Fehler. */
/* Level und Held. Der Held faengt FileError neu an (ein Spielstand sagt
   sein Ergebnis selbst), und ein Fehler beim Level davor ging so
   verloren; er bleibt jetzt stehen. */
static void SpielSpeichern(void)
{
	int fehler;
	SaveLevel(Spieler.LevelNumber);
	fehler = FileError;
	LoadOrSavePlayer(FALSE);
	if (fehler) FileError = TRUE;
}

static void SpeichernMelden(void)
{
	if (FileError) {
		OutputText("Speicherfehler!");
		FileError = FALSE;      /* gemeldet */
	} else if (SpielstaendeFluechtig)
		OutputText("Gespeichert -- aber dieser Browser gibt keinen Speicher: nur bis die Seite zugeht.");
	else
		OutputText("Gespeichert.");
}

void QuickSave(void)
{
	if (!LvlCanSave) {
		OutputText("Speichern nicht erlaubt.");
		return;
	}
	SpielSpeichern();
	SpeichernMelden();
}

void QuickLoad(void)
{
	/* Check if a save file exists before calling LoadOrSavePlayer
	 * (which calls fatal Error() on missing file).
	 * Try .sav (JSON) first, then .PLA (legacy binary). */
	char path[DateiPfadLaenge];
	Concat(path, PlaPath, Spieler.Name);
	Concat(path, path, ".sav");
	unsigned long flen = FileLength(path);
	if (FileError || flen == 0) {
		FileError = FALSE;
		Concat(path, PlaPath, Spieler.Name);
		Concat(path, path, ".PLA");
		flen = FileLength(path);
	}
	if (FileError || flen == 0) {
		FileError = FALSE;
		OutputText("Kein Spielstand.");
		return;
	}
	FileError = FALSE;

	LoadOrSavePlayer(TRUE);
	if (FileError) {
		FileError = FALSE;
		OutputText("Ladefehler!");
		return;
	}
	LoadLevel(Spieler.LevelNumber);
	BildGeaendert();
	GespeichertePositionPruefen();
	Spieler.Sichtweite = SetLightRange();
	MakeSichtBereich(TRUE);
	BildGeaendert();
	OutputText("Geladen.");
}


int ZaubernGelungen(void)
{
	if (SchutzWurf(Spieler.Zt)) return TRUE;
	if (SZaubern & Spieler.Status && SchutzWurf(Spieler.Zt))
		return TRUE;
	if (SMagier & Spieler.Typ && SchutzWurf(Spieler.Zt))
		return TRUE;
	else {
		OutputText("#610#");
		return FALSE;
	}
}

int RingAnlegen(GegenstandTyp *ref_r)
{
#define r (*ref_r)
	if (Spieler.Ring.KennNummer != 0) {
		OutputText("#711#"); /* Zwei Ringe? */
		return FALSE;
	} else if (ZaubernGelungen()) {
		/* HASCS II: gelungen, und doch kann er ausbrennen -- mit seiner
		   eigenen Chance, im zweiten Wort (Rules.RingBrenntBeimAnlegen,
		   HASCS_II.204/HASCSSPI.MOD:839). Weg ist er so oder so. */
		if (Rules.RingBrenntBeimAnlegen && r.RingWirkung > 0
		 && Zufall(100) <= r.RingWirkung) {
			OutputText("#660#");
			return TRUE;
		}
		/* Ein Ring, der sitzt, wirkt -- und ist damit erkannt
		   (Lew Palm, 2026-10-13). */
		r.Flags |= GErkannt;
		Spieler.Ring = r;
		Erfahrung(15 + Zufall(15));
		/* Was der Ring tut, hat der Lader aufgeloest (GegenstandAufloesen).
		   Hier steht nur noch, was mit der aufgeloesten Form geschieht
		   -- kein Blick mehr auf r.Ring, und damit keine Frage mehr
		   danach, welche Generation ihn geschrieben hat. */
		Spieler.Status |= r.RingStatus;
		Spieler.Permanent |= r.RingStatus;
		if (r.RingWertNr)
			ChangeBasiswert(r.RingWertNr - 1, r.RingWertUm);
		OutputText("#669#");
		return TRUE;
	} else if (Rules.RingBrichtProzent > 0
	        && Zufall(100) <= Rules.RingBrichtProzent) {
		/* HASCS I: misslungen, und der Ring zerbricht dabei
		   (HASCS_I.2_0/HASCSSPI.MOD:600-605). */
		OutputText("Der Ring geht kaputt!");
		return TRUE;
	} else
		return FALSE;
#undef r
}

void RingAblegen(GegenstandTyp *ref_r)
{
#define r (*ref_r)
	/* Genau die Umkehrung des Anlegens, auf derselben aufgeloesten Form.
	   Der Basiswert geht zurueck, nicht ein zweites Mal herunter: das
	   tat der Port, und zwei Zyklen desselben Rings kosteten sechs
	   Punkte, die dorthin zurueckgehoert haetten, wo sie waren
	   (HASCSSPI.I:159). */
	Spieler.Status &= ~r.RingStatus;
	Spieler.Permanent &= ~r.RingStatus;
	if (r.RingWertNr)
		ChangeBasiswert(r.RingWertNr - 1, -r.RingWertUm);
	r.KennNummer = 0;
#undef r
}

int RuestungAnlegen(GegenstandTyp *ref_r)
{
#define r (*ref_r)
	if (Spieler.Ruestung.KennNummer == 0) {
		if (GMagisch & Spieler.Ruestung.Flags) {
			if (!ZaubernGelungen())
				return FALSE;
		}
		Spieler.Ruestung = r;
		return TRUE;
	} else {
		OutputText("#710#"); /* Zwei Rüstungen? */
		return FALSE;
	}
#undef r
}

void RuestungAblegen(GegenstandTyp *ref_r)
{
#define r (*ref_r)
	r.KennNummer = 0;
#undef r
}

static int GetButton(unsigned *ref_x, unsigned *ref_y)
{
#define x (*ref_x)
#define y (*ref_y)
	BITSET m;
	char ch;
	WaitInput(&x, &y, &m, &ch, -1); x = x / 16; y = y / 16;
	if (ch != '\0') {
		x = MaxSichtweite; y = MaxSichtweite;
		if (ch == '1') {x--; y++;}
		else if (ch == '2') y++;
		else if (ch == '3') {x++; y++;}
		else if (ch == '4') x--;
		else if (ch == '6') x++;
		else if (ch == '7') {x--; y--;}
		else if (ch == '8') y--;
		else if (ch == '9') {x++; y--;}
		else if (ch != '5')
			return FALSE;
		SichtLevelUmrechnung(x, y, &x, &y);
		return TRUE;
	} else {
		unsigned vx, vy;
		if (KlickSichtkachel(x * 16, y * 16, &vx, &vy)) {
			SichtLevelUmrechnung(vx, vy, &x, &y);
			return TRUE;
		} else
			return FALSE;
	}
#undef x
#undef y
}

/* Ein fernes Ziel (Schuss, Stab), wie GetButton in Levelkoordinaten --
   ueber den Zielmodus, damit es ohne Maus geht; ein Klick nimmt ihn wie
   vorher. */
static int GetZiel(int art, char taste, unsigned *x, unsigned *y)
{
	unsigned vx, vy;
	if (!ZielWaehlen(art, taste, &vx, &vy)) return FALSE;
	SichtLevelUmrechnung(vx, vy, x, y);
	return TRUE;
}

static int Near(unsigned x, unsigned y)
{
	unsigned xs, ys;
	if (LevelSichtUmrechnung(x, y, &xs, &ys))
		return xs >= MaxSichtweite-1 && xs <= MaxSichtweite+1
		    && ys >= MaxSichtweite-1 && ys <= MaxSichtweite+1;
	else return FALSE;
}

static int NearSicht(unsigned xs, unsigned ys)
{
	return xs >= MaxSichtweite-1 && xs <= MaxSichtweite+1
	    && ys >= MaxSichtweite-1 && ys <= MaxSichtweite+1;
}

/* Der Schluesselbund, aufgeschlagen.
 *
 * Seit SchluesselAufnehmen die Schluessel neben dem Rucksack fuehrt, sieht
 * der Spieler sie nirgends mehr -- also zeigt die Rucksackmaske eine Zeile
 * auf den Bund, und dahinter liegt diese Liste. Zehn je Seite, in denselben
 * Zeilen, in denen die Rucksackmaske ihre erste Spalte zeigt; geblaettert
 * wird mit 8 und 2 wie ueberall sonst in dieser Engine.
 *
 * Alle Beschriftungen sind Literale. Keines der 27 Spiele definiert eine
 * Textnummer fuer einen Schluesselbund -- den gibt es in keinem der drei
 * Originale --, und eine geliehene Nummer ist Pitfall 28.
 */
#define SchluesselProSeite 10

/* Zeichnet eine Seite und liefert, wie viele es insgesamt gibt. Eine Seite
   jenseits der letzten faellt auf die letzte zurueck. Getrennt von der
   Eingabeschleife, damit ein Test das Bild befragen kann, ohne auf einen
   Klick zu warten. */
unsigned ZeichneSchluesselbundSeite(unsigned seite)
{
	unsigned seiten, i;
	char z[96];   /* die Fusszeile traegt zwei Zahlen und drei Hinweise */

	if (AnzahlSchluessel == 0) return 0;
	seiten = (AnzahlSchluessel + SchluesselProSeite - 1) / SchluesselProSeite;
	if (seite >= seiten) seite = seiten - 1;

	ReserveScreen(0, 4, 27, 19);
	TextMode = 1;
		PrintAt(2, 6, "Schlüsselbund");
	TextMode = 0;
	for (i = 0; i < SchluesselProSeite; i++) {
		unsigned k = seite * SchluesselProSeite + i + 1;
		if (k > AnzahlSchluessel) break;
		SetSprite(2, 8 + i, GetItemSprite(&SchluesselBund[k]));
		GotoXY(7, 8 + i);
		Print(SchluesselBund[k].Name);
		GotoXY(28, 8 + i);
		if (SchluesselBeschriftung(&SchluesselBund[k], z, sizeof z))
			Print(z);
	}
	GotoXY(4, 18);
	if (seiten > 1) {
		snprintf(z, sizeof z, "Seite %u/%u   8 = zurück   2 = weiter"
		         "   Klick: zu", seite + 1, seiten);
		Print(z);
	} else
		Print("Ein Klick schließt die Liste.");
	return seiten;
}

void ZeigeSchluesselbund(void)
{
	unsigned seite = 0;

	while (AnzahlSchluessel > 0) {
		unsigned mx, my, seiten;
		BITSET mb;
		char ch;

		seiten = ZeichneSchluesselbundSeite(seite);
		if (seiten == 0) break;
		if (seite >= seiten) seite = seiten - 1;
		WaitInput(&mx, &my, &mb, &ch, -1);
		RestoreScreen();
		if (ch == '8' && seite > 0) { seite--; continue; }
		if (ch == '2' && seite + 1 < seiten) { seite++; continue; }
		break;
	}
}

static void Angriff(unsigned zx, unsigned zy, unsigned WM, GegenstandTyp *ref_Waffe)
{
#define Waffe (*ref_Waffe)
	unsigned Schaden, i,/*t ,*/ Trefferwurf;
	Trefferwurf = Zufall(20);
	if (Trefferwurf + Spieler.Ge >= 20 + WM) {
		if (Waffe.KennNummer == GWaffe)
			Schaden = Zufall(Waffe.WaffenSchaden) + Waffe.WaffenBonus +
				   Zufall(Spieler.St) / 4;
		else
			Schaden = Zufall(Spieler.St) / 4;
		if (SKrieger & Spieler.Typ)
			Schaden += Zufall(Spieler.Grad);
		else if (SAbenteurer & Spieler.Typ
		      || SPriester & Spieler.Typ
		      || SAmazone & Spieler.Typ)
			Schaden += Zufall(Spieler.Grad) / 2;
		if (SKraft & Spieler.Status) /* Krafttrunk */
			Schaden += Zufall(Schaden);
		if (Trefferwurf == 20) /* natürliche 20 */
			Schaden = Schaden * 2;
		i = FindMonster(zx, zy);
		if (MonsterParade(&Monster[i], &Waffe, Spieler.Ge + Trefferwurf)) {
			Schadenszahl(zx, zy, 0, ZahlAbgewehrt);
			BeginOutput(); /* Du triffst! ??? pariert! */
			Print("#511#"); Print(Monster[i].Name); Print("#515#");
			EndOutput();
		} else {
			/* Magisch ist nur eine Waffe, die eine ist: die Faust
			   ist die leere Hand, und in ihr steht noch, was
			   LegeAb zuletzt herausnahm -- samt Magie-Bit
			   (Kirchners auch). Die Todeskrieger in Agent des
			   Herzogs nahmen so waffenlos Schaden (Lew Palm,
			   2026-10-21). */
			if (MonsterMagisch & Monster[i].Spezial
			  && !(Waffe.KennNummer == GWaffe && GMagisch & Waffe.Flags))
				Schaden = 0; /* keine magische Waffe */
			BeginOutput();
			Print("#511#"); PrintCard(Schaden, 1); Print("#512#");
			if (HitMonsterArt(&Monster[i], Schaden,
			                  Trefferwurf == 20 ? ZahlKritisch : ZahlTreffer))
				Print("#510#");
			EndOutput();
			/* The two originals differ in their weights and in
			 * where the integer division falls; both live in
			 * Rules.XP now. */
			Erfahrung(RulesExperience(Monster[i].Trefferwurf,
						  Monster[i].Schaden,
						  Monster[i].Bonus, Schaden));
		}
	} else { /* nicht getroffen */
		Schadenszahl(zx, zy, 0, ZahlDaneben);
		if (Trefferwurf == 1 && Zufall(10) == 1
		  && Waffe.KennNummer != 0)
		{
			OutputText("#513#");
			Waffe.KennNummer = 0;
			BildGeaendert();
		} else
			OutputText("#514#");
	}
	if (Waffe.WaffenAnwendungen > 1) {
		Waffe.WaffenAnwendungen--; BildGeaendert();
	} else if (Waffe.WaffenAnwendungen == 1) {
		Waffe.KennNummer = 0;
		BildGeaendert();
	}
#undef Waffe
}

static int NahkampfWaffe(GegenstandTyp r)
{
	return r.KennNummer == GWaffe && (1<<0) & r.Spezial;
}

static int FernWaffe(GegenstandTyp r)
{
	return r.KennNummer == GWaffe && (1<<1) & r.Spezial;
}

static void Schuss(GegenstandTyp *ref_r, unsigned mx, unsigned my, int hit);

void NahAngriff(unsigned zx, unsigned zy)
{
	int rWaffe, lWaffe;
	unsigned Bonus;

	if (SSchutz & Spieler.Status) /* Schutz */
		return;
	/* One shape for every generation: the two weapon modifiers and
	 * whether an Abenteurer gets his -1 are in Rules. */
	Bonus = 0;
	if (Rules.AdventurerMeleeBonus && (SAbenteurer & Spieler.Typ))
		Bonus = 1;
	rWaffe = NahkampfWaffe(Spieler.rechteHand);
	lWaffe = NahkampfWaffe(Spieler.linkeHand);
	{
		/* The two branches were structurally identical -- same order,
		 * same unarmed fallbacks -- and differed only in the two
		 * modifiers. Those are data now. */
		unsigned wm1 = Rules.WMOneHand - Bonus;
		unsigned wm2 = Rules.WMTwoHand - Bonus;

		if (rWaffe && lWaffe) {
			Angriff(zx, zy, wm2, &Spieler.rechteHand);
			if (LevelMonster & Level[zx][zy].Spezial)
				Angriff(zx, zy, wm2, &Spieler.linkeHand);
		} else if (rWaffe)
			Angriff(zx, zy, wm1, &Spieler.rechteHand);
		else if (lWaffe)
			Angriff(zx, zy, wm1, &Spieler.linkeHand);
		/* Keine Nahkampfwaffe, aber eine, die schiesst: damit wird
		   geschossen, auch auf das Monster daneben (Lew Palm,
		   2026-10-17: Shin-Tan, eine magische zweihaendige
		   Schusswaffe, und der Held schlug mit der Faust zu --
		   Kirchners HASCS I tut das, HASCSSPI.MOD:122-145). Mit der
		   Faust kaempft nur, wer keine Waffe traegt. */
		else if (FernWaffe(Spieler.rechteHand))
			Schuss(&Spieler.rechteHand, zx, zy, TRUE);
		else if (FernWaffe(Spieler.linkeHand))
			Schuss(&Spieler.linkeHand, zx, zy, TRUE);
		else if (Spieler.rechteHand.KennNummer == 0)
			Angriff(zx, zy, wm1, &Spieler.rechteHand);
		else if (Spieler.linkeHand.KennNummer == 0)
			Angriff(zx, zy, wm1, &Spieler.linkeHand);
	}
}

static void LeiterBenutz(int Hoch)
{
	int Leiter; ParameterTyp r; unsigned i/*, j*/;
	Leiter = FALSE;
	if (LevelParameter & Level[Spieler.x][Spieler.y].Spezial
	 && SReitet & ~Spieler.Status) {
		i = FindParameter(Spieler.x, Spieler.y);
		if (Parameter[i].Art == FLeiterBeide) {
			if (Hoch) {
				r.ZielX = Parameter[i].xhoch;
				r.ZielY = Parameter[i].yhoch;
				r.ZielLevel = Parameter[i].Levelhoch;
			} else {
				r.ZielX = Parameter[i].xrunter;
				r.ZielY = Parameter[i].yrunter;
				r.ZielLevel = Parameter[i].Levelrunter;
			}
			Leiter = TRUE;
		} else if (Hoch
			? Parameter[i].Art == FLeiterHoch
			: Parameter[i].Art == FLeiterRunter)
		{
			r = Parameter[i];
			Leiter = TRUE;
		}
	}
	if (Leiter) {
		if (Hoch)
			OutputText("#520#");
		else
			OutputText("#521#");
		if (r.ZielLevel == 0) /* gelöst ! */
			Spieler.LevelNumber = 0;
		else if (LevelNummerGueltig(r.ZielLevel, "Leiter")) {
			Spieler.x = r.ZielX; Spieler.y = r.ZielY;
			if (r.ZielLevel != Spieler.LevelNumber) { /* neues Level laden */
				SaveLevel(Spieler.LevelNumber);
				Spieler.LevelNumber = r.ZielLevel;
				LoadOrSavePlayer(FALSE);
				LoadLevel(Spieler.LevelNumber);
				BildGeaendert();
				Rueckgabe = 3;
			}
		}
	} else
		OutputText("#523#");
}


/* Traegt der Spieler einen, der auf diese Tuer passt?
   Das Original haelt Schluessel auf einem eigenen Bund, an dem der Rucksack
   vorbeigeht (HASCSGLO.MOD:693-699). HASCS IV laesst sie im Rucksack, also
   wird der durchsucht -- und die beiden Haende dazu, weil ein Schluessel
   dort liegen kann, wenn der Spieler ihn selbst benutzt hat.

   Gezaehlt wird ueber die Plaetze, nicht ueber Spieler.AnzGegenstaende:
   NimmGegenstand sucht den ersten freien Platz und erhoeht den Zaehler
   nicht, sodass er bei einem Spieler, der alles aufgesammelt hat, immer
   noch 0 sein kann. Puppet umgeht das seit langem mit demselben Kunstgriff
   ("scan real slots", Puppet.c:442). Ein belegter Platz ist einer mit
   KennNummer ungleich 0. */
static int HatPassendenSchluessel(unsigned x, unsigned y)
{
	/* Am Bund, nicht im Rucksack -- siehe Global.h. Haende und Rucksack
	   werden nicht mehr durchsucht: dort kann seit der Umstellung kein
	   Schluessel mehr liegen, und ein alter Spielstand wird beim Lesen
	   umgeraeumt (SchluesselAusAltemStandHolen in Disk.c). */
	return SchluesselImBund(x, y, Spieler.LevelNumber);
}

static void TuerOeffnen(unsigned px, unsigned py)
{
	unsigned i = FindParameter(px, py);
	if (Parameter[i].Art == FTuerZu) {
		Level[px][py].Feld = Parameter[i].SpriteOffen;
		Parameter[i].Art = FTuerOffen;
		OutputText("#550#"); /* geoeffnet */
		Rueckgabe = 3;
	} else if (Parameter[i].Art == FTuerVerschlossen) {
		/* Das Original sieht hier den Schluesselbund durch und
		   schliesst selbst auf (HASCSSPI.MOD:458-485). Der Port hatte
		   nur die Absage -- er behauptete also, kein Schluessel passe,
		   ohne je nachgesehen zu haben, und liess den Spieler den
		   Schluessel von Hand nehmen und die Tuer erneut anklicken.
		   Aufgeschlossen heisst zu, nicht offen: der naechste Klick
		   oeffnet, wie bei jeder anderen geschlossenen Tuer. */
		if (HatPassendenSchluessel(px, py)) {
			Level[px][py].Feld = Parameter[i].SpriteZu;
			Parameter[i].Art = FTuerZu;
			OutputText("#560#"); /* aufgeschlossen */
			Rueckgabe = 3;
		} else
			OutputText("#561#"); /* kein Schluessel passt */
	}
}

/* Wie oft ein Teleport im Radius w nach einem freien Feld wuerfeln darf.
   Das Original wuerfelt ohne Ende (`REPEAT ... UNTIL MonsterFrei` bzw.
   `SpielerFrei`, HASCSIII/250295/HASCSSPI.I:595, :667) und haengt, wo im
   Quadrat keins frei ist -- mit Wirkung 0 bei jedem Zauberstab 8, denn
   dann ist das Quadrat das Feld, auf dem das Monster steht (N17, Review
   2026-10-09). 64 Wuerfe je Feld des Quadrats: liegt dort ein freies,
   verfehlt man es so seltener als e^-64, und bis dahin wuerfelt der Port
   genau wie das Original. */
static unsigned SuchVersuche(unsigned w)
{
	/* Gerechnet in 64 Bit und gedeckelt: ein Radius aus der Datei kann
	   bis 65535 reichen, und 64 * n * n laege dann jenseits von 32 Bit. */
	unsigned long long n = 2ULL * w + 1, v = 64ULL * n * n;
	return v > (1ULL << 24) ? 1U << 24 : (unsigned)v;
}

/* Der Teleport von HASCS IV, fuer Spieler und Monster (Lew Palm,
   2026-10-17: ein Mechanismus, auf den die alten abgebildet werden):
   ein freies Feld im Umkreis `n` um (cx, cy), oder mit `TeleportUeberall`
   irgendwo im Level -- so meinen es HASCS I und II, HASCS III meint einen
   Umkreis. Wo das Level nicht umbricht, zaehlt ein Wurf ausserhalb als
   nicht frei; an den Rand geklemmt landete ein grosser Umkreis fast immer
   dort. Gewuerfelt wird begrenzt (SuchVersuche); 1, wenn ein Feld frei
   war. */
typedef int (*TeleportFreiTyp)(void *wer, unsigned x, unsigned y);

static int TeleportZiel(unsigned cx, unsigned cy, unsigned n, TeleportFreiTyp frei,
                        void *wer, unsigned *zx, unsigned *zy)
{
	unsigned long versuche;
	unsigned i, j;
	int ueberall = n >= TeleportUeberall;
	if (ueberall) {
		versuche = 64ul * (LevelBreite + 1) * (LevelHoehe + 1);
		if (versuche > 4000000ul) versuche = 4000000ul;
	} else
		versuche = SuchVersuche(n);
	while (versuche-- > 0) {
		if (ueberall) {
			i = Zufall(LevelBreite);
			j = Zufall(LevelHoehe);
		} else {
			int xh = (int)(Zufall(2 * n + 1) + cx) - (int)n - 1;
			int yh = (int)(Zufall(2 * n + 1) + cy) - (int)n - 1;
			if (LvlCyclic)
				NormalKoords(xh, yh, &i, &j);
			else if (xh < 0 || yh < 0 || xh > (int)LevelBreite || yh > (int)LevelHoehe)
				continue;
			else {
				i = (unsigned)xh;
				j = (unsigned)yh;
			}
		}
		if (frei(wer, i, j)) { *zx = i; *zy = j; return 1; }
	}
	return 0;
}

static int SpielerFrei(unsigned x, unsigned y);
static int TeleportSpielerFrei(void *wer, unsigned x, unsigned y)
{
	(void)wer;
	return SpielerFrei(x, y);
}

static int TeleportMonsterFrei(void *wer, unsigned x, unsigned y)
{
	return MonsterFrei((MonsterTyp *)wer, x, y);
}

static unsigned AufsitzWurf(unsigned attribut)
{
	return Zufall(Rules.AufsitzenSeiten)
	     + (Rules.AufsitzenAttributWurf ? Zufall(attribut) : attribut);
}

static void Besteigen(void)
{
	unsigned tx, ty/*, l*/, i/*, j*/; int ok, gezielt;
	/* Der Knopf "Aufsteigen" des Kontextmenues meint sein Tier
	   (KontextWaehlen): dann kein "Wohin?". */
	BeginOutput();
	gezielt = AufsitzZielNehmen(&tx, &ty);
	if (!gezielt) Print("#530#"); /* Wohin auf-/absteigen? */
	if (gezielt || GetButton(&tx, &ty)) {
		if (SReitet & Spieler.Status) { /* absteigen */
			if (Near(tx, ty)) {
				Spieler.Status &= ~SReitet;
				if (SpielerFrei(tx, ty)
				  && LevelMonster & ~Level[tx][ty].Spezial)
				{
					/* Volle Monsterliste: das Original
					   ueberschreibt den letzten Eintrag,
					   der Port laesst den Spieler sitzen
					   (Lew Palm, 2026-10-09). Die Meldung
					   gibt es nur hier, also ein Literal
					   (Pitfall 28). */
					if (AnzahlMonster >= MaxMonster) {
						Spieler.Status |= SReitet;
						Print("Hier ist kein Platz für dein Reittier.");
						EndOutput();
						return;
					}
					Spieler.ReitTier.x = Spieler.x;
					Spieler.ReitTier.y = Spieler.y;
					Level[Spieler.x][Spieler.y].Spezial |= LevelMonster;
					Spieler.x = tx; Spieler.y = ty;
					MonsterAbsetzen(&Spieler.ReitTier);
					SetNewSprite(MaxSichtweite, MaxSichtweite);
					Print("#531#"); /* ok */
					EndOutput();
					return;
				} else
					Spieler.Status |= SReitet;
			}
		} else { /* aufsteigen */
			if (Near(tx,ty) && LevelMonster & Level[tx][ty].Spezial) {
				i = FindMonster(tx, ty);
				if (MonsterReitbar & Monster[i].Spezial) {
					ok = TRUE;
					if (Monster[i].Status == 1 || Monster[i].Status == 7) {
						/* Monster will aber nicht bestiegen werden! */
						/* Die Wuerfe sind eine Regel der
						   Generation, siehe Rules. */
						ok = AufsitzWurf(Spieler.Ge) > Monster[i].Trefferwurf;
						/* drauf sind wir, aber ob wir oben bleiben? */
						ok = ok && AufsitzWurf(Spieler.St) > Monster[i].Trefferwurf;
					}
					if (ok) {
						Spieler.x = tx; Spieler.y = ty;
						Spieler.Status |= SReitet;
						Spieler.ReitTier = Monster[i];
						Level[tx][ty].Spezial &= ~LevelMonster;
						/* Dieselbe Liste, dasselbe
						   Aufruecken -- und damit
						   dieselbe Herkunft, die
						   mitwandern muss. */
						MonsterAusListeNehmen(i);
						SetNewSprite(MaxSichtweite, MaxSichtweite);
						Print("#531#"); /* ok */
						EndOutput();
						return;
					} else {
						Print("#533#"); /* nicht geschafft */
						EndOutput();
						return;
					}
				}
			}
		}
	}
	Print("#532#"); /* geht nicht */;
	EndOutput();
}

void Wegwerfen(unsigned n)
{
	while (n < MaxRuck) {
		Spieler.Rucksack[n] = Spieler.Rucksack[n+1];
		n++;
	}
	Spieler.Rucksack[MaxRuck].KennNummer = 0;
}

static void Ausruhen(void)
{
	unsigned hunger;
	if (Spieler.TP >= Spieler.TPMax)
		return;
	hunger = (Spieler.TPMax - Spieler.TP) / 5;
	if (Spieler.Nahrung >= hunger) {
		OutputText("#590#");
		Spieler.Nahrung -= hunger;
		Spieler.Status |= SAusruhen;
		BildGeaendert();
	} else
		OutputText("#591#");
}

/* Was ein Schuss mit der Waffe r auf (mx, my) tut, wenn er getroffen
   (`hit`) oder verfehlt hat: der Angriff mit dem Fernkampf-Abzug, die
   Abnutzung, und eine Wurfwaffe faellt dort zu Boden. Aus Fernkampf
   herausgezogen, damit auch NahAngriff schiesst (Lew Palm, 2026-10-17). */
static void Schuss(GegenstandTyp *ref_r, unsigned mx, unsigned my, int hit)
{
#define r (*ref_r)
	if (hit) {
		if (SAmazone & Spieler.Typ) /* Amazone */
			Angriff(mx, my, 0, &r);
		else
			Angriff(mx, my, 2, &r); /* Fernkampf mit WM -2 */
	} else {
		if (r.WaffenAnwendungen > 1)
			r.WaffenAnwendungen--;
		else if (r.WaffenAnwendungen == 1)
			r.KennNummer = 0;
	}
	if ((1 << 3) & r.Spezial && r.KennNummer != 0) {
		if (SchutzWurf(Spieler.Ge) || SchutzWurf(Spieler.Ge)) {
			if (!LegeGegenstand(mx, my, r))
				OutputText("#601#");
		} else
			OutputText("#601#");
		r.KennNummer = 0;
	}
#undef r
}

static void Fernkampf(GegenstandTyp *ref_r)
{
#define r (*ref_r)
	unsigned x, y, x2, y2, mx, my; int hit;
	if ((1 << 1) & ~r.Spezial) {
		OutputText("#667#"); return;
	}
	OutputText("#600#");
	if (!GetZiel(ZielSchuss, 'F', &x2, &y2)) return;
	if (LevelSichtUmrechnung(x2, y2, &x2, &y2)) {
		x = MaxSichtweite; y = MaxSichtweite;
		hit = MakeShoot(&x, &y, x2, y2, 100, TRUE);
		SichtLevelUmrechnung(x, y, &mx, &my);
		Schuss(&r, mx, my, hit);
	}
#undef r
}

static void Verzaubert(MonsterTyp *ref_m, unsigned *ref_Stab, unsigned *ref_Wirkung)
{
#define m (*ref_m)
#define Stab (*ref_Stab)
#define Wirkung (*ref_Wirkung)
	unsigned i, j; /*int b;*/ MonsterTyp nm;
	switch (Stab) {
	case 1 : j = W6(Wirkung);
		BeginOutput(); /* erst Ausgabe, da Monster tot sein könnte! */
		Print(m.Name); Print("#620#"); PrintCard(j, 1); Print("#626#");
		EndOutput();
		/*b =*/ HitMonsterArt(&m, j, ZahlMagie);
		return;
	case 2 : m.Status = Wirkung; break;
	case 3 : m.Spezial |= Wirkung; break;
	case 4 : m.Spezial &=  ~Wirkung; break;
	case 5 : Minus(&m.Trefferwurf, Wirkung); break;
	case 6 : Minus(&m.Schaden, Wirkung); break;
	case 7 : Minus(&m.Bonus, Wirkung); break;
	case 8 : BeginOutput(); Print(m.Name); Print("#628#"); EndOutput();
		if (!TeleportZiel(m.x, m.y, Wirkung, TeleportMonsterFrei, &m, &i, &j))
			return;  /* kein Platz: es bleibt */
		nm = m; DeleteMonster(m.x, m.y); NewMonster(i, j, &nm);
		return;
	case 10 : DoMonsterDialog(Wirkung, &m);
		return;
	case 11 : { /* Metamorph: das Monster wird zu einem
		       anderen dieses Levels
		       (HASCS_II.204/HASCSSPI.MOD:645-652). */
		unsigned k = Zufall(AnzahlMonster);
		if (k >= 1 && k <= AnzahlMonster) {
			m.Typ = Monster[k].Typ;
			m.Spezial = Monster[k].Spezial;
		}
		break;
	}
	}
	BeginOutput(); Print(m.Name); Print("#628#"); EndOutput();
#undef m
#undef Stab
#undef Wirkung
}

static void NimmZauberstab(GegenstandTyp *ref_r, int *angewandt)
{
#define r (*ref_r)
	unsigned x, y, mx, my, i; /*int b;*/

	if (ZaubernGelungen()) {
		OutputText("#624#"); /* Wohin... */
		if (GetZiel(ZielSchuss, 0, &mx, &my)) {
			/*b =*/ LevelSichtUmrechnung(mx, my, &mx, &my);
			if (mx <= MaxSichtmal2 && my <= MaxSichtmal2) {
				x = MaxSichtweite; y = MaxSichtweite;
				if (MakeShoot(&x, &y, mx, my, 30, r.Spezial == 0)) {
					SichtLevelUmrechnung(x, y, &mx, &my);
					i = FindMonster(mx, my);
					if (MonsterSchutzwurf(&Monster[i]))
						OutputText("#625#"); /* keine Wirkung */
					else {
						*angewandt = TRUE;
						Verzaubert(&Monster[i], &r.WirkArt, &r.WirkWert);
					}
				}
			}
		}
		Erfahrung(25 + Zufall(25));
		if (Zufall(100) <= r.ZStabAbw) {
			OutputText("#666#"); /* brennt aus */
			r.KennNummer = 0;
		}
	}
#undef r
}

static void SagWirkung(unsigned nr)
{
	char t[16];
	if (nr == WirkTextStumm) return;
	if (nr == 0) { OutputText("#651#"); return; }
	sprintf(t, "#%u#", nr);
	OutputText(t);
}

static void NimmPhiole(GegenstandTyp *ref_r, int *angewandt)
{
#define r (*ref_r)
	unsigned i, j; GegenstandTyp *g; BITSET b;
	/* Welche Wirkung und mit welchem Wert -- aufgeloest beim Laden.
	   Die drei Generationen zaehlen Phiolen verschieden; hier steht
	   nur noch die Zaehlung von HASCS IV. */
	unsigned art = r.WirkArt, wert = r.WirkWert;
	*angewandt = TRUE;
	switch (art) {
	case 1: TrefferPunkte(W6(wert), TRUE); /* Heilung */
		OutputText("#650#"); break;
	case 2: /* Gift. Der Antigift-Ring laesst den Schaden aus
		   (HASCS_II.204/HASCSSPI.MOD:822-828). Eine Meldung
		   dazu gibt es nicht: #657# definiert kein einziges
		   der 27 Spiele, also wird keine erfunden -- man
		   merkt es daran, dass nichts abgeht. */
		if (!(Spieler.Ring.KennNummer == GRing
		   && (RingGiftfest & Spieler.Ring.RingSonder)))
			TrefferPunkte(W6(wert), FALSE);
		OutputText("#656#"); break;
	/* Welche Meldung, steht am Gegenstand -- der Lader hat sie
	   aufgeloest. 0 ist die allgemeine von HASCS III. */
	case 3: Spieler.Status = Spieler.Status | wert;
		SagWirkung(r.WirkText); break;
	case 4: Spieler.Status = Spieler.Status & ~wert;
		SagWirkung(r.WirkText); break;
	case 5: Todeshauch(1, wert); /* Todeshauch */
		OutputText("#654#"); break;
	case 6 ... 7: OutputText("#630#");
		g = RucksackMaske(RucksackWaehlen, &i, &b);
		if (g)
			if (g->KennNummer ) {
				/* 6 setzt, 7 loescht. Das Original
				   unterscheidet die beiden Arme mit
				   `r.Pergament = 6` -- dort ist das
				   dasselbe Wort wie `r.Phiole`, also
				   die Fallnummer selbst. Hier ist die
				   Wirkung aufgeloest, und der Rohwert
				   aus der Datei bedeutet je nach
				   Generation etwas anderes: fuer
				   HASCS I und II ist 1 die
				   Erkenntnisrolle, und die landete so
				   im Loesch-Arm. */
				if (art == 6)
					g->Flags |= wert;
				else
					g->Flags &= ~wert;
				BeginOutput(); Print("#631#"); PrintGegenstand(*g); EndOutput();
			}
		break;
	case 8: OutputText("#632#");
		Erweckung(wert);
		break;
	case 9: OutputText("#633#");
		if (TeleportZiel(Spieler.x, Spieler.y, wert, TeleportSpielerFrei, NULL, &i, &j)) {
			Spieler.x = i; Spieler.y = j;
		}
		break;
	case 10: Spieler.Status |= SLicht;   /* HASCS IIIs Licht */
		Spieler.Sichtweite = wert;
		SagWirkung(r.WirkText);
		break;

	/* Das Licht von HASCS I und II. Es sagt, ob der Blick weiter
	   reicht als vorher oder kuerzer -- #635# gegen #636#,
	   HASCS_II.204/HASCSSPI.MOD:744-748. Der Vergleich faellt
	   beim Lesen, nicht beim Laden, und passt deshalb in kein
	   Textfeld; die beiden Nummern stehen hier, wo die Nummern
	   jeder anderen Wirkungsart auch stehen. */
	case 17:
		OutputText(wert >= Spieler.Sichtweite
		           ? "#635#" : "#636#");
		Spieler.Status |= SLicht;
		Spieler.Sichtweite = wert;
		break;
	/* Was HASCS IV dem Katalog von HASCS III hinzufuegt, damit die
	   zwoelf Rollen von HASCS I und II vollstaendig darin Platz
	   haben (HASCS_II.204/HASCSSPI.MOD:734-786). */
	case 12: /* Macht: ein Basiswert steigt um eins */
		ChangeBasiswert(wert, 1);
		BildGeaendert();
		OutputText(wert == 0 ? "#637#" : wert == 1 ? "#638#"
			 : wert == 2 ? "#639#" : wert == 3 ? "#640#"
			 : wert == 4 ? "#641#" : "#643#");
		break;
	case 13: /* Bannen: die Fluechte auf Haenden und Ruestung */
		OutputText("#642#");
		Spieler.rechteHand.Flags &= ~GVerflucht;
		Spieler.linkeHand.Flags  &= ~GVerflucht;
		Spieler.Ruestung.Flags   &= ~GVerflucht;
		BildGeaendert();
		break;
	case 14: /* Zauberschluessel: eine Tuer dieser Art geht auf */
	case 15: /* Zauberschloss: eine Tuer dieser Art geht zu */
		BeginOutput(); Print("#644#");
		if (GetButton(&i, &j) && Near(i, j)
		 && (LevelParameter & Level[i][j].Spezial)) {
			unsigned pi = FindParameter(i, j);
			if (art == 14
			 && Parameter[pi].Art == FTuerVerschlossen
			 && Parameter[pi].SpriteVerschlossen == wert) {
				Parameter[pi].Art = FTuerZu;
				Level[i][j].Feld = Parameter[pi].SpriteZu;
				Print("#645#");
			} else if (art == 15
			 && Parameter[pi].Art == FTuerZu
			 && Parameter[pi].SpriteZu == wert) {
				Parameter[pi].Art = FTuerVerschlossen;
				Level[i][j].Feld = Parameter[pi].SpriteVerschlossen;
				Print("#645#");
			}
		}
		EndOutput();
		break;
	case 16: /* Magisch machen: ein Gegenstand im Rucksack */
		OutputText("#646#");
		g = RucksackMaske(RucksackWaehlen, &i, &b);
		if (g && g->KennNummer
		 && (wert == 0 || g->KennNummer == wert)) {
			/* Eine Waffe, die magisch wird, schlaegt einen Punkt
			   staerker -- wie eine magisch gefundene von HASCS I
			   (HASCSSPI.MOD:88); ein Mechanismus fuer beide (Lew
			   Palm, 2026-10-17). Nur beim ersten Mal. */
			if (g->KennNummer == GWaffe && !(GMagisch & g->Flags))
				g->WaffenBonus++;
			g->Flags |= GMagisch | GErkannt;
			BeginOutput();
			Print("#647#"); PrintGegenstand(*g);
			EndOutput();
		}
		break;
	case 11:
                    if (Vision(wert, 2, &i, &j))
                        ;
                    RestoreScreen();
                    break;
	}
	if (r.PhioleAnwendungen > 0) {
		r.PhioleAnwendungen--;
		if (r.PhioleAnwendungen == 0)
			r.KennNummer = 0;
	}
#undef r
}

static void NimmPergament(GegenstandTyp *ref_r, int *angewandt)
{
#define r (*ref_r)
	if (ZaubernGelungen()) {
		Erfahrung(50 + Zufall(50));
		NimmPhiole(&r, angewandt);
	} else {
		if (r.PergamentAnwendungen > 0) {
			r.PergamentAnwendungen--;
			if (r.PergamentAnwendungen == 0)
				r.KennNummer = 0;
		}
	}
#undef r
}

/* Ob der Schluessel k die Tuer auf (x, y) schliesst. */
static int KeyFits(const GegenstandTyp *k, unsigned x, unsigned y)
{
	unsigned f;
	if ((1 << 0) & k->Spezial) { /* Muster-Schluessel */
		f = Level[x][y].Feld;
		return f == k->SchluesselX || f == k->SchluesselY
		    || f == k->SchluesselLevel;
	} else
		return x == k->SchluesselX && y == k->SchluesselY
		    && Spieler.LevelNumber == k->SchluesselLevel;
}

static void BenutzeSchluessel(GegenstandTyp *ref_r)
{
#define r (*ref_r)
	unsigned x, y, i;

	BeginOutput(); Print("#540#"); /* Welche Tür... */
	if (!GetButton(&x, &y)) { EndOutput(); return; }
	if (Near(x, y) && LevelParameter & Level[x][y].Spezial) {
		i = FindParameter(x, y);
		if (Parameter[i].Art == FTuerZu) { /* Abschließen */
			if (KeyFits(&r, x, y)) {
				Parameter[i].Art = FTuerVerschlossen;
				Level[x][y].Feld = Parameter[i].SpriteVerschlossen;
				Print("#541#"); /* verschlossen */
			} else
				Print("#542#"); /* Schlüssel paßt nicht */
		} else if (Parameter[i].Art == FTuerVerschlossen) { /* Aufschließen */
			if (KeyFits(&r, x, y)) {
				Parameter[i].Art = FTuerZu;
				Level[x][y].Feld = Parameter[i].SpriteZu;
				Print("#560#"); /* aufgeschlossen */
			} else
				Print("#542#"); /* Schlüssel paßt nicht */
		}
	}
	EndOutput();
#undef r
}

static void NimmNahrung(GegenstandTyp *ref_r)
{
#define r (*ref_r)
	Spieler.Nahrung += r.Nahrung;
	if (Spieler.Nahrung > MaxNahrung)
		Spieler.Nahrung = MaxNahrung;
	BildGeaendert();
	r.KennNummer = 0;
#undef r
}

void Benutze(GegenstandTyp *ref_r)
{
	/* Ob der Gegenstand gewirkt hat, so dass der Spieler sah, was er tut
	   -- dann kennt er ihn (Lew Palm, 2026-10-13). Gesetzt, wo die
	   Wirkung eintritt: jede Phiole, eine Rolle nur, wenn das Zaubern
	   gelingt (sie geht durch NimmPhiole), ein Stab nur, wenn er ein
	   Monster verzaubert. */
	int angewandt = FALSE;

#define r (*ref_r)
	GegenstandTyp vorher = r;
	switch (r.KennNummer) {
	case GZauberstab: NimmZauberstab(&r, &angewandt); break;
	case GPergament:  NimmPergament(&r, &angewandt); break;
	case GPhiole:     NimmPhiole(&r, &angewandt); break;
	case GWaffe:      Fernkampf(&r); break;
	case GSchluessel: BenutzeSchluessel(&r); break;
	case GNahrung:    NimmNahrung(&r); break;
	default:
		if (r.KennNummer > 10) /* Sondergegenstand */
			if (r.DialogNr != 0) {
				unsigned long fenster = FensterGeoeffnet;
				unsigned long meldungen = MeldungenGeschrieben;
				DoGegenstandDialog(r.DialogNr, &r);
				/* Benutzen gibt immer eine Rueckmeldung (Lew Palm,
				   2026-10-26): hat sein Dialog kein Fenster gezeigt
				   und nichts gemeldet, sagt der Gegenstand, dass er
				   benutzt wurde -- "nichts geschieht" waere falsch,
				   wo er still etwas veraendert hat. Literal, wie
				   in ReitFrage (Pitfall 28). */
				if (FensterGeoeffnet == fenster
				 && MeldungenGeschrieben == meldungen) {
					BeginOutput();
					Print(TexteEnglisch ? "You use: " : "Du benutzt: ");
					Print((char *)GegenstandName(&vorher));
					EndOutput();
				}
				if (r.DialogAnzahl > 0) {
					r.DialogAnzahl--;
					if (r.DialogAnzahl == 0)
						r.KennNummer = 0;
				}
			}
	}
	/* Erkannt ist dieser eine, nicht jeder gleiche. Ist er dabei
	   verbraucht worden, sagt das Spiel mit seinem eigenen "Du
	   erkennst:" (#631#), was es war -- sonst stuende sein Name nirgends. */
	if (angewandt && !(GErkannt & vorher.Flags)) {
		if (r.KennNummer == vorher.KennNummer)
			r.Flags |= GErkannt;
		else if (r.KennNummer == 0) {
			vorher.Flags |= GErkannt;
			if (vorher.KennNummer == GPhiole) vorher.PhioleAnwendungen = 0;
			else if (vorher.KennNummer == GPergament) vorher.PergamentAnwendungen = 0;
			else if (vorher.KennNummer == GZauberstab) vorher.ZStabAbw = 0;
			BeginOutput();
			Print("#631#");
			PrintGegenstand(vorher);
			EndOutput();
		}
	}
#undef r
}


/* Wohin LegeAb ein Ding legt: wie der Rechtsklick des Originals ein Feld
   daneben oder, bei einem Klick anderswo, in den Rucksack; oder nur in
   den Rucksack; oder nur auf ein Feld daneben (Lew Palm, 2026-10-24: der
   Rucksack als Ausweg fuer "anderswo" war fuer niemanden zu finden). */
enum { AblegenFragen, AblegenRucksack, AblegenBoden };

static void LegeAb(GegenstandTyp *ref_r, int wohin, int teil)
{
#define r (*ref_r)
	unsigned x, y; int abgelegt, feld;

	abgelegt = FALSE;
	if (r.KennNummer == 0) /* leer */
		return;
	else if (GVerflucht & r.Flags) { /* verfluchter Gegenstand */
		OutputText("#671#"); /* geht nicht! */
		return;
	}
	BeginOutput();
	if (wohin == AblegenRucksack)
		feld = FALSE;
	else {
		Print("#720#"); /* Wohin ablegen... */
		WahlSetzen(WahlAblegen, teil);
		feld = GetButton(&x, &y);
		WahlSetzen(WahlKeine, -1);
	}
	if (feld) { /* ins Level */
		if (Near(x, y)) {
			if (LegeGegenstand(x, y, r)) {
				abgelegt = TRUE;
				Print("#721#"); /* OK */
			} else
				Print("#722#"); /* unmöglich */
		} else
			Print("#722#");
	} else if (wohin != AblegenBoden) { /* in den Rucksack */
		if (RucksackFrei() == 0) { /* Rucksack voll */
			Print("#670#");
		} else {
			Spieler.Rucksack[RucksackFrei()] = r;
			Print("#721#"); /* OK */
			abgelegt = TRUE;
		}
	}
	EndOutput();
	if (abgelegt) {
		if (r.KennNummer == GRing)
			RingAblegen(&r);
		else if (r.KennNummer == GRuestung)
			RuestungAblegen(&r);
		else if (r.KennNummer == GLicht) {
			r.KennNummer = 0;
			Spieler.Sichtweite = SetLightRange();
		} else
			r.KennNummer = 0;
		BildGeaendert();
	}
#undef r
}

/* Was "benutzen" bei diesem Ding heisst, als Knopf -- oder NULL, wenn
   ein Tippen darauf nichts tut (Benutze kennt es nicht, oder eine Waffe,
   die nicht schiesst). */
static char *BenutzenKnopf(const GegenstandTyp *g, int en)
{
	switch (g->KennNummer) {
	case GWaffe:
		return (1 << 1) & g->Spezial ? (en ? "     Shoot" : "    Schießen") : NULL;
	case GZauberstab: return en ? "    Use wand" : "  Stab benutzen";
	case GPergament:  return en ? "      Read" : "      Lesen";
	case GPhiole:     return en ? "     Drink" : "     Trinken";
	case GNahrung:    return en ? "      Eat" : "      Essen";
	case GSchluessel: return en ? "    Use key" : "Schlüssel benutzen";
	default:
		return g->KennNummer > 10 && g->DialogNr != 0
		     ? (en ? "      Use" : "    Benutzen") : NULL;
	}
}

/* Was in der Hand ist, am Leib oder am Finger, antippen (Lew Palm,
   2026-10-24): "man klickt drauf und das System ueberlegt sich, was will
   der User machen". Ein Fenster mit seinem Namen und dem, was damit geht
   -- zuerst benutzen, wo es das gibt, dann in den Rucksack, auf den
   Boden. Waehrend es benutzt wird und vielleicht ein Ziel braucht, steht
   sein Teil der Anzeige hervorgehoben (WahlZiel); Zurueck ist nichts.
   Literale, wie in ReitFrage (Pitfall 28). */
void HandMenue(GegenstandTyp *g, int teil)
{
	static char name[64];
	unsigned knopf[3], n = 0, i, h, x;
	int en = TexteEnglisch != 0, art[3];
	char *benutzen;
	if (g->KennNummer == 0) return;
	benutzen = BenutzenKnopf(g, en);
	GegenstandText(g, name, sizeof name);
	h = 4 + 2 * (benutzen ? 3 : 2);
	NewScreen(8, (25 - h) / 2, 24, h, "");
	(void)AddObject(2, 1, 20, 1, name, Centered);
	if (benutzen) {
		art[n] = 0;
		knopf[n] = AddObject(2, 3 + 2 * n, 20, 1, benutzen, BigText|Outlined|Exit);
		n++;
	}
	art[n] = AblegenRucksack;
	knopf[n] = AddObject(2, 3 + 2 * n, 20, 1,
	                     en ? " Into backpack" : "In den Rucksack",
	                     BigText|Outlined|Exit);
	n++;
	art[n] = AblegenBoden;
	knopf[n] = AddObject(2, 3 + 2 * n, 20, 1,
	                     en ? "  Put on ground" : "Auf den Boden",
	                     BigText|Outlined|Exit);
	n++;
	ScreenZurueck(ScreenOhneKnopf);
	DrawScreen();
	x = HandleScreen();
	RestoreScreen();
	for (i = 0; i < n; i++) {
		if (x != knopf[i]) continue;
		if (art[i] == 0) {
			WahlSetzen(WahlZiel, teil);
			Benutze(g);
			WahlSetzen(WahlKeine, -1);
			BildGeaendert();
		} else
			LegeAb(g, art[i], teil);
	}
}

/**********************************************************************/

static void InfoGegenstand(unsigned gx, unsigned gy)
{
	unsigned i;

	BeginOutput();
	i = FindGegenstand(gx,gy);
	Print("#695#");
	PrintGegenstand(Gegenstand[i]);
	EndOutput();
}

static int SucheFalle(ParameterTyp *ref_p)
{
#define p (*ref_p)
	unsigned EP;
	EP = 0;
	if (SchutzWurf(Spieler.In)
	  || (SAbenteurer & Spieler.Typ && SchutzWurf(Spieler.In)))
	{
		if (Zufall(100) > p.Chance1) {
			BeginOutput(); Print("#571#"); /* Falle! */
			FalleMerken(&p);   /* gefunden ist gefunden (Global.h) */
			if (SchutzWurf(Spieler.Ge)
			 || (SAbenteurer & Spieler.Typ && SchutzWurf(Spieler.Ge)))
			{
				if (Zufall(100) > p.Chance2) {
					Print("#572#"); /* Entschärft! */
					p.Art = 0;
					p.Flag &= ~FalleGemerkt;
					FalleFeldRaeumen(p.x, p.y);
					EP = 10 + Zufall(10 + p.Schaden * 6);
				}
			}
			EndOutput();
			Erfahrung(EP);
			return TRUE;
		}
	}
	return FALSE;
#undef p
}

static void FeldNennen(unsigned x, unsigned y);

/* "Falle suchen" (die Taste S, das Heldenmenue): findet sie eine, sagt
   SucheFalle es; sonst sagt sie, dass sie nichts fand, wie jedes Original
   (HASCS I "nichts!", HASCS II #573#). Bis zum 2026-11-17 nannte sie dann
   das Feld -- in HASCS I "Du siehst: Falle", und wer das las, hielt sie
   fuer gefunden (Lew Palm, Agadan). */
static void FalleSuchen(unsigned x, unsigned y)
{
	if (Near(x, y) && LevelParameter & Level[x][y].Spezial) {
		unsigned i = FindParameter(x, y);
		if (Parameter[i].Art == FFalle && SucheFalle(&Parameter[i]))
			return;
	}
	OutputText("#573#");
}

static void InfoFeld(unsigned x, unsigned y)
{
	unsigned i;

	if (Near(x, y) && LevelParameter & Level[x][y].Spezial) {
		i = FindParameter(x, y);
		if (Parameter[i].Art == FFalle) {
			if (SucheFalle(&Parameter[i]))
				return;
		} else if ((Parameter[i].Art == FDialog || Parameter[i].Art == FBild || Parameter[i].Art == FSound)) {
			if (Parameter[i].automatisch == 0) {
				if (Parameter[i].Art == FDialog) DoParameterDialog(Parameter[i].Nummer, &Parameter[i]);
				else if (Parameter[i].Art == FSound) PlaySoundN(Parameter[i].Nummer);
				else if (Parameter[i].Art == FBild) ShowPicture(Parameter[i].Nummer, TRUE);
				if (Parameter[i].Zaehler > 0) {
					Parameter[i].Zaehler--;
					if (Parameter[i].Zaehler == 0)
						Parameter[i].Art = 0;
				}
				return;
			}
		} else if (Parameter[i].Art == FTuerOffen) {
			Level[x][y].Feld = Parameter[i].SpriteZu;
			Parameter[i].Art = FTuerZu;
			OutputText("#543#"); /* Du schließt die Tür! */
			Rueckgabe = 3;
			return;
		}
	}
	FeldNennen(x, y);
}

static void FeldNennen(unsigned x, unsigned y)
{
	BeginOutput();
	Print("#700#"); Print(FeldNameGesehen(x, y));
	EndOutput();
}

/* Wie ein Spiel die Haltung einer Figur nennt, nach ihrem Status.
   Die Zuordnung ist die des Originals (HASCS_II.204/HASCSSPI.MOD:949-954);
   die Woerter gehoeren dem Spiel und stehen in Rules. Ein Status, den das
   Original nicht zuordnet -- 11..18, die acht Laufrichtungen, und alles
   ueber 1000 -- bekommt auch hier keines. */
/* Ob eine Figur etwas zu sagen hat: ein Dialog unter 1000 (darueber
   spricht sie von selbst, wenn sie den Helden sieht) und kein feindlicher
   Status 1. */
static int FigurRedet(unsigned i)
{
	return Monster[i].Sprich > 0 && Monster[i].Sprich < 1000
	    && Monster[i].Status > 1;
}

/* Friedlich ist eine Figur, die da ist (Status nicht 0), kein Generator
   (ab 1000) und nicht feindlich (MonsterAggressiv: 1, 7, 9). */
static int FigurFriedlich(unsigned i)
{
	return Monster[i].Status != 0 && Monster[i].Status < 1000
	    && !MonsterAggressiv(Monster[i].Status);
}

static char *MoodLabel(unsigned Status)
{
	if (MonsterAggressiv(Status)) return Rules.Mood[0];
	switch (Status) {
	case 2: case 6: case 10: return Rules.Mood[1];   /* neutral */
	case 4: case 8:          return Rules.Mood[2];   /* aengstlich */
	case 3: case 5:          return Rules.Mood[3];   /* bewegungslos */
	default:                 return "";
	}
}

/* Mit sprechen 0 nur beschrieben, nicht angesprochen (die Lupe). */
static void MonsterAnsehen(unsigned mx, unsigned my, int sprechen)
{
	unsigned i;
	i = FindMonster(mx, my);
	if (Monster[i].Status == 0) {
		if (LevelGegenstand & Level[mx][my].Spezial)
			InfoGegenstand(mx, my);
		else if (sprechen)
			InfoFeld(mx, my);
		else
			FeldNennen(mx, my);
	} else {
		int redet = sprechen && FigurRedet(i);
		BeginOutput();
		Print("#680#"); Print(Monster[i].Name); /* Du siehst: ... */
		Print(MoodLabel(Monster[i].Status));
		/* Eine Figur, die nichts (mehr) zu sagen hat, sagt wenigstens
		   das. HASCS I und II taten das in ihrer eigenen
		   Ansprechen-Handlung (HASCSSPI.MOD:534-536); HASCS IV hat
		   deren Aufgabe hier mituebernommen, also gehoert das Wort
		   auch hierher. Wo ein Spiel keines hat, bleibt es still. */
		if (sprechen && !redet) Print(Rules.TalkNoReaction);
		EndOutput();
		if (redet)
			DoMonsterDialog(Monster[i].Sprich, &Monster[i]);
	}
}

void InfoMonster(unsigned mx, unsigned my)
{
	MonsterAnsehen(mx, my, 1);
}

/**********************************************************************/

static int Beidhaendig(GegenstandTyp r)
{
	return r.KennNummer == GWaffe && (1 << 2) & r.Spezial;
}

void Nimm(unsigned number)
{
	int rfrei, lfrei; GegenstandTyp r;

	rfrei = Spieler.rechteHand.KennNummer == 0;
	lfrei = Spieler.linkeHand.KennNummer == 0;
	if (Beidhaendig(Spieler.rechteHand)) lfrei = FALSE;
	r = Spieler.Rucksack[number];
	switch (r.KennNummer) {
	case GRuestung:
		if (RuestungAnlegen(&r))
			Wegwerfen(number);
		break;
	case GRing:
		if (RingAnlegen(&r))
			Wegwerfen(number);
		break;
	default:
		if (!rfrei && !lfrei)
			OutputText("#712#");
		else if (Beidhaendig(r) && !(rfrei && lfrei))
			OutputText("#713#");
		else {
			if (rfrei) Spieler.rechteHand = r;
			else Spieler.linkeHand = r;
			Wegwerfen(number);
			if (r.KennNummer == GLicht)
				Spieler.Sichtweite = SetLightRange();
		}
	}
}

static void DoRucksack(void)
{
	unsigned  x,y,i; BITSET b; /*void *g;*/
	RucksackMaske(RucksackBenutzen, &i, &b);
	if (i >= 1 && i <= MaxRuck && (1 << 0) & b) { /* in die Hand nehmen */
		if ((Spieler.Rucksack[i].KennNummer != 0)) {
			Nimm(i);
			BildGeaendert();
		}
	} else if (i >= 1 && i <= MaxRuck && (1 << 1) & b) /* ablegen */
		if (Spieler.Rucksack[i].KennNummer) {
			int feld;
			BeginOutput(); Print("#720#"); /* Wohin ablegen... */
			WahlSetzen(WahlAblegen, -1);
			feld = GetButton(&x, &y);
			WahlSetzen(WahlKeine, -1);
			if (feld) /* dahin ablegen */
				if (Near(x, y))
					if (LegeGegenstand(x, y, Spieler.Rucksack[i])) {
						Wegwerfen(i);
						Print("#721#"); /* OK */
						EndOutput();
						return;
					}
			Print("#722#");
			EndOutput();
		}
}

void DoGegenstand(unsigned x, unsigned y)
{
	GegenstandTyp g;
	int aufgenommen;

	aufgenommen = NimmGegenstand(x, y, TRUE, &g);
	BeginOutput();
		Print("#322#");      /* Du findest: */
		PrintGegenstand(g);
	EndOutput();
	if (aufgenommen) {
		BildGeaendert();
	} else if (g.KennNummer == GNahrung)
		BildGeaendert();
	else
		OutputText("#335#"); /* Rucksack voll! */
}

static void Karte()
{
	if (LvlHasMap) KarteZeigen();
}

/**********************************************************************/

static int SpielerFrei(unsigned x, unsigned y)
{
	BITSET Spezial; /*unsigned i;*/
	Spezial = Felder[Level[x][y].Feld].Spezial;
	if (SReitet & Spieler.Status) /* reitet */
		return MonsterFrei(&Spieler.ReitTier, x, y);
	else if (LevelMonster & Level[x][y].Spezial)
		return FALSE;
	else if (FeldBegehbar & Spezial && FeldSumpf & Spezial)
		return Zufall(10) <= 5;
	else if (FeldBegehbar & Spezial)
		return TRUE;
	else if (FeldWasser & Spezial)
		return SSchwimmt & Spieler.Status;
	return FALSE;
}

static int IsMonster(unsigned x, unsigned y)
{
	unsigned i;
	if (LevelMonster & Level[x][y].Spezial) {
		i = FindMonster(x, y);
		return MonsterImmun & ~Monster[i].Spezial;
	}
	return FALSE;
}

static int IsGegenstand(unsigned x, unsigned y)
{
	return LevelGegenstand & Level[x][y].Spezial
		&& FeldBegehbar & Felder[Level[x][y].Feld].Spezial;
}

static int IsTuer(unsigned x, unsigned y)
{
	unsigned i;
	if (LevelParameter & Level[x][y].Spezial) {
		i = FindParameter(x, y);
		return Parameter[i].Art == FTuerZu || Parameter[i].Art == FTuerVerschlossen;
	}
	return FALSE;
}


/* Ein Klick auf ein reitbares Tier daneben, oder ein Schritt hinein (Lew
   Palm, 2026-10-21): gefragt, nicht angegriffen. Kann man es angreifen --
   es ist nicht immun, die Regel, nach der IsMonster einen Gegner erkennt
   --, waehlt man zwischen Aufsteigen und Angreifen; ein Boot fragt nur
   "Aufsteigen?". Aufgestiegen wird auf genau dieses Tier, ohne "Wohin?"
   (AufsitzZielSetzen). Nicht im Sattel -- dann ist es ein Gegner wie jeder
   --, und nur, wenn der Held es sieht: eine Frage verriete ein
   unsichtbares Tier. 1, wenn gefragt wurde. Die Texte gibt es nur hier,
   also Literale (Pitfall 28). */
static int ReitFrage(unsigned fx, unsigned fy)
{
	unsigned i, ja, nein, x;
	int angreifbar;
	if (SReitet & Spieler.Status || !MonsterGesehen(fx, fy)) return 0;
	i = FindMonster(fx, fy);
	if (i == 0 || !(MonsterReitbar & Monster[i].Spezial)) return 0;
	angreifbar = (MonsterImmun & Monster[i].Spezial) == 0;
	NewScreen(8, 7, 24, 9, "");
	(void)AddObject(2, 1, 20, 1, Monster[i].Name, Centered);
	(void)AddObject(2, 2, 20, 1, angreifbar
	                ? (TexteEnglisch ? "Mount or attack?" : "Aufsteigen oder angreifen?")
	                : (TexteEnglisch ? "Get on?" : "Aufsteigen?"), Centered);
	ja = AddObject(2, 4, 20, 1, TexteEnglisch ? "      Get on" : "    Aufsteigen",
	               BigText|Outlined|Exit);
	nein = AddObject(2, 6, 20, 1, angreifbar
	                 ? (TexteEnglisch ? "      Attack" : "     Angreifen")
	                 : (TexteEnglisch ? "        No" : "       Nein"),
	                 BigText|Outlined|Exit);
	/* Zurueck heisst beim Boot "Nein", sonst keins von beiden -- am
	   Handy mit dem Kreuz im Fenster. */
	ScreenZurueck(angreifbar ? ScreenOhneKnopf : nein);
	DrawScreen();
	x = HandleScreen();
	RestoreScreen();
	if (x == ja) {
		AufsitzZielSetzen(fx, fy);
		Besteigen();
	} else if (x == nein && angreifbar)
		NahAngriff(fx, fy);
	return 1;
}

/* Ein Tippen auf eine friedliche Figur daneben, oder ein Schritt hinein
   (Lew Palm, 2026-10-23): am Handy tippt man nur, und ein versehentlicher
   Angriff auf eine friedliche Figur ist nicht zurueckzunehmen. Spricht sie
   und ist immun, wird sie angesprochen; spricht sie und ist angreifbar,
   "Ansprechen / Angreifen"; spricht sie nicht, "Wirklich angreifen?".
   Bestaetigt angegriffen wird sie sofort feindlich (Status 1), auch wenn
   der Hieb danebengeht -- sonst fragte sie beim naechsten Mal wieder; ein
   Treffer taete dasselbe (HitMonster). Nur, was der Held sieht: eine Frage
   verriete eine unsichtbare Figur. Das Harmlose ist der erste Knopf, weil
   Return ihn waehlt. 1, wenn etwas geschah oder gefragt wurde. Literale,
   wie in ReitFrage (Pitfall 28). */
static int FriedlichFrage(unsigned fx, unsigned fy)
{
	unsigned i, harmlos, angriff, x;
	int redet;
	if (!MonsterGesehen(fx, fy)) return 0;
	i = FindMonster(fx, fy);
	if (i == 0 || !FigurFriedlich(i)) return 0;
	redet = FigurRedet(i);
	if (MonsterImmun & Monster[i].Spezial) {
		if (!redet) return 0;   /* kommt nicht voran, wie bisher */
		InfoMonster(fx, fy);
		return 1;
	}
	NewScreen(8, 7, 24, 9, "");
	(void)AddObject(2, 1, 20, 1, Monster[i].Name, Centered);
	(void)AddObject(2, 2, 20, 1, redet
	                ? (TexteEnglisch ? "Talk or attack?" : "Ansprechen oder angreifen?")
	                : (TexteEnglisch ? "Really attack?" : "Wirklich angreifen?"), Centered);
	harmlos = AddObject(2, 4, 20, 1, redet
	                    ? (TexteEnglisch ? "       Talk" : "    Ansprechen")
	                    : (TexteEnglisch ? "        No" : "       Nein"),
	                    BigText|Outlined|Exit);
	angriff = AddObject(2, 6, 20, 1,
	                    TexteEnglisch ? "      Attack" : "     Angreifen",
	                    BigText|Outlined|Exit);
	ScreenZurueck(redet ? ScreenOhneKnopf : harmlos);
	DrawScreen();
	x = HandleScreen();
	RestoreScreen();
	if (x == harmlos && redet)
		InfoMonster(fx, fy);
	else if (x == angriff) {
		Monster[i].Status = 1;
		NahAngriff(fx, fy);
	}
	return 1;
}

int FigurAnsprechenStattHinlaufen(unsigned vx, unsigned vy)
{
	unsigned fx, fy, i;
	if (vx > MaxSichtmal2 || vy > MaxSichtmal2 || NearSicht(vx, vy))
		return 0;
	SichtLevelUmrechnung(vx, vy, &fx, &fy);
	if (!MonsterGesehen(fx, fy)) return 0;
	i = FindMonster(fx, fy);
	return i != 0 && FigurFriedlich(i) && FigurRedet(i);
}

/* Die acht Nachbarn im Uhrzeigersinn ab oben, als Versatz der
   Sichtkachel, und wie ein Knopf die Tuer dort nennt. */
static const int HeldNachbar[8][2] = {
	{ 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 },
	{ 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }
};
static const char *const TuerRichtung[2][8] = {
	{ "Tür im Norden", "Tür im Nordosten", "Tür im Osten",
	  "Tür im Südosten", "Tür im Süden", "Tür im Südwesten",
	  "Tür im Westen", "Tür im Nordwesten" },
	{ "Door to the north", "Door to the north-east", "Door to the east",
	  "Door to the south-east", "Door to the south", "Door to the south-west",
	  "Door to the west", "Door to the north-west" }
};

/* Eine Tuer, die ein Rechtsklick schloesse: offen, neben dem Helden, und
   nichts darauf -- dort meinte er die Figur oder das Ding. */
static int OffeneTuerAn(unsigned vx, unsigned vy)
{
	unsigned x, y;
	SichtLevelUmrechnung(vx, vy, &x, &y);
	return ValidCoord(x, y)
	    && LevelParameter & Level[x][y].Spezial
	    && !((LevelMonster | LevelGegenstand) & Level[x][y].Spezial)
	    && Parameter[FindParameter(x, y)].Art == FTuerOffen;
}

/* Eine Figur daneben, die redet und die der Held sieht -- auch eine
   feindliche (Lew Palm, 2026-10-24: die Galgenvoegel in Agent des
   Herzogs wollen angesprochen werden). */
static int RedendeFigurAn(unsigned vx, unsigned vy)
{
	unsigned x, y, i;
	SichtLevelUmrechnung(vx, vy, &x, &y);
	if (!ValidCoord(x, y) || !MonsterGesehen(x, y)) return 0;
	i = FindMonster(x, y);
	return i != 0 && FigurRedet(i);
}

/* Die Texte gibt es nur hier, also Literale (Pitfall 28). Das Fenster
   waechst mit den Knoepfen; Zurueck ist nichts. Zuerst, wen er ansprechen
   kann -- das Harmlose vorn, Return waehlt es --, dann die Tueren, dann
   "Falle suchen" und "Warten". Eine Gruppe aus mehreren nennt jeden
   Knopf (die Figur beim Namen, die Tuer nach der Richtung) und hat eine
   Zeile darueber. */
BITSET HeldMenue(unsigned *vx, unsigned *vy)
{
	unsigned zielX[16], zielY[16], knopf[16], n = 0, figuren, tueren;
	unsigned k, i, h, x, z;
	unsigned falle, warten;
	int en = TexteEnglisch != 0;
	char *text[16];
	for (k = 0; k < 8; k++) {
		unsigned tx = (unsigned)((int)MaxSichtweite + HeldNachbar[k][0]);
		unsigned ty = (unsigned)((int)MaxSichtweite + HeldNachbar[k][1]);
		unsigned fx, fy;
		if (!RedendeFigurAn(tx, ty)) continue;
		SichtLevelUmrechnung(tx, ty, &fx, &fy);
		zielX[n] = tx; zielY[n] = ty;
		text[n] = Monster[FindMonster(fx, fy)].Name;
		n++;
	}
	figuren = n;
	for (k = 0; k < 8; k++) {
		unsigned tx = (unsigned)((int)MaxSichtweite + HeldNachbar[k][0]);
		unsigned ty = (unsigned)((int)MaxSichtweite + HeldNachbar[k][1]);
		if (!OffeneTuerAn(tx, ty)) continue;
		zielX[n] = tx; zielY[n] = ty;
		text[n] = (char *)TuerRichtung[en][k];
		n++;
	}
	tueren = n - figuren;
	h = 4 + 2 * (n + 2) + (figuren > 1) + (tueren > 1);
	NewScreen(8, (25 - h) / 2, 24, h, "");
	(void)AddObject(2, 1, 20, 1, en ? "What do you do?" : "Was tust du?", Centered);
	z = 3;
	if (figuren > 1)
		(void)AddObject(2, z++ - 1, 20, 1, en ? "Talk to whom?" : "Wen ansprechen?",
		                Centered);
	for (i = 0; i < figuren; i++, z += 2)
		knopf[i] = AddObject(2, z, 20, 1, figuren == 1
		                     ? (en ? "      Talk" : "   Ansprechen") : text[i],
		                     BigText|Outlined|Exit);
	if (tueren > 1)
		(void)AddObject(2, z++ - 1, 20, 1,
		                en ? "Close which door?" : "Welche Tür schließen?", Centered);
	for (; i < n; i++, z += 2)
		/* Eine Tuer heisst schliessen; mehrere nennen ihre Richtung. */
		knopf[i] = AddObject(2, z, 20, 1, tueren == 1
		                     ? (en ? "   Close door" : " Tür schließen") : text[i],
		                     BigText|Outlined|Exit);
	falle = AddObject(2, z, 20, 1,
	                  en ? "  Search trap" : "  Falle suchen", BigText|Outlined|Exit);
	warten = AddObject(2, z + 2, 20, 1,
	                   en ? "      Wait" : "     Warten", BigText|Outlined|Exit);
	ScreenZurueck(ScreenOhneKnopf);
	DrawScreen();
	x = HandleScreen();
	RestoreScreen();
	for (i = 0; i < n; i++)
		if (x == knopf[i]) {
			*vx = zielX[i]; *vy = zielY[i];
			return MausRechts | MausSicht;
		}
	if (x == warten) {
		*vx = *vy = MaxSichtweite;
		return MausLinks | MausSicht;
	}
	if (x == falle)
		return FalleSuchenFragen(vx, vy);
	return 0;
}

BITSET FalleSuchenFragen(unsigned *vx, unsigned *vy)
{
	unsigned fx, fy;
	OutputText(TexteEnglisch ? "Where do you search?" : "Wo suchst du?");
	if (GetButton(&fx, &fy) && Near(fx, fy)
	 && LevelSichtUmrechnung(fx, fy, vx, vy))
		return MausRechts | MausSicht | MausSuchen;
	return 0;
}

BITSET TuerSchliessenTaste(unsigned *vx, unsigned *vy)
{
	unsigned k, n = 0, tx = 0, ty = 0;
	for (k = 0; k < 8; k++) {
		unsigned x = (unsigned)((int)MaxSichtweite + HeldNachbar[k][0]);
		unsigned y = (unsigned)((int)MaxSichtweite + HeldNachbar[k][1]);
		if (OffeneTuerAn(x, y)) { n++; tx = x; ty = y; }
	}
	if (n == 1) {
		*vx = tx; *vy = ty;
		return MausRechts | MausSicht;
	}
	if (n > 1) return HeldMenue(vx, vy);
	OutputText(TexteEnglisch ? "There is no open door beside you."
	                         : "Neben dir ist keine offene T\xc3\xbcr.");
	return 0;
}

/* Wen A ansprechen kann: eine Figur, die er sieht und die etwas zu sagen
   hat -- auch eine feindliche, wie mit dem Mund. */
static int Ansprechbar(unsigned x, unsigned y)
{
	unsigned i;
	if (!ValidCoord(x, y) || !MonsterGesehen(x, y)) return 0;
	i = FindMonster(x, y);
	return i != 0 && Monster[i].Status != 0 && Monster[i].Status < 1000
	    && Monster[i].Sprich > 0 && Monster[i].Sprich < 1000;
}

BITSET AnsprechenTaste(unsigned *vx, unsigned *vy, unsigned *zahl)
{
	unsigned x, y, n = 0, tx = 0, ty = 0;
	for (y = 0; y <= MaxSichtmal2; y++)
		for (x = 0; x <= MaxSichtmal2; x++) {
			unsigned fx, fy;
			if (x == MaxSichtweite && y == MaxSichtweite) continue;
			if (!(LevelMonster & SichtBereich[x][y].Spezial)) continue;
			SichtLevelUmrechnung(x, y, &fx, &fy);
			if (!Ansprechbar(fx, fy)) continue;
			n++; tx = x; ty = y;
		}
	*zahl = n;
	if (n == 1) {
		*vx = tx; *vy = ty;
		return MausRechts | MausSicht | MausSprechen;
	}
	if (n == 0)
		OutputText(TexteEnglisch ? "Nobody here wants to talk."
		                         : "Hier ist niemand, der redet.");
	return 0;
}

GegenstandTyp *SchussHand(int *teil)
{
	if (Spieler.rechteHand.KennNummer == GWaffe
	 && (1 << 1) & Spieler.rechteHand.Spezial) {
		*teil = AnzHandRechts;
		return &Spieler.rechteHand;
	}
	if (Spieler.linkeHand.KennNummer == GWaffe
	 && (1 << 1) & Spieler.linkeHand.Spezial) {
		*teil = AnzHandLinks;
		return &Spieler.linkeHand;
	}
	return NULL;
}

/* Was art an einer Sichtkachel als Ziel nimmt: die Gruppe (0 zuerst), -1
   fuer nichts. */
/* Welche Sichtkacheln das Fenster zeigt: nur dort gibt es Ziele und
   steht das Kreuz -- eine Nummer auf etwas, das man nicht sieht, waere
   ein Raetsel. */
static void ZielRahmen(int *x0, int *x1, int *y0, int *y1)
{
	LayoutTyp l;
	LayoutJetzt(&l);
	*x0 = (int)l.weltVonX; *x1 = (int)(l.weltVonX + l.weltSpalten) - 1;
	*y0 = (int)l.weltVonY; *y1 = (int)(l.weltVonY + l.weltZeilen) - 1;
	if (*x0 < 0) *x0 = 0;
	if (*y0 < 0) *y0 = 0;
	if (*x1 > (int)MaxSichtmal2 || l.weltSpalten == 0) *x1 = (int)MaxSichtmal2;
	if (*y1 > (int)MaxSichtmal2 || l.weltZeilen == 0) *y1 = (int)MaxSichtmal2;
}

static int ZielGruppe(int art, unsigned vx, unsigned vy)
{
	unsigned fx, fy, sp = SichtBereich[vx][vy].Spezial, i;
	SichtLevelUmrechnung(vx, vy, &fx, &fy);
	if (!ValidCoord(fx, fy)) return -1;
	if (LevelMonster & sp && MonsterGesehen(fx, fy)) {
		i = FindMonster(fx, fy);
		if (i == 0 || Monster[i].Status == 0 || Monster[i].Status >= 1000)
			return -1;
		switch (art) {
		case ZielSchuss:     return MonsterAggressiv(Monster[i].Status) ? 0 : 1;
		case ZielAnsprechen: return Ansprechbar(fx, fy) ? 0 : -1;
		case ZielAnsehen:    return 0;
		default:             return -1;
		}
	}
	if (art == ZielAnsehen && LevelGegenstand & sp && LevelSichtbar & sp)
		return 1;
	if (art == ZielGehen && LevelBekannt & sp) {
		if (LevelParameter & sp) {
			switch (Parameter[FindParameter(fx, fy)].Art) {
			case FLeiterBeide: case FLeiterHoch: case FLeiterRunter:
				return 0;
			case FTuerOffen: case FTuerZu: case FTuerVerschlossen:
				return 1;
			default: break;
			}
		}
		if (LevelGegenstand & sp) return 2;
	}
	return -1;
}

unsigned ZieleSammeln(int art, unsigned *vx, unsigned *vy, unsigned max)
{
	unsigned x, y, n = 0, i;
	int rang[64], neu, x0, x1, y0, y1;
	if (max == 0) return 0;
	ZielRahmen(&x0, &x1, &y0, &y1);
	for (y = (unsigned)y0; y <= (unsigned)y1; y++)
		for (x = (unsigned)x0; x <= (unsigned)x1; x++) {
			int g, dx, dy, d;
			if (x == MaxSichtweite && y == MaxSichtweite) continue;
			g = ZielGruppe(art, x, y);
			if (g < 0) continue;
			dx = (int)x - (int)MaxSichtweite;
			dy = (int)y - (int)MaxSichtweite;
			d = ABS(dx) > ABS(dy) ? ABS(dx) : ABS(dy);
			/* Gruppe, dann Entfernung; die Reihenfolge der Schleife
			   ordnet gleich weite von oben nach unten. */
			neu = g * 1000 + d;
			if (n >= max || n >= 64) {
				if (neu >= rang[n - 1]) continue;
				n--;   /* das letzte weicht */
			}
			for (i = n; i > 0 && rang[i - 1] > neu; i--) {
				rang[i] = rang[i - 1]; vx[i] = vx[i - 1]; vy[i] = vy[i - 1];
			}
			rang[i] = neu; vx[i] = x; vy[i] = y;
			n++;
		}
	return n;
}

static int ZielVorigDa;
static unsigned ZielVorigX, ZielVorigY;

void ZielVergessen(void) { ZielVorigDa = 0; }

static void ZielBildSetzen(int art, int kx, int ky, const unsigned *zx,
                           const unsigned *zy, unsigned n)
{
	unsigned i;
	ZielBild.aktiv = 1;
	ZielBild.art = art;
	ZielBild.kx = kx; ZielBild.ky = ky;
	ZielBild.n = n < ZielMarkenMax ? n : ZielMarkenMax;
	for (i = 0; i < ZielBild.n; i++) {
		ZielBild.vx[i] = (int)zx[i]; ZielBild.vy[i] = (int)zy[i];
	}
	BildGeaendert();
}

int ZielWaehlen(int art, char taste, unsigned *vx, unsigned *vy)
{
	unsigned zx[64], zy[64], n, k = 0, i;
	int cx = (int)MaxSichtweite, cy = (int)MaxSichtweite, genommen = -1;
	n = ZieleSammeln(art, zx, zy, 64);
	if (n) {
		if (art == ZielSchuss && ZielVorigDa)
			for (i = 0; i < n; i++) {
				unsigned fx, fy;
				SichtLevelUmrechnung(zx[i], zy[i], &fx, &fy);
				if (fx == ZielVorigX && fy == ZielVorigY) { k = i; break; }
			}
		cx = (int)zx[k]; cy = (int)zy[k];
	}
	OutputText(TexteEnglisch
	           ? "1-9 picks, Tab next, arrows move, Return takes, Esc back."
	           : "1-9 w\xc3\xa4hlt, Tab weiter, Pfeile frei, Return nimmt, Esc zur\xc3\xbc""ck.");
	while (genommen < 0) {
		unsigned x, y;
		BITSET b;
		char ch;
		ZielBildSetzen(art, cx, cy, zx, zy, n);
		WaitInput(&x, &y, &b, &ch, -1);
		if (b) {
			unsigned tx, ty;
			if (!(MausLinks & b)) genommen = 0;
			else if (KlickSichtkachel(x / 16 * 16, y / 16 * 16, &tx, &ty)) {
				cx = (int)tx; cy = (int)ty; genommen = 1;
			}
			continue;
		}
		if (ch == 27 || ch == ZurueckTaste) genommen = 0;
		else if (ch == '\r' || (taste && CAP(ch) == CAP(taste))) genommen = 1;
		else if (ch == '\t') {
			if (n) {
				k = TasteUmschalt ? (k + n - 1) % n : (k + 1) % n;
				cx = (int)zx[k]; cy = (int)zy[k];
			}
		} else if (ch >= '1' && ch <= '9') {
			if (TastePfeil || TasteZiffernblock) {
				/* Eine Richtung: das Kreuz frei, mit Umschalt fuenf. */
				int d = ch - '0', s = TasteUmschalt ? 5 : 1;
				int x0, x1, y0, y1;
				ZielRahmen(&x0, &x1, &y0, &y1);
				cx += s * ((d - 1) % 3 - 1);
				cy -= s * ((d - 1) / 3 - 1);
				if (cx < x0) cx = x0;
				if (cy < y0) cy = y0;
				if (cx > x1) cx = x1;
				if (cy > y1) cy = y1;
			} else if ((unsigned)(ch - '1') < n
			        && (unsigned)(ch - '1') < ZielMarkenMax) {
				k = (unsigned)(ch - '1');
				cx = (int)zx[k]; cy = (int)zy[k];
				genommen = 1;
			}
		}
	}
	ZielBild.aktiv = 0;
	BildGeaendert();
	if (!genommen) return 0;
	*vx = (unsigned)cx; *vy = (unsigned)cy;
	if (art == ZielSchuss) {
		unsigned fx, fy;
		SichtLevelUmrechnung(*vx, *vy, &fx, &fy);
		if (ValidCoord(fx, fy) && MonsterGesehen(fx, fy)) {
			ZielVorigDa = 1; ZielVorigX = fx; ZielVorigY = fy;
		}
	}
	return 1;
}

unsigned SpielerBewegung(unsigned x, unsigned y, BITSET t)
{
    unsigned /*i,*/ ix, iy, fx, fy;
    /*BITSET b;*/
    /*char ch;*/
    /*int NichtFrei;*/

    unsigned vx = 0, vy = 0;
    int welt;

    Rueckgabe = 0;

    if (SBetrunken & Spieler.Status && Zufall(10) <= 5) { /* betrunken */
        x = Zufall(23);
        y = Zufall(23);
        t = (1<<0);
    }

    /* Ein Klick auf die Welt, als Sichtkachel: entweder kommt er schon so
       (MausSicht, L6), oder er traf eine Kachel des alten Schirms. */
    if (MausSicht & t) {
        vx = x; vy = y;
        welt = vx <= MaxSichtmal2 && vy <= MaxSichtmal2;
    } else
        welt = x < 24 && y < 24 && SchirmAufSicht(x, y, &vx, &vy);

    if (welt && (1 << 0) & t) { /* Bewegung */
        ix = MaxSichtweite;
        iy = MaxSichtweite;
        if (vx > MaxSichtweite)
            ix++;
        else if (vx < MaxSichtweite)
            ix--;
        if (vy > MaxSichtweite)
            iy++;
        else if (vy < MaxSichtweite)
            iy--;
        SichtLevelUmrechnung(ix, iy, &fx, &fy);

        if (NearSicht(vx, vy) && ReitFrage(fx, fy))
            ; /* aufgestiegen, angegriffen oder nichts */
        else if (NearSicht(vx, vy) && FriedlichFrage(fx, fy))
            ; /* angesprochen, angegriffen oder nichts */
        else if (NearSicht(vx, vy) && IsMonster(fx, fy))
            NahAngriff(fx, fy); /* Nahkampf */
        else if (NearSicht(vx, vy) && IsGegenstand(fx, fy))
            DoGegenstand(fx, fy);
        else if (SpielerFrei(fx,fy)) { /* Bewegung */
            Rueckgabe = 1;
            /* Das Reittier steht unter dem Reiter, also kommt es mit.
               Das Original setzt beide in derselben Verzweigung
               (HASCS_II.204/HASCSSPI.MOD:1120-1124); hier stand nur der
               Spieler, und das Tier blieb auf der Kachel zurueck, auf der
               aufgestiegen wurde. Sichtbar wird das an MonsterFrei: dessen
               Randsperre nimmt die Figur aus, auf welcher der Spieler
               sitzt, und diese Ausnahme erkennt sie an den Koordinaten.
               Eine Schiffsreise endete darum vor dem Randstreifen mit
               "Du kommst nicht voran." -- gemeldet aus Agent des
               Herzogs. */
            if (SReitet & Spieler.Status) {
                Spieler.ReitTier.x = fx;
                Spieler.ReitTier.y = fy;
            }
            Spieler.x = fx; Spieler.y = fy;
        } else if (IsTuer(fx, fy))
            TuerOeffnen(fx, fy);
        else {
            if (FeldSumpf & Felder[Level[fx][fy].Feld].Spezial)
                OutputText("#731#");
            else
                OutputText("#730#");
        }

    } else if (welt && (1 << 1) & t) /* Info */
	{
            ix = vx; iy = vy;
            SichtLevelUmrechnung(ix, iy, &fx, &fy);

            /* Der Mund spricht nur eine Figur an, die der Held sieht --
               ein Schild liest er nicht, und eine unsichtbare Figur
               verriete er (Lew Palm, 2026-10-24). */
            if (MausSuchen & t) {
                FalleSuchen(fx, fy);
            } else if (MausSprechen & t) {
                if (MonsterGesehen(fx, fy))
                    MonsterAnsehen(fx, fy, 1);
                else
                    OutputText(TexteEnglisch ? "There is nobody there."
                                             : "Dort ist niemand.");
            } else if (LevelBekannt & SichtBereich[ix][iy].Spezial) {
                if (LevelMonster & Level[fx][fy].Spezial)
                    MonsterAnsehen(fx, fy, !(MausAnsehen & t));
                else if (LevelGegenstand & Level[fx][ fy].Spezial)
                    InfoGegenstand(fx, fy);
                else if (MausAnsehen & t)
                    FeldNennen(fx, fy);
                else
                    InfoFeld(fx, fy);
            }

	} else if (!(MausSicht & t) && MenueFeldBei(x, y) >= 0 && (1 << 0) & t) /* Menü */
	{
            /* Welches Feld, entscheidet die Geometrie aus dem
               Layout-Block -- nicht eine zweite Zahlenreihe neben der,
               mit der die Anzeige zeichnet. */
            switch (MenueFeldBei(x, y)) {
            case 0: LeiterBenutz(TRUE); break;   /* hoch */
            case 1: LeiterBenutz(FALSE); break;  /* runter */
            case 2: Besteigen(); break;
            case 3: DoRucksack(); break;
            case 4: Karte(); break;
            case 5: Ausruhen(); break;
            case 6: if (DiskScreen()) Rueckgabe = 2; /* Quit */
            }
	} else if (!(MausSicht & t) && x >= PanelSpalte
	        && (y == HandRechtsZeile || y == HandLinksZeile
	         || y == RuestungZeile || y == RingZeile)) {
        /* Links fragt, was damit geschehen soll (HandMenue, 2026-10-24);
           rechts ist der Weg des Originals: wohin ablegen. */
        GegenstandTyp *g = y == HandRechtsZeile ? &Spieler.rechteHand
                         : y == HandLinksZeile ? &Spieler.linkeHand
                         : y == RuestungZeile ? &Spieler.Ruestung : &Spieler.Ring;
        int teil = y == HandRechtsZeile ? AnzHandRechts
                 : y == HandLinksZeile ? AnzHandLinks
                 : y == RuestungZeile ? AnzRuestung : AnzRing;
        if ((1 << 0) & t)
            HandMenue(g, teil);
        else if ((1 << 1) & t)
            LegeAb(g, AblegenFragen, teil);
    }

    return Rueckgabe;
}

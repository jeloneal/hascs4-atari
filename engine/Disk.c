/* Disk — file I/O, encryption, level and player load/save */
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <cjson/cJSON.h>
#include "Native.h"
#include "compat.h"
#include "Charset.h"
#include "Disk.h"

/* HASCS Importe */
#include "Global.h"
#include "Graphics.h"
#include "System.h"
#include "Output.h"
#include "GameScanner.h"
#include "MonsterWerte.h"
#include "Screen.h"

/* Definitions of the globals Disk.h declares.
 * Every header declares these extern; this is where they live. */
unsigned VersionsNummer, BenutzerNummer;
int NewSprites;
char DiaPath[PfadLaenge], MapPath[PfadLaenge], PlaPath[PfadLaenge],
	PrgPath[PfadLaenge], TextEditor[PfadLaenge], IniFile[PfadLaenge],
	InsPath[PfadLaenge];
V1WaffenTyp V1Waffen[100];
V1RuestTyp V1Ruestungen[100];
V1ItemRec V1Items[201];
FmtTyp Fmt;


#define BufferSize 40000

/* Forward declarations */
static int IsJSONSave(char *path);

/* Inscription system (Inschriften) — HASCS I narrative texts.
   MaxInschrift and these two live in Disk.h now. */
char Inschrift[MaxInschrift + 2][60 * Utf8ProZeichen + 1]; /* 1-based indexing */
unsigned InschriftZeilenZahl;


typedef char *CharPtr;

static char LevelPars[100];

String60Typ LastSprites;
String60Typ LastDat;

unsigned long ZufallsZahl;
static unsigned LevelVersion;
/* Traegt der zuletzt gelesene Kopf HASCS IIs zehn Woerter (Lowbyte bei
   30+x, Hochbyte bei 40+x, mit HASCS IIs Bedeutungen)? Fuer HASCS I und
   II immer, fuer HASCS III nur vor Version 10 -- siehe AuswertLevelPars. */
int LevelKopfAlt;
int V1DatLoaded; /* Set by LoadOrSaveDat when 9400-byte V1 DAT is loaded */

static char *Buffer;

unsigned long LevelPruefsummenFehler;

/* Fehlermeldung *********************************************************/

static void Fehler(char msg[], char file[])
{
	char s[PfadMeldungLaenge];
	Concat(s, msg, file);
	Error(s, 0);
}


/* Kodierung *************************************************************/

unsigned PseudoZufall(unsigned n)
{
	ZufallsZahl = (ZufallsZahl * 153 + 97) % 16777216;
	return ZufallsZahl % (long)n + 1;
}

void WriteBlock(int handle, unsigned anzahl, CharPtr a)
{
	unsigned i;
	unsigned long count, pruef, start;
	if (anzahl == 0) return;
	pruef = 0;
	/* Unspecified order, but that's okay here --rtc */
	ZufallsZahl = ((long)(Zufall(256)-1)*256+(long)(Zufall(256)-1))*256+
		(long)(Zufall(256)-1);
	start = ZufallsZahl; /* Startwert */
	for (i = 0; i <= anzahl-1; i++) {
		pruef = (pruef * 3 + (unsigned long)*a) % 65536;
		Buffer[i] = ((unsigned)*a++ + PseudoZufall(256)) % 256;
	}
	Buffer[anzahl]   = start / 65536;
	Buffer[anzahl+1] = (start % 65536) / 256;
	Buffer[anzahl+2] = start % 256;
	Buffer[anzahl+3] = pruef / 256;
	Buffer[anzahl+4] = pruef % 256;
	count = (long)anzahl + 5;
	WriteFile(handle, count, Buffer);
}

/* Ob der letzte ReadBlock gelesen und entschluesselt hat, nur die
   Pruefsumme nicht stimmte. FileError allein sagt das nicht: es steht
   ebenso, wenn die Datei zu kurz war und nichts entschluesselt wurde --
   und nur im ersten Fall gibt es etwas, das man noch nehmen kann. */
static int BlockPruefsummeFalsch;

void ReadBlock(int handle, unsigned anzahl, CharPtr a)
{
	unsigned i;
	unsigned long count, pruef, test;
	BlockPruefsummeFalsch = FALSE;
	if (anzahl == 0) return;
	pruef = 0;
	count = (long)anzahl + 5;
	ReadFile(handle, count, Buffer);
	if (FileError) return;
	ZufallsZahl = (long)Buffer[anzahl] * 65536 +
		(long)Buffer[anzahl+1] * 256 +
		(long)Buffer[anzahl+2];
	test = (long)Buffer[anzahl+3] * 256 +
		(long)Buffer[anzahl+4];
	for (i = 0; i <= anzahl-1; i++) {
		*a = ((unsigned)Buffer[i] + 256 - PseudoZufall(256)) % 256;
		pruef = (pruef * 3 + (unsigned long)*a++) % 65536;
	}
	if (test != pruef && !Editor) {
		BlockPruefsummeFalsch = TRUE;
		FileError = TRUE;
		return;
	}
}

static unsigned char V1Secret[] = {
	0xC1, 0x61, 0x4B, 0x21,
	0xB7, 0xC9, 0x80, 0x41,
	0x4E, 0x32, 0x24, 0x3C,
	0x3F, 0xE4, 0x92, 0x00
};

void V1CodeBuffer(unsigned code, unsigned long size, CharPtr Buffer)
{
	unsigned char *p;

	if (code >= sizeof V1Secret)
		code = 0;
	p = V1Secret + code % (sizeof V1Secret - 1);
	while (size) {
		*Buffer = (*Buffer + *p++)%256;
		Buffer++;
		if (*p == '\0')
			p = V1Secret;
		size--;
	}
}

void V1DecodeBuffer(unsigned code, unsigned long size, CharPtr Buffer)
{
	unsigned char *p;

	if (code >= sizeof V1Secret)
		code = 0;
	p = V1Secret + code % (sizeof V1Secret - 1);
	while (size) {
		*Buffer = (*Buffer - *p++)%256;
		Buffer++;
		if (*p == '\0')
			p = V1Secret;
		size--;
	}
}

void V1DecodeFile(unsigned code, char *s, char *t)
{
	int f;
	char *p;
	unsigned long l;
	l = FileLength(s); if (l == 0) return;
	f = OpenFile(s);
	if (FileError)
		return;
	/* So gross wie die Datei, nicht BufferSize: GetBuffer liefert, was
	   der Systempuffer gerade hat, und eine groessere Datei schrieb
	   dahinter (Review, Verdacht 6 -- unter ASan belegt). */
	p = GetBuffer(l);
	ReadFile(f, l, p);
	CloseFile(f);

	V1DecodeBuffer(code, l, p);

	f = CreateFile(t); WriteFile(f, l, p); CloseFile(f);
}

/* Serialisierung ********************************************************/

/*
 * Fill the format record for a generation.
 *
 * Everything here is a statement about bytes in a file, checkable against the
 * files themselves -- which is what test_fmt_bank_size_divides_every_sprite_file
 * does for the sprite geometry.
 */
void FmtInit(HASCSVersion v)
{
	memset(&Fmt, 0, sizeof Fmt);
	/* Bis ein Kopf gelesen ist, gilt das Layout der Generation -- nicht
	   das des Levels, das ein anderes Spiel zuletzt las. */
	LevelKopfAlt = (v != HASCS_VERSION_III);

	if (v == HASCS_VERSION_I) {
		/* 3 banks of 80; the third is the system bank, which the port
		   does not take -- ReserveScreen expects the HASCS III
		   ornamental borders at indices 25-32, and the bootstrapped
		   ones are already there. */
		Fmt.SpriteBankSize  = 80;
		Fmt.SpriteBankCount = 2;
		/* ... ausser den vier Helden: das Original zeichnet den Spieler
		   mit SystemSprite[10+Spieler.Typ] (HASCS.MOD:144) und die
		   Klassen der Maske mit 10-13 (HASCSCHA.MOD:68-71). */
		Fmt.HeldenBank = 2;
		Fmt.HeldenVon  = 10;
		Fmt.HeldenBis  = 13;
		Fmt.ItemsUseTerrainBank = TRUE;
		Fmt.ZaehlerInP4 = TRUE;
	} else {
		/* 160 per bank. HASCS II files hold three and the fourth read
		   is an expected EOF; HASCS III holds four. */
		Fmt.SpriteBankSize  = 160;
		Fmt.SpriteBankCount = 4;
		Fmt.ItemsUseTerrainBank = FALSE;
		Fmt.ZaehlerInP4 = FALSE;
	}

	/* HASCSGLO.DEF:211 -- four BOOLEANs plus a padding byte where the
	   later record keeps Flags and Dialog as words. */
	Fmt.ItemFlagsAsBooleans = (v == HASCS_VERSION_II);
	Fmt.ItemWorteHascsII = (v == HASCS_VERSION_II);

	/* HASCSGLO.MOD:757-782 against HASCSSPI.I -- see FmtTyp. */
	Fmt.OldItemCatalogue = (v != HASCS_VERSION_III);
	Fmt.ScrollDoorFieldsFixed = (v == HASCS_VERSION_I);
	Fmt.StatusBitsV2 = (v != HASCS_VERSION_III);

	/* HASCSGLO.DEF:273 against HASCSGLO.DUP:242 -- see FmtTyp. */
	Fmt.MonsterStatusHasTyp = (v == HASCS_VERSION_III);

	Fmt.SpezialV3Layout    = (v == HASCS_VERSION_III);
	Fmt.AutoDialogSlot     = (v == HASCS_VERSION_III) ? 2 : 9;

	Fmt.TokenizedDialogs      = (v == HASCS_VERSION_III);
	Fmt.V1PlaintextFieldOrder = (v == HASCS_VERSION_I);
}

/* Die Phiolen der beiden alten Generationen, in die Zaehlung von HASCS IV.
 *
 * HASCS I und II zaehlen gleich (HASCS_I.2_0/HASCSGLO.MOD:778-784 und
 * HASCS_II.204/HASCSSPI.MOD:795-830): 1 Heilung, 2 Verschwinden,
 * 3 Versteinern, 4 Kraft, 5 Todeshauch, 6 Vinum, 7 Gift, 8 Magisch.
 * HASCS III hat umnummeriert (HASCSIII/250295/HASCSSPI.I:636-646):
 * 1 Heilung, 2 Gift, 3 Status setzen, 4 Status loeschen, 5 Todeshauch.
 * Vier der alten acht sind Statuszustaende und werden deshalb zur 3 mit dem
 * passenden Bit -- HASCS I schreibt denselben Zustand als Zahl, HASCS II
 * als Bit einer ganz anderen Nummerierung, und beides endet hier gleich. */
static void PhioleAufloesen(GegenstandTyp *g)
{
	unsigned w = g->PhioleWirkung;
	switch (g->Phiole) {
	case 1: g->WirkArt = 1; g->WirkWert = w; break;           /* Heilung */
	/* Jeder Trank hat seine eigene Meldung (HASCSSPI.MOD:800-830). Der
	   gemeinsame Handler druckte fuer jede Statusaenderung #651#, was in
	   HASCS III "Du wirst verzaubert!" heisst und in HASCS I/II "Du wirst
	   unsichtbar!" -- also meldete auch der Wein Unsichtbarkeit. */
	case 2: g->WirkArt = 3; g->WirkWert = SUnsichtbar;
		g->WirkText = 651; break;
	case 3: g->WirkArt = 3; g->WirkWert = SVersteinert;
		g->WirkText = 652; break;
	case 4: g->WirkArt = 3; g->WirkWert = SKraft;
		g->WirkText = 653; break;
	case 5: g->WirkArt = 5; g->WirkWert = w; break;           /* Todeshauch */
	case 6: g->WirkArt = 3; g->WirkWert = SBetrunken;
		g->WirkText = 655; break;
	case 7: g->WirkArt = 2; g->WirkWert = w; break;           /* Gift */
	case 8: g->WirkArt = 3; g->WirkWert = SMagisch;
		g->WirkText = WirkTextStumm; break;
	default: g->WirkArt = 0; g->WirkWert = 0; break;
	}
}

/* Die Pergamente der beiden alten Generationen, in die Zaehlung von HASCS IV.
 *
 * HASCS III hat Pergament und Phiole zu einem Katalog verschmolzen --
 * NimmPergament ruft dort NimmPhiole (HASCSIII/250295/HASCSSPI.I:684-688) --
 * und HASCS IV tut es ihm nach. HASCS I und II fuehren dagegen einen eigenen
 * Katalog von zwoelf Rollen (HASCSGLO.MOD:766-777), von denen sechs im
 * HASCS-III-Katalog kein Gegenstueck haben. Die sechs sind die Codes 12 bis
 * 16, die HASCS IV ergaenzt; die anderen sechs treffen auf Vorhandenes. */
static void PergamentAufloesen(GegenstandTyp *g)
{
	unsigned w = g->PergamentWirkung;
	switch (g->Pergament) {
	case 1:  g->WirkArt = 6;                           /* Erkenntnis */
		 /* Das Original setzt genau ein Bit und liest den Wert der
		    Rolle dabei gar nicht: `Erkannt := TRUE`
		    (HASCS_II.204/HASCSSPI.MOD:693-695). HASCS III fuehrt die
		    Erkenntnis dagegen als "setze diese Flags" mit einer Maske
		    in der Datei -- also traegt der Lader die Maske nach, die
		    die alte Generation meint. */
		 g->WirkWert = GErkannt; break;
	case 2:  g->WirkArt = 8;  g->WirkWert = w; break;  /* Erweckung */
	case 3:  g->WirkArt = 9;                           /* Teleport:
		 irgendwohin im Level (HASCS_I.2_0/HASCSSPI.MOD:466), nicht
		 im Umkreis des zweiten Werts, den Kirchner nie liest -- in
		 Eritra 0, und der Held blieb stehen (Lew Palm, 2026-10-17) */
		 g->WirkWert = TeleportUeberall; break;
	case 4:  g->WirkArt = 3;  g->WirkWert = SSchild;   /* HASCSSPI.MOD:739 */
		 g->WirkText = 634; break;
	case 5:  g->WirkArt = 17; g->WirkWert = w; break;  /* Licht, mit
		    eigenen Meldungen: HASCS I und II sagen, ob es heller
		    oder dunkler wird (HASCSSPI.MOD:744-748), HASCS III
		    druckt seine eine. Das ist ein Unterschied im
		    Verhalten, nicht nur in einem Wort, und deshalb eine
		    eigene Wirkungsart statt eines zweiten Textfeldes. */
	case 6:  g->WirkArt = 12; g->WirkWert = w; break;  /* Macht */
	case 7:  g->WirkArt = 13; g->WirkWert = 0; break;  /* Bannen */
	case 8:  g->WirkArt = 11; g->WirkWert = w; break;  /* Vision */
	case 9:  g->WirkArt = 14;                          /* Z-Schluessel */
		 g->WirkWert = Fmt.ScrollDoorFieldsFixed ? 18 : w; break;
	case 10: g->WirkArt = 15;                          /* Z-Schloss */
		 g->WirkWert = Fmt.ScrollDoorFieldsFixed ? 15 : w; break;
	case 11: g->WirkArt = 16;                          /* Magiewaffe */
		 g->WirkWert = Fmt.ScrollDoorFieldsFixed ? GWaffe : w; break;
	case 12: g->WirkArt = 16; g->WirkWert = GRuestung; break;
	default: g->WirkArt = 0; g->WirkWert = 0; break;
	}
}

/* Die Zauberstaebe der beiden alten Generationen, in die Zaehlung von
 * HASCS IV. HASCS I und II zaehlen gleich (HASCSGLO.MOD:762-766 und
 * HASCS_II.204/HASCSSPI.MOD:642-665): 1 Feuerkugel, 2 Metamorph, 3 Schlaf,
 * 4 Furcht, 5 Teleport, 6 ein beliebiger Status. HASCS III zaehlt anders
 * und feiner -- Schaden, Status, Spezialbits setzen und loeschen, drei
 * Kampfwerte senken, versetzen, ansprechen -- und Schlaf und Furcht sind
 * dort nur zwei Werte des Status. Metamorph hat dort kein Gegenstueck; das
 * ist der Code 11, den HASCS IV ergaenzt. */
static void ZauberstabAufloesen(GegenstandTyp *g)
{
	unsigned w = g->ZStabWirkung;
	switch (g->Zauberstab) {
	case 1: g->WirkArt = 1;  g->WirkWert = w; break;  /* Feuerkugel */
	case 2: g->WirkArt = 11; g->WirkWert = 0; break;  /* Metamorph */
	case 3: g->WirkArt = 2;  g->WirkWert = 3; break;  /* Schlaf */
	case 4: g->WirkArt = 2;  g->WirkWert = 4; break;  /* Furcht */
	case 5: g->WirkArt = 8;  g->WirkWert = TeleportUeberall; break;
		/* Teleport: irgendwohin im Level, wie die Rolle
		   (HASCS_I.2_0/HASCSSPI.MOD:405-411, HASCS_II.204/HASCSSPI.MOD:
		   655-661) -- bis 2026-10-17 ein Umkreis von hoechstens 5 */
	case 6: g->WirkArt = 2;  g->WirkWert = w; break;  /* Status */
	default: g->WirkArt = 0; g->WirkWert = 0; break;
	}
}

/* Eine Rolle eines alten Spiels, wie ein Spielstand sie traegt: ihre
   Wirkung ist aus der alten Art abgeleitet und aendert sich im Spiel nie.
   Neu gerechnet, weil die Ableitung sich geaendert hat -- bis 2026-10-17
   war die Teleport-Rolle ein Radius 0 (Lew Palm, Eritra). Nicht in einem
   nativen Spiel: dort koennen die Unionsworte HASCS IIIs Arten sein. */
void AlteGegenstaendeAbgleichen(GegenstandTyp *g)
{
	if (Fmt.Nativ) return;
	if ((g->KennNummer == GPergament || g->KennNummer == GZauberstab)
	 && Fmt.OldItemCatalogue)
		GegenstandAufloesen(g);
	/* Und bis 2026-10-17 trug eine Rolle oder Phiole von HASCS I statt
	   ihres Zaehlers P3, meist 0 -- unbegrenzt, wo Kirchner sie nach
	   einmal wegwirft. Eine 0 ist dort nie richtig. */
	if (Fmt.ZaehlerInP4 && (g->KennNummer == GPergament || g->KennNummer == GPhiole)
	 && g->Par3 == 0)
		g->Par3 = 1;
	/* Und eine Waffe oder Ruestung von HASCS I trug P3 -- 1 magisch, 2
	   verflucht -- als Anwendungen. Abnutzen tut sich dort nichts, also
	   heisst ein Zaehler hier immer das. */
	if (Fmt.ZaehlerInP4 && (g->KennNummer == GWaffe || g->KennNummer == GRuestung)
	 && (g->Par3 == 1 || g->Par3 == 2))
		V1MagieAufloesen(g, g->Par3);
}

void GegenstandAufloesen(GegenstandTyp *g)
{
	g->WirkArt = 0;
	g->WirkWert = 0;
	g->WirkText = 0;
	g->RingStatus = 0;
	g->RingSonder = 0;
	g->RingWertNr = 0;
	g->RingWertUm = 0;

	if (g->KennNummer == GZauberstab) {
		if (Fmt.OldItemCatalogue) {
			ZauberstabAufloesen(g);
		} else {
			g->WirkArt = g->Zauberstab;
			g->WirkWert = g->ZStabWirkung;
		}
		return;
	}

	if (g->KennNummer == GPergament) {
		if (Fmt.OldItemCatalogue) {
			PergamentAufloesen(g);
		} else {
			g->WirkArt = g->Pergament;
			g->WirkWert = g->PergamentWirkung;
		}
		return;
	}

	if (g->KennNummer == GPhiole) {
		if (Fmt.OldItemCatalogue) {
			PhioleAufloesen(g);
		} else {
			g->WirkArt = g->Phiole;
			g->WirkWert = g->PhioleWirkung;
		}
		return;
	}

	if (g->KennNummer != GRing)
		return;

	if (Fmt.OldItemCatalogue) {
		/* Wandeln, Flink, Schutz, Zaubern, Stille, Feuer, Anti-Gift.
		   Fuenf davon sind Statusbits, die HASCS IV schon auswertet:
		   SSchwimmt laesst ins Wasser und nimmt den Schaden
		   (Game.c, Spieler.c), SFlink gibt den Extrazug (Game.c),
		   SSchutz haelt Monsterschaden ab und den eigenen Schlag zurueck
		   (Monster.c, Spieler.c), SZaubern gibt den zweiten Schutzwurf
		   (ZaubernGelungen), SFeuer nimmt den Lavaschaden (Game.c).
		   Fuer die beiden ohne Bit gibt es RingSonder. */
		switch (g->Ring) {
		case 1: g->RingStatus = SSchwimmt; break;
		case 2: g->RingStatus = SFlink;    break;
		case 3: g->RingStatus = SSchutz;   break;
		case 4: g->RingStatus = SZaubern;  break;
		case 5: g->RingSonder = RingStille;   break;
		case 6: g->RingStatus = SFeuer;    break;
		case 7: g->RingSonder = RingGiftfest; break;
		default: break;   /* 0 und alles andere: ein Ring ohne Wirkung */
		}
	} else if (g->Ring == 1) {
		g->RingStatus = g->RingWirkung;
	} else if (g->Ring >= 10 && g->Ring <= 15) {
		g->RingWertNr = g->Ring - 10 + 1;
		g->RingWertUm = (int)g->RingWirkung;
	} else if (g->Ring >= 20 && g->Ring <= 25) {
		g->RingWertNr = g->Ring - 20 + 1;
		g->RingWertUm = -(int)g->RingWirkung;
	}
}

/* Die drei Worte eines Gegenstands aus HASCS IIs Reihenfolge in die von
   HASCS IV, und zurueck (Fmt.ItemWorteHascsII). Ein Licht hat dort keine
   Art; die Datei hat dafuer ein drittes Wort, das niemand liest. */
static void WorteAusHascsII(GegenstandTyp *g)
{
	unsigned a = g->Par1, b = g->Par2, c = g->Par3;
	switch (g->KennNummer) {
	case GZauberstab:
	case GPhiole:  g->Par2 = c; g->Par3 = b; break;
	case GLicht:   g->Par1 = 0; g->Par2 = a; g->Par3 = b; break;
	default:       break;
	}
}

static void WorteNachHascsII(const GegenstandTyp *g, unsigned w[3])
{
	w[0] = g->Par1; w[1] = g->Par2; w[2] = g->Par3;
	switch (g->KennNummer) {
	case GZauberstab:
	case GPhiole:  w[1] = g->Par3; w[2] = g->Par2; break;
	case GLicht:   w[0] = g->Par2; w[1] = g->Par3; w[2] = 0; break;
	default:       break;
	}
}

/* Ein Spielstand von vor dem 2026-10-17 (Ableitung 3, Levelversion 9):
   ein HASCS-II-Stab, eine Phiole oder ein Licht traegt die Worte der
   Datei an den Stellen von HASCS IV -- einmal umgestellt, die Wirkung
   neu abgeleitet --, und ein HASCS-I-Ring oder -Stab nutzt sich noch
   nicht ab. Den Zaehler einer HASCS-I-Waffe hat er verloren; der ist
   nicht wiederzufinden. */
void AbleitungDreiHeilen(GegenstandTyp *g)
{
	if (Fmt.Nativ) return;
	if (Fmt.ItemWorteHascsII && (g->KennNummer == GZauberstab
	 || g->KennNummer == GPhiole || g->KennNummer == GLicht)) {
		WorteAusHascsII(g);
		GegenstandAufloesen(g);
	}
	if (Fmt.ZaehlerInP4 && g->KennNummer == GRing && g->RingDauer == 0)
		g->RingDauer = 1;
	if (Fmt.ZaehlerInP4 && g->KennNummer == GZauberstab && g->ZStabAbw == 0)
		g->ZStabAbw = 20;
}

void MakeGegen(GegenstandTyp *g, CharPtr Buffer) {
    unsigned w[3];
    Buffer[0] = g->x / 256;
    Buffer[1] = g->x % 256;
    Buffer[2] = g->y / 256;
    Buffer[3] = g->y % 256;
    /* Zurueck in die Codepage der Datei -- intern ist der Name UTF-8. */
    {   char roh[AtariNameBytes + 1];
        Utf8ToAtari(g->Name, roh, sizeof roh);
        memset(Buffer + 4, 0, AtariNameBytes);
        memcpy(Buffer + 4, roh, strlen(roh) < AtariNameBytes
                                ? strlen(roh) : AtariNameBytes); }
    if (Fmt.ItemFlagsAsBooleans) {
        /* Mirror of AuswertGegen: four BOOLEANs plus a padding byte. */
        Buffer[25] = (g->Flags & GMagisch)   ? 1 : 0;
        Buffer[26] = (g->Flags & GVerflucht) ? 1 : 0;
        Buffer[27] = (g->Flags & GErkannt)   ? 1 : 0;
        Buffer[28] = (g->Flags & GChance)    ? 1 : 0;
        Buffer[29] = 0;
    } else {
        Buffer[26] = g->Flags / 256;
        Buffer[27] = g->Flags % 256;
        Buffer[28] = g->Dialog / 256;
        Buffer[29] = g->Dialog % 256;
    }
    Buffer[30] = g->Sprite / 256;
    Buffer[31] = g->Sprite % 256;
    Buffer[32] = g->Spezial / 256;
    Buffer[33] = g->Spezial % 256;
    Buffer[34] = g->KennNummer / 256;
    Buffer[35] = g->KennNummer % 256;
    if (Fmt.ItemWorteHascsII) WorteNachHascsII(g, w);
    else { w[0] = g->Par1; w[1] = g->Par2; w[2] = g->Par3; }
    Buffer[36] = w[0] / 256;
    Buffer[37] = w[0] % 256;
    Buffer[38] = w[1] / 256;
    Buffer[39] = w[1] % 256;
    Buffer[40] = w[2] / 256;
    Buffer[41] = w[2] % 256;
}

static void MakeMonster(MonsterTyp *m, CharPtr Buffer) {
    {   char roh[AtariNameBytes + 1];
        Utf8ToAtari(m->Name, roh, sizeof roh);
        memset(Buffer, 0, AtariNameBytes);
        memcpy(Buffer, roh, strlen(roh) < AtariNameBytes
                            ? strlen(roh) : AtariNameBytes); }
    Buffer[22] = m->Trefferwurf / 256;
    Buffer[23] = m->Trefferwurf % 256;
    Buffer[24] = m->Schaden / 256;
    Buffer[25] = m->Schaden % 256;
    Buffer[26] = m->Bonus / 256;
    Buffer[27] = m->Bonus % 256;
    Buffer[28] = m->x / 256;
    Buffer[29] = m->x % 256;
    Buffer[30] = m->y / 256;
    Buffer[31] = m->y % 256;
    Buffer[32] = m->Typ / 256;
    Buffer[33] = m->Typ % 256;
    Buffer[34] = m->Status / 256;
    Buffer[35] = m->Status % 256;
    Buffer[36] = m->TP / 256;
    Buffer[37] = m->TP % 256;
    Buffer[38] = m->Sprich / 256;
    Buffer[39] = m->Sprich % 256;
    Buffer[40] = m->Spezial / 256;
    Buffer[41] = m->Spezial % 256;
}

void AuswertGegen(GegenstandTyp *g, CharPtr Buffer) {
    g->x = Buffer[0]*256+Buffer[1];
    g->y = Buffer[2]*256+Buffer[3];
    memcpy(g->Name, Buffer + 4, AtariNameBytes);
    g->Name[AtariNameBytes] = '\0';
    AtariToUtf8InPlace(g->Name, sizeof g->Name);
    if (Fmt.ItemFlagsAsBooleans) {
        /* HASCS II keeps four separate BOOLEANs here, not two words:
           Magisch, Verflucht, Erkannt, Chance at 25..28, then one padding
           byte before the even-aligned Sprite (HASCSGLO.DEF:211). Reading
           them as words lost Magisch entirely, put Verflucht in bit 8, and
           turned Chance into a Dialog number of 256 on every item. */
        g->Flags = (Buffer[25] ? GMagisch   : 0)
                 | (Buffer[26] ? GVerflucht : 0)
                 | (Buffer[27] ? GErkannt   : 0)
                 | (Buffer[28] ? GChance    : 0);
        g->Dialog = 0;   /* no HASCS II version has a dialog on items */
    } else {
        g->Flags = Buffer[26]*256+Buffer[27];
        g->Dialog = Buffer[28]*256+Buffer[29];
    }
    g->Sprite = Buffer[30]*256+Buffer[31];
    /* Set on every path, not left to whatever the slot held. Gegenstand[]
       is a global array reused between games, and a HASCS I level loaded
       earlier in the same process leaves SpriteBankFelder behind -- which
       then draws every HASCS II item out of the terrain bank.

       And it is a question about the format, not a constant: V1LoadLevel
       resolves a HASCS I item to the terrain bank, and this reader -- the
       one a *saved* level comes back through -- used to answer differently,
       so saving a HASCS I game once redrew every ground item out of the
       system bank. */
    g->SpriteBank = Fmt.ItemsUseTerrainBank ? SpriteBankFelder
					    : SpriteBankSystem;
    g->Spezial = Buffer[32]*256+Buffer[33];
    g->KennNummer = Buffer[34]*256+Buffer[35];
    g->Ring = Buffer[36]*256+Buffer[37];
    g->RingWirkung = Buffer[38]*256+Buffer[39];
    g->RingDauer = Buffer[40]*256+Buffer[41];
    if (Fmt.ItemWorteHascsII) WorteAusHascsII(g);
    GegenstandAufloesen(g);
}

static void AuswertMonster(MonsterTyp *m, CharPtr Buffer) {
    memcpy(m->Name, Buffer, AtariNameBytes);
    m->Name[AtariNameBytes] = '\0';
    AtariToUtf8InPlace(m->Name, sizeof m->Name);
    m->Trefferwurf = Buffer[22]*256+Buffer[23];
    m->Schaden = Buffer[24]*256+Buffer[25];
    m->Bonus = Buffer[26]*256+Buffer[27];
    m->x = Buffer[28]*256+Buffer[29];
    m->y = Buffer[30]*256+Buffer[31];
    m->Typ = Buffer[32]*256+Buffer[33];
    m->Status = Buffer[34]*256+Buffer[35];
    m->TP = Buffer[36]*256+Buffer[37];
    m->Sprich = Buffer[38]*256+Buffer[39];
    m->Spezial = Buffer[40]*256+Buffer[41];
}

static void DoMonsterList(MonsterTyp Monster[], unsigned AnzahlMonster,
	CharPtr Buffer, void (*Do)(MonsterTyp *, CharPtr))
{
	int i;
	for (i = 0; i < AnzahlMonster; i++)
		Do(&Monster[i], Buffer + i * 42);
}

static void DoGegenList(GegenstandTyp Gegen[], unsigned AnzahlGegen,
	CharPtr Buffer, void (*Do)(GegenstandTyp *, CharPtr))
{
	int i;
	for (i = 0; i < AnzahlGegen; i++)
		Do(&Gegen[i], Buffer + i * 42);
}

/* Felder ****************************************************************/

static void MakeFeld(FeldTyp *f, CharPtr Buffer)
{
	/* In den Puffer, nicht aus ihm heraus. Hier stand die Leserichtung --
	   dieselbe Zeile wie in AuswertFeld daneben -- und damit ueberschrieb
	   das Speichern den Feldnamen im Speicher mit dem, was zufaellig im
	   Ausgabepuffer lag, und legte diesen Puffer in die Datei. Eine im
	   Editor geaenderte Bezeichnung war danach an beiden Stellen weg.
	   Ein Umlauftest allein findet das nicht: ohne Aenderung traegt der
	   Puffer noch die Bytes vom Laden, und dann gelingt der Umlauf. */
	memset(Buffer, 0, AtariNameBytes);
	{   char roh[AtariNameBytes + 1];
	    /* Ein festes Feld ohne Abschluss: die Bytes, die der Name hat
	       (Utf8ToAtari schreibt hoechstens AtariNameBytes). */
	    Utf8ToAtari(f->Name, roh, sizeof roh);
	    memcpy(Buffer, roh, strlen(roh)); }
	Buffer[22] = f->Spezial / 256;
	Buffer[23] = f->Spezial % 256;
}

static void AuswertFeld(FeldTyp *f, CharPtr Buffer)
{
	memcpy(f->Name, Buffer, AtariNameBytes);
	f->Name[AtariNameBytes] = '\0';
	AtariToUtf8InPlace(f->Name, sizeof f->Name);
	f->Spezial = Buffer[22]*256+Buffer[23];
}

/* V1 DAT format: String20Typ Name (21 bytes) then three BOOLEAN bytes:
 * byte 21 = begehbar (walkable), byte 22 = durchsichtig (transparent),
 * byte 23 = Gegenstand (item field).  Convert to engine bitmask. */
static void V1AuswertFeld(FeldTyp *f, CharPtr Buffer)
{
	memcpy(f->Name, Buffer, AtariNameBytes);
	f->Name[AtariNameBytes] = '\0';
	AtariToUtf8InPlace(f->Name, sizeof f->Name);
	f->Spezial = (Buffer[21] ? FeldBegehbar : 0)
	           | (Buffer[22] ? FeldDurchsichtig : 0);
}

static void DoFeldList(FeldTyp Feld[], unsigned AnzahlFeld,
	CharPtr Buffer, void (*Do)(FeldTyp *, CharPtr))
{
	int i;
	for (i = 0; i < AnzahlFeld; i++)
		Do(&Feld[i], Buffer + i * 24);
}

/* Ob hinter der Leseposition von h noch etwas steht. */
static int DateiRestDa(int h)
{
	struct stat st;
	off_t hier = lseek(h, 0, SEEK_CUR);
	if (hier < 0 || fstat(h, &st) != 0) return TRUE; /* lesen, scheitern */
	return hier < st.st_size;
}

void KlassenVorgabe(void)
{
	unsigned i;
	for (i = 0; i < MaxSprites; i++) {
		memset(&MonsterKlasse[i], 0, sizeof MonsterKlasse[i]);
		MonsterKlasse[i].Typ = i;
		memset(&GegenKlasse[i], 0, sizeof GegenKlasse[i]);
		GegenKlasse[i].Sprite = i;
	}
}

unsigned KlassenAusLeveln(void)
{
	DIR *d = opendir(MapPath);
	struct dirent *e;
	static unsigned char vonLevel[MaxSprites], gegenVonLevel[MaxSprites];
	static unsigned statusZahl[1001];
	unsigned long tpSumme = 0, trefferSumme = 0, monster = 0;
	unsigned i, t, gefuellt = 0, status = 1, beste = 0;

	static unsigned char da[1000];
	/* Gesammelt wird abseits und uebernommen am Ende: der HASCS-I-Lader
	   benennt die Monster eines Levels aus MonsterKlasse, und eine
	   Tabelle, die waehrend des Lesens waechst, gaebe den spaeteren
	   Leveln die Namen der frueheren statt die der DAT. */
	static MonsterTyp klassen[MaxSprites];
	static GegenstandTyp gegen[MaxSprites];
	unsigned n;

	/* Die Vorlagen gehoeren zu einem Mustersatz: eine Monsternummer ist
	   ein Bild seiner Bank, in einem anderen Satz ein anderes. Gesammelt
	   wird also nur aus Leveln des Satzes, der gerade geladen ist, und
	   der ist am Ende wieder geladen. */
	String60Typ satz;
	char satzDatei[sizeof satz + 8];

	memcpy(satz, LastSprites, sizeof satz);
	memcpy(klassen, MonsterKlasse, sizeof klassen);
	memcpy(gegen, GegenKlasse, sizeof gegen);

	memset(vonLevel, 0, sizeof vonLevel);
	memset(gegenVonLevel, 0, sizeof gegenVonLevel);
	memset(statusZahl, 0, sizeof statusZahl);
	memset(da, 0, sizeof da);
	/* Welche Level es gibt, sagt das Verzeichnis; gelesen wird in der
	   Folge ihrer Nummern, damit "das erste Monster dieses Musters" nicht
	   davon abhaengt, in welcher Folge readdir sie liefert. */
	if (d) {
		while ((e = readdir(d)) != NULL) {
			if (strncasecmp(e->d_name, "MAP.", 4) != 0) continue;
			n = (unsigned)atoi(e->d_name + 4);
			if (n > 0 && n < 1000) da[n] = 1;
		}
		closedir(d);
	}
	{
		for (n = 1; n < 1000; n++) {
			if (!da[n] || !LevelNummerGueltig(n, "KlassenAusLeveln"))
				continue;
			memset(Spieler.OldLevels, 0, sizeof Spieler.OldLevels);
			/* Ein Level zu lesen beginnt eine eigene Folge; was davor
			   in FileError stand (ReadConfig), gehoert nicht zu ihm.
			   Bis hier stand es noch, und der Editor bekam fuer Das
			   Grab von Manuleos keine einzige Vorlage. */
			FileError = FALSE;
			LoadLevel(n);
			if (FileError) { /* LoadLevel hat es gemeldet */
				FileError = FALSE;
				continue;
			}
			if (strcasecmp(LastSprites, satz) != 0) continue;
			for (i = 1; i <= AnzahlMonster; i++) {
				MonsterTyp *m = &Monster[i];
				t = m->Typ;
				if (m->Status > 0 && m->Status <= 1000)
					statusZahl[m->Status]++;
				tpSumme += m->TP;
				trefferSumme += m->Trefferwurf;
				monster++;
				if (t >= MaxSprites || vonLevel[t]) continue;
				klassen[t] = *m;
				vonLevel[t] = 1;
				gefuellt++;
			}
			for (i = 1; i <= AnzahlGegen; i++) {
				t = Gegenstand[i].Sprite;
				if (t >= MaxSprites || gegenVonLevel[t]) continue;
				gegen[t] = Gegenstand[i];
				gegenVonLevel[t] = 1;
				gefuellt++;
			}
		}
	}
	/* Was das Spiel am haeufigsten setzt -- ein ruhendes Monster (1)
	   oder ein wanderndes --, und im Mittel wie stark. */
	for (i = 1; i < 1000; i++)
		if (statusZahl[i] > beste) { beste = statusZahl[i]; status = i; }
	for (t = 0; t < MaxSprites; t++) {
		MonsterTyp *k = &klassen[t];
		k->Typ = t;
		/* Auch eine Vorlage aus einem Level: Eritra setzt manche
		   Monster mit Status 0, und erst ein Dialog weckt sie. Als
		   Vorlage gaebe das wieder eines, das nicht da ist. */
		if (k->Status == 0) k->Status = status;
		if (vonLevel[t] && k->TP > 0) continue;
		if (k->TP == 0)
			k->TP = monster ? (unsigned)((tpSumme + monster / 2) / monster) : 10;
		if (k->TP == 0) k->TP = 1;
		if (k->Trefferwurf == 0)
			k->Trefferwurf = monster
				? (unsigned)((trefferSumme + monster / 2) / monster) : 10;
		gegen[t].Sprite = t;
	}
	if (satz[0] && strcasecmp(LastSprites, satz) != 0) {
		const char *punkt = strrchr(satz, '.');
		FileError = FALSE;
		LoadOrSaveSprites(TRUE, satz);
		snprintf(satzDatei, sizeof satzDatei, "%.*s.DAT",
			 punkt ? (int)(punkt - satz) : (int)strlen(satz), satz);
		if (!FileError) LoadOrSaveDat(TRUE, satzDatei);
	}
	memcpy(MonsterKlasse, klassen, sizeof klassen);
	memcpy(GegenKlasse, gegen, sizeof gegen);
	return gefuellt;
}

void LoadOrSaveDat(int Load, char *FileName)
{
	int h;
	char s[DateiPfadLaenge];

	Buffer = GetBuffer(BufferSize);
	Concat(s, PrgPath, FileName);

	/* V1 encoded packed DAT format, usually HASCS.DAT
	 * (ascii version: HASCS.PAR)
	 *
	 * 2800 block= 100 records, 28 bytes each
	 *    Waffen
	 *    22 bytes name
	 *    2 bytes Schaden?
	 *    2 bytes Bonus?
	 *    2 bytes Anwendungen?
	 *    index 0 = Hand (ohne Waffe)
	 * 2600 block = 100 records, 26 bytes each
	 *    Rüstungen
	 *    22 bytes name
	 *    2 bytes Schutz?
	 *    2 bytes Bonus?
	 *    index 0 = Haut (ohne Rüstung)
	 * 2080 block = 80 records, 26 bytes each
	 *    Monster
	 *    22 bytes name
	 *    2 bytes Schaden?
	 *    2 bytes Bonus?
	 * 1920 block = 80 records, 24 bytes each
	 *    Felder
	 *    22 bytes name
	 *    1 byte 1=begehbar, 0=nicht begehbar
	 *    1 byte 1=durchsichtig, 0=nicht durchsichtig
	 * total 9400 bytes
	 *
	 * separate using:
	 *
	 *  dd if=HASCS.DAT of=A.DAT bs=1 count=2800
	 *  dd if=HASCS.DAT of=B.DAT bs=1 count=2600 skip=2800
	 *  dd if=HASCS.DAT of=C.DAT bs=1 count=2080 skip=5400
	 *  dd if=HASCS.DAT of=D.DAT bs=1 count=1920 skip=7480
	 *
	 * Then decode using V1CodeBuffer, like calling
	 * V1DecodeFile(0, "D.DAT", "D.DEC")
	 * from the debugger
	 *
	 * V1 uncoded format
	 */
	if (Load) {
		unsigned long fsize;
		/* Welche Tabelle jetzt gilt -- auch wenn das Lesen scheitert:
		   dann gilt keine bekannte mehr, und das ist LoadLevelSprites
		   lieber als die vorige. */
		Assign(LastDat, FileName);
		/* Eine native Datentabelle sagt selbst, was sie ist. */
		switch (LoadDatNative(PrgPath, FileName)) {
		case 1:  return;
		case -1: Fehler("Native Datentabelle unlesbar: ", s); return;
		}
		h = OpenFile(s);
		if (FileError) {
			Fehler("Felderdaten Lesefehler: ", s); return;
		}
		/* Use fstat on the open handle to get size — avoids
		 * case-sensitivity mismatch between stat() and open_ci(). */
		{
			struct stat st;
			if (fstat(h, &st) == 0)
				fsize = st.st_size;
			else
				fsize = 0;
		}
		if (fsize == 9400) {
			V1DatLoaded = 1;
			/* Gegenstandsklassen kennt HASCS I nicht; die Monster
			   kommen unten aus der Datei. */
			KlassenVorgabe();
			/* V1 DAT format: 4 sections, each V1-encrypted
			 * independently with code=0.
			 * Fields are the last section (80 × 24 = 1920 bytes
			 * at offset 7480). */
			ReadFile(h, 9400, Buffer);
			if (FileError) { CloseFile(h); return; }
			/* Decode each section independently */
			V1DecodeBuffer(0, 2800, Buffer);        /* weapons */
			V1DecodeBuffer(0, 2600, Buffer + 2800); /* armor */
			V1DecodeBuffer(0, 2080, Buffer + 5400); /* monsters */
			V1DecodeBuffer(0, 1920, Buffer + 7480); /* fields */
			/* Parse V1 weapons: 100 × 28 bytes at offset 0.
			 * Record: Name[22] + Schaden[2BE] + Bonus[2BE] + Spezial[2BE] */
			{
				int i;
				CharPtr wb = Buffer;
				for (i = 0; i < 100; i++) {
					memset(&V1Waffen[i], 0, sizeof(V1WaffenTyp));
					strncpy(V1Waffen[i].Name, wb + i*28,
						sizeof V1Waffen[i].Name - 1);
					AtariToUtf8InPlace(V1Waffen[i].Name,
					                   sizeof V1Waffen[i].Name);
					V1Waffen[i].Schaden  = wb[i*28+22]*256 + wb[i*28+23];
					V1Waffen[i].Bonus    = wb[i*28+24]*256 + wb[i*28+25];
					V1Waffen[i].Spezial  = wb[i*28+26]*256 + wb[i*28+27];
				}
			}
			/* Parse V1 armor: 100 × 26 bytes at offset 2800.
			 * Record: Name[22] + Schutz[2BE] + Spezial[2BE] */
			{
				int i;
				CharPtr ab = Buffer + 2800;
				for (i = 0; i < 100; i++) {
					memset(&V1Ruestungen[i], 0, sizeof(V1RuestTyp));
					strncpy(V1Ruestungen[i].Name, ab + i*26,
						sizeof V1Ruestungen[i].Name - 1);
					AtariToUtf8InPlace(V1Ruestungen[i].Name,
					                   sizeof V1Ruestungen[i].Name);
					V1Ruestungen[i].Schutz  = ab[i*26+22]*256 + ab[i*26+23];
					V1Ruestungen[i].Spezial = ab[i*26+24]*256 + ab[i*26+25];
				}
			}
			/* Parse the 80 V1 fields into Felder[] */
			DoFeldList(Felder, 80, Buffer + 7480, V1AuswertFeld);
			/* Wasser ist in HASCS I kein Datum, sondern Feld Nummer
			 * 27: nur dorthin darf ein Schwimmer, auch dorthin ein
			 * Flieger (HASCS_I.2_0/HASCSMON.MOD:46,51), und der
			 * Spieler mit dem Schwimmring (HASCSSPI.MOD:815). HASCS
			 * IV fragt die Eigenschaft, also bekommt Feld 27 sie --
			 * in jedem HASCS-I-Spiel, auch wo es anders heisst
			 * (Alien: "Dunkel", Ararnyn: "Mauerecke"), denn das
			 * Original behandelte es dort genauso. */
			Felder[27].Spezial |= FeldWasser;
			/* Die Sonderfelder von HASCS I sind, was ihre Nummer
			 * sagt: das Original fragt beim Betreten die Nummer
			 * (HASCSGAM.MOD:202-206), Leitern und Tueren ebenso
			 * (HASCSSPI.MOD). Die Tabelle traegt das, damit es auch
			 * nach einer Feldaenderung gilt (FeldWechseln). */
			{
				static const unsigned art[][2] = {
					{ 11, FLeiterBeide }, { 12, FLeiterHoch },
					{ 13, FLeiterRunter }, { 14, FTuerOffen },
					{ 15, FTuerZu }, { 18, FTuerVerschlossen },
					{ 20, FFalle }, { 21, FTeleport },
					{ 22, FInschrift }, { 23, FFeldAenderung },
				};
				unsigned i;
				for (i = 0; i < 80; i++)
					Felder[i].ParameterArt = 0;
				for (i = 0; i < sizeof art / sizeof art[0]; i++)
					Felder[art[i][0]].ParameterArt = art[i][1];
			}
			/* Zero remaining field slots */
			{
				int i;
				for (i = 80; i < MaxSprites; i++)
					memset(&Felder[i], 0, sizeof(FeldTyp));
			}
			/* Parse V1 MonsterArt into MonsterKlasse[].
			 * V1 MonsterArtTyp = 26 bytes: Name[22] +
			 * Schaden[2BE] + Spezial[2BE].
			 * 80 entries at offset 5400. */
			{
				int i;
				CharPtr mb = Buffer + 5400;
				for (i = 0; i < 80; i++) {
					memset(&MonsterKlasse[i], 0,
					       sizeof(MonsterTyp));
					strncpy(MonsterKlasse[i].Name,
						mb + i * 26,
						sizeof MonsterKlasse[i].Name);
					AtariToUtf8InPlace(MonsterKlasse[i].Name,
					                   sizeof MonsterKlasse[i].Name);
					MonsterKlasse[i].Schaden =
						mb[i*26+22]*256 + mb[i*26+23];
					MonsterKlasse[i].Spezial =
						mb[i*26+24]*256 + mb[i*26+25];
					MonsterKlasse[i].Typ = i;
				}
				for (i = 80; i < MaxSprites; i++)
					memset(&MonsterKlasse[i], 0,
					       sizeof(MonsterTyp));
			}
		} else {
			V1DatLoaded = 0;
			/* V2/V3 DAT format: ReadBlock-encrypted */
			ReadBlock(h, 24*MaxSprites, Buffer);
			if (FileError) { CloseFile(h); return; }
			DoFeldList(Felder, MaxSprites, Buffer, AuswertFeld);
			/* Hier tragen die Parameter ihre Art selbst; nichts darf
			   aus einem vorher geladenen HASCS-I-Spiel stehen bleiben. */
			{
				unsigned i;
				for (i = 0; i < MaxSprites; i++)
					Felder[i].ParameterArt = 0;
			}
			/* Die Monster- und Gegenstandsklassen stehen nur in
			   einer DAT, die der Editor geschrieben hat (17295
			   Bytes); was ein Spiel ausliefert, traegt nur die
			   Felder (3845). Kirchners Editor las trotzdem weiter,
			   und sein CloseFile nahm den Fehler zurueck
			   (HASCSIII/250295/HASCSDIS.I:135-138). Hier wird
			   gefragt: fehlen die Klassen, bleiben die Vorgaben
			   aus InitEditor. Bis 2026-10-10 brach der Editor in
			   jedem Spiel ab, dessen Level 1 eine solche DAT
			   nachlud -- Das Grab von Manuleos zuerst. */
			/* Gelesen wird, was da ist, auch ausserhalb des Editors:
			   der Konverter nimmt die Klassen ins native Spiel mit, und
			   was er nicht liest, kann er nicht mitnehmen. Fehlen sie,
			   gelten die Vorgaben und nicht der Rest des vorigen
			   Spiels. */
			if (DateiRestDa(h)) {
				ReadBlock(h, 42*MaxSprites, Buffer);
				if (FileError) { CloseFile(h); return; }
				DoMonsterList(MonsterKlasse, MaxSprites,
					Buffer, AuswertMonster);
				ReadBlock(h, 42*MaxSprites, Buffer);
				if (FileError) { CloseFile(h); return; }
				DoGegenList(GegenKlasse, MaxSprites,
					Buffer, AuswertGegen);
			} else
				KlassenVorgabe();
		}
	} else {
		/* Ein natives Spiel bekommt seine Tabellen nativ zurueck: das
		   alte Format kann nicht sagen, was ein HASCS-I-Feld seiner
		   Nummer nach ist, und kennt die Waffen von HASCS I nicht. */
		if (Fmt.Nativ) {
			if (!SaveDatNative(PrgPath, FileName))
				Fehler("Felderdaten Schreibfehler: ", s);
			return;
		}
		h = CreateFile(s);
		if (FileError) {
			Fehler("Felderdaten Schreibfehler: ", s); return;
		}
		DoFeldList(Felder, MaxSprites, Buffer, MakeFeld);
		WriteBlock(h, 24*MaxSprites, Buffer);
		DoMonsterList(MonsterKlasse, MaxSprites, Buffer, MakeMonster);
		WriteBlock(h, 42*MaxSprites, Buffer);
		DoGegenList(GegenKlasse, MaxSprites, Buffer, MakeGegen);
		WriteBlock(h, 42*MaxSprites, Buffer);
	}
	CloseFile(h);
}

static void MakeSpriteArrayBuf(char *SpriteArrayBuf, SpriteArrayType s) {
    int i, j, k;
    for (i = k = 0; i < MaxSprites; i++)
        /* Beide Bytes eines Worts in der Schleife. Das zweite stand
           hinter ihr, und jedes geschriebene Muster bestand aus
           den Hochbytes und Nullen -- gefunden, als der Editor
           begann, native Musterdateien zu schreiben (2026-10-10). */
        for (j = 0;
             j < sizeof (SpriteType) / sizeof (uint16_t);
             j++, k+=2) {
            SpriteArrayBuf[k] = s[i][j] / 256;
            SpriteArrayBuf[k+1] = s[i][j] % 256;
        }
}

static void AuswertSpriteArrayBuf(const char *SpriteArrayBuf, SpriteArrayType s)
{
	int i, j, k;
	for (i = k = 0; i < MaxSprites; i++)
		for (j = 0;
		     j < sizeof (SpriteType) / sizeof (uint16_t);
		     j++, k+=2)
		{
			s[i][j] = SpriteArrayBuf[k]*256
				+ SpriteArrayBuf[k+1];
		}
}

void LoadOrSaveSprites(int Load, char *FileName) {
    int h;
    unsigned long Count;
    char s[DateiPfadLaenge];
    char SpriteArrayBuf[2*(sizeof (SpriteType) / sizeof (uint16_t))
                        * MaxSprites];

	Assign(LastSprites, FileName);
	Concat(s, PrgPath, FileName);
	if (Load) {
		h = OpenFile(s);
		if (FileError) {
			Fehler("Muster Lesefehler: ", s); return;
		}
		/* Eine native Musterdatei sagt selbst, was sie ist, und Fmt
		   hat ihr nichts zu sagen: die vier Baenke, wie sie nach dem
		   Laden des alten Spiels im Speicher standen (NativeMusterKopf). */
		{
			unsigned char kopf[NativeMusterKopfBytes];
			unsigned b;
			ReadFile(h, sizeof kopf, kopf);
			if (!FileError && NativeMusterKopfPruefen(kopf, sizeof kopf)) {
				SpriteType *const nb[4] = {
					FelderSprite, MonsterSprite, SystemSprite, GegenSprite
				};
				for (b = 0; b < 4; b++) {
					ReadFile(h, sizeof SpriteArrayBuf, SpriteArrayBuf);
					if (FileError) {
						CloseFile(h);
						Fehler("Muster Lesefehler: ", s);
						return;
					}
					AuswertSpriteArrayBuf(SpriteArrayBuf, nb[b]);
				}
				CloseFile(h);
				LoadSpriteReplacementsFuer("sprites", ActiveGameDir);
				if (HasColorSprites)
					UpgradeToColorResolution(ColorSpriteScale);
				return;
			}
			if (!FileError && memcmp(kopf, NativeMusterMagic, 4) == 0) {
				CloseFile(h);
				Fehler("Native Musterdatei einer anderen Fassung: ", s);
				return;
			}
			FileError = FALSE; /* kuerzer als ein Kopf: der alte Leser misst selbst */
			FileSeek(h, 0);
		}
		/* The banks come in this order, and Fmt says how large one is
		 * and how many of them to take. Reading 160 sprites out of an
		 * 80-sprite bank misaligns the rest of the file, so
		 * MonsterSprite would get SystemSprite's data.
		 *
		 * HASCS I stops after two: its third bank is the system bank,
		 * and ReserveScreen() wants the HASCS III ornamental borders
		 * at indices 25-32, which are already bootstrapped. HASCS II
		 * files hold three banks, so the fourth read is an expected
		 * EOF and GegenSprite keeps what it had. */
		SpriteType *const bank[4] = {
			FelderSprite, MonsterSprite, SystemSprite, GegenSprite
		};
		unsigned b, banksInFile, want;
		struct stat st;
		if (Fmt.SpriteBankSize == 0 || Fmt.SpriteBankCount == 0) {
			CloseFile(h);
			Error("Sprites ohne Formatsatz geladen", 0);
			return;
		}
		Count = Fmt.SpriteBankSize * 2
			* (sizeof(SpriteType) / sizeof(uint16_t));
		/* Ask the file how many banks it has instead of reading until it
		 * runs out. A HASCS II file holds three where the format defines
		 * four, and discovering that by hitting EOF meant returning from
		 * the middle of this function -- past LoadSpriteReplacements and
		 * the colour upgrade -- and leaving an error behind for every
		 * caller to clear. */
		if (fstat(h, &st) != 0) {
			CloseFile(h);
			Fehler("Muster nicht messbar: ", s);
			return;
		}
		banksInFile = (unsigned)((unsigned long)st.st_size / Count);
		if (banksInFile < 2) {
			CloseFile(h);
			Fehler("Muster zu klein: ", s);
			return;
		}
		want = Fmt.SpriteBankCount;
		if (want > banksInFile) want = banksInFile;
		for (b = 0; b < want; b++) {
			memset(SpriteArrayBuf, 0, sizeof SpriteArrayBuf);
			ReadFile(h, Count, SpriteArrayBuf);
			if (FileError) {
				CloseFile(h);
				Fehler("Muster Lesefehler: ", s);
				return;
			}
			AuswertSpriteArrayBuf(SpriteArrayBuf, bank[b]);
		}
		/* Die Helden aus einer Bank, die sonst nicht gelesen wird -- sie
		   folgt im HASCS-I-Fall unmittelbar auf die gelesenen. Ohne sie
		   lief in Eritra der Held des Spiels herum, aus dem die Schrift
		   geladen wurde (2026-10-08). */
		if (Fmt.HeldenBank && Fmt.HeldenBank == want
		 && Fmt.HeldenBank < banksInFile) {
			static SpriteArrayType held;
			unsigned i;
			memset(SpriteArrayBuf, 0, sizeof SpriteArrayBuf);
			ReadFile(h, Count, SpriteArrayBuf);
			if (FileError) {
				CloseFile(h);
				Fehler("Muster Lesefehler: ", s);
				return;
			}
			AuswertSpriteArrayBuf(SpriteArrayBuf, held);
			for (i = Fmt.HeldenVon; i <= Fmt.HeldenBis && i < MaxSprites; i++)
				memcpy(SystemSprite[i], held[i], sizeof held[i]);
		}
		CloseFile(h);

		/* Try PNG sprite replacements from sprites/ directory */
		LoadSpriteReplacementsFuer("sprites", ActiveGameDir);
		if (HasColorSprites)
			UpgradeToColorResolution(ColorSpriteScale);
		return;
	} else {
		h = CreateFile(s);
		if (FileError) {
			Fehler("Muster Schreibfehler: ", s); return;
		}
		/* Ein natives Spiel bekommt eine native Datei zurueck, kein
		   altes Format, das sein Leser in Fmt nachschlagen muesste. */
		if (Fmt.Nativ) {
			unsigned char kopf[NativeMusterKopfBytes];
			NativeMusterKopfSchreiben(kopf, sizeof kopf);
			WriteFile(h, sizeof kopf, kopf);
		}
		Count = sizeof SpriteArrayBuf;
		MakeSpriteArrayBuf(SpriteArrayBuf, FelderSprite);
		WriteFile(h, Count, SpriteArrayBuf);
		MakeSpriteArrayBuf(SpriteArrayBuf, MonsterSprite);
		WriteFile(h, Count, SpriteArrayBuf);
		MakeSpriteArrayBuf(SpriteArrayBuf, SystemSprite);
		WriteFile(h, Count, SpriteArrayBuf);
		MakeSpriteArrayBuf(SpriteArrayBuf, GegenSprite);
		WriteFile(h, Count, SpriteArrayBuf);
	}
	CloseFile(h);
}


/* Level *****************************************************************/

/* The two generations put their "matches any status" at opposite ends.
   HASCS II asks "or alterStatus = 1000" (HASCS_II.204/HASCSMON.MOD:108) and
   HASCS III "or alterStatus = 0" (HASCSIII/1_130_TDI/HASCSMON.MOD:95), so 0
   and 1000 mean precisely the other thing in the other generation: a
   HASCS II parameter asking for status 0 can never fire, because
   MonsterParameter is only reached for a monster whose status is above 0 and
   below 1000, and neither can a HASCS IV one asking for 1000. Swapping the
   two carries both meanings across and is its own inverse. */
static unsigned SwapStatusWildcard(unsigned s)
{
	if (s == 0)    return 1000;
	if (s == 1000) return 0;
	return s;
}

void MakeParameter(ParameterTyp *p, CharPtr Buffer)
{
	Buffer[0] = p->x / 256;
	Buffer[1] = p->x % 256;
	Buffer[2] = p->y / 256;
	Buffer[3] = p->y % 256;
	Buffer[4] = p->Art / 256;
	Buffer[5] = p->Art % 256;
	if (p->Art == FMonsterStatus && !Fmt.MonsterStatusHasTyp) {
		/* Back into the two-word form this generation wrote, the
		   wildcard included. The third word is not part of that
		   record -- it is whatever the editor left behind -- and
		   goes out as zero. */
		unsigned alt = SwapStatusWildcard(p->alterStatus);
		Buffer[6] = alt / 256;
		Buffer[7] = alt % 256;
		Buffer[8] = p->neuerStatus / 256;
		Buffer[9] = p->neuerStatus % 256;
		Buffer[10] = 0;
		Buffer[11] = 0;
	} else {
		Buffer[6] = p->xhoch / 256;
		Buffer[7] = p->xhoch % 256;
		Buffer[8] = p->yhoch / 256;
		Buffer[9] = p->yhoch % 256;
		Buffer[10] = p->Levelhoch / 256;
		Buffer[11] = p->Levelhoch % 256;
	}
	Buffer[12] = p->xrunter / 256;
	Buffer[13] = p->xrunter % 256;
	Buffer[14] = p->yrunter / 256;
	Buffer[15] = p->yrunter % 256;
	Buffer[16] = p->Levelrunter / 256;
	Buffer[17] = p->Levelrunter % 256;
}

void AuswertParameter(ParameterTyp *p, CharPtr Buffer)
{
	p->x = Buffer[0]*256+Buffer[1];
	p->y = Buffer[2]*256+Buffer[3];
	p->Art = Buffer[4]*256+Buffer[5];
	p->xhoch = Buffer[6]*256+Buffer[7];
	p->yhoch = Buffer[8]*256+Buffer[9];
	p->Levelhoch = Buffer[10]*256+Buffer[11];
	p->xrunter = Buffer[12]*256+Buffer[13];
	p->yrunter = Buffer[14]*256+Buffer[15];
	p->Levelrunter = Buffer[16]*256+Buffer[17];

	if (p->Art == FMonsterStatus && !Fmt.MonsterStatusHasTyp) {
		/* Two words, not three: the earlier generations have no type
		   test, so every monster qualifies. */
		unsigned alt = p->xhoch, neu = p->yhoch;
		p->alterTyp     = 0;
		p->alterStatus  = SwapStatusWildcard(alt);
		p->neuerStatus  = neu;
	}
}

static void DoParameterList(ParameterTyp Parameter[],
	unsigned AnzahlParameter,
	CharPtr Buffer, void (*Do)(ParameterTyp *, CharPtr))
{
	int i;
	for (i = 0; i < AnzahlParameter; i++)
		Do(&Parameter[i], Buffer + i * 18);
}

/* Ein Wort big-endian in zwei Bytes, und zurueck. */
static void MakeShort(char *ShortBuffer, unsigned shortlength)
{
	ShortBuffer[0] = shortlength / 256;
	ShortBuffer[1] = shortlength % 256;
}

static unsigned AuswertShort(const char *ShortBuffer)
{
	return ShortBuffer[0] * 256 + ShortBuffer[1];
}

static void MakeLevelPars(void)
{
	unsigned x;
	char name[21] = {0}, sprites[21] = {0};
	LevelPars[0] = VersionsNummer;
	LevelPars[1] = LevelBreite;
	LevelPars[2] = LevelHoehe;
	LevelPars[4] = AnzahlGegen;
	LevelPars[5] = AnzahlMonster;
	LevelPars[6] = AnzahlParameter;
	LevelPars[7] = BenutzerNummer / 256;
	LevelPars[8] = BenutzerNummer % 256;
	/* Levelname, Spritename: zwanzig Bytes der Atari-Codepage,
	   wie AuswertLevelPars sie zurueckwandelt -- intern sind beide
	   UTF-8, und ein Umlaut ist dort zwei Bytes (Review M6). */
	Utf8ToAtari(LevelName, name, sizeof name);
	Utf8ToAtari(LevelSprites, sprites, sizeof sprites);
	for (x = 0; x <= 19; x++) {
		LevelPars[x + 10] = name[x];
		LevelPars[x + 80] = sprites[x];
	}
	/* HASCS III schreibt vier Woerter hintereinander und sonst
	   nichts (HASCSIII/250295/HASCSDIS.I:201-208, gleich in allen
	   sieben Quellbaeumen). Hier stand fuer jede Generation das
	   HASCS-II-Layout, und ein im Editor gespeichertes HASCS-III-
	   Level legte seine Sichtweite in Byte 31, das Hochbyte der
	   Flags -- dort, wo das Original sie nicht sucht. */
	if (Fmt.SpezialV3Layout && !LevelKopfAlt) {
		LevelPars[30] = LevelFlags % 256;
		LevelPars[31] = LevelFlags / 256;
		LevelPars[32] = LevelSichtweite % 256;
		LevelPars[33] = LevelSichtweite / 256;
		LevelPars[34] = LevelDialog % 256;
		LevelPars[35] = LevelDialog / 256;
		LevelPars[36] = LevelMaxMonster % 256;
		LevelPars[37] = LevelMaxMonster / 256;
		return;
	}
	/* Ein HASCS-III-Level der Version 9 geht so hinaus, wie es
	   kam: die Version gehoert zum Layout. */
	if (Fmt.SpezialV3Layout)
		LevelPars[0] = LevelVersion;
	/* Die benannten Werte zurueck in die zehn Woerter, mit HASCS
	   IIs Bedeutungen. Das Limit der Monster liegt dort in [7]
	   (ComputeLevelFlags); hier stand [3], und das heisst "nicht
	   zyklisch". */
	LevelSpezial[0] = LevelFlags;
	LevelSpezial[1] = LevelSichtweite;
	LevelSpezial[2] = LevelDialog;
	LevelSpezial[7] = LevelMaxMonster;
	LevelSpezial[9] = LevelV2AutoDialog;
	for (x = 0; x <= 9; x++) {
		LevelPars[30+x] = LevelSpezial[x] % 256;
		LevelPars[40+x] = LevelSpezial[x] / 256;
	}
}

static unsigned MakeBuffer(void)
{
	unsigned i, x, y, old, counter, anzahl;
	counter = 0;
	anzahl = 0;
	old = Level[0][0].Feld;
	for (x = 0; x <= LevelBreite; x++) {
		for (y = 0; y <= LevelHoehe; y++) {
			if (old == Level[x][y].Feld && anzahl < 255)
				anzahl++;
			else {
				if (anzahl < 3)
					for (i = 1; i <= anzahl; i++)
						Buffer[counter++] = old;
				else {
					Buffer[counter++] = 255;
					Buffer[counter++] = anzahl;
					Buffer[counter++] = old;
				}
				anzahl = 1;
				old = Level[x][y].Feld;
			}
		}
	}
	if (anzahl < 3)
		for (i = 1; i <= anzahl; i++) {
			Buffer[counter++] = old;
		}
	else {
		Buffer[counter++] = 255;
		Buffer[counter++] = anzahl;
		Buffer[counter++] = old;
	}
	return counter;
}

/* HASCS I level format (eritra):
 *
 * 1 Byte Version? == 0;
 * 1 Byte Breite
 * 1 Byte Höhe
 * 7 bytes ???
 *90 bytes titel
 *
 * HASCS I level format (Weisen):
 *
 * 1 byte version? == 6;
 * 1 byte breite
 * 1 byte höhe
 *90 bytes titel
 *
 * HASCS I level format (midgard)
 *
 * 1 Byte Version? == 7;
 * 1 Byte Breite
 * 1 Byte Höhe
 * 7 bytes ???
 *20 bytes titel
 *
 */
static void AuswertLevelPars(void)
{
	unsigned x/*, p*/;
	LevelVersion    = LevelPars[0];
	LevelBreite     = LevelPars[1];
	LevelHoehe      = LevelPars[2];
	/* Platz schaffen, bevor die Kachelschleife schreibt: die
	   Masse kommen aus der Datei, die Kapazitaet vom letzten
	   WorldAlloc. */
	WorldEnsure(LevelBreite + 1, LevelHoehe + 1);
	AnzahlGegen     = LevelPars[4];
	AnzahlMonster   = LevelPars[5];
	AnzahlParameter = LevelPars[6];
	BenutzerNummer  = LevelPars[7]*256+LevelPars[8];
	for (x = 0; x <= 19; x++) {
		LevelName[x] = LevelPars[10 + x];
		LevelSprites[x] = LevelPars[80+x];
	}
	/* Der Atari-Satz fuehrt zwanzig Bytes ohne Abschluss. Solange
	   der Puffer genau einundzwanzig Bytes hatte, fiel das nicht
	   auf; jetzt traegt er UTF-8 und ist laenger, und was hinter
	   dem Namen steht, gehoert nicht dazu. */
	LevelName[20] = '\0';
	LevelSprites[20] = '\0';
	AtariToUtf8InPlace(LevelName, sizeof LevelName);
	AtariToUtf8InPlace(LevelSprites, sizeof LevelSprites);
	/* Die zehn Woerter, wie HASCS II sie ablegt: Lowbyte bei
	 * 30+x, Hochbyte bei 40+x (HASCS_II.204/HASCSDIS.MOD:257-260).
	 * Roh und fuer jede Generation -- ein Spielstand traegt sie,
	 * und Start.c liest den Startpunkt daraus. */
	for (x = 0; x <= 9; x++)
		LevelSpezial[x] = LevelPars[40+x]*256+LevelPars[30+x];
	/* HASCS III ab Version 10 legt vier Woerter hintereinander ab:
	 * Flags, Sichtweite, Dialog, MaxMonster (HASCSIII/250295/
	 * HASCSDIS.I:264-267, gleich in allen sieben Quellbaeumen). Der
	 * Port las auch sie im HASCS-II-Layout: die Sichtweite war dann
	 * Byte 31 -- das Hochbyte der Flags, 0 in jeder Karte des
	 * Korpus --, der Dialog Byte 32, das Lowbyte der Sichtweite,
	 * und das wirkliche Dialogwort las niemand.
	 *
	 * Version 9 -- im Korpus nur Das Grab von Manuleos -- ist das
	 * nicht. Kein Quellbaum liest sie anders als Version 10, aber
	 * ihre Daten sind HASCS IIs zehn Woerter: hintereinander
	 * gelesen hiessen die Level 1 und 2 Sichtweite 512 und
	 * MaxMonster 33280; im HASCS-II-Layout Licht 0 -- sie tragen 33
	 * und 46 Lampen -- und MaxMonster 130 und 200, und Level 3, die
	 * "HALLE" mit "...onfusi" im Namenspuffer, nennt in [9] den
	 * Dialog 30, "Du bist ploetzlich verwirrt", ein Wurf je Zug.
	 * Gelesen wird Version 9 darum wie ein HASCS-II-Kopf, und
	 * ComputeLevelFlags uebersetzt sie auch so. */
	LevelKopfAlt = !Fmt.SpezialV3Layout || LevelVersion < 10;
	if (!LevelKopfAlt) {
		LevelFlags      = LevelPars[31]*256+LevelPars[30];
		LevelSichtweite = LevelPars[33]*256+LevelPars[32];
		LevelDialog     = LevelPars[35]*256+LevelPars[34];
		LevelMaxMonster = LevelPars[37]*256+LevelPars[36];
	} else {
		/* Wie HASCS II: [0]/[1] Start, [2] Licht, [7] Limit
		 * (ComputeLevelFlags). */
		LevelFlags      = LevelSpezial[0];
		LevelSichtweite = LevelSpezial[1];
		LevelDialog     = LevelSpezial[2];
		LevelMaxMonster = LevelSpezial[7];
	}
	LevelV2AutoDialog = LevelSpezial[9];
}

static void AuswertBuffer(unsigned counter)
{
	unsigned x, y, i, j, anzahl, f;
	x = 0;
	y = 0;
	i = 0;
	/* Die Masse kommen aus dem Kopf, die Kacheln aus den Daten --
	   und die beiden muessen nicht zusammenpassen.
	 *
	 * `x` bekam hier keine obere Schranke: nennt die
	 * Lauflaengenkodierung mehr Kacheln, als das Level hat,
	 * schrieb die Schleife ueber die Welt hinaus. Gemessen an
	 * einer Karte, die 510 Kacheln fuer ein Level mit hundert
	 * nennt: 410 Felder ausserhalb ueberschrieben, und bei
	 * groesserem Ueberhang ein Speicherzugriffsfehler. Gefunden
	 * 2026-10-04, als eine HASCS-I-Klartextkarte versehentlich
	 * durch diesen Leser lief.
	 *
	 * `KarteLaden` unmittelbar darunter hat die Schranke von
	 * jeher (`while (x <= LevelBreite && y <= LevelHoehe)`) --
	 * es war eine vergessene Zeile, kein Entwurf. */
	while (i < counter && x <= LevelBreite) {
		if (Buffer[i] == 255) {
			/* Ein Lauf braucht drei Bytes; einer, der in den
			   letzten beiden beginnt, laese hinter das Gelesene. */
			if (i + 2 >= counter) break;
			anzahl = Buffer[i+1];
			f = Buffer[i+2];
			i += 3;
		} else {
			anzahl = 1;
			f = Buffer[i];
			i++;
		}
		/* A tile number has to be one the DAT defines. Felder[]
		   and FelderSprite[] are both MaxSprites long and every
		   reader indexes them directly -- walkability, sight,
		   drawing -- so a map that names field 252 reads past
		   the end of both. Nine tiles of Das Geheimnis von
		   Midgard level 6 do. Normalise here, once, and count
		   it rather than leave it to twenty readers. */
		if (f >= MaxSprites) {
			LevelTileFixups++;
			f = 0;
		}
		for (j = 1; j <= anzahl && x <= LevelBreite; j++) {
			Level[x][y].Feld = f;
			Level[x][y].Spezial = 0;
			if (y < LevelHoehe)
				y++;
			else {
				y = 0;
				x++;
			}
		}
	}
}

static void KarteLaden(unsigned Counter)
{
	unsigned x, y, c, i; int k;
	x = 0; y = 0; c = 0; i = 0;
	while (x <= LevelBreite && y <= LevelHoehe) {
		if (c == 0) {
			c = Buffer[i] % 128;
			k = Buffer[i] / 128 == 1;
			i++;
			if (i >= Counter)
				return;
		}
		if (k)
			Level[x][y].Spezial |= LevelKarte;
		x++;
		if (x > LevelBreite) {
			x = 0; y++;
		}
		c--;
	}
}

static unsigned KarteSpeichern()
{
	unsigned x, y, c, i, k, n;
	x = 1; y = 0; i = 0; k = 0; c = 1;
	if (LevelKarte & Level[0][0].Spezial) k = 128;
	while (x <= LevelBreite && y <= LevelHoehe) {
		n = 0;
		if (LevelKarte & Level[x][y].Spezial) n = 128;
		if (n != k || c >= 127) {
			Buffer[i] =k + c;
			i++;
			c = 1;
		} else {
			c++;
		}
		k = n;
		x++;
		if (x > LevelBreite) {
			x = 0; y++;
		}
	}
	Buffer[i] = k + c;
	return i + 1;
}

/* Der Puffer muss fassen, was die Datei als Laenge nennt: das ist ein
   16-Bit-Wert, BufferSize nur 40000, und ReadFile schrieb dahinter.
   GetBuffer waechst nur, also ist das fuer jedes gueltige Level
   derselbe Puffer wie bisher. */
static void PufferFuer(unsigned n)
{
	Buffer = GetBuffer(n > BufferSize ? n : BufferSize);
}

/* Ein Block mit Monstern, Gegenstaenden oder Parametern. Nicht
   gelesen heisst nicht geladen. Gelesen mit falscher Pruefsumme wird
   gemeldet, gezaehlt und genommen: Jenseits des Flusses liefert Level 4
   so aus -- zwoelf von 160 Gegenstaenden sind Rauschen (pitfall 27) --,
   und das Original braeche beim Betreten ab
   (HASCS_II.204/HASCSDIS.MOD:111-113). Der Port spielt dieses Level
   seit jeher, und dabei bleibt es; nur nicht mehr stillschweigend. Wie
   LevelTileFixups ein Datenfehler, der gezaehlt wird, kein Abbruch --
   der Fehler ist damit gemeldet, und FileError gehoert wieder dem
   naechsten Schritt. */
static int EintraegeLesen(int h, unsigned long n, const char *was)
{
	ReadBlock(h, n, Buffer);
	if (!FileError) return TRUE;
	if (!BlockPruefsummeFalsch) return FALSE;
	LevelPruefsummenFehler++;
	fprintf(stderr, "Pruefsummenfehler in %s (%s), "
		"uebernommen wie gelesen\n", Name, was);
	FileError = FALSE;
	return TRUE;
}

/* Ob nach den Eintraegen noch etwas kommt. Die Karte des Spielers ist
   ein Anhang, den nur ein gespeichertes Level traegt -- keine der 200
   ausgelieferten Karten in diesem Format hat einen (gezaehlt
   2026-10-09). Bisher fiel das Lesen am Dateiende durch und CloseFile
   loeschte den Fehler wieder; das Original loeschte ihn ausdruecklich
   (HASCSIII/011195/HASCSDIS.I:341-346), auch fuer einen Kartenblock,
   der mittendrin abbricht. Hier wird gefragt, statt zu loeschen: kein
   Anhang ist kein Fehler, ein abgebrochener schon. */
static int AnhangDa(int h)
{
	struct stat st;
	off_t hier = lseek(h, 0, SEEK_CUR);
	if (hier < 0 || fstat(h, &st) != 0) return TRUE; /* lesen, scheitern */
	return hier < st.st_size;
}

void LoadOrSaveLevel(int Load, String60Typ Name)
{
	unsigned long Count;
	unsigned shortlength, i;
	char ShortBuffer[2];
	int h;

	Buffer = GetBuffer(BufferSize);
	if (Load) { /* Level laden */

		/* Jeder Schritt prueft, bevor der naechste etwas uebernimmt.
		   Bisher wurde zu Ende gelesen und dem Aufrufer FileError
		   ueberlassen -- das das naechste ReadFile oder CloseFile wieder
		   geloescht hatte. */
		h = OpenFile(Name);
		if (FileError) return;
		Count = sizeof LevelPars;
		ReadBlock(h, Count, LevelPars);
		/* Die Zaehler, bevor AuswertLevelPars sie uebernimmt: ein Byte
		   kann 255 sagen, Monster[] und Gegenstand[] fassen 200, und
		   DoMonsterList schrieb bis zum Zaehler -- dahinter liegt, was
		   der Linker dahinter legt. Ein Kopf mit falscher Pruefsumme ist
		   ganz abzulehnen; das Original beendete an dieser Stelle das
		   Programm (HASCS_II.204/HASCSDIS.MOD:111-113). */
		/* Die Parameterzahl steht in einem Byte und kommt nie ueber
		   MaxPar (1000); dort wird nichts geprueft. */
		if (FileError
		 || LevelPars[4] > MaxGegen
		 || LevelPars[5] > MaxMonster) {
			FileError = TRUE;
			CloseFile(h);
			return;
		}
		AuswertLevelPars();

		ReadFile(h, 2, ShortBuffer);
		if (FileError) { CloseFile(h); return; }
		shortlength = AuswertShort(ShortBuffer);
		PufferFuer(shortlength);
		ReadFile(h, shortlength, Buffer);
		if (FileError) { CloseFile(h); return; }
		AuswertBuffer(shortlength);

		if (!EintraegeLesen(h, 42UL * AnzahlMonster, "Monster")) {
			CloseFile(h); return;
		}
		DoMonsterList(Monster + 1, AnzahlMonster,
			Buffer, AuswertMonster);
		if (!EintraegeLesen(h, 42UL * AnzahlGegen, "Gegenstaende")) {
			CloseFile(h); return;
		}
		DoGegenList(Gegenstand + 1, AnzahlGegen,
			Buffer, AuswertGegen);
		if (!EintraegeLesen(h, 18UL * AnzahlParameter, "Parameter")) {
			CloseFile(h); return;
		}
		DoParameterList(Parameter + 1, AnzahlParameter,
				Buffer, AuswertParameter);

		if (!Editor && AnhangDa(h)) { /* Karte laden */
			ReadFile(h,  2, ShortBuffer);
			if (FileError) { CloseFile(h); return; }
			shortlength = AuswertShort(ShortBuffer);
			PufferFuer(shortlength);
			ReadFile(h, shortlength, Buffer);
			if (FileError) { CloseFile(h); return; }
			KarteLaden(shortlength);
		}

		for (i = 1; i <= AnzahlGegen; i++) {
			if (Gegenstand[i].x > LevelBreite
			 || Gegenstand[i].y > LevelHoehe)
				continue;
			/* KennNummer 0 is an empty slot, not an item. HASCS I
			   carries ladder, trap and field-change data in items and
			   V1LoadLevel marks those consumed with KennNummer = 0
			   once they have become Parameter entries — it skips them
			   here for exactly this reason. A saved level comes back
			   through this reader instead, and flagging them made the
			   tile claim an item that is not there: a blank sprite
			   painted white over the floor, and "Du findest:" with
			   nothing behind it. */
			if (Gegenstand[i].KennNummer == 0)
				continue;
			Level[Gegenstand[i].x][Gegenstand[i].y].Spezial |= LevelGegenstand;
		}
		if (Editor)
			for (i = 1; i <= AnzahlMonster; i++) {
				if (Monster[i].x <= LevelBreite && Monster[i].y <= LevelHoehe)
					Level[Monster[i].x][Monster[i].y].Spezial |= LevelMonster;
			}
		else
			for (i = 1; i <= AnzahlMonster; i++)
				if (Monster[i].Status > 0 && Monster[i].Status < 1000)
					if (Monster[i].x <= LevelBreite && Monster[i].y <= LevelHoehe)
						Level[Monster[i].x][Monster[i].y].Spezial |= LevelMonster;
		for (i = 1; i <= AnzahlParameter; i++) {
			if (Parameter[i].x <= LevelBreite && Parameter[i].y <= LevelHoehe) {
				Level[Parameter[i].x][Parameter[i].y].Spezial |= LevelParameter;
				if (Parameter[i].Art == FLicht)
					SetOneLight(Parameter[i].x, Parameter[i].y, Parameter[i].Weite, TRUE);
			}
		}

	} else { /* Level speichern */

		h = CreateFile(Name);
		if (FileError) return;

		Count = sizeof LevelPars;
		MakeLevelPars();
		WriteBlock(h, Count, LevelPars);

		shortlength = MakeBuffer();
		MakeShort(ShortBuffer, shortlength);
		WriteFile(h, 2, ShortBuffer);
		WriteFile(h, shortlength, Buffer);

		DoMonsterList(Monster + 1, AnzahlMonster, Buffer, MakeMonster);
		Count = 42 * AnzahlMonster;
#if 1 /* HASCS III */
		WriteBlock(h, Count, Buffer);
#else
		WriteFile(h, Count, Buffer);
#endif
		DoGegenList(Gegenstand + 1, AnzahlGegen, Buffer, MakeGegen);
		Count = 42 * AnzahlGegen;
#if 1 /* HASCS III */
		WriteBlock(h, Count, Buffer);
#else
		WriteFile(h, Count, Buffer);
#endif
		DoParameterList(Parameter + 1, AnzahlParameter,
				Buffer, MakeParameter);
		Count = 18 * AnzahlParameter;
#if 1 /* HASCS III */
		WriteBlock(h, Count, Buffer);
#else
		WriteFile(h, Count, Buffer);
#endif

		if (!Editor) { /* Karte speichern */
			shortlength = KarteSpeichern();
			MakeShort(ShortBuffer, shortlength);
			WriteFile(h, 2, ShortBuffer);
			WriteFile(h, shortlength, Buffer);
		}
	}

	CloseFile(h);
}


static void Korrektur(char *s)
{
	unsigned i;
	for (i = 0; i <= HIGH(s); i++) {
		if (s[i] == '\0') return;
		if (s[i] != '.' && s[i] != DIRSEPCHR && s[i] != ':') {
			s[i] = CAP(s[i]);
			if ((s[i] < 'A' || s[i] > 'Z')
				&& (s[i] < '0' || s[i] > '9'))
				s[i] = '_';
		}
		if (i > 7) s[i] = '\0';
	}
}

/* The parameter used to be declared String60Typ, which claims 61 bytes while
   every caller passes 256 — and the composition below is a path plus a player
   name, which does not fit 61. Take the real size instead of guessing. */
/* A name that does not fit is not shortened, it is left empty: the
   open that follows fails and says so. It used to be cut at the buffer
   and then searched backwards for its '.' -- which a cut name need not
   have, and the search walked off the front of the buffer. */
static void MakeLevelName(char *s, size_t ssize, unsigned org, unsigned n)
{
	char name[64], nr[4];
	const char *dir = MapPath, *stamm = "MAP";

	if (ssize == 0) return;
	switch (org) {
	case 0 : /* Spielerlevel */
		snprintf(name, sizeof name, "%s", Spieler.Name);
		Korrektur(name);
		dir = PlaPath; stamm = name;
		break;
	case 2 : /* Backuplevel */
		stamm = "OLD";
		break;
	}
	if (n == 0) {
		snprintf(nr, sizeof nr, "???");
	} else {
		nr[0] = n / 100 + '0';
		nr[1] = (n % 100) / 10 + '0';
		nr[2] = n % 10 + '0';
		nr[3] = '\0';
	}
	if ((size_t)snprintf(s, ssize, "%s%s.%s", dir, stamm, nr) >= ssize)
		s[0] = '\0';
}


/* Where a player's copy of level n lives. MakeLevelName is static and its
   name mangling (upper-case, non-alphanumerics to '_', eight characters) is
   not something a second copy should try to reproduce -- a copy drifts. */
void PlayerLevelPath(unsigned n, char *out, size_t size)
{
	if (n > MaxLevelNummer) { /* kein Name, den es geben kann */
		if (size) out[0] = '\0';
		return;
	}
	MakeLevelName(out, size, 0, n);
}

int LevelNummerGueltig(unsigned n, const char *wer)
{
	char msg[160];
	if (n >= 1 && n <= MaxLevelNummer) return 1;
	snprintf(msg, sizeof msg, "%s: Level %u gibt es nicht (1..%u)",
		 wer, n, MaxLevelNummer);
	Error(msg, 1);
	return 0;
}

int LevelPositionGueltig(unsigned x, unsigned y, const char *wer)
{
	char msg[160];
	if (ValidCoord(x, y)) return 1;
	snprintf(msg, sizeof msg, "%s: %u,%u liegt nicht in Level %u "
		 "(0..%u, 0..%u)", wer, x, y, Spieler.LevelNumber,
		 LevelBreite, LevelHoehe);
	Error(msg, 1);
	return 0;
}

int SpielerVersetzen(unsigned l, unsigned x, unsigned y, const char *wer)
{
	unsigned altL = Spieler.LevelNumber, altX = Spieler.x, altY = Spieler.y;

	if (!LevelNummerGueltig(l, wer)) return 0;
	if (l == altL) {
		if (!LevelPositionGueltig(x, y, wer)) return 0;
		Spieler.x = x; Spieler.y = y;
		return 1;
	}
	/* Die Groesse des Ziels steht in seiner Datei, und die liest erst
	   LoadLevel -- in drei Formaten. Ein eigener Kopfleser waere eine
	   vierte Stelle, die das weiss; zurueckgehen braucht keine. */
	Spieler.x = x; Spieler.y = y;
	SaveLevel(altL);
	Spieler.LevelNumber = l;
	LoadOrSavePlayer(FALSE);
	LoadLevel(l);
	if (LevelPositionGueltig(x, y, wer)) return 1;

	Spieler.LevelNumber = altL;
	Spieler.x = altX; Spieler.y = altY;
	LoadLevel(altL);
	LoadOrSavePlayer(FALSE);
	return 0;
}

int GespeichertePositionPruefen(void)
{
	if (LevelPositionGueltig(Spieler.x, Spieler.y, "Spielstand"))
		return 1;
	if (ValidCoord(Spieler.StartX, Spieler.StartY)) {
		Spieler.x = Spieler.StartX; Spieler.y = Spieler.StartY;
	} else if (ValidCoord(LevelSpezial[0], LevelSpezial[1])) {
		Spieler.x = LevelSpezial[0]; Spieler.y = LevelSpezial[1];
	} else {
		Spieler.x = LevelBreite / 2; Spieler.y = LevelHoehe / 2;
	}
	if (SReitet & Spieler.Status) {
		Spieler.ReitTier.x = Spieler.x;
		Spieler.ReitTier.y = Spieler.y;
	}
	fprintf(stderr, "Spielstand: auf %u,%u versetzt\n",
		Spieler.x, Spieler.y);
	/* Vom Port erfunden, also ein Literal (Pitfall 28). */
	OutputText("Die gespeicherte Stelle lag nicht im Level; "
		   "du stehst am Startpunkt.");
	return 0;
}

void SaveLevel(unsigned n)
{
	char LName[DateiPfadLaenge], backup[DateiPfadLaenge];
	char errmsg[PfadMeldungLaenge];
	/* Hinter Spieler.OldLevels schreibt sonst das Bit, und der Name
	   bekommt ':' statt einer Ziffer. */
	if (!LevelNummerGueltig(n, "SaveLevel")) return;
	if (Editor) {
		MakeLevelName(backup, sizeof backup, 2, n);
		DeleteFile(backup); /* Backup löschen */
		MakeLevelName(LName, sizeof LName, 1, n);
		RenameFile(LName, backup);
		/* Der Editor schreibt nur noch HASCS IVs Format (Lew Palm,
		   2026-10-10): er oeffnet jedes alte Spiel als native Kopie,
		   und ein Level, das er schreibt, traegt alles, was das Modell
		   hat. Bis dahin schrieb er HASCS IIs Binaerform, auch in ein
		   HASCS-I-Spiel, dessen Leser sie nicht lesen kann -- das
		   Level war danach verloren. */
		FileError = FALSE;
		if (SaveLevelNative(LName)) return;
		snprintf(errmsg, sizeof errmsg,
			 "Level Schreibfehler: %s", LName);
		Error(errmsg, 1);
		FileError = TRUE;
		return;
	} else {
		MakeLevelName(LName, sizeof LName, 0, n);
		Spieler.OldLevels[n/8] |= 1<<(n%8);
		/* A player's copy goes out in the native format. It carries
		   the fields the Atari record has no room for -- which is not
		   cosmetic: the old form could not say which sprite bank a
		   HASCS I item draws from, so a level that had been saved
		   once came back drawn out of the wrong one.

		   The game's own maps are not touched. The editor branch
		   above still writes what the game shipped. */
		if (SaveLevelNative(LName)) {
			SpielstaendeBewahren();
			return;
		}
		snprintf(errmsg, sizeof errmsg,
			 "Level Schreibfehler: %s", LName);
		Error(errmsg, 0);
		return;
	}
}

/* The sprite set a level asks for, reloaded if it is not the one already in
   memory. Shared by both readers so they cannot drift.

   An empty LevelSprites keeps what is loaded: it used to default to
   "HASCSIII", which is the wrong file for a HASCS II game. */
static void LoadLevelSprites(char *s, size_t ssize)
{
	char dat[sizeof(String60Typ) + 8];
	if (Compare(LevelSprites, "")) return;
	ConcatN(s, ssize, LevelSprites, ".SPR");
	ConcatN(dat, sizeof dat, LevelSprites, ".DAT");
	/* Ohne Gross- und Kleinschreibung, wie das Dateisystem des ST: Das
	   Grab von Manuleos nennt denselben Satz in Level 3 "tomb" und sonst
	   "TOMB", und jeder Wechsel lud die DAT neu -- samt den Vorlagen des
	   Editors, die darin stehen.

	   Liegen bleibt der Satz nur, wenn *beide* Haelften geladen sind.
	   Bis 2026-10-11 fragte das nur nach der SPR: in Ueber Nedimor lag
	   vom Start SF.SPR mit FANTASY.DAT, Level 1 nennt "SF", und die
	   Raumstation zeigte ihre Bilder mit Fantasy-Namen -- der Boden hiess
	   "Kamin", die Wand "Dschungel". Das Original laedt beide immer
	   zusammen (HASCS_II.204/HASCSDIS.MOD:459-465). */
	if (strcasecmp(LastSprites, s) == 0 && strcasecmp(LastDat, dat) == 0)
		return;
	NewSprites = TRUE;
	LoadOrSaveSprites(TRUE, s);
	ConcatN(s, ssize, LevelSprites, ".DAT");
	LoadOrSaveDat(TRUE, s);
}

void LoadLevel(unsigned n)
{
	char s[256], LName[DateiPfadLaenge];
	char errmsg[PfadMeldungLaenge];

	FeldVergessen();   /* ein geladenes Level betritt man (FeldBetreten) */

	/* Ein neues Level: keine Herkunft aus dem alten nachziehen.
	 *
	 * Hier und nicht in den Zweigen. Das stand bis zum 2026-09-28 nur im
	 * Zweig fuer das native Format, der frueh zurueckkehrt -- der alte
	 * Binaerleser und der V1-Klartextleser liefen daran vorbei, und das
	 * sind die Wege, auf denen jedes ausgelieferte Spiel seine Karten
	 * laedt. Gemessen an Agadans Level 1: alle zwoelf Monster gleiten im
	 * ersten Bild aus der Herkunft des vorigen Levels heraus. Eine
	 * Aufraeumarbeit, die an einem von drei Ausgaengen steht, ist keine. */
	/* Vor allem anderen: die Welt bleibt, wie sie ist. */
	if (!LevelNummerGueltig(n, "LoadLevel")) return;

	MonsterHerkunftVergessen();

	if (1<<(n%8) & Spieler.OldLevels[n/8])
		MakeLevelName(LName, sizeof LName, 0, n); /* saved Level */
	else
		MakeLevelName(LName, sizeof LName, 1, n); /* original Level */

	int is_saved = (1<<(n%8)) & Spieler.OldLevels[n/8];

	/* The read chain the plan asks for: native first, then the old binary
	   form, then V1 plaintext. **The file decides, not where it came
	   from.** Trying the native reader only for saved levels was enough
	   until a native game turned up whose *maps* are native too, and then
	   the old reader got them and produced a level whose sprite name was
	   whatever the bytes happened to spell.

	   A player who was mid-game when the format changed has old files,
	   and the fallback happens on the file's own say-so -- its head either
	   carries the magic or it does not -- rather than on a flag somebody
	   remembered to set.

	   A native level carries its own derived layer, so nothing here
	   computes it again: that is what lets the same reader serve a game
	   with no generation at all. */
	if (LoadLevelNative(LName)) {
		unsigned r;
		FeldBedeutungenAbgleichen();
		if (NativeLevelGelesen < 8)
			for (r = 1; r <= AnzahlGegen; r++) AlteGegenstaendeAbgleichen(&Gegenstand[r]);
		if (NativeLevelGelesen < 9)
			for (r = 1; r <= AnzahlGegen; r++) AbleitungDreiHeilen(&Gegenstand[r]);
		LoadLevelSprites(s, sizeof s);
		Spieler.Sichtweite = SetLightRange();
		return;
	}

	/* A player's copy that is not there any more is a loss, not the end
	   of the game. OldLevels says the copy exists; if it does not -- a
	   disk that hiccuped, a file somebody removed -- what is lost is what
	   had changed on that one level, and the game's own map is still
	   there. Killing the session over it costs the character, the other
	   levels and the run, which is out of all proportion.

	   Said out loud, at a mode the engine survives, and the claim is
	   withdrawn so the next save writes a copy instead of failing again. */
	if (is_saved) {
		LoadOrSaveLevel(TRUE, LName);
		if (FileError) {
			FileError = FALSE;
			snprintf(errmsg, sizeof errmsg,
				 "Gespeicherter Level fehlt, benutze die "
				 "Originalkarte: %s", LName);
			Error(errmsg, 1);
			Spieler.OldLevels[n / 8] &= ~(1 << (n % 8));
			is_saved = 0;
			MakeLevelName(LName, sizeof LName, 1, n);
		}
	}

	/* V1LoadLevel reads plaintext V1 levels; a saved level is never in
	 * that form, so it goes to LoadOrSaveLevel. */
	if (!is_saved) {
		if (V1DatLoaded) {
			/* Original V1 level — plaintext parser */
			if (!V1LoadLevel(LName)) {
				snprintf(errmsg, sizeof errmsg,
					 "Level Lesefehler: %s", LName);
				Error(errmsg, 0);
			}
		} else {
			LoadOrSaveLevel(TRUE, LName);
			if (FileError) {
				snprintf(errmsg, sizeof errmsg,
					 "Level Lesefehler: %s", LName);
				Error(errmsg, 0);
			}
		}
	}
	/* Before the sight range, not after it. SetLightRange() reads
	   LvlBaseSight, and LvlBaseSight is what this derives -- computing the
	   range first read the range of the level *before* this one. Walking
	   from a level that sees far into one that does not left the first
	   look at the dark level using the bright level's range, and it
	   corrected itself only on the next load. 149 of the corpus's 302
	   levels were affected; test_a_level_load_leaves_the_sight_range_of_
	   the_level_it_loaded holds it. */
	ComputeLevelFlags();
	if (!FileError) FeldBedeutungenAbgleichen();
	/* Die alten Formate kennen keine Monsterwerte; der Lader setzt sie.
	   Neu, nicht nur, wo eine Luecke ist: die alten Leser schreiben
	   einen Monsterdatensatz Feld fuer Feld, und was sie nicht kennen,
	   bliebe vom Monster des vorigen Levels auf demselben Platz. */
	if (!FileError) {
		unsigned m;
		for (m = 1; m <= AnzahlMonster && m <= MaxMonster; m++)
			memset(Monster[m].Werte, 0, sizeof Monster[m].Werte);
		MonsterWerteAllerSetzen();
	}

	if (!FileError) {
		Spieler.Sichtweite = SetLightRange();
		LoadLevelSprites(s, sizeof s);
	}
}

void ComputeLevelFlags(void)
{
	if (Fmt.SpezialV3Layout && !LevelKopfAlt) {
		/* HASCS III: die vier Woerter des Kopfs, siehe AuswertLevelPars. */
		LvlCyclic          = !(LevelNotZyklisch & LevelFlags);
		LvlCanSave         = !(LevelNoSave & LevelFlags);
		LvlHasMap          = !(LevelNoMap & LevelFlags);
		LvlMonAllAlert     = (LevelMonAll & LevelFlags) != 0;
		LvlMonTypeAlert    = (LevelMonType & LevelFlags) != 0;
		/* Das Licht des Levels ist LevelSichtweite (HASCSGLO.I:390);
		 * der Dialog am Rand eines nicht zyklischen Levels und der
		 * Dialog je Zug sind dasselbe Wort (HASCSGAM.I:350, 387). */
		LvlBaseSight       = LevelSichtweite;
		LvlEdgeDialogNr    = LevelDialog;
		LvlEdgeTeleport    = FALSE;
		LvlEdgeTeleportX   = 0;
		LvlEdgeTeleportY   = 0;
		LvlEdgeTeleportLevel = 0;
		/* V3: auto-dialog if LevelAutoDialog flag is set */
		LvlAutoDialogNr    = (LevelAutoDialog & LevelFlags) ? LevelDialog : 0;
	} else {
		/* V1/V2: LevelSpezial indices have DIFFERENT meanings:
		 * [0] = starting X, [1] = starting Y
		 * [2] = day/night light value (= base sight range)
		 * [3] = non-cyclic flag (1 = non-cyclic, 0 = cyclic)
		 * [4-6] = boundary teleport (ZielX, ZielY, ZielLevel)
		 * [7] = max monster count (0 = use MaxMonster=200)
		 * [9] = auto-dialog number */
		LvlCyclic          = (LevelSpezial[3] == 0);
		LvlCanSave         = TRUE;
		LvlHasMap          = TRUE;
		LvlMonAllAlert     = FALSE;
		LvlMonTypeAlert    = FALSE;
		/* The level's own number, in the game's own scale. The three
		   that used to be added here was a blanket conversion to the
		   port's wider view: right by accident where a level said its
		   maximum, and it opened up the darkness of every level
		   that deliberately said less. The translation belongs in
		   SightFromGame(), once, and the original adds nothing
		   (HASCSGLO.MOD:450). */
		LvlBaseSight       = LevelDialog;     /* = LevelSpezial[2] */
		/* V2: edge-of-level triggers direct teleport via [4-6] */
		LvlEdgeDialogNr    = 0; /* no edge dialog for V2 */
		LvlEdgeTeleport    = !LvlCyclic && LevelSpezial[6] != 0;
		LvlEdgeTeleportX   = LevelSpezial[4];
		LvlEdgeTeleportY   = LevelSpezial[5];
		LvlEdgeTeleportLevel = LevelSpezial[6];
		/* V2: auto-dialog from [9] */
		LvlAutoDialogNr    = LevelV2AutoDialog; /* [9] */
		/* V2: max monster from [7], not [3] */
		LevelMaxMonster    = LevelSpezial[7];
	}
}

/*
 * Clear the saved level files of the character whose name is in Spieler, so a
 * new character of that name walks into the game's own levels rather than the
 * previous one's leftovers.
 *
 * This used to hand DeleteFile() the pattern "NAME.???" and step through the
 * matches, using FileError to mean "there is another one". The removal inside
 * had been commented out for years, so nothing was ever deleted and old level
 * files piled up in the game directories.
 *
 * Switching that back on would have deleted by pattern, and "NAME.???" matches
 * NAME.txt and a directory called NAME.dir as readily as NAME.001. On a
 * directory full of save games that is not a risk worth taking for three lines
 * of convenience, so this walks the exact names the engine itself writes:
 * MakeLevelName produces NAME.001 through NAME.999 and nothing else can be a
 * saved level. A name the engine never wrote is simply not there, and that is
 * not an error.
 */
void DeleteLevels(void)
{
	char s[DateiPfadLaenge];
	unsigned n;

	/* Without a name there is nothing to identify the files by. */
	if (Spieler.Name[0] == '\0') {
		FileError = FALSE;
		return;
	}

	for (n = 1; n <= 999; n++) {
		MakeLevelName(s, sizeof s, 0, n);
		remove(s);   /* absent is the normal case, not a failure */
	}
	SpielstaendeBewahren();
	FileError = FALSE;
}


/*
static void CodeBuffer(unsigned long code, unsigned size, char *Buffer)
{
	SetzeZufall(code);
	while (size > 0) {
		*Buffer++ ^= Zufall(256) - 1;
		size--;
	}
	SetzeZufall(0L);
}
*/

static unsigned long MakeCode(char *s)
{
	unsigned long code = 290568; int i;
	for (i = 0; i < HIGH(s); i++) {
		if (s[i] == '\0')
			return code;
		code += s[i];
	}
	return code;
}


/* Spieler ***************************************************************/

void LoadOrSavePlayer(int Load) {
    char s[256];
    char jsonpath[DateiPfadLaenge];
    char msg[PfadMeldungLaenge];

    /* Nur noch das eigene Format.
     *
     * Der Leser fuer den Atari-Satz ist raus, und er war nie die
     * Unterstuetzung, nach der er aussah: ReadBlock(1292) liest 1297 Byte,
     * und von den 55 Original-.PLA im Korpus haben genau 38 diese Groesse.
     * Keine einzige HASCS-I-Datei ist darunter -- die sind 576 oder 580 --,
     * und test_scan_save_files_mixed hielt das Loch schon als Kommentar
     * fest (".PLA (576 = invalid)"), ohne dass es jemandem auffiel.
     * Geschrieben hat der Port das Format ohnehin seit langem nicht mehr.
     * Ein halb funktionierender zweiter Leser fuer Dateien, die niemand
     * hier erzeugt, kostet mehr als er traegt -- diese Sitzung hat zweimal
     * vorgefuehrt, was ein paralleler Pfad kostet. */
    Assign(s, Spieler.Name);
    Korrektur(s);
    MakeCode(s);
    Concat(jsonpath, PlaPath, s);
    Concat(jsonpath, jsonpath, ".sav");

    if (Load) {
        if (!IsJSONSave(jsonpath)) {
            Concat(msg, "Spieler Lesefehler: ", jsonpath);
            Error(msg, 0);
            FileError = TRUE;
            return;
        }
        LoadPlayerJSON(jsonpath);
    } else {
        SavePlayerJSON(jsonpath);
    }
}

void LoadOldPlayer(void) {
    /*unsigned long Count;*/ unsigned i; /*String60Typ s; int b;*/
    LoadOrSavePlayer(TRUE);
    Spieler.Gold = 0; Spieler.Nahrung = 0; Spieler.Moves = 0;
    Spieler.Permanent = STot|SAusruhen|SReitet|SMann;
    Spieler.Status = Spieler.Status & (SMann|SReitet);
    Spieler.AnzGegenstaende = 0; Spieler.LevelNumber = 1;
    Spieler.rechteHand.KennNummer = 0; Spieler.linkeHand.KennNummer = 0;
    Spieler.Ruestung.KennNummer = 0; Spieler.Ring.KennNummer = 0;
    for (i = 1; i <= MaxRuck; i++)
        Spieler.Rucksack[i].KennNummer = 0;
    for (i = 1; i <= MaxFlags; i++)
        Spieler.Flags[i] = 0;
    memset(Spieler.OldLevels, 0, sizeof Spieler.OldLevels);
    /* `Schluessel := 0` (HASCS_II.204/HASCSDIS.MOD:502): der Spielstand
       hat den Bund eben mitgebracht, und ein alter Charakter faengt ein
       neues Spiel ohne ihn an, wie ohne Rucksack und Gold. */
    SchluesselBundLeeren();
}

/* Leveldatei *************************************************/

static void Skip(CharPtr *ref_p, char c)
{
#define p (*ref_p)
	while (*p != c && *p >= ' ') p++;
	if (*p != '\0') p++;
#undef p
}

static void GetLine(CharPtr *ref_p, char *s)
{
#define p (*ref_p)
	unsigned i;
	i = 0;
	while (*p >= ' ') {
		s[i] = *p; i++; p++;
	}
	s[i] = '\0';
#undef p
}

static unsigned GetCard(CharPtr *ref_p)
{
#define p (*ref_p)
	unsigned v;
	v = 0;
	while (*p == ' ' || *p == '#') p++;
	while (*p >= '0' && *p <= '9') {
		v = v * 10 + *p - '0';
		p++;
	}
	return v;
#undef p
}

static int NextLine(CharPtr *ref_p)
{
#define p (*ref_p)
	while (*p >= ' ') p++;
	while (*p != '\0' && *p != 10) p++;
	if (*p != 0) p++;
	return *p != '\0';
#undef p
}

static void SetString(CharPtr *ref_p, char *s)
{
#define p (*ref_p)
	unsigned i;
	for (i = 0; i <= HIGH(s); i++) {
		if (s[i] == '\0') return;
		*p++ = s[i];
	}
#undef p
}

static void SetCard(CharPtr *ref_p, unsigned c, unsigned l)
{
#define p (*ref_p)
	String20Typ s;
	CardToString(c, l, s);
	SetString(&p, s);
	if (l != 1) SetString(&p, "#");
#undef p
}

static void SetLF(CharPtr *ref_p)
{
#define p (*ref_p)
	*p++ = 13;
	*p++ = 10;
#undef p
}

static void WriteMonster(CharPtr *ref_p, MonsterTyp *ref_m)
{
#define p (*ref_p)
#define m (*ref_m)
	SetString(&p, "M#");
	SetCard(&p, m.x, 4); SetCard(&p, m.y, 4); SetCard(&p, m.Typ, 4); SetCard(&p, m.Status, 4);
	SetCard(&p, m.Trefferwurf, 4); SetCard(&p, m.Schaden, 4); SetCard(&p, m.Bonus, 4);
	SetCard(&p, m.TP, 4); SetCard(&p, m.Sprich, 4); SetCard(&p, m.Spezial, 4);
	SetString(&p, m.Name);
	SetLF(&p);
#undef m
#undef p
}

static void WriteGegenstand(CharPtr *ref_p, GegenstandTyp *ref_g)
{
#define p (*ref_p)
#define g (*ref_g)
	SetString(&p, "G#");
	SetCard(&p, g.x, 4); SetCard(&p, g.y, 4); SetCard(&p, g.Sprite, 4);
	SetCard(&p, g.Flags, 4); SetCard(&p, g.Spezial, 4);
	SetCard(&p, g.KennNummer, 4); SetCard(&p, g.Ring, 4); SetCard(&p, g.RingWirkung, 4);
	SetCard(&p, g.RingDauer, 4); SetString(&p, g.Name);
	SetLF(&p);
#undef g
#undef p
}

static void WriteParameter(CharPtr *ref_p, ParameterTyp *ref_a)
{
#define p (*ref_p)
#define a (*ref_a)
	SetString(&p, "P#");
	SetCard(&p, a.x, 4); SetCard(&p, a.y, 4); SetCard(&p, a.Art, 4);
	SetCard(&p, a.xhoch, 4); SetCard(&p, a.yhoch, 4); SetCard(&p, a.Levelhoch, 4);
	SetCard(&p, a.xrunter, 4); SetCard(&p, a.yrunter, 4); SetCard(&p, a.Levelrunter, 4);
	SetLF(&p);
#undef a
#undef p
}

void WriteLevel(char *Name)
{
	CharPtr p;
	unsigned i;
	int h;

	Buffer = GetBuffer(BufferSize);
	p = Buffer;
	SetString(&p, "*    x    y  Typ Stat Tref Scha Bonu   TP  Dia Spez Name");
	SetLF(&p);
	for (i = 1; i <= AnzahlMonster; i++) WriteMonster(&p, &Monster[i]);
	SetString(&p, "*    x    y Must Flag Spez  Typ   P1   P2   P3 Name");
	SetLF(&p);
	for (i = 1; i <= AnzahlGegen; i++) WriteGegenstand(&p, &Gegenstand[i]);
	SetString(&p, "*    x    y  Typ   P1   P2   P3   P4   P5   P6");
	SetLF(&p);
	for (i = 1; i <= AnzahlParameter; i++) WriteParameter(&p, &Parameter[i]);
/*
	for (i = 0; i <= MaxSprites-1; i++) {
		SetString(&p, "#FELD.NAME("); SetCard(&p, i, 1); SetString(&p, ') = "');
		SetString(&p, Felder[i].Name); SetString(&p, '"'); SetLF(&p);
		SetString(&p, "#FELD.SPEZIAL("); SetCard(&p, i, 1); SetString(&p, ') = ');
		SetCard(&p, Felder[i].Spezial % 128, 1); SetLF(&p);
	}
*/
	h = CreateFile(Name);
	WriteFile(h, p - Buffer, Buffer);
	CloseFile(h);
}

static void ReadMonster(CharPtr *ref_p) {
#define p (*ref_p)
    MonsterTyp m;
    p++;
    m.x = GetCard(&p); m.y = GetCard(&p); m.Typ = GetCard(&p); m.Status = GetCard(&p);
    m.Trefferwurf = GetCard(&p); m.Schaden = GetCard(&p); m.Bonus = GetCard(&p);
    m.TP = GetCard(&p); m.Sprich = GetCard(&p); m.Spezial = GetCard(&p);
    Skip(&p, '#'); GetLine(&p, m.Name);
    NewMonster(m.x, m.y, &m);
#undef p
}

static void ReadGegen(CharPtr *ref_p) {
#define p (*ref_p)
    GegenstandTyp g;
    p++;
    g.x = GetCard(&p); g.y = GetCard(&p); g.Sprite = GetCard(&p);
    g.Flags = GetCard(&p); g.Spezial = GetCard(&p);
    g.KennNummer = GetCard(&p); g.Ring = GetCard(&p); g.RingWirkung = GetCard(&p);
    g.RingDauer = GetCard(&p); Skip(&p, '#'); GetLine(&p, g.Name);
    NewGegenstand(g.x, g.y, &g);
#undef p
}

static void ReadParameter(CharPtr *ref_p) {
#define p (*ref_p)
    ParameterTyp o;
    p++;
    o.x = GetCard(&p); o.y = GetCard(&p); o.Art = GetCard(&p);
    o.xhoch = GetCard(&p); o.yhoch = GetCard(&p); o.Levelhoch = GetCard(&p);
    o.xrunter = GetCard(&p); o.yrunter = GetCard(&p); o.Levelrunter = GetCard(&p);
    NewParameter(o.x, o.y, &o);
#undef p
}

void ReadLevel(char *Name) {
    unsigned long l;
    int h;
    CharPtr p;

    l = FileLength(Name);
    if (FileError)
        return;
    Buffer = GetBuffer(l);
    h = OpenFile(Name);
    ReadFile(h, l, Buffer);
    CloseFile(h);
    while (AnzahlMonster > 0)
        DeleteMonster(Monster[1].x, Monster[1].y);
    while (AnzahlGegen > 0)
        DeleteGegenstand(Gegenstand[1].x, Gegenstand[1].y);
    while (AnzahlParameter > 0)
        DeleteParameter(Parameter[1].x, Parameter[1].y);
    p = Buffer;
    do {
        switch (*p) {
        case 'M' : ReadMonster(&p); break;
        case 'G' : ReadGegen(&p); break;
        case 'P' : ReadParameter(&p); break;
        }
    } while (NextLine(&p));
}


void LoadIniTexts(void)
{
	/* Load INI text table. Two formats exist:
	 *   Binary (.INI): 4-byte header + ReadBlock-encrypted data.
	 *   Plaintext (.TXT): raw 'T#N#string' entries (Das Taschentuch etc).
	 * After loading, both produce 'T <number> #<string>' text with '*' comments. */
	char path[DateiPfadLaenge];
	int h;
	unsigned char hdr[4];
	unsigned data_len, i;
	char *buf, *p;

	/* Start from empty, whatever happens below.
	   The table used to be cleared only once the file had been read, so
	   every early return -- no INI file at all, which is every HASCS I
	   game, or a file that will not open -- left the previous game's
	   words in place to answer this game's #NNN# lookups. One process
	   plays one game in the suites, so it took a corpus sweep to see it:
	   Mirdad resolved five labels against Gaia's table. From the launcher
	   it is reachable by playing one game, coming back and starting
	   another. */
	AnzahlTexte = 0;

	if (IniFile[0] == '\0')
		return; /* No INI file — caller will use hardcoded defaults */

	/* IniFile ist ein Dateiname; ein Pfad darin passte nicht, und ein
	   gekuerzter oeffnete eine andere Datei. */
	if (snprintf(path, sizeof path, "%s%s", PrgPath, IniFile)
	    >= (int)sizeof path) {
		Fehler("INI-Pfad zu lang: ", IniFile);
		FileError = TRUE;
		return;
	}
	h = OpenFile(path);
	if (FileError) return;

	ReadFile(h, 4, hdr);
	if (FileError) { CloseFile(h); return; }

	if (hdr[0] == '*' || hdr[0] == 'T' || hdr[0] == '#') {
		/* Plaintext format — read entire file as text */
		struct stat st;
		CloseFile(h);
		if (stat(path, &st) != 0) return;
		data_len = (unsigned)st.st_size;
		Buffer = GetBuffer(data_len + 16);
		buf = GetBuffer(data_len + 16);
		h = OpenFile(path);
		if (FileError) return;
		ReadFile(h, data_len, buf);
		buf[data_len] = '\0';
		CloseFile(h);
		if (FileError) return;
	} else {
		/* Binary encrypted format */
		data_len = hdr[0] * 256 + hdr[1];
		Buffer = GetBuffer(data_len + 16);
		buf = GetBuffer(data_len + 16);
		ReadBlock(h, data_len, buf);
		CloseFile(h);
		if (FileError) return;
	}

	/* Parse text entries. Three formats supported:
	 *   T#<num>#<text>                          — HASCS II plaintext (Sample = 0)
	 *   S#<num>#<sound>#<text>                  — HASCS II with sound
	 *   #text.string(<num>) := "<text>"         — HASCS III dialog-script INI */
	p = buf;
	AnzahlTexte = 0;

	/* Detect format: #text.string vs T#/S# */
	{
		char *probe = buf;
		while (*probe != '\0' && ((unsigned char)*probe <= ' ' || *probe == '*')) {
			if (*probe == '*')
				while (*probe != '\0' && (unsigned char)*probe >= ' ') probe++;
			else
				probe++;
		}
		if (strncmp(probe, "#text.string", 12) == 0
		    || strncmp(probe, "#sound", 6) == 0
		    || strncmp(probe, "#picture", 8) == 0) {
			/* HASCS III dialog-script INI format:
			 * #text.string(N) := "text"
			 * #sound N[, M]
			 * #picture N */
			while (*p != '\0') {
				/* Skip whitespace and comment lines */
				while (*p != '\0' && (unsigned char)*p <= ' ') p++;
				if (*p == '*') {
					while (*p != '\0' && (unsigned char)*p >= ' ') p++;
					continue;
				}
				if (*p == '\0') break;

				if (strncmp(p, "#text.string(", 13) == 0) {
					p += 13;
					unsigned num = 0;
					while (*p >= '0' && *p <= '9') {
						num = num * 10 + (*p - '0');
						p++;
					}
					/* Skip ') := "' */
					while (*p != '\0' && *p != '"') p++;
					if (*p == '"') p++;

					if (AnzahlTexte >= MaxText) break;
					AnzahlTexte++;
					Text[AnzahlTexte].Nummer = num;
					Text[AnzahlTexte].Sample = 0;
					i = 0;
					while (*p != '\0' && *p != '"'
					       && i < sizeof(Text[0].String) - 1) {
						Text[AnzahlTexte].String[i++] = *p++;
					}
					Text[AnzahlTexte].String[i] = '\0';
					AtariToUtf8InPlace(Text[AnzahlTexte].String,
					                   sizeof Text[AnzahlTexte].String);
					if (*p == '"') p++;
				}
				/* Skip to end of line */
				while (*p != '\0' && (unsigned char)*p >= ' ') p++;
			}
			Buffer = GetBuffer(BufferSize);
			return;
		}
	}

	/* Standard T#/S# format */
	for (;;) {
		while (*p != '\0' && (unsigned char)*p <= ' ') p++;
		while (*p == '*') {
			while (*p != '\0' && (unsigned char)*p >= ' ') p++;
			while (*p != '\0' && (unsigned char)*p < ' ') p++;
		}
		int is_sound = (*p == 'S');
		if (*p != 'T' && *p != 'S') break;
		if (AnzahlTexte >= MaxText) break;
		AnzahlTexte++;

		while (*p != '\0' && (*p < '0' || *p > '9')) p++;
		{
			unsigned num = 0;
			while (*p >= '0' && *p <= '9') {
				num = num * 10 + (*p - '0');
				p++;
			}
			Text[AnzahlTexte].Nummer = num;
		}

		/* Skip past the '#' after the text number */
		while (*p != '\0' && *p != '#') p++;
		if (*p == '#') p++;

		/* S# entries have an extra sound number before the text:
		 * S#111#109#text  →  num=111, sample=109, text="text" */
		unsigned sample = 0;
		if (is_sound) {
			while (*p >= '0' && *p <= '9') {
				sample = sample * 10 + (*p - '0');
				p++;
			}
			while (*p != '\0' && *p != '#') p++;
			if (*p == '#') p++;
		}

		i = 0;
		while ((unsigned char)*p >= ' ' && i < sizeof(Text[0].String) - 1) {
			Text[AnzahlTexte].String[i++] = *p++;
		}
		Text[AnzahlTexte].String[i] = '\0';
		AtariToUtf8InPlace(Text[AnzahlTexte].String,
		                   sizeof Text[AnzahlTexte].String);
		Text[AnzahlTexte].Sample = sample;
	}

	Buffer = GetBuffer(BufferSize);
}


/* Ein Spiel ohne eigene Texte (HASCS I, Vartoria) bekommt HASCS IVs
 * eigene ganz -- die Tabelle steht in Output.c (StandardTexte), weil auch
 * Aufloesen sie fragt. */
void LoadDefaultTexts(void)
{
	unsigned i, n = StandardTexteZahl();
	if (n > MaxText) n = MaxText;
	AnzahlTexte = n;
	for (i = 0; i < n; i++) {
		const char *s;
		Text[i + 1].Nummer = StandardTextBei(i, &s);
		strncpy(Text[i + 1].String, s, sizeof Text[0].String - 1);
		Text[i + 1].String[sizeof Text[0].String - 1] = '\0';
		Text[i + 1].Sample = 0;
	}
}

/* Inscription system *****************************************************/

unsigned LoadInschrift(unsigned n)
{
	char name[64], result[256];   /* ein Dateiname, NAME_MAX */
	FILE *f;
	unsigned char hdr[4];
	unsigned zz, payload;

	InschriftZeilenZahl = 0;
	if (InsPath[0] == '\0')
		return 0;

	/* Ein natives Spiel: INSCHRIFT.NNN, UTF-8, jede Zeile eine Zeile
	   und keine Endmarke -- ein "*" ist in einer Inschrift Inhalt
	   (DoInschrift ueberspringt ihn), und TTEXTs Endmarke "*" haette
	   ihn verschluckt. */
	if (Fmt.Nativ) {
		char path[sizeof InsPath + 32], zeile[sizeof Inschrift[0] + 8];
		unsigned z = 0;
		snprintf(path, sizeof path, "%sINSCHRIFT.%03u", InsPath, n);
		f = fopen(path, "rb");
		if (!f) return 0;
		while (fgets(zeile, sizeof zeile, f)) {
			size_t len = strlen(zeile);
			while (len > 0 && (zeile[len-1] == '\n' || zeile[len-1] == '\r'))
				zeile[--len] = '\0';
			if (z >= MaxInschrift) break;
			z++;
			Utf8CopyChars(Inschrift[z], sizeof Inschrift[z], zeile, 60);
		}
		fclose(f);
		InschriftZeilenZahl = z;
		return z;
	}

	/* Try binary format first: TEXT.NNN */
	sprintf(name, "TEXT.%03u", n);
	if (FindFileCI(InsPath, name, result)) {
		char path[DateiPfadLaenge];
		snprintf(path, sizeof path, "%s%s", InsPath, result);
		f = fopen(path, "rb");
		if (f) {
			/* Read 4-byte header: [ZeilenZahl:2BE][Nummer:2BE] */
			if (fread(hdr, 1, 4, f) == 4) {
				zz = (hdr[0] << 8) | hdr[1];
				/* The file is a contiguous dump of the original's
				 * Inschrift array. String60Typ (ARRAY[0..60] OF CHAR) is
				 * 61 bytes but sits on a 62-byte stride in an array on the
				 * 68000, and the array is 1-based -- so line i begins at
				 * offset (i-1)*62 and the first line is at offset 0.
				 *
				 * The writer's length is a different formula for the same
				 * thing, (ZeilenZahl+1)*61, which is the larger of the two
				 * up to 61 lines -- so the file carries 61-ZeilenZahl bytes
				 * of padding past the last line, and above 61 lines it is
				 * short instead. */
				fseek(f, 0, SEEK_END);
				long fsize = ftell(f);
				if (zz <= MaxInschrift
				 && fsize == 4 + (long)(zz + 1) * 61) {
					fseek(f, 4, SEEK_SET);
					payload = (zz + 1) * 61;
					char buf[(MaxInschrift + 2) * 62];
					if (payload <= sizeof buf
					 && fread(buf, 1, payload, f) == payload) {
						V1DecodeBuffer(0, payload, buf);
						unsigned i;
						for (i = 1; i <= zz; i++) {
							unsigned off = (i - 1) * 62;
							if (off + 61 <= payload) {
								{   char roh[62];
								    memcpy(roh, buf + off, 61);
								    roh[61] = 0;
								    AtariToUtf8(roh, Inschrift[i],
								                sizeof Inschrift[i]); }
							} else {
								/* Above 61 lines the writer's length runs
								 * out before the last record does. */
								unsigned avail = off < payload
								               ? payload - off : 0;
								if (avail > 60) avail = 60;
								{   char roh[62];
								    memcpy(roh, buf + off, avail);
								    roh[avail] = 0;
								    AtariToUtf8(roh, Inschrift[i],
								                sizeof Inschrift[i]); }
							}
						}
						InschriftZeilenZahl = zz;
					}
				}
			}
			fclose(f);
			if (InschriftZeilenZahl > 0)
				return InschriftZeilenZahl;
		}
	}

	/* Plaintext fallback: TTEXT.NNN */
	sprintf(name, "TTEXT.%03u", n);
	if (FindFileCI(InsPath, name, result)) {
		char path[DateiPfadLaenge];
		snprintf(path, sizeof path, "%s%s", InsPath, result);
		f = fopen(path, "r");
		if (f) {
			unsigned z = 0;
			char line[128];
			while (fgets(line, sizeof line, f)) {
				/* Strip trailing newline */
				int len = strlen(line);
				while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r'))
					line[--len] = '\0';
				/* Sentinel: line starting with '*' */
				if (line[0] == '*')
					break;
				z++;
				if (z <= MaxInschrift) {
					/* Die Codepage des ST, wie im Binaerzweig
					   oben -- hier stand die Zeile roh im
					   UTF-8-Puffer (Review N22). */
					line[60] = '\0';
					AtariToUtf8(line, Inschrift[z],
					            sizeof Inschrift[z]);
				}
			}
			fclose(f);
			if (z > MaxInschrift) z = MaxInschrift;
			InschriftZeilenZahl = z;
			return InschriftZeilenZahl;
		}
	}

	return 0;
}

void DoInschrift(void)
{
	unsigned i;

	/* Pre-fill dialog history with all visible inscription lines. */
	DialogHistoryClear();
	unsigned spalten = 0;
	for (i = 1; i <= InschriftZeilenZahl; i++) {
		if (Inschrift[i][0] == '*' && Inschrift[i][1] == '\0')
			continue;
		if (Inschrift[i][0] == '-')
			continue;
		DialogHistoryPush(Inschrift[i]);
		unsigned l = strlen(Inschrift[i]);
		if (l > spalten) spalten = l;
	}

	unsigned zeilen = DialogHistoryCount;
	if (zeilen == 0) return;
	if (spalten > 60) spalten = 60;
	if (zeilen > 17) zeilen = 17;
	if (spalten == 0) spalten = 40;
	/* Die Zeilen kamen, bevor das Fenster seine Breite kannte. */
	for (i = 0; i < DialogHistoryCount; i++)
		DialogHistorySpalten[i] = (unsigned char)spalten;

	/* Open a centered dialog window. */
	unsigned rx = 18 - (spalten - 1) / 4;
	unsigned ry = 11 - (zeilen - 1) / 2;
	unsigned rx2 = rx + (spalten - 1) / 2 + 2;
	unsigned ry2 = ry + (zeilen - 1) + 2;
	unsigned xOff = rx * 2 + 2;

	ReserveScreen(rx, ry, rx2, ry2);
	GespraechFensterMerken(spalten);

	/* Display with viewport-based scrolling from the buffer. */
	DialogViewport(rx, ry, rx2, xOff, zeilen, 0, DV_MODE_ALL);

	RestoreScreen();
}

void InitDisk(void)
{
	/* VersionsNummer = 7; erste Farbversion */
	/* VersionsNummer = 8; HASCS II schwarz-weiß */
	/* VersionsNummer = 9; HASCS III */
	VersionsNummer = 10; /* mit Karte */

	*LastSprites = *"";
	*LastDat = *"";
	NewSprites = FALSE;

	/* Until a game is activated, Fmt describes the later generations --
	   which is what every `== HASCS_VERSION_x` test used to fall through
	   to when nothing had set the version yet. A zeroed Fmt would make
	   the sprite loader read banks of no sprites and say nothing. */
	FmtInit(HASCS_VERSION_UNKNOWN);

	Buffer = GetBuffer(BufferSize);
}

/* ===== Save file browser ===== */

static int cmp_save_mtime_desc(const void *a, const void *b) {
	const SaveFileInfo *sa = a, *sb = b;
	if (sb->mtime > sa->mtime) return 1;
	if (sb->mtime < sa->mtime) return -1;
	return 0;
}

/* ===== JSON save format ===== */

static cJSON *ItemToJSON(GegenstandTyp *g)
{
	cJSON *j = cJSON_CreateObject();
	cJSON_AddStringToObject(j, "name", g->Name);
	cJSON_AddNumberToObject(j, "x", g->x);
	cJSON_AddNumberToObject(j, "y", g->y);
	cJSON_AddNumberToObject(j, "flags", g->Flags);
	cJSON_AddNumberToObject(j, "dialog", g->Dialog);
	cJSON_AddNumberToObject(j, "sprite", g->Sprite);
	/* Which bank the icon comes from. Without it a reloaded HASCS I
	   character draws every carried item from the wrong one. */
	cJSON_AddNumberToObject(j, "spriteBank", g->SpriteBank);
	cJSON_AddNumberToObject(j, "spezial", g->Spezial);
	cJSON_AddNumberToObject(j, "kennNummer", g->KennNummer);
	cJSON_AddNumberToObject(j, "p1", g->Ring);  /* union field 1 */
	cJSON_AddNumberToObject(j, "p2", g->RingWirkung);  /* union field 2 */
	cJSON_AddNumberToObject(j, "p3", g->RingDauer);  /* union field 3 */
	/* Die aufgeloeste Schicht -- was der Gegenstand *tut*, nicht was in
	   seinem Datensatz stand. Ohne sie trug ein wieder geladener Held
	   einen Ring, der nichts tut, und Phiolen, die nichts tun:
	   NimmPhiole schaltet auf WirkArt, und JSONToItem nullt vorher.
	   Sie ist zwar aus den Unionsworten ableitbar, solange Fmt steht --
	   und beim Lesen eines alten Spielstands wird sie genau so
	   wiederhergestellt --, aber ein Spielstand soll sagen koennen, was
	   er meint, ohne dass jemand die Generation kennt. */
	cJSON_AddNumberToObject(j, "wirkArt", g->WirkArt);
	cJSON_AddNumberToObject(j, "wirkWert", g->WirkWert);
	cJSON_AddNumberToObject(j, "wirkText", g->WirkText);
	cJSON_AddNumberToObject(j, "ringStatus", g->RingStatus);
	cJSON_AddNumberToObject(j, "ringSonder", g->RingSonder);
	cJSON_AddNumberToObject(j, "ringWertNr", g->RingWertNr);
	cJSON_AddNumberToObject(j, "ringWertUm", g->RingWertUm);
	return j;
}

/* Ob der Spielstand, der gerade gelesen wird, schon nach den heutigen
   Regeln abgeleitet ist ("ableitung"). */
static int SpielstandAbleitung;

static void JSONToItem(cJSON *j, GegenstandTyp *g)
{
	cJSON *v;
	memset(g, 0, sizeof *g);
	if (!j || !cJSON_IsObject(j)) return;
	v = cJSON_GetObjectItem(j, "name");
	/* Bounded: the length comes from the file, the limit must not. */
	if (v && cJSON_IsString(v))
		Utf8CopyChars(g->Name, sizeof g->Name, v->valuestring, 20);
	v = cJSON_GetObjectItem(j, "x"); if (v) g->x = v->valueint;
	v = cJSON_GetObjectItem(j, "y"); if (v) g->y = v->valueint;
	v = cJSON_GetObjectItem(j, "flags"); if (v) g->Flags = v->valueint;
	v = cJSON_GetObjectItem(j, "dialog"); if (v) g->Dialog = v->valueint;
	v = cJSON_GetObjectItem(j, "sprite"); if (v) g->Sprite = v->valueint;
	v = cJSON_GetObjectItem(j, "spriteBank"); if (v) g->SpriteBank = v->valueint;
	v = cJSON_GetObjectItem(j, "spezial"); if (v) g->Spezial = v->valueint;
	v = cJSON_GetObjectItem(j, "kennNummer"); if (v) g->KennNummer = v->valueint;
	v = cJSON_GetObjectItem(j, "p1"); if (v) g->Ring = v->valueint;
	v = cJSON_GetObjectItem(j, "p2"); if (v) g->RingWirkung = v->valueint;
	v = cJSON_GetObjectItem(j, "p3"); if (v) g->RingDauer = v->valueint;

	/* Die aufgeloeste Schicht. Ein Spielstand, der aelter ist als sie,
	   hat die Schluessel nicht -- dann wird sie neu berechnet, was
	   genau geht, weil sie aus den Unionsworten und Fmt ableitbar ist
	   und Fmt beim Laden einer Figur steht. So repariert sich ein alter
	   Spielstand selbst, statt mit einem toten Ring weiterzulaufen.
	   Deshalb auch keine neue Formatversion: die Schluessel sind
	   zusaetzlich, und einen vorhandenen Spielstand zu verweigern waere
	   teurer als ihn zu heilen. */
	v = cJSON_GetObjectItem(j, "wirkArt");
	if (v) {
		g->WirkArt = v->valueint;
		v = cJSON_GetObjectItem(j, "wirkWert");
		if (v) g->WirkWert = v->valueint;
		v = cJSON_GetObjectItem(j, "wirkText");
		if (v) g->WirkText = v->valueint;
		v = cJSON_GetObjectItem(j, "ringStatus");
		if (v) g->RingStatus = v->valueint;
		v = cJSON_GetObjectItem(j, "ringSonder");
		if (v) g->RingSonder = v->valueint;
		v = cJSON_GetObjectItem(j, "ringWertNr");
		if (v) g->RingWertNr = v->valueint;
		v = cJSON_GetObjectItem(j, "ringWertUm");
		if (v) g->RingWertUm = v->valueint;
		/* Ein Trank, Stab oder Pergament ohne Wirkung: bis zum
		   2026-10-07 baute die Charaktererschaffung die
		   Startausruestung ohne GegenstandAufloesen, und ein
		   Spielstand aus dieser Zeit traegt sie so. Neu rechnen ist
		   hier immer richtig -- einer, der wirklich nichts tut,
		   kommt wieder bei 0 an. */
		if (g->WirkArt == 0
		 && (g->KennNummer == GZauberstab || g->KennNummer == GPergament
		  || g->KennNummer == GPhiole))
			GegenstandAufloesen(g);
		if (SpielstandAbleitung < 2) AlteGegenstaendeAbgleichen(g);
		if (SpielstandAbleitung < 3) AbleitungDreiHeilen(g);
	} else if (g->KennNummer != 0)
		GegenstandAufloesen(g);
}

static cJSON *MonsterToJSON(MonsterTyp *m)
{
	cJSON *j = cJSON_CreateObject();
	cJSON_AddStringToObject(j, "name", m->Name);
	cJSON_AddNumberToObject(j, "trefferwurf", m->Trefferwurf);
	cJSON_AddNumberToObject(j, "schaden", m->Schaden);
	cJSON_AddNumberToObject(j, "bonus", m->Bonus);
	cJSON_AddNumberToObject(j, "x", m->x);
	cJSON_AddNumberToObject(j, "y", m->y);
	cJSON_AddNumberToObject(j, "typ", m->Typ);
	cJSON_AddNumberToObject(j, "status", m->Status);
	cJSON_AddNumberToObject(j, "tp", m->TP);
	cJSON_AddNumberToObject(j, "sprich", m->Sprich);
	cJSON_AddNumberToObject(j, "spezial", m->Spezial);
	{
		cJSON *w = cJSON_AddArrayToObject(j, "werte");
		unsigned k;
		for (k = 0; k < MonsterWertAnzahl; k++)
			cJSON_AddItemToArray(w, cJSON_CreateNumber(m->Werte[k]));
	}
	return j;
}

static void JSONToMonster(cJSON *j, MonsterTyp *m)
{
	cJSON *v;
	memset(m, 0, sizeof *m);
	if (!j || !cJSON_IsObject(j)) return;
	v = cJSON_GetObjectItem(j, "name");
	if (v && cJSON_IsString(v))
		Utf8CopyChars(m->Name, sizeof m->Name, v->valuestring, 20);
	v = cJSON_GetObjectItem(j, "trefferwurf"); if (v) m->Trefferwurf = v->valueint;
	v = cJSON_GetObjectItem(j, "schaden"); if (v) m->Schaden = v->valueint;
	v = cJSON_GetObjectItem(j, "bonus"); if (v) m->Bonus = v->valueint;
	v = cJSON_GetObjectItem(j, "x"); if (v) m->x = v->valueint;
	v = cJSON_GetObjectItem(j, "y"); if (v) m->y = v->valueint;
	v = cJSON_GetObjectItem(j, "typ"); if (v) m->Typ = v->valueint;
	v = cJSON_GetObjectItem(j, "status"); if (v) m->Status = v->valueint;
	v = cJSON_GetObjectItem(j, "tp"); if (v) m->TP = v->valueint;
	v = cJSON_GetObjectItem(j, "sprich"); if (v) m->Sprich = v->valueint;
	v = cJSON_GetObjectItem(j, "spezial"); if (v) m->Spezial = v->valueint;
	v = cJSON_GetObjectItem(j, "werte");
	if (v && cJSON_IsArray(v)) {
		unsigned k;
		for (k = 0; k < MonsterWertAnzahl; k++) {
			cJSON *e = cJSON_GetArrayItem(v, (int)k);
			if (e && cJSON_IsNumber(e) && e->valueint > 0)
				m->Werte[k] = (unsigned)e->valueint;
		}
	}
	/* Ein Spielstand von vor den Werten: die Tabelle ergaenzt. Ein
	   leeres Reittier ist keines und bekommt nichts. */
	if (m->Name[0]) MonsterWerteSetzen(m);
}

void SavePlayerJSON(char *path)
{
	cJSON *root = cJSON_CreateObject();
	unsigned i;

	/* Metadata */
	cJSON_AddStringToObject(root, "format", SaveFormatMagic);
	cJSON_AddNumberToObject(root, "version", SaveFormatVersion);
	/* Nach welchen Regeln die Gegenstaende abgeleitet sind: 2 seit dem
	   2026-10-17 (Teleport mit Reichweite, Zaehler von HASCS I, Magie in
	   P3). Ein Spielstand ohne den Schluessel ist aelter und wird beim
	   Laden geheilt (AlteGegenstaendeAbgleichen) -- ein neuer nie. */
	cJSON_AddNumberToObject(root, "ableitung", 3);
	cJSON_AddStringToObject(root, "game", ActiveGameTitle);
	cJSON_AddNumberToObject(root, "timestamp", (double)time(NULL));

	/* Player scalar fields */
	cJSON *player = cJSON_AddObjectToObject(root, "player");
	cJSON_AddStringToObject(player, "name", Spieler.Name);
	cJSON_AddNumberToObject(player, "x", Spieler.x);
	/* Where this game began -- the HASCS I revival returns here. */
	cJSON_AddNumberToObject(player, "startX", Spieler.StartX);
	cJSON_AddNumberToObject(player, "startY", Spieler.StartY);
	cJSON_AddNumberToObject(player, "y", Spieler.y);
	cJSON_AddNumberToObject(player, "tp", Spieler.TP);
	cJSON_AddNumberToObject(player, "tpMax", Spieler.TPMax);
	cJSON_AddNumberToObject(player, "gold", Spieler.Gold);
	cJSON_AddNumberToObject(player, "nahrung", Spieler.Nahrung);
	cJSON_AddNumberToObject(player, "grad", Spieler.Grad);
	cJSON_AddNumberToObject(player, "lernen", Spieler.Lernen);
	cJSON_AddNumberToObject(player, "st", Spieler.St);
	cJSON_AddNumberToObject(player, "ko", Spieler.Ko);
	cJSON_AddNumberToObject(player, "ge", Spieler.Ge);
	cJSON_AddNumberToObject(player, "in", Spieler.In);
	cJSON_AddNumberToObject(player, "zt", Spieler.Zt);
	cJSON_AddNumberToObject(player, "ch", Spieler.Ch);
	cJSON_AddNumberToObject(player, "sprite", Spieler.Sprite);
	cJSON_AddNumberToObject(player, "sichtweite", Spieler.Sichtweite);
	/* Abgeleitet, nicht mitgefuehrt: siehe das Ende von LoadPlayerJSON. */
	Spieler.AnzGegenstaende = MaxRuck - RucksackFreieAnzahl();
	cJSON_AddNumberToObject(player, "anzGegenstaende", Spieler.AnzGegenstaende);
	cJSON_AddNumberToObject(player, "levelNumber", Spieler.LevelNumber);
	cJSON_AddNumberToObject(player, "status", Spieler.Status);
	cJSON_AddNumberToObject(player, "permanent", Spieler.Permanent);
	cJSON_AddNumberToObject(player, "typ", Spieler.Typ);
	cJSON_AddNumberToObject(player, "ep", Spieler.EP);
	cJSON_AddNumberToObject(player, "epNext", Spieler.EPnext);
	cJSON_AddNumberToObject(player, "moves", Spieler.Moves);

	/* Equipment */
	cJSON *equip = cJSON_AddObjectToObject(root, "equipment");
	cJSON_AddItemToObject(equip, "rechteHand", ItemToJSON(&Spieler.rechteHand));
	cJSON_AddItemToObject(equip, "linkeHand", ItemToJSON(&Spieler.linkeHand));
	cJSON_AddItemToObject(equip, "ruestung", ItemToJSON(&Spieler.Ruestung));
	cJSON_AddItemToObject(equip, "ring", ItemToJSON(&Spieler.Ring));

	/* Backpack */
	cJSON *ruck = cJSON_AddArrayToObject(root, "rucksack");
	for (i = 1; i <= MaxRuck; i++)
		cJSON_AddItemToArray(ruck, ItemToJSON(&Spieler.Rucksack[i]));

	/* Mount */
	cJSON_AddItemToObject(root, "mount", MonsterToJSON(&Spieler.ReitTier));

	/* Der Schluesselbund. Er liegt neben dem Rucksack, nicht darin --
	   siehe Global.h -- und deshalb auch hier neben ihm. */
	{
		cJSON *bund = cJSON_AddArrayToObject(root, "schluesselbund");
		unsigned k;
		for (k = 1; k <= AnzahlSchluessel; k++)
			cJSON_AddItemToArray(bund,
				ItemToJSON(&SchluesselBund[k]));
	}

	/* Flags */
	cJSON *flags = cJSON_AddArrayToObject(root, "flags");
	for (i = 1; i <= MaxFlags; i++)
		cJSON_AddItemToArray(flags, cJSON_CreateNumber(Spieler.Flags[i]));

	/* Visited levels (bitset → array of level numbers) */
	cJSON *visited = cJSON_AddArrayToObject(root, "visitedLevels");
	for (i = 0; i < 1000; i++)
		if (Spieler.OldLevels[i / 8] & (1 << (i % 8)))
			cJSON_AddItemToArray(visited, cJSON_CreateNumber(i));

	/* Write to file */
	char *text = cJSON_Print(root);
	if (text) {
		FILE *f = fopen(path, "w");
		/* Wer eine Datei oeffnet, sagt neu, wie es ausging -- wie
		   OpenFile und CreateFile (System.c, bei CloseFile). Bisher
		   hing das Ergebnis an dem, was vorher in FileError stand. */
		FileError = f == NULL;
		if (f) {
			if (fputs(text, f) < 0) FileError = TRUE;
			if (fclose(f) != 0) FileError = TRUE;
		}
		cJSON_free(text);
		SpielstaendeBewahren();
	}
	cJSON_Delete(root);
}

void LoadPlayerJSON(char *path)
{
	unsigned i;
	/* A refusal must leave the character alone. This function fills
	   Spieler as it parses, so the way to promise that is to keep a copy
	   and put it back on any path that gives up. */
	SpielerTyp keep = Spieler;
	FILE *f = fopen(path, "r");
	FileError = f == NULL;          /* eine neue Datei, siehe SavePlayerJSON */
	if (!f) return;

	fseek(f, 0, SEEK_END);
	long len = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *buf = malloc(len + 1);
	if (!buf) { fclose(f); FileError = TRUE; return; }
	fread(buf, 1, len, f);
	buf[len] = '\0';
	fclose(f);

	cJSON *root = cJSON_Parse(buf);
	free(buf);
	if (!root) { FileError = TRUE; return; }
	{
		cJSON *ab = cJSON_GetObjectItem(root, "ableitung");
		SpielstandAbleitung = ab && cJSON_IsNumber(ab) ? ab->valueint : 0;
	}

	/* Der Marker sagt, ob das ueberhaupt ein Spielstand ist -- ohne ihn
	   war jedes JSON mit einem "player"-Objekt darin einer.
	
	   Die *Version* wird bewusst nicht geprueft. Ein Spielstand ist das
	   Einzige in diesem Baum, was dem Spieler gehoert; ihn wegen einer
	   Zahl im Kopf zurueckzuweisen kostet ihn seine Figur, und zu
	   gewinnen ist dabei nichts. Gelesen wird, was zu lesen ist: jedes
	   Feld einzeln und nur, wenn es dasteht, sodass ein aelterer Stand
	   seine Vorgabewerte behaelt und ein neuerer das mitbringt, was
	   diese Fassung schon kennt. Die abgeleiteten Felder eines
	   Gegenstands werden dabei notfalls neu berechnet -- siehe
	   JSONToItem. */
	{
		cJSON *fmt = cJSON_GetObjectItem(root, "format");
		if (!cJSON_IsString(fmt) || !fmt->valuestring
		 || strcmp(fmt->valuestring, SaveFormatMagic) != 0) {
			cJSON_Delete(root);
			Spieler = keep;
			FileError = TRUE;
			return;
		}
	}

	/* Player scalar fields */
	cJSON *player = cJSON_GetObjectItem(root, "player");
	if (!player) {
		cJSON_Delete(root); Spieler = keep; FileError = TRUE; return;
	}

	/* Ein Level, das es nicht geben kann, ist kein Wert, den man
	   lesen und spaeter pruefen kann: LoadLevel und SaveLevel nehmen ihn
	   als Index in Spieler.OldLevels. Abgelehnt, bevor sich etwas
	   aendert. 0 ist kein Level, aber ein Spielstand: "geloest" -- der
	   Sieg speichert die Figur mit Level 0 (Start.c, DoGame liefert 3). */
	{
		cJSON *ln = cJSON_GetObjectItem(player, "levelNumber");
		if (ln && (!cJSON_IsNumber(ln) || ln->valuedouble < 0
			   || ln->valuedouble > MaxLevelNummer)) {
			cJSON_Delete(root);
			Spieler = keep;
			FileError = TRUE;
			Error("Spielstand: levelNumber liegt nicht in 0..999", 1);
			return;
		}
	}

	SchluesselBundLeeren();

	cJSON *v;
	v = cJSON_GetObjectItem(player, "name");
	if (v && cJSON_IsString(v))
		/* Nach Zeichen kuerzen, nicht nach Bytes: der Name steht in
		   fester Spaltenbreite auf dem Schirm, und seit die Puffer
		   UTF-8 tragen, faellt beides auseinander -- sechzig
		   lateinische Zeichen passten durch, zwanzig Umlaute nicht. */
		Utf8CopyChars(Spieler.Name, sizeof Spieler.Name,
		              v->valuestring, 20);
	v = cJSON_GetObjectItem(player, "x"); if (v) Spieler.x = v->valueint;
	v = cJSON_GetObjectItem(player, "startX"); if (v) Spieler.StartX = v->valueint;
	v = cJSON_GetObjectItem(player, "startY"); if (v) Spieler.StartY = v->valueint;
	v = cJSON_GetObjectItem(player, "y"); if (v) Spieler.y = v->valueint;
	v = cJSON_GetObjectItem(player, "tp"); if (v) Spieler.TP = v->valueint;
	v = cJSON_GetObjectItem(player, "tpMax"); if (v) Spieler.TPMax = v->valueint;
	v = cJSON_GetObjectItem(player, "gold"); if (v) Spieler.Gold = v->valueint;
	v = cJSON_GetObjectItem(player, "nahrung"); if (v) Spieler.Nahrung = v->valueint;
	v = cJSON_GetObjectItem(player, "grad"); if (v) Spieler.Grad = v->valueint;
	v = cJSON_GetObjectItem(player, "lernen"); if (v) Spieler.Lernen = v->valueint;
	v = cJSON_GetObjectItem(player, "st"); if (v) Spieler.St = v->valueint;
	v = cJSON_GetObjectItem(player, "ko"); if (v) Spieler.Ko = v->valueint;
	v = cJSON_GetObjectItem(player, "ge"); if (v) Spieler.Ge = v->valueint;
	v = cJSON_GetObjectItem(player, "in"); if (v) Spieler.In = v->valueint;
	v = cJSON_GetObjectItem(player, "zt"); if (v) Spieler.Zt = v->valueint;
	v = cJSON_GetObjectItem(player, "ch"); if (v) Spieler.Ch = v->valueint;
	v = cJSON_GetObjectItem(player, "sprite"); if (v) Spieler.Sprite = v->valueint;
	v = cJSON_GetObjectItem(player, "sichtweite"); if (v) Spieler.Sichtweite = v->valueint;
	v = cJSON_GetObjectItem(player, "anzGegenstaende"); if (v) Spieler.AnzGegenstaende = v->valueint;
	v = cJSON_GetObjectItem(player, "levelNumber"); if (v) Spieler.LevelNumber = v->valueint;
	v = cJSON_GetObjectItem(player, "status"); if (v) Spieler.Status = v->valueint;
	v = cJSON_GetObjectItem(player, "permanent"); if (v) Spieler.Permanent = v->valueint;
	v = cJSON_GetObjectItem(player, "typ"); if (v) Spieler.Typ = v->valueint;
	v = cJSON_GetObjectItem(player, "ep"); if (v) Spieler.EP = (unsigned long)v->valuedouble;
	v = cJSON_GetObjectItem(player, "epNext"); if (v) Spieler.EPnext = (unsigned long)v->valuedouble;
	v = cJSON_GetObjectItem(player, "moves"); if (v) Spieler.Moves = (unsigned long)v->valuedouble;

	/* Equipment */
	cJSON *equip = cJSON_GetObjectItem(root, "equipment");
	if (equip) {
		JSONToItem(cJSON_GetObjectItem(equip, "rechteHand"), &Spieler.rechteHand);
		JSONToItem(cJSON_GetObjectItem(equip, "linkeHand"), &Spieler.linkeHand);
		JSONToItem(cJSON_GetObjectItem(equip, "ruestung"), &Spieler.Ruestung);
		JSONToItem(cJSON_GetObjectItem(equip, "ring"), &Spieler.Ring);
	}

	/* Backpack */
	for (i = 1; i <= MaxRuck; i++)
		memset(&Spieler.Rucksack[i], 0, sizeof(GegenstandTyp));
	cJSON *ruck = cJSON_GetObjectItem(root, "rucksack");
	if (ruck && cJSON_IsArray(ruck)) {
		int n = cJSON_GetArraySize(ruck);
		if (n > MaxRuck) n = MaxRuck;
		for (i = 0; i < (unsigned)n; i++)
			JSONToItem(cJSON_GetArrayItem(ruck, i), &Spieler.Rucksack[i + 1]);
	}

	/* Mount */
	JSONToMonster(cJSON_GetObjectItem(root, "mount"), &Spieler.ReitTier);

	/* Flags */
	for (i = 1; i <= MaxFlags; i++)
		Spieler.Flags[i] = 0;
	cJSON *flags = cJSON_GetObjectItem(root, "flags");
	if (flags && cJSON_IsArray(flags)) {
		int n = cJSON_GetArraySize(flags);
		if (n > MaxFlags) n = MaxFlags;
		for (i = 0; i < (unsigned)n; i++) {
			cJSON *fi = cJSON_GetArrayItem(flags, i);
			if (fi) Spieler.Flags[i + 1] = fi->valueint;
		}
	}

	/* Visited levels (array → bitset) */
	memset(Spieler.OldLevels, 0, sizeof Spieler.OldLevels);
	cJSON *visited = cJSON_GetObjectItem(root, "visitedLevels");
	if (visited && cJSON_IsArray(visited)) {
		int n = cJSON_GetArraySize(visited);
		for (i = 0; i < (unsigned)n; i++) {
			cJSON *li = cJSON_GetArrayItem(visited, i);
			if (li) {
				unsigned lvl = li->valueint;
				if (lvl < 1000)
					Spieler.OldLevels[lvl / 8] |= 1 << (lvl % 8);
			}
		}
	}

	/* Der Schluesselbund. */
	{
		cJSON *bund = cJSON_GetObjectItem(root, "schluesselbund");
		if (bund && cJSON_IsArray(bund)) {
			int n = cJSON_GetArraySize(bund);
			for (i = 0; i < (unsigned)n; i++) {
				GegenstandTyp k;
				JSONToItem(cJSON_GetArrayItem(bund, i), &k);
				if (k.KennNummer == GSchluessel)
					SchluesselAufnehmen(&k, FALSE);
			}
		}
	}

	/* Ein Spielstand von vor dem Bund traegt seine Schluessel im
	   Rucksack und in den Haenden. Die werden hier umgeraeumt, damit er
	   nicht mit Schluesseln weiterlaeuft, die keine Tuer mehr oeffnen --
	   HatPassendenSchluessel sieht nur noch am Bund nach. Entdoppelt,
	   falls derselbe Schluessel zweimal herumlag. */
	{
		GegenstandTyp *haende[2];
		haende[0] = &Spieler.rechteHand;
		haende[1] = &Spieler.linkeHand;
		for (i = 0; i < 2; i++)
			if (haende[i]->KennNummer == GSchluessel) {
				SchluesselAufnehmen(haende[i], TRUE);
				memset(haende[i], 0, sizeof *haende[i]);
			}
		for (i = 1; i <= MaxRuck; i++)
			if (Spieler.Rucksack[i].KennNummer == GSchluessel) {
				SchluesselAufnehmen(&Spieler.Rucksack[i], TRUE);
				memset(&Spieler.Rucksack[i], 0,
				       sizeof Spieler.Rucksack[i]);
			}
	}

	/* Wie viel im Rucksack liegt -- gezaehlt, nicht geglaubt.
	 *
	 * Kirchners Original fuehrt AnzGegenstaende bei jedem Aufnehmen und
	 * Ablegen mit (HASCS_II.204/HASCSGLO.MOD:701). Der Port zaehlt im
	 * Spiel ueber die Plaetze und hat den Zaehler nie mehr gepflegt: ein
	 * Spielstand aus Agent des Herzogs trug dreizehn Gegenstaende bei
	 * Zaehler 0. Statt ihn wieder an jeder Stelle mitzufuehren -- eine
	 * vergessene, und er luegt erneut --, wird er dort abgeleitet, wo
	 * jemand ihn sieht: beim Schreiben und hier beim Lesen, *nach* dem
	 * Umraeumen der Schluessel, das Plaetze frei macht. Ein alter
	 * Spielstand mit falschem Zaehler ist damit nach dem Laden richtig.
	 * Entschieden 2026-10-06, Weg 2 aus OPEN_ISSUES. */
	Spieler.AnzGegenstaende = MaxRuck - RucksackFreieAnzahl();

	cJSON_Delete(root);
}

/* Ist das einer von unseren? Auf ein '{' zu sehen hiess "irgendein JSON",
   und so wurde eine fremde Datei zu einer Spielfigur. Der Marker
   entscheidet. Wer ihn nicht traegt, ist kein Spielstand -- seit der Leser
   fuer das Atari-Format raus ist, gibt es dahinter nichts mehr. */
static int IsJSONSave(char *path)
{
	char head[512];
	size_t n;
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	n = fread(head, 1, sizeof head - 1, f);
	fclose(f);
	head[n] = '\0';
	return strstr(head, "\"" SaveFormatMagic "\"") != NULL;
}


int ScanSaveFiles(SaveFileInfo *saves, int max_saves)
{
	DIR *d;
	struct dirent *e;
	struct stat st;
	int count = 0;
	char path[DateiPfadLaenge];

	d = opendir(PlaPath);
	if (!d) return 0;

	while ((e = readdir(d)) != NULL && count < max_saves) {
		int len = strlen(e->d_name);
		if (len < 5) continue;
		if (e->d_name[0] == '.') continue;

		if (strcasecmp(e->d_name + len - 4, ".sav") != 0) continue;
		/* Ein Name, der nicht ins Feld passt, ist kein Held (die
		   Namen sind kurz) -- gekuerzt naennte er eine andere Datei. */
		if (len >= (int)sizeof saves[0].filename) continue;

		SaveFileInfo *si = &saves[count];
		memset(si, 0, sizeof *si);
		memcpy(si->filename, e->d_name, (size_t)len + 1);

		snprintf(path, sizeof path, "%s%s", PlaPath, e->d_name);
		if (stat(path, &st) == 0)
			si->mtime = st.st_mtime;

		/* Parse JSON save for preview */
		FILE *f = fopen(path, "r");
		if (!f) continue;
		fseek(f, 0, SEEK_END);
		long flen = ftell(f);
		fseek(f, 0, SEEK_SET);
		char *buf = malloc(flen + 1);
		if (!buf) { fclose(f); continue; }
		fread(buf, 1, flen, f);
		buf[flen] = '\0';
		fclose(f);

		cJSON *root = cJSON_Parse(buf);
		free(buf);
		if (!root) continue;

		cJSON *player = cJSON_GetObjectItem(root, "player");
		if (player) {
			cJSON *v;
			v = cJSON_GetObjectItem(player, "name");
			if (v && cJSON_IsString(v)) {
				strncpy(si->playerName, v->valuestring, 21);
				si->playerName[21] = '\0';
			}
			v = cJSON_GetObjectItem(player, "grad"); if (v) si->grad = v->valueint;
			v = cJSON_GetObjectItem(player, "tp"); if (v) si->tp = v->valueint;
			v = cJSON_GetObjectItem(player, "tpMax"); if (v) si->tpMax = v->valueint;
			v = cJSON_GetObjectItem(player, "gold"); if (v) si->gold = v->valueint;
			v = cJSON_GetObjectItem(player, "levelNumber"); if (v) si->levelNumber = v->valueint;
			v = cJSON_GetObjectItem(player, "typ"); if (v) si->typ = v->valueint;
			si->valid = 1;
		}
		cJSON_Delete(root);

		if (si->valid) count++;
	}
	closedir(d);

	/* Sort by modification time, most recent first */
	if (count > 1)
		qsort(saves, count, sizeof saves[0], cmp_save_mtime_desc);

	return count;
}


int ShowSaveBrowser(int for_save, char *selected_name, int name_size)
{
	SaveFileInfo saves[MAX_SAVE_FILES];
	int total = ScanSaveFiles(saves, MAX_SAVE_FILES);
	int page = 0;
	int per_page = 10;

	for (;;) {
		int first = page * per_page;
		int shown = total - first;
		if (shown > per_page) shown = per_page;
		int pages = (total + per_page - 1) / per_page;
		if (pages < 1) pages = 1;

		NewScreen(5, 2, 30, 21, for_save ? " Speichern " : " Laden ");

		/* Column header. Jede Ueberschrift endet, wo ihre Werte enden --
		   die Werte stehen rechtsbuendig, und unter der neuen Grafik
		   setzt Anzeige.c jede Spalte nach der ersten rechtsbuendig an
		   ihr Ende. */
		AddObject(2, 1, 26, 1, "Name       Gd       TP    Gold", 0);

		/* Save entries */
		unsigned ids[10];
		for (int i = 0; i < shown; i++) {
			SaveFileInfo *si = &saves[first + i];
			char line[60], tp[24];
			snprintf(tp, sizeof tp, "%u/%u", si->tp, si->tpMax);
			snprintf(line, sizeof line, "%-10.10s %2u  %7.7s  %5u",
				si->playerName, si->grad, tp, si->gold);
			ids[i] = AddObject(2, 3 + i, 26, 1, line, Outlined|Exit);
		}

		/* Pagination controls */
		unsigned prev_id = 0, next_id = 0;
		if (page > 0)
			prev_id = AddObject(2, 14, 12, 1, "< Vorige",
			                    Outlined|Exit|Centered);
		if (page < pages - 1)
			next_id = AddObject(16, 14, 12, 1, "Nächste >",
			                    Outlined|Exit|Centered);

		/* New save slot (save mode only) */
		unsigned new_id = 0;
		if (for_save)
			new_id = AddObject(2, 16, 26, 1, "Neuer Spielstand",
			                   BigText|Outlined|Exit|Centered);

		/* Cancel */
		/* Zentriert statt von Hand mit Leerzeichen geschoben: die
		   Zahl der Leerzeichen war fuer "Zurueck" ausgerechnet und
		   stimmte fuer kein anderes Wort. */
		unsigned back_id = AddObject(2, 18, 26, 1, "Zurück",
		                             BigText|Outlined|Exit|Centered);
		ScreenZurueck(back_id);

		DrawScreen();
		unsigned choice = HandleScreen();
		RestoreScreen();

		/* Evaluate choice */
		if (choice == back_id || choice == 0)
			return 0;

		if (choice == prev_id && prev_id) {
			page--;
			continue;
		}
		if (choice == next_id && next_id) {
			page++;
			continue;
		}

		if (choice == new_id && new_id) {
			/* New save: prompt for name via existing dialog */
			char newname[22] = "";
			NewScreen(8, 7, 23, 7, "");
			AddObject(2, 2, 19, 1, "Spielername:", BigText);
			unsigned edit = AddObject(2, 4, 19, 1, "", Editable|Outlined|BigText);
			DrawScreen();
			HandleScreen();
			GetInputString(edit, newname, sizeof newname);
			RestoreScreen();
			if (newname[0] == '\0')
				continue;
			strncpy(selected_name, newname, name_size - 1);
			selected_name[name_size - 1] = '\0';
			return 1;
		}

		/* Check if a save entry was clicked */
		for (int i = 0; i < shown; i++) {
			if (choice == ids[i]) {
				/* Extract player name (without .PLA extension) */
				char base[sizeof saves[0].filename];
				memcpy(base, saves[first + i].filename, sizeof base);
				/* Strip .PLA or .sav extension */
				int blen = strlen(base);
				if (blen >= 4 && (strcasecmp(base + blen - 4, ".PLA") == 0
				               || strcasecmp(base + blen - 4, ".sav") == 0))
					base[blen - 4] = '\0';
				/* Ganz oder gar nicht: ein gekuerzter Name laedt einen
				   anderen Helden. */
				if (snprintf(selected_name, name_size, "%s", base) >= (int)name_size) {
					selected_name[0] = '\0';
					continue;
				}
				return 1;
			}
		}
	}
}


#if 0
int main(void)
{
	int h = OpenFile("RTC.PLA");
	char xblock[1292];
	unsigned long code = MakeCode("RTC");

	ReadFile(h, sizeof xblock, xblock);
	CloseFile(h);
	printf("decoding...\n");
	CodeBuffer(code, sizeof xblock, xblock);
	h = CreateFile("RTC.DEC");
	WriteFile(h, sizeof xblock, xblock);
	CloseFile(h);
	return 0;
}
#endif

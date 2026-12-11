/* DiskV1 — V1 level loader, separated from Disk.c to avoid
 * GCC nested-function trampoline interference with LoadOrSaveLevel.
 *
 * Ported from vendor/SOURCE/HASCS_I/HASCSDIS.MOD LoadOrSaveLevel.
 *
 * V1 MAP file format (HASCS I):
 *   100-byte header (all versions)
 *   Plain level bytes (no RLE, no encryption):
 *     version 7: (LevelBreite+1)*(LevelHoehe+1) bytes
 *     version <7: 10000 bytes (fixed)
 *   Monster array:
 *     version 7: AnzahlMonster * 12 bytes
 *     version <7: 100 * 12 bytes (full array)
 *   Item array:
 *     version 7: AnzahlGegen * 14 bytes
 *     version <7: 200 * 14 bytes (full array)
 *   No parameters, no map discovery data.
 *
 * V1 MonsterTyp = 6 CARDINALs (12 bytes): x, y, Typ, Status, TP, Spezial
 * V1 GSTyp = 7 CARDINALs (14 bytes): x, y, Dialog, Sprite, Spezial,
 *                                      KennNummer, Ring
 */

#include <stdio.h>
#include <string.h>
#include "compat.h"
#include "Disk.h"
#include "Charset.h"
#include "Global.h"
#include "Graphics.h"
#include "System.h"
#include "Output.h"

#define V1_BUFFER_SIZE 40000

/* V1 monster record: 12 bytes (6 big-endian 16-bit CARDINALs).
 * No Name, Trefferwurf, Schaden, Bonus, or Sprich — those come
 * from MonsterArt[Typ] at runtime in the original engine. */
static void ParseV1Monster(MonsterTyp *m, const char *b)
{
	memset(m, 0, sizeof *m);
	m->x       = b[0]*256+b[1];
	m->y       = b[2]*256+b[3];
	m->Typ     = b[4]*256+b[5];
	m->Status  = b[6]*256+b[7];
	m->TP      = b[8]*256+b[9];
	m->Spezial = b[10]*256+b[11];
}

/* V1 item record: 14 bytes (7 big-endian 16-bit CARDINALs).
 * No Name or Flags — items reference types via KennNummer. */
/*
 * A HASCS I item record has no name field: the original names an item by its
 * kind where it prints it (InfoGegenstand, HASCSSPI.MOD:743-755 -- "Da liegt
 * ein Ring.", "Da sind ein paar Goldstuecke.", "Da liegt Nahrung."). The port
 * prints GegenstandTyp.Name through PrintGegenstand instead, so the name has
 * to be on the record. Without it the player reads "Du findest:" followed by
 * nothing.
 *
 * Nouns rather than the original's whole sentences, because the port already
 * supplies the sentence around them, and it appends a count for gold, food and
 * light. Umlauts are Atari ST encoding, as everywhere else in this engine.
 * Weapons and armour are left alone: their name comes out of the game's own
 * tables a few lines further down.
 *
 * Das ist aber nur die halbe Antwort, und die schwaechere: nach der Art
 * heisst ein Gegenstand im Original nur dort, wo er auf dem Boden liegt.
 * Sobald der Spieler ihn erkannt hat, nennt ihn das Original nach seinem
 * Untertyp -- siehe gleich darunter.
 */
/*
 * Ein Ring, ein Zauberstab, ein Pergament und eine Phiole heissen im Original
 * nach ihrem *Untertyp*, nicht nach ihrer Art: PrintRuck druckt Ring[P1],
 * Zauberstab[P1], Pergament[P1] oder Phiole[P1] aus vier fest eingebauten
 * Tabellen (HASCSGLO.MOD:441-444, gefuellt :757-782). Die Art ist nur das
 * Wort fuer das, was auf dem Boden liegt ("Da liegt ein Ring").
 *
 * HASCS IV fuehrt den Namen am Gegenstand, also schreibt der Lader den
 * Untertypnamen dorthin -- sonst liest der Spieler "Erkenntnis" als
 * "Pergament" und eine erkannte Phiole heisst wie jede andere.
 */
static const char *const V1Ringe[] = {
	NULL, "Wandeln", "Flink", "Schutz", "Zaubern", "Stille"
};
static const char *const V1Staebe[] = {
	NULL, "Feuerkugel", "Metamorph", "Schlaf", "Furcht", "Teleport"
};
static const char *const V1Pergamente[] = {
	NULL, "Erkenntnis", "Erweckung", "Teleport", "Zauberschild", "Licht",
	"Macht", "Bannen", "Vision", "Z-Schlüssel", "Z-Schloß",
	"Magiewaffe", "Magierüstung"
};
static const char *const V1Phiolen[] = {
	NULL, "Heilung", "Verschwinden", "Versteinern", "Kraft",
	"Todeshauch", "Vinum", "Gift"
};

/* Der Untertypname, oder NULL wo das Original nichts zu sagen hat. */
static const char *V1NameBySubtype(unsigned kind, unsigned p1)
{
	const char *const *tab;
	unsigned n;

	switch (kind) {
	case GRing       : tab = V1Ringe;       n = sizeof V1Ringe / sizeof *V1Ringe;             break;
	case GZauberstab : tab = V1Staebe;      n = sizeof V1Staebe / sizeof *V1Staebe;           break;
	case GPergament  : tab = V1Pergamente;  n = sizeof V1Pergamente / sizeof *V1Pergamente;   break;
	case GPhiole     : tab = V1Phiolen;     n = sizeof V1Phiolen / sizeof *V1Phiolen;         break;
	default          : return NULL;
	}
	if (p1 == 0 || p1 >= n) return NULL;
	return tab[p1];
}

static void V1NameItem(GegenstandTyp *g)
{
	const char *name;

	/* Der Untertyp zuerst; die Art bleibt das Wort fuer alles, was das
	   Original hier ungenannt laesst -- PrintGegenstand druckt immer
	   einen Namen, und "Pergament" ist ehrlicher als nichts. */
	name = V1NameBySubtype(g->KennNummer, g->Par1);
	if (name != NULL) {
		snprintf(g->Name, sizeof g->Name, "%s", name);
		return;
	}

	switch (g->KennNummer) {
	case GRing       : name = "Ring";              break;
	case GZauberstab : name = "Zauberstab";        break;
	case GPergament  : name = "Pergament";         break;
	case GPhiole     : name = "Phiole";            break;
	case GGold       : name = "Goldstücke";   break;
	case GSchluessel : name = "Schlüssel";    break;
	case GNahrung    : name = "Nahrung";           break;
	case GLicht      : name = "Licht";             break;
	default          : return;  /* weapons, armour, and the carriers */
	}
	snprintf(g->Name, sizeof g->Name, "%s", name);
}

/*
 * The V1 item record, exactly as the original declares and stores it:
 *
 *   GSTyp = RECORD x, y, KennNummer, P1, P2, P3, P4 : CARDINAL END
 *   (vendor/SOURCE/HASCS_I.2_0/HASCSGLO.DEF:14)
 *
 * The original reads the whole array as one raw block (ADR(GSFeld),
 * HASCSDIS.MOD:150), so the file layout is that declaration order: seven
 * 16-bit words, 14 bytes.
 *
 * KennNummer is the item kind. Below 10 it is one of GRing(1)..GLicht(10) and
 * the thing lies on the floor; at 10 or above the record is not an item at all
 * but the parameter block of a ladder, trap or field change on that tile
 * (HASCSDIS.MOD:156). P1..P4 mean different things per kind and are only
 * needed while this file converts them -- they are deliberately NOT stored on
 * GegenstandTyp, whose field names carry the engine-wide meanings that all
 * three generations share. Putting V1 parameters in those fields made
 * KennNummer hold P3, and every piece of shared code that asks "is this slot
 * empty" then asked about the wrong number.
 *
 * V1ItemRec and V1Items are declared in Disk.h.
 */

/* V1Items is sized in Disk.h, which cannot see MaxGegen. Keep them
 * from drifting apart. */
_Static_assert(sizeof V1Items / sizeof V1Items[0] == MaxGegen + 1,
	       "V1Items must hold one entry per Gegenstand slot");
/* Magisch(), HASCSGLO.MOD:267-276: a ring, wand, scroll or phial is always
   magical; a weapon or armour is magical when its own P3 is non-zero. */
void V1MagieAufloesen(GegenstandTyp *g, unsigned p3)
{
	if (g->KennNummer == GWaffe) {
		g->WaffenAnwendungen = 0;
		if (p3 == 1) g->WaffenBonus++;
	} else if (g->KennNummer == GRuestung)
		g->RuestAnwendungen = 0;
	else
		return;
	if (p3 > 0) g->Flags |= GMagisch;
	if (p3 == 2) g->Flags |= GVerflucht;
}

static int V1IsMagical(const V1ItemRec *r)
{
	if (r->KennNummer <= GPhiole)
		return r->KennNummer != 0;
	return (r->KennNummer == GWaffe || r->KennNummer == GRuestung)
	    && r->P3 > 0;
}

static void ParseV1Item(V1ItemRec *r, const char *b)
{
	r->x          = b[0]*256+b[1];
	r->y          = b[2]*256+b[3];
	r->KennNummer = b[4]*256+b[5];
	r->P1         = b[6]*256+b[7];
	r->P2         = b[8]*256+b[9];
	r->P3         = b[10]*256+b[11];
	r->P4         = b[12]*256+b[13];
}

int V1LoadLevel(char *Name)
{
	int h;
	unsigned long Count;
	unsigned x, y, i;
	char hdr[100];
	char *buf;
	unsigned version;

	h = OpenFile(Name);
	if (FileError) return 0;

	/* Always read 100-byte header (all V1 versions).
	 * Original: p(FileHandle, 100, ADR(LevelString)); AuswertLevelString; */
	ReadFile(h, 100, hdr);
	if (FileError || hdr[0] > 7) {
		CloseFile(h);
		return 0;
	}
	/* Die Zaehler sind Bytes, die Arrays fassen MaxMonster und MaxGegen.
	 * Die Parse-Schleifen unten sind begrenzt, die Schleifen danach
	 * (Namen, Waffen, Trefferwurf, Parameter) laufen bis zum Zaehler --
	 * und der blieb stehen, sodass auch jede Engine-Schleife danach
	 * hinter das Array las. Das Original hat 100 Monster und 200
	 * Gegenstaende (HASCS_I.2_0/HASCSGLO.DEF:4-5); kein Level im Korpus
	 * nennt mehr als 100 und 200 (gezaehlt 2026-10-09). */
	if (hdr[4] > MaxGegen || hdr[5] > MaxMonster) {
		CloseFile(h);
		FileError = TRUE;
		return 0;
	}

	version = hdr[0];

	/* Parse header — layout matches AuswertLevelString in HASCSDIS.MOD:
	 * [0] Version  [1] Width  [2] Height  [3] SightRange
	 * [4] ItemCount  [5] MonsterCount  [6] LevelNumber
	 * [7] LevelSpezial1 (start X)  [8] LevelSpezial2 (start Y)
	 * [9] LevelSpezial3
	 * [10-29] LevelName  [97-99] UserNummer */
	LevelBreite     = hdr[1];
	LevelHoehe      = hdr[2];
	/* Die Masse kommen aus der Datei, die Kapazitaet vom letzten
	   WorldAlloc. Passt das eine nicht ins andere, schreibt die
	   Kachelschleife unten ueber den Rand -- also erst Platz
	   schaffen. WorldEnsure waechst und schrumpft nie. */
	WorldEnsure(LevelBreite + 1, LevelHoehe + 1);
	AnzahlGegen     = hdr[4];
	AnzahlMonster   = hdr[5];
	AnzahlParameter = 0;  /* V1 has no parameters in MAP files */
	for (x = 0; x <= 19; x++) {
		LevelName[x] = hdr[10 + x];
		LevelSprites[x] = 0; /* V1 has no LevelSprites */
	}
	/* Atari-Zeichensatz nach UTF-8, wie der Lader fuer HASCS II und
	   III es tut (Disk.c). Roh kopiert, stand ueber Eritras
	   Orkhoehlen "ORC H HLEN" (Lew Palm, 2026-10-07). */
	LevelName[20] = '\0';
	AtariToUtf8InPlace(LevelName, sizeof LevelName);
	/* V1 stores specials as single bytes at offsets 7-9. Map to
	 * LevelSpezial[0..9] using V2 semantics for consistency. */
	memset(LevelSpezial, 0, sizeof LevelSpezial);
	LevelSpezial[0] = hdr[7];  /* starting X */
	LevelSpezial[1] = hdr[8];  /* starting Y */
	LevelSpezial[2] = hdr[3];  /* sight range */
	LevelFlags      = LevelSpezial[0];
	LevelSichtweite = LevelSpezial[1];
	LevelDialog     = LevelSpezial[2];
	LevelMaxMonster = 0;
	BenutzerNummer  = hdr[97]*10609 + hdr[98]*103 + hdr[99];

	/* Read plain level data — NO RLE in V1.
	 * Original: IF VersionsNummer = 7 THEN
	 *     Count := (LevelBreite+1)*(LevelHoehe+1);
	 *   ELSE Count := 10000; END;
	 *   p(FileHandle, Count, ADR(LevelString)); */
	if (version == 7)
		Count = (unsigned long)(LevelBreite + 1) * (LevelHoehe + 1);
	else
		Count = 10000;
	/* Bis 256 x 256 = 65536 Bytes, der Puffer hatte 40000. Das Original
	 * kennt nur 100 x 100 (MaxBreite = 99), das Format aber mehr. */
	buf = GetBuffer(Count > V1_BUFFER_SIZE ? Count : V1_BUFFER_SIZE);
	ReadFile(h, Count, buf);
	if (FileError) { CloseFile(h); return 0; }

	/* Decode level tiles: column-major order.
	 * Original: Level[x,y].Feld := ORD(LevelString[x*(LevelHoehe+1)+y]);
	 *           IF (Feld < 10) THEN Feld := 10; Gegenstand := TRUE; END; */
	for (x = 0; x <= LevelBreite; x++) {
		for (y = 0; y <= LevelHoehe; y++) {
			unsigned idx = x * (LevelHoehe + 1) + y;
			unsigned f = (idx < Count) ? (unsigned char)buf[idx] : 10;
			Level[x][y].Spezial = 0;
			if (f < 10) {
				Level[x][y].Feld = 10;
				Level[x][y].Spezial |= LevelGegenstand;
			} else {
				/* The number has to be one the DAT defines:
				   Felder[] and FelderSprite[] are both
				   MaxSprites long and every reader indexes
				   them directly. Nine tiles of Das Geheimnis
				   von Midgard level 6 name fields 174 to 252. */
				if (f >= MaxSprites) {
					LevelTileFixups++;
					f = 10;
				}
				Level[x][y].Feld = f;
			}
		}
	}

	/* Read entities — V1 struct sizes differ from V2/V3.
	 * Original: IF VersionsNummer = 7 THEN
	 *     Count := AnzahlMonster * TSIZE(MonsterTyp);  [12 bytes]
	 *   ELSE Count := SIZE(Monster);  [100*12 = 1200]  END; */
	if (version == 7) {
		Count = (unsigned long)AnzahlMonster * 12;
	} else {
		Count = 100 * 12; /* full array for version <7 */
	}
	ReadFile(h, Count, buf);
	if (FileError) { CloseFile(h); return 0; }

	unsigned nmons = (version == 7) ? AnzahlMonster : 100;
	for (i = 0; i < nmons && i < MaxMonster; i++)
		ParseV1Monster(&Monster[i + 1], buf + i * 12);
	/* Clear remaining monster slots */
	for (i = nmons; i < MaxMonster; i++)
		memset(&Monster[i + 1], 0, sizeof(MonsterTyp));

	/* V1 monsters don't store Name/Schaden in the MAP file — those
	 * come from MonsterArt (loaded into MonsterKlasse[] by the V1
	 * DAT parser).  Copy them now so the engine can use Monster[i].Name
	 * directly, matching HASCS II/III behavior.
	 * Original: Print(MonsterArt[Monster[i].Typ].Name); */
	for (i = 1; i <= AnzahlMonster; i++) {
		unsigned t = Monster[i].Typ;
		if (t < MaxSprites) {
			strncpy(Monster[i].Name, MonsterKlasse[t].Name,
				sizeof Monster[i].Name);
			Monster[i].Schaden = MonsterKlasse[t].Schaden;
		}
		/* V1 MonsterTyp uses Spezial as dialog number (not flags).
		 * Move it to Sprich so InfoMonster/DoMonsterDialog work. */
		Monster[i].Sprich = Monster[i].Spezial;
		/* Die Faehigkeiten stehen bei HASCS I bei der *Art*
		 * (MonsterArt[Typ].Spezial, HASCS_I.2_0/HASCSMON.MOD:56-59),
		 * in denselben Bits 0..6 wie MonsterMagisch .. MonsterGeist.
		 * Hier stand 0: jedes HASCS-I-Monster verlor sie, Eritras
		 * Seeschlangen standen still (Lew Palm, 2026-10-07), und
		 * Szaranors Steine, die als Schwimmer an Land festsitzen
		 * sollen, liefen herum. */
		Monster[i].Spezial = t < MaxSprites
			? MonsterKlasse[t].Spezial & 0x7Fu : 0;
	}

	/* Items: version 7 = count-based, else full 200-entry array.
	 * Original: IF VersionsNummer = 7 THEN
	 *     Count := AnzahlGegen * TSIZE(GSTyp);  [14 bytes]
	 *   ELSE Count := SIZE(GSFeld);  [200*14 = 2800]  END; */
	if (version == 7) {
		Count = (unsigned long)AnzahlGegen * 14;
	} else {
		Count = 200 * 14; /* full array for version <7 */
	}
	ReadFile(h, Count, buf);
	if (FileError) { CloseFile(h); return 0; }

	unsigned nitems = (version == 7) ? AnzahlGegen : 200;
	for (i = 0; i < nitems && i < MaxGegen; i++)
		ParseV1Item(&V1Items[i + 1], buf + i * 14);
	/* Carry the record over into the engine's own item struct, where every
	 * field means what its name says. V1 draws an item by its kind
	 * (FelderSprite[KennNummer], HASCS_ED.MOD:155), and HASCS I items have
	 * no dialog of their own -- those come from Parameter[] and monsters. */
	for (i = 0; i < nitems; i++) {
		GegenstandTyp *g = &Gegenstand[i + 1];
		memset(g, 0, sizeof *g);
		g->x          = V1Items[i + 1].x;
		g->y          = V1Items[i + 1].y;
		g->KennNummer = V1Items[i + 1].KennNummer;
		g->Sprite     = V1Items[i + 1].KennNummer;
		g->SpriteBank = SpriteBankFelder;   /* V1 draws by kind */
		g->Dialog     = 0;
		/* NimmGegenstand reads the parameters straight off the record
		 * (HASCSGLO.MOD:529-563): gold and food are worth P1, a key
		 * opens P1,P2,P3. Those are the same three words the union
		 * holds, in the same order, whatever the kind calls them. */
		g->Par1       = V1Items[i + 1].P1;
		g->Par2       = V1Items[i + 1].P2;
		g->Par3       = V1Items[i + 1].P3;
		/* Eine Rolle, eine Phiole zaehlt in P4, und 0 heisst einmal
		   (Fmt.ZaehlerInP4); ihr P3 liest Kirchner nie. */
		if (Fmt.ZaehlerInP4 && (g->KennNummer == GPergament || g->KennNummer == GPhiole))
			g->Par3 = V1Items[i + 1].P4 ? V1Items[i + 1].P4 : 1;
		/* Und was ein Ring davon bedeutet, in den Worten von HASCS IV.
		   HASCS I fuehrt die Art in P1 (HASCSGLO.MOD:490-493). */
		GegenstandAufloesen(g);
		/* NimmGegenstand starts from `r.erkannt := TRUE`
		 * (HASCSGLO.MOD:535) and then overwrites it for a magical item:
		 * the pickup rolls SchutzWurf(In), twice for an Abenteurer
		 * (:569-578). Magisch() is KennNummer <= 4 -- ring, wand,
		 * scroll, phial -- or an enchanted weapon or armour, meaning
		 * P3 > 0 (:267-276). The V1 record has no room to say so, so
		 * the loader says it with the flags the later generations
		 * carry in their own records and NimmGegenstand already
		 * honours: GMagisch names the kind of thing it is, GChance
		 * asks for the roll. Everything else arrives identified. */
		if (V1IsMagical(&V1Items[i + 1]))
			g->Flags |= GMagisch | GChance;
		else
			g->Flags |= GErkannt;
		V1NameItem(g);
	}
	/* Clear remaining item slots */
	for (i = nitems; i < MaxGegen; i++) {
		memset(&Gegenstand[i + 1], 0, sizeof(GegenstandTyp));
		memset(&V1Items[i + 1], 0, sizeof(V1ItemRec));
	}

	CloseFile(h);

	/* Resolve V1 weapon/armor items from V1Waffen/V1Ruestungen arrays.
	 * V1 MAP items only carry raw fields (KennNummer, P1=Ring union field).
	 * The original engine looks up Name/Schaden/Bonus/Spezial at runtime
	 * via Waffen[P1] and Ruestungen[P1]. The C port stores these on the
	 * item struct directly — resolve them now at load time.
	 * WaffenSchaden/WaffenBonus share storage with the Ring union fields,
	 * which is safe now that the V1 parameters live in V1Items and not in
	 * that union. */
	for (i = 1; i <= AnzahlGegen; i++) {
		unsigned p1 = V1Items[i].P1;
		if (V1Items[i].KennNummer == GWaffe && p1 < 100) {
			strncpy(Gegenstand[i].Name, V1Waffen[p1].Name,
				sizeof Gegenstand[i].Name - 1);
			Gegenstand[i].WaffenSchaden = V1Waffen[p1].Schaden;
			Gegenstand[i].WaffenBonus = V1Waffen[p1].Bonus;
			Gegenstand[i].Spezial = V1Waffen[p1].Spezial;
		} else if (V1Items[i].KennNummer == GRuestung && p1 < 100) {
			strncpy(Gegenstand[i].Name, V1Ruestungen[p1].Name,
				sizeof Gegenstand[i].Name - 1);
			Gegenstand[i].RuestSchutz = V1Ruestungen[p1].Schutz;
		}
		/* P3 einer Waffe oder Ruestung ist in HASCS I kein Zaehler:
		   0 normal, 1 magisch (ein Punkt Schaden mehr), 2 verflucht
		   (HASCS_I.2_0/HASCSSPI.MOD:88, :93, :664-676). Bis 2026-10-17
		   stand es im Wort, das HASCS IV als Anwendungen zaehlt -- eine
		   magische Waffe war nach dem ersten Schlag weg (Lew Palm,
		   Eritra). Gezaehlt wird P2: jeder Angriff und jeder
		   Fehlschuss nimmt einen, 0 ist unbegrenzt (:115-120,
		   :350-354) -- meist die Pfeile eines Bogens. Eine Ruestung hat
		   weder Zaehler noch Bonus; P2 stand dort als Schutzpunkt. */
		if (V1Items[i].KennNummer == GWaffe || V1Items[i].KennNummer == GRuestung)
			V1MagieAufloesen(&Gegenstand[i], V1Items[i].P3);
		if (V1Items[i].KennNummer == GWaffe)
			Gegenstand[i].WaffenAnwendungen = V1Items[i].P2;
		else if (V1Items[i].KennNummer == GRuestung)
			Gegenstand[i].RuestBonus = 0;
		/* Ein Ring brennt je Zug zu 1 % aus (HASCSGAM.MOD:222-225): die
		   Dauer 1 und Rules.RingZehrtProzent 1. Ein Stab zerfaellt nach
		   der Wirkung zu einem Fuenftel (HASCSSPI.MOD:607-612). P3 ist
		   bei beiden in keinem Spiel gesetzt. */
		if (V1Items[i].KennNummer == GRing)
			Gegenstand[i].RingDauer = 1;
		else if (V1Items[i].KennNummer == GZauberstab)
			Gegenstand[i].ZStabAbw = 20;
		/* Some games point at a table slot their own DAT never filled --
		   Das Singende Schwert has armour 11 on level 10 and no armour 11.
		   The original reads that slot regardless and shows the nothing
		   it finds. Say at least what kind of thing it is. */
		if (Gegenstand[i].Name[0] == '\0') {
			if (V1Items[i].KennNummer == GWaffe)
				snprintf(Gegenstand[i].Name,
					 sizeof Gegenstand[i].Name, "Waffe");
			else if (V1Items[i].KennNummer == GRuestung)
				snprintf(Gegenstand[i].Name,
					 sizeof Gegenstand[i].Name,
					 "Rüstung");
		}
	}

	/* V1 monsters have no Trefferwurf (not in MonsterArtTyp) — stays 0.
	 * In the V1 original, monster attacks always hit (no to-hit roll).
	 * The C port uses V2/V3 combat: "Wurf + Trefferwurf >= 20 + WM".
	 * With Trefferwurf=0, monsters only hit on natural 20 (~5% chance).
	 * Set Trefferwurf=10 for a reasonable ~50% base hit rate. */
	for (i = 1; i <= AnzahlMonster; i++)
		if (Monster[i].Trefferwurf == 0 && Monster[i].Schaden > 0)
			Monster[i].Trefferwurf = 10;

	/* Convert V1 special fields to Parameter[] entries.
	 *
	 * V1 has no Parameter[] array in the MAP file. Special fields are
	 * encoded as Feld type values, with items on those tiles carrying
	 * the parameter data. The V1 field types (from real game data):
	 *
	 *   Feld 11: FLeiterBeide (both-way ladder)
	 *            P1 = upX*100+upY, P2 = upLevel, P3 = downX*100+downY, P4 = downLevel
	 *   Feld 12: FLeiterHoch (up ladder)
	 *            P1 = destX, P2 = destY, P3 = destLevel
	 *   Feld 13: FLeiterRunter (down ladder)
	 *            P1 = destX, P2 = destY, P3 = destLevel
	 *   Feld 14: FTuerOffen (door open)
	 *   Feld 15: FTuerZu (door closed)
	 *   Feld 18: FTuerVerschlossen (door locked)
	 *   Feld 20: FFalle (trap) — P1 = damage
	 *   Feld 22: FInschrift (inscription) — P1 = text number
	 *   Feld 23: FFeldAenderung (field change) — P1=x, P2=y, P3=newFeld
	 *
	 * The parameters come from V1Items[i], the raw record; the item struct
	 * beside it only carries the engine-wide fields.
	 *
	 * Doors (14, 15, 18) don't need item data — they're pure field-type
	 * state machines. But they need Parameter entries with sprite info
	 * for the open/closed/locked tile graphics.
	 */
	AnzahlParameter = 0;

	/* Pass 1: Create parameters from items on special fields (11-13, 20-23).
	 * The tile keeps its own field number, exactly as doors do below: the
	 * original reads it back at runtime (HASCSSPI.MOD:167,194,835;
	 * HASCSGAM.MOD:202-206) and FelderSprite[Feld] is what draws the ladder,
	 * the trapdoor and the inscription slab. Overwriting it with 10 drew
	 * every one of them as bare floor. */
	for (i = 1; i <= AnzahlGegen; i++) {
		unsigned gx = Gegenstand[i].x, gy = Gegenstand[i].y;
		if (gx > LevelBreite || gy > LevelHoehe) continue;
		unsigned feld = Level[gx][gy].Feld;

		unsigned p1 = V1Items[i].P1;
		unsigned p2 = V1Items[i].P2;
		unsigned p3 = V1Items[i].P3;
		unsigned p4 = V1Items[i].P4;

		unsigned pi;
		switch (feld) {
		case 11: /* FLeiterBeide — both-way ladder */
			pi = ++AnzahlParameter;
			if (pi > MaxPar) { AnzahlParameter = MaxPar; goto zu_viele; }
			memset(&Parameter[pi], 0, sizeof Parameter[pi]);
			Parameter[pi].x = gx;
			Parameter[pi].y = gy;
			Parameter[pi].Art = FLeiterBeide;
			Parameter[pi].xhoch = p1 / 100;     /* up dest X */
			Parameter[pi].yhoch = p1 % 100;     /* up dest Y */
			Parameter[pi].Levelhoch = p2;        /* up dest level */
			Parameter[pi].xrunter = p3 / 100;   /* down dest X */
			Parameter[pi].yrunter = p3 % 100;   /* down dest Y */
			Parameter[pi].Levelrunter = p4;      /* down dest level */
			Level[gx][gy].Spezial |= LevelParameter;
			Gegenstand[i].KennNummer = 0; /* consumed as parameter */
			break;

		case 12: /* FLeiterHoch — up ladder (or down, depending on context) */
			pi = ++AnzahlParameter;
			if (pi > MaxPar) { AnzahlParameter = MaxPar; goto zu_viele; }
			memset(&Parameter[pi], 0, sizeof Parameter[pi]);
			Parameter[pi].x = gx;
			Parameter[pi].y = gy;
			Parameter[pi].Art = FLeiterHoch;
			Parameter[pi].ZielX = p1;
			Parameter[pi].ZielY = p2;
			Parameter[pi].ZielLevel = p3;
			Level[gx][gy].Spezial |= LevelParameter;
			Gegenstand[i].KennNummer = 0; /* consumed */
			break;

		case 13: /* FLeiterRunter -- a ladder DOWN, not a teleport.
		            HASCSSPI.MOD:194-199: LeiterRunter accepts field 11
		            or 13 and reads P1/P2/P3 for 13. The move handler
		            (HASCSGAM.MOD:202-206) fires on 20, 21 and 23 and
		            never on 13, so nothing happens by walking onto it --
		            the player has to use the ladder. */
			pi = ++AnzahlParameter;
			if (pi > MaxPar) { AnzahlParameter = MaxPar; goto zu_viele; }
			memset(&Parameter[pi], 0, sizeof Parameter[pi]);
			Parameter[pi].x = gx;
			Parameter[pi].y = gy;
			Parameter[pi].Art = FLeiterRunter;
			Parameter[pi].ZielX = p1;
			Parameter[pi].ZielY = p2;
			Parameter[pi].ZielLevel = p3;
			Level[gx][gy].Spezial |= LevelParameter;
			Gegenstand[i].KennNummer = 0; /* consumed */
			break;

		case 21: /* FTeleport (HASCSGAM.MOD:204) */
			pi = ++AnzahlParameter;
			if (pi > MaxPar) { AnzahlParameter = MaxPar; goto zu_viele; }
			memset(&Parameter[pi], 0, sizeof Parameter[pi]);
			Parameter[pi].x = gx;
			Parameter[pi].y = gy;
			Parameter[pi].Art = FTeleport;
			Parameter[pi].ZielX = p1;
			Parameter[pi].ZielY = p2;
			Parameter[pi].ZielLevel = p3;
			Level[gx][gy].Spezial |= LevelParameter;
			Gegenstand[i].KennNummer = 0; /* consumed */
			break;

		case 20: /* FFalle (trap) */
			pi = ++AnzahlParameter;
			if (pi > MaxPar) { AnzahlParameter = MaxPar; goto zu_viele; }
			memset(&Parameter[pi], 0, sizeof Parameter[pi]);
			Parameter[pi].x = gx;
			Parameter[pi].y = gy;
			Parameter[pi].Art = FFalle;
			Parameter[pi].Schaden = p1;
			/* Kein Zaehler: Feld 20 wirkt bei jedem Tritt
			   (HASCS_I.2_0/HASCSGAM.MOD:104-116, 202-203). Mit 1
			   war sie nach dem ersten weg, samt Warnzeichen (Lew
			   Palm, 2026-11-17, Agadan). */
			Parameter[pi].Anzahl = 0;
			/* HASCS I has no chance gate on trap searching: the original
			   (HASCSSPI.MOD:252) decides on an Intelligence roll alone,
			   then a Dexterity roll to disarm. The HASCS III shape this is
			   converted into tests `Zufall(100) > Chance`, and Zufall(100)
			   returns 1..100 — so 0 is the value that lets the rolls
			   decide, which is what V1 wants. It used to be 1000, which no
			   roll can beat: every trap in every HASCS I game could be
			   stepped on for damage but never found and never disarmed. */
			Parameter[pi].Chance1 = 0;
			Parameter[pi].Chance2 = 0;
			Level[gx][gy].Spezial |= LevelParameter;
			Gegenstand[i].KennNummer = 0; /* consumed */
			break;

		case 22: /* FInschrift (inscription) */
			pi = ++AnzahlParameter;
			if (pi > MaxPar) { AnzahlParameter = MaxPar; goto zu_viele; }
			memset(&Parameter[pi], 0, sizeof Parameter[pi]);
			Parameter[pi].x = gx;
			Parameter[pi].y = gy;
			Parameter[pi].Art = FInschrift;
			Parameter[pi].Nummer = p1;
			Parameter[pi].Zaehler = 0;
			Parameter[pi].automatisch = 1;
			Level[gx][gy].Spezial |= LevelParameter;
			Gegenstand[i].KennNummer = 0; /* consumed */
			break;

		case 23: /* FFeldAenderung (field change) */
			pi = ++AnzahlParameter;
			if (pi > MaxPar) { AnzahlParameter = MaxPar; goto zu_viele; }
			memset(&Parameter[pi], 0, sizeof Parameter[pi]);
			Parameter[pi].x = gx;
			Parameter[pi].y = gy;
			Parameter[pi].Art = FFeldAenderung;
			Parameter[pi].FeldX = p1;
			Parameter[pi].FeldY = p2;
			Parameter[pi].FeldNummer = p3;
			Level[gx][gy].Spezial |= LevelParameter;
			Gegenstand[i].KennNummer = 0; /* consumed */
			break;
		}
	}

	/* Pass 2: Create door parameters from field types (no item data needed).
	 * Doors use field type as state: 14=open, 15=closed, 18=locked.
	 * The Parameter entry stores the sprite for each state so TuerOeffnen
	 * can switch the tile appearance. */
	for (x = 0; x <= LevelBreite; x++) {
		for (y = 0; y <= LevelHoehe; y++) {
			unsigned feld = Level[x][y].Feld;
			if (feld != 14 && feld != 15 && feld != 18) continue;
			unsigned pi = ++AnzahlParameter;
			if (pi > MaxPar) { AnzahlParameter = MaxPar; goto zu_viele; }
			memset(&Parameter[pi], 0, sizeof Parameter[pi]);
			Parameter[pi].x = x;
			Parameter[pi].y = y;
			/* V1 doors: the field tile IS the door sprite.
			 * SpriteOffen = open tile, SpriteZu = closed tile,
			 * SpriteVerschlossen = locked tile.
			 * We don't know the other states' sprites — use field 14/15/18
			 * as defaults (the Felder[] array should have correct graphics). */
			Parameter[pi].SpriteOffen = 14;
			Parameter[pi].SpriteZu = 15;
			Parameter[pi].SpriteVerschlossen = 18;
			switch (feld) {
			case 14: Parameter[pi].Art = FTuerOffen; break;
			case 15: Parameter[pi].Art = FTuerZu; break;
			case 18: Parameter[pi].Art = FTuerVerschlossen; break;
			}
			Level[x][y].Spezial |= LevelParameter;
			/* Keep the door's Feld value — it IS the visual tile */
		}
	}
	goto done_params;
zu_viele:
	/* Still abschneiden hiess: jede Tuer nach der letzten war eine
	 * Wand (Vartoria, Das Singende Schwert, bis MaxPar 200 war). */
	Error("Level hat mehr Parameterfelder als MaxPar", 1);
done_params: ;

	/* Post-process: place entities on level grid.
	 * Original: IF KennNummer < 10 THEN Level[x,y].Gegenstand := TRUE END;
	 *           IF Status > 0 THEN Level[x,y].Monster := TRUE; END;
	 * Skip items on special-field tiles (now converted to Parameters) —
	 * those items carry parameter data, not real item data. Marking them
	 * as LevelGegenstand causes SetNewSprite to render garbage sprites. */
	for (i = 1; i <= AnzahlGegen; i++) {
		unsigned gx = Gegenstand[i].x, gy = Gegenstand[i].y;
		if (gx > LevelBreite || gy > LevelHoehe) continue;
		if (Gegenstand[i].KennNummer == 0) continue; /* consumed as parameter */
		Level[gx][gy].Spezial |= LevelGegenstand;
	}
	for (i = 1; i <= AnzahlMonster; i++)
		if (Monster[i].Status > 0 && Monster[i].Status < 1000)
			if (Monster[i].x <= LevelBreite &&
			    Monster[i].y <= LevelHoehe)
				Level[Monster[i].x][Monster[i].y].Spezial
					|= LevelMonster;

	return 1;
}

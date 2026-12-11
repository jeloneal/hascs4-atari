/* Global — game state shared by every module */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include "Spieler.h"
#include "Global.h"
#include "Formular.h"
#include "Layout.h"
#include "SceneRender.h"

#include "Output.h"
#include "Graphics.h"
#include "System.h"
#include "Screen.h"
#include "GameScanner.h"

/* Definitions of the globals Global.h declares.
 * Every header declares these extern; this is where they live. */
RulesTyp Rules;
LevelTyp **Level;
GegenstandTyp *SchluesselBund;
unsigned AnzahlSchluessel;
static unsigned CapSchluessel;
unsigned CapBreite, CapHoehe;
unsigned LevelBreite, LevelHoehe;
String20Typ LevelName, LevelSprites;
BITSET LevelFlags;
unsigned LevelSichtweite, LevelDialog, LevelMaxMonster, LevelV2AutoDialog;
unsigned LevelSpezial[10];
unsigned long LevelTileFixups;
int LvlCyclic;
int LvlCanSave;
int LvlHasMap;
int LvlMonAllAlert;
int LvlMonTypeAlert;
unsigned LvlBaseSight;
unsigned LvlAutoDialogNr;
unsigned LvlEdgeDialogNr;
unsigned LvlEdgeTeleportX, LvlEdgeTeleportY, LvlEdgeTeleportLevel;
int LvlEdgeTeleport;
FeldTyp Felder[MaxSprites];
GegenstandTyp Gegenstand[MaxGegen+1];
MonsterTyp Monster[MaxMonster+1];
ParameterTyp Parameter[MaxPar+1];
MonsterTyp MonsterKlasse[MaxSprites];
GegenstandTyp GegenKlasse[MaxSprites];
LevelTyp **SichtBereich;
/* Wie hell eine Sichtbereichs-Kachel ist, 0 bis 255. Liegt neben
   SichtBereich und nicht darin, weil LevelTyp die Form einer Kachel im
   Level beschreibt -- Helligkeit ist keine Eigenschaft des Levels,
   sondern des Blicks von hier aus. */
unsigned char *SichtLicht;
/* Wie nah eine Kachel an einer vom Autor gesetzten Lichtquelle liegt,
   0 bis 255. Eine zweite Zahl neben der Helligkeit, weil es etwas
   anderes ist: hell ist, was der Spieler sieht; warm ist, was brennt. */
unsigned char *SichtWarm;
/* Die Phase der Quelle, die diese Kachel waermt -- aus ihren Koordinaten
   gehasht. Ohne sie pulsiert der ganze Raum im Gleichtakt, und das sieht
   nach Stroboskop aus statt nach Feuer. */
unsigned char *SichtWarmPhase;
/* Welche Sichtkachel umgedreht steht (InvertSicht, BlinkeFeld). */
static unsigned char *SichtUmgedreht;
static void UmgedrehtLoeschen(unsigned vx, unsigned vy);
static unsigned char *VorherLicht, *VorherWarm, *VorherPhase, *VorherZustand;
static int VorherDx, VorherDy, VorherDa;
unsigned SichtLichtSpan;
unsigned **OldScreen;
unsigned MaxSichtweite;
unsigned MaxSichtmal2;
unsigned SichtMitteX, SichtMitteY;

static LevelTyp *SichtBlock;
static unsigned *OldScreenBlock;
SpielerTyp Spieler;
unsigned AnzahlGegen, AnzahlMonster, AnzahlParameter;
int Editor, SoundAusgabe, DebugMode, MonsterKlassisch;
/* Der Hunger ist ein Schalter im Systemmenue (Lew Palm, 2026-10-16):
   eine Bequemlichkeit, keine Regel eines Spiels -- darum nicht in Rules. */
int Hunger = 1;

static int ScreenReserved;

/* Liegt gerade ein Fenster ueber dem Spielfeld? Der Kachel-Renderer muss
   das wissen: er zeichnet die Weltflaeche nach der Mono-Flaeche, und ein
   Dialogfenster wuerde er sonst uebermalen. */
int ScreenIsReserved(void) { return ScreenReserved; }

/* Ist das Spielfeld gerade das, was auf dem Schirm steht?
 *
 * "Kein Fenster offen" reicht dafuer nicht: das Launcher-Menue und die
 * Charaktermaske raeumen den Schirm ohne ihn zu reservieren, und die
 * Charaktermaske zeichnet ueberhaupt an Screen.c vorbei (Pitfall 26). Wer
 * die Weltflaeche nach der Mono-Flaeche malt, muss das wissen, sonst malt
 * er das Menue zu. */
static int WorldVisible;
unsigned FensterX1, FensterY1, FensterX2, FensterY2;

int WorldIsVisible(void)
{
	/* ScreenReserved steht hier *nicht* mehr: ein Fenster verdeckt die
	   Welt nur teilweise, und wo es steht, ist bekannt -- der
	   Bildaufbau stellt es danach wieder her. Die Charaktermaske auch
	   nicht mehr (PLAN-UI L4, 2026-10-08): sie zeichnet zwar an
	   Screen.c vorbei (Pitfall 26), oeffnet ihr Fenster aber mit
	   ReserveScreen, ihr Ausmass ist also bekannt, und sie wird neu
	   gesetzt wie jedes Fenster -- mit der Anzeige daneben, die den
	   Helden zeigt, der gerade entsteht. */
	return WorldVisible;
}

/* Verdeckt gerade ein Fenster die Welt, und wo? Kachelkoordinaten. */
int FensterOffen(unsigned *x1, unsigned *y1, unsigned *x2, unsigned *y2)
{
	if (!ScreenReserved) return 0;
	if (x1) *x1 = FensterX1;
	if (y1) *y1 = FensterY1;
	if (x2) *x2 = FensterX2;
	if (y2) *y2 = FensterY2;
	return 1;
}


/* The world grid ********************************************************/

/* One block for the tiles plus a column table, so Level[x][y] keeps the
 * syntax the whole engine already uses and the tiles stay contiguous. */
static LevelTyp *WorldBlock;

LevelTyp *WorldTiles(void)
{
	return WorldBlock;
}

size_t WorldTileCount(void)
{
	return (size_t)CapBreite * CapHoehe;
}

void WorldClear(void)
{
	if (WorldBlock)
		memset(WorldBlock, 0, WorldTileCount() * sizeof(LevelTyp));
}

void WorldFree(void)
{
	free(Level);
	free(WorldBlock);
	Level = NULL;
	WorldBlock = NULL;
	CapBreite = 0;
	CapHoehe = 0;
}

/* Dafuer sorgen, dass die Welt mindestens so gross ist -- waechst, aber
   schrumpft nie.

   LevelBreite und LevelHoehe kommen aus einer Datei, die Kapazitaet aus
   dem letzten WorldAlloc. Passt das eine nicht ins andere, schreibt der
   Lader ueber die Allokation hinaus, und zwar mitten in seiner
   Kachelschleife -- weit weg von der Stelle, die die Welt klein gemacht
   hat. WorldAlloc selbst taugt dafuer nicht: es setzt die Groesse exakt
   und wuerde eine grosse Welt fuer ein kleines Level verkleinern. */
void WorldEnsure(unsigned breite, unsigned hoehe)
{
	unsigned b = breite > CapBreite ? breite : CapBreite;
	unsigned h = hoehe  > CapHoehe  ? hoehe  : CapHoehe;
	if (!Level || b != CapBreite || h != CapHoehe)
		WorldAlloc(b, h);
}

void WorldAlloc(unsigned breite, unsigned hoehe)
{
	LevelTyp **cols;
	LevelTyp *tiles;
	unsigned x;

	if (breite == 0 || hoehe == 0)
		Error("WorldAlloc: leere Welt", 0);
	if (Level && breite == CapBreite && hoehe == CapHoehe)
		return;

	tiles = calloc((size_t)breite * hoehe, sizeof(LevelTyp));
	cols = calloc(breite, sizeof(LevelTyp *));
	if (!tiles || !cols) {
		free(tiles);
		free(cols);
		Error("WorldAlloc: kein Speicher fuer die Welt", 0);
		return;   /* Error() does not return; keeps the analyser quiet */
	}
	for (x = 0; x < breite; x++)
		cols[x] = tiles + (size_t)x * hoehe;

	WorldFree();
	WorldBlock = tiles;
	Level = cols;
	CapBreite = breite;
	CapHoehe = hoehe;
}

/* --- the view --------------------------------------------------------- */

/* A sight range as a game states it, in the view HASCS IV draws.
 *
 * Every number in a game's data -- a level's base sight, a lamp's range --
 * is written in that game's own scale, whose maximum is
 * Rules.OriginalSightMax: 8 for HASCS I and II, 11 for HASCS III. Saying
 * the maximum is the game's way of saying "the player sees everything", and
 * HASCS IV's everything is MaxSichtweite, which is a variable and will grow.
 * Saying less than the maximum is a statement about *this* level or *this*
 * lamp -- the dark cave is the game -- and is kept exactly.
 *
 * The port used to add three to every HASCS I/II level's base sight, which
 * came out right for a level that said its maximum and opened up the
 * darkness of every level that deliberately said less. The original adds
 * nothing at all (HASCSGLO.MOD:450). How the corpus divides between the two
 * is counted by
 * test_a_level_load_leaves_the_sight_range_of_the_level_it_loaded, which
 * walks every level of every game anyway.
 */
unsigned SightFromGame(unsigned s)
{
	if (Rules.OriginalSightMax && s >= Rules.OriginalSightMax)
		return MaxSichtweite;
	return s > MaxSichtweite ? MaxSichtweite : s;
}

/* Der groesste Sichtradius, der in eine Flaeche dieser Masse passt.
 *
 * SetNewSprite malt eine Sichtkachel (x,y) auf die Bildkachel (x+1,y+1),
 * die Weltflaeche belegt also die Bildkacheln 1 bis 2r+1. Sie muss links
 * von der Anzeige bleiben und ueber der letzten Zeile -- mehr sagt die
 * Rechnung nicht.
 *
 * Die Masse sind Parameter und keine Konstanten, damit die *Regel* pruefbar
 * ist und nicht bloss ihr heutiges Ergebnis: eine Funktion, die 11
 * zurueckgibt, ist fuer 40x25 nicht von einer richtigen zu unterscheiden.
 */
unsigned SichtRadiusFuerLayout(unsigned panelSpalte, unsigned rasterHoehe)
{
	unsigned platzX = panelSpalte > 1 ? panelSpalte - 1 : 0;
	unsigned platzY = rasterHoehe > 1 ? rasterHoehe - 1 : 0;
	unsigned seite = platzX < platzY ? platzX : platzY;

	return seite ? (seite - 1) / 2 : 0;
}

/* Hier stand eine 11 und daneben der Satz, dies sei die eine Stelle, die
 * das Layout kennt. Die Zahl hatte damit keine Herkunft: sie stimmte fuer
 * 40x25 und waere falsch geworden, sobald das Fenster waechst. Die Masse
 * stehen in Graphics.h. */
unsigned SichtMaxRadiusForScreen(void)
{
	return SichtRadiusFuerLayout(PanelSpalte, RasterHoehe);
}

static void SichtFree(void)
{
	free(SichtBereich);
	free(SichtBlock);
	free(OldScreen);
	free(OldScreenBlock);
	SichtBereich = NULL; SichtBlock = NULL;
	OldScreen = NULL; OldScreenBlock = NULL;
}

unsigned char SichtHelligkeit(unsigned x, unsigned y)
{
	if (!SichtLicht || x >= SichtLichtSpan || y >= SichtLichtSpan)
		return 0;
	return SichtLicht[(size_t)x * SichtLichtSpan + y];
}

unsigned char SichtWaerme(unsigned x, unsigned y)
{
	if (!SichtWarm || x >= SichtLichtSpan || y >= SichtLichtSpan)
		return 0;
	return SichtWarm[(size_t)x * SichtLichtSpan + y];
}

unsigned char SichtWaermePhase(unsigned x, unsigned y)
{
	if (!SichtWarmPhase || x >= SichtLichtSpan || y >= SichtLichtSpan)
		return 0;
	return SichtWarmPhase[(size_t)x * SichtLichtSpan + y];
}

/* Das vorige Lichtfeld. Ohne Aufnahme liefert jeder Zugriff 0, was der
   Renderer nie zu sehen bekommt: er fragt erst SichtVorherGueltig. */
static unsigned char VorherWert(const unsigned char *feld,
                                unsigned x, unsigned y)
{
	if (!feld || !VorherDa || x >= SichtLichtSpan || y >= SichtLichtSpan)
		return 0;
	return feld[(size_t)x * SichtLichtSpan + y];
}

unsigned char SichtVorherLicht(unsigned x, unsigned y)
{ return VorherWert(VorherLicht, x, y); }
unsigned char SichtVorherWaerme(unsigned x, unsigned y)
{ return VorherWert(VorherWarm, x, y); }
unsigned char SichtVorherPhase(unsigned x, unsigned y)
{ return VorherWert(VorherPhase, x, y); }
unsigned char SichtVorherZustand(unsigned x, unsigned y)
{ return VorherWert(VorherZustand, x, y); }

int SichtVorherGueltig(int *dx, int *dy)
{
	if (dx) *dx = VorherDx;
	if (dy) *dy = VorherDy;
	return VorherDa;
}

void SichtVorherVergessen(void) { VorherDa = 0; }

/* Aufnehmen, was gleich ueberschrieben wird.
 *
 * Der Aufrufer ist MakeSichtBereich, und zwar genau dort, wo es sich
 * fuer das Gleiten entscheidet: davor stehen SichtLicht, SichtWarm und
 * SichtBereich noch vollstaendig auf dem alten Mittelpunkt, danach
 * nicht mehr. */
void SichtVorherMerken(int dx, int dy)
{
	size_t n = (size_t)SichtLichtSpan * SichtLichtSpan;
	unsigned x, y;

	if (!SichtLicht || !SichtWarm || !SichtWarmPhase || !SichtBereich) {
		VorherDa = 0;
		return;
	}
	if (!VorherLicht) {
		VorherLicht   = calloc(n, 1);
		VorherWarm    = calloc(n, 1);
		VorherPhase   = calloc(n, 1);
		VorherZustand = calloc(n, 1);
	}
	if (!VorherLicht || !VorherWarm || !VorherPhase || !VorherZustand) {
		VorherDa = 0;
		return;
	}
	memcpy(VorherLicht, SichtLicht, n);
	memcpy(VorherWarm,  SichtWarm,  n);
	memcpy(VorherPhase, SichtWarmPhase, n);
	for (x = 0; x <= MaxSichtmal2; x++)
		for (y = 0; y <= MaxSichtmal2; y++) {
			size_t i = (size_t)x * SichtLichtSpan + y;
			unsigned char z = SichtZustandNichts;
			if (SichtLicht[i] > 0)
				z = SichtZustandSichtbar;
			else if (LevelKarte & SichtBereich[x][y].Spezial)
				z = SichtZustandErinnert;
			VorherZustand[i] = z;
		}
	VorherDx = dx; VorherDy = dy; VorherDa = 1;
}

int SichtAlloc(unsigned radius)
{
	unsigned span, x;
	LevelTyp **cols, *tiles;
	unsigned **ocols, *otiles;

	if (radius == 0 || radius > LayoutSichtMax) {
		Error("Sichtweite passt nicht auf den Bildschirm", 1);
		return 0;
	}
	if (SichtBereich && radius == MaxSichtweite)
		return 1;

	span = 2 * radius + 1;
	tiles  = calloc((size_t)span * span, sizeof(LevelTyp));
	cols   = calloc(span, sizeof(LevelTyp *));
	otiles = calloc((size_t)span * span, sizeof(unsigned));
	ocols  = calloc(span, sizeof(unsigned *));
	if (!tiles || !cols || !otiles || !ocols) {
		free(tiles); free(cols); free(otiles); free(ocols);
		Error("Kein Speicher fuer den Sichtbereich", 0);
		return 0;   /* Error() does not return; keeps the analyser quiet */
	}
	for (x = 0; x < span; x++) {
		cols[x]  = tiles  + (size_t)x * span;
		ocols[x] = otiles + (size_t)x * span;
	}

	SichtFree();
	SichtBereich = cols;   SichtBlock = tiles;
	free(SichtLicht);  free(SichtWarm);  free(SichtWarmPhase);
	free(SichtUmgedreht);
	SichtUmgedreht = calloc((size_t)span * span, 1);
	if (!SichtUmgedreht) Error("Kein Speicher fuer den Sichtbereich", 0);
	SichtLicht     = calloc((size_t)span * span, 1);
	SichtWarm      = calloc((size_t)span * span, 1);
	SichtWarmPhase = calloc((size_t)span * span, 1);
	if (!SichtLicht || !SichtWarm || !SichtWarmPhase)
		Error("Kein Speicher fuer das Licht", 0);
	SichtLichtSpan = span;
	/* Eine neue Spannweite macht jede Aufnahme ungueltig -- sie ist in
	   der alten indiziert. */
	free(VorherLicht); free(VorherWarm);
	free(VorherPhase); free(VorherZustand);
	VorherLicht = VorherWarm = VorherPhase = VorherZustand = NULL;
	VorherDa = 0;
	OldScreen = ocols;     OldScreenBlock = otiles;
	/* The three that follow from it, recomputed rather than remembered --
	   a second copy of a number is a number that drifts. */
	MaxSichtweite = radius;
	MaxSichtmal2  = 2 * radius;
	/* Wo der Spieler im alten Schirm steht: der traegt hoechstens die
	   mittleren 23 x 23 (L6). */
	SichtMitteX   = (radius < SichtMaxRadiusForScreen()
	                 ? radius : SichtMaxRadiusForScreen()) + 1;
	SichtMitteY   = SichtMitteX;
	return 1;
}

unsigned SichtAltVersatz(void)
{
	unsigned r = SichtMaxRadiusForScreen();
	return MaxSichtweite > r ? MaxSichtweite - r : 0;
}

int SichtAufSchirm(unsigned vx, unsigned vy, unsigned *tx, unsigned *ty)
{
	unsigned v = SichtAltVersatz(), n = MaxSichtmal2 + 1 - 2 * v;
	if (vx < v || vy < v || vx - v >= n || vy - v >= n) return 0;
	*tx = vx - v + 1;
	*ty = vy - v + 1;
	return 1;
}

int KlickSichtkachel(unsigned px, unsigned py, unsigned *vx, unsigned *vy)
{
	if (MausWeltKlick(vx, vy)) return *vx <= MaxSichtmal2 && *vy <= MaxSichtmal2;
	return SchirmAufSicht(px / KachelKante, py / KachelKante, vx, vy);
}

unsigned SichtRadiusFuerFenster(void)
{
	LayoutTyp l;
	unsigned sp, ze, n;
	if (!SceneRenderEnabled) return SichtMaxRadiusForScreen();
	LayoutJetzt(&l);
	LayoutWeltWunsch(l.fensterW, l.fensterH, &sp, &ze);
	n = sp > ze ? sp : ze;
	if (n < 2 * SichtMaxRadiusForScreen() + 1)
		return SichtMaxRadiusForScreen();
	return (n - 1) / 2;
}

void SichtKachelNeu(unsigned vx, unsigned vy)
{
	UmgedrehtLoeschen(vx, vy);
	BildGeaendert();
}

/* Eine umgedrehte Weltkachel gehoert dem Modell (PLAN-UI L5): die
 * Kachelebene zeichnet sie, auch dort, wo der alte Schirm keine Kachel
 * hat. Bis 2026-10-11 stand sie nur in dessen Pixeln, und auf einem
 * breiten Fenster sah man ein #INVERT jenseits der mittleren 23 Spalten
 * nicht. Sie bleibt umgedreht, bis an ihrer Stelle ein anderes Bild
 * gezeichnet wird -- wie im alten Schirm, wo SetNewSprite eine Kachel
 * mit gleicher Nummer nicht neu zeichnet. */
static unsigned char *Umgedreht(unsigned vx, unsigned vy)
{
	if (!SichtUmgedreht || vx >= SichtLichtSpan || vy >= SichtLichtSpan)
		return NULL;
	return &SichtUmgedreht[(size_t)vx * SichtLichtSpan + vy];
}

int SichtUmgedrehtAm(unsigned vx, unsigned vy)
{
	unsigned char *u = Umgedreht(vx, vy);
	return u && *u;
}

static void UmgedrehtLoeschen(unsigned vx, unsigned vy)
{
	unsigned char *u = Umgedreht(vx, vy);
	if (u) *u = 0;
}

/* Nur im Modell: die Kachelebene zeichnet das Negativ. Bis Schritt 7
   von L5 drehte das hier auch die Schirmkachel um -- und lag dort ein
   offenes Fenster, dessen Leinwand, also ein Loch im Dialog. */
void InvertSicht(unsigned vx, unsigned vy)
{
	unsigned char *u = Umgedreht(vx, vy);
	if (u) *u ^= 1;
	BildGeaendert();
}

int SchirmAufSicht(unsigned tx, unsigned ty, unsigned *vx, unsigned *vy)
{
	unsigned v = SichtAltVersatz(), n = MaxSichtmal2 + 1 - 2 * v;
	if (tx < 1 || ty < 1 || tx > n || ty > n) return 0;
	*vx = tx - 1 + v;
	*vy = ty - 1 + v;
	return 1;
}

/* The view arrays used to be static too, for the same reason the world grid
 * was: anything could touch SichtBereich[x][y] from program start. */
__attribute__((constructor))
static void SichtInitDefault(void)
{
	SichtAlloc(SichtMaxRadiusForScreen());
}

/* The grid used to be a static array, so every translation unit could touch
 * Level[x][y] the moment the program started -- including tests that never
 * load a level. Allocating the legacy size before main keeps that true. */
__attribute__((constructor))
static void WorldInitDefault(void)
{
	WorldAlloc(MaxBreite + 1, MaxHoehe + 1);
}


/* Bildschirm-Ausgaben ****************************************************/

/* Was auf dieser Kachel liegt, von hinten nach vorn.
 *
 * Das ist dieselbe Rangfolge wie eh und je -- Monster ueber Gegenstand ueber
 * Boden --, nur wird sie angehaengt statt ueberschrieben. Wer das Oberste
 * will, nimmt das letzte Element; das tut SetNewSprite und zeichnet damit
 * genau dasselbe Bild wie vorher. Wer spaeter mit Alphakanal zeichnet, hat
 * den Boden noch, auf dem das Monster steht.
 *
 * **Ohne Seiteneffekt.** Hier stand das Vermerken einer gesehenen Kachel
 * (LevelKarte), und das war falsch am Platz: SceneCels wird auch vom
 * Zeichnen gerufen. Solange das einmal je Zug geschah, fiel es nicht auf
 * -- mit flackernden Fackeln zeichnet die Engine zwoelfmal je Sekunde,
 * und damit veraenderte das *Zeichnen* die Welt. Zwei Dialogvergleiche,
 * die beide Executoren gegeneinander halten, meldeten daraufhin je einen
 * abweichenden Dialog.
 *
 * Gesehen wird jetzt in SetNewSprite vermerkt: das ist der Weg, den der
 * Spielzug geht, und er geht ihn einmal.
 */
/* Liegt diese Sichtbereichs-Kachel im Level, und wo?
 *
 * SichtLevelUmrechnung geht ueber NormalKoords, und das *klemmt* bei einem
 * nicht zyklischen Level an den Rand. Wer damit eine Kachel ausserhalb des
 * Levels umrechnet, bekommt die Randkachel zurueck -- und wuerde deren
 * Erinnerung an einer Stelle zeigen, an der gar keine Welt ist. */
/* Ist das Level fuer den Spieler in x (bzw. y) zyklisch?
 *
 * Technisch sind es in den alten Spielen die meisten -- 203 von 302 --,
 * gedacht sind es viele nicht: Fels oder eine Mauer laeuft am Rand
 * entlang, und im Original merkt der Spieler den Umlauf nie, weil es
 * Erinnertes nicht zeigt (Lew Palm, 2026-10-12). Die Naht allein sagt es
 * nicht: Midgards Schloss ist mit begehbarem Gelaende aufgepolstert, die
 * Naht ist ueberall frei, und hinter der Burgmauer kommt doch keiner
 * hin. Also die Flaeche, die der Spieler von seinem Feld aus betreten
 * kann -- Begehbares, Wasser, Sumpf und Tueren --, und eine Achse ist
 * offen, wenn diese Flaeche ueber ihre Naht reicht. MakeSichtBereich
 * rechnet sie bei jedem Aufbau neu: eine Flutung ueber hoechstens
 * 200 x 200 Felder, und nichts, das veralten koennte, wenn ein Feld sich
 * aendert oder der Spieler versetzt wird. Die Regeln bleiben, wie sie
 * sind -- wer laeuft, laeuft weiter um; es geht nur darum, was gezeigt
 * wird. */
int NahtOffenX = 1, NahtOffenY = 1;
static unsigned *NahtSchlange;
static unsigned char *NahtGesehen;
static size_t NahtPlatz;

static int NahtBegehbar(unsigned x, unsigned y)
{
	unsigned sp = Felder[Level[x][y].Feld].Spezial;
	if ((FeldBegehbar | FeldWasser | FeldSumpf) & sp) return TRUE;
	if (LevelParameter & Level[x][y].Spezial) {
		unsigned p = FindParameter(x, y);
		if (p && Parameter[p].Art >= FTuerOffen
		 && Parameter[p].Art <= FTuerVerschlossen)
			return TRUE;
	}
	return FALSE;
}

void NahtPruefen(void)
{
	unsigned b = LevelBreite + 1, h = LevelHoehe + 1, kopf = 0, fuss = 0;
	size_t n = (size_t)b * h;
	NahtOffenX = NahtOffenY = 0;
	if (!LvlCyclic || Spieler.x >= b || Spieler.y >= h) return;
	if (n > NahtPlatz) {
		unsigned *q = realloc(NahtSchlange, n * sizeof *q);
		unsigned char *g = q ? realloc(NahtGesehen, n) : NULL;
		if (q) NahtSchlange = q;
		if (!q || !g) { NahtOffenX = NahtOffenY = 1; return; }
		NahtGesehen = g;
		NahtPlatz = n;
	}
	memset(NahtGesehen, 0, n);
	NahtGesehen[(size_t)Spieler.x * h + Spieler.y] = 1;
	NahtSchlange[fuss++] = Spieler.x * h + Spieler.y;
	while (kopf < fuss) {
		unsigned i = NahtSchlange[kopf++], x = i / h, y = i % h;
		int dx, dy;
		for (dx = -1; dx <= 1; dx++)
			for (dy = -1; dy <= 1; dy++) {
				int nx = (int)x + dx, ny = (int)y + dy, ueberX, ueberY;
				size_t j;
				if (!dx && !dy) continue;
				ueberX = nx < 0 || nx >= (int)b;
				ueberY = ny < 0 || ny >= (int)h;
				nx = (nx + (int)b) % (int)b;
				ny = (ny + (int)h) % (int)h;
				if (!NahtBegehbar((unsigned)nx, (unsigned)ny)) continue;
				if (ueberX) NahtOffenX = 1;
				if (ueberY) NahtOffenY = 1;
				j = (size_t)nx * h + (size_t)ny;
				if (NahtGesehen[j]) continue;
				NahtGesehen[j] = 1;
				NahtSchlange[fuss++] = (unsigned)j;
			}
	}
}

/* Wo das Level fuer den Spieler aufhoert: am Rand eines nicht zyklischen,
   und an der Naht einer Achse, ueber die er nicht kommt. */
static int SceneTileInWorld(unsigned x, unsigned y, unsigned *xl, unsigned *yl)
{
	int wx = (int)Spieler.x + (int)x - (int)MaxSichtweite;
	int wy = (int)Spieler.y + (int)y - (int)MaxSichtweite;

	if (!(LvlCyclic && NahtOffenX) && (wx < 0 || wx > (int)LevelBreite))
		return FALSE;
	if (!(LvlCyclic && NahtOffenY) && (wy < 0 || wy > (int)LevelHoehe))
		return FALSE;
	SichtLevelUmrechnung(x, y, xl, yl);
	return TRUE;
}

/* Liegt Sichtkachel (x, y) jenseits einer vollen Runde eines zyklischen
   Levels? Ist das Fenster breiter als das Level (Eritras erstes ist 63
   Felder breit, 32:9 zeigt 67), steht dasselbe Feld zweimal im Bild;
   jede Kachel ausser dem einen Original ist dann Wiederholung. Das
   Original liegt dem Helden am naechsten, rechts mit Vorrang. */
static int SichtWiederholung(unsigned x, unsigned y)
{
	int dx = (int)x - (int)MaxSichtweite, dy = (int)y - (int)MaxSichtweite;
	int w = (int)LevelBreite + 1, h = (int)LevelHoehe + 1;
	if (!LvlCyclic) return 0;
	return (NahtOffenX && (dx < -((w - 1) / 2) || dx > w / 2))
	    || (NahtOffenY && (dy < -((h - 1) / 2) || dy > h / 2));
}

/* Ob Sichtkachel (vx, vy) eine bekannte Falle zeigt (Global.h): wo der
   Held das Feld sieht oder erinnert -- unbekannt ist auch die Falle
   unbekannt, und in einer Wiederholung stuende sie zweimal da. */
int SichtFalleGezeigt(unsigned vx, unsigned vy)
{
	unsigned cels[MaxSceneCels], xl, yl;
	unsigned char z;
	if (vx > MaxSichtmal2 || vy > MaxSichtmal2 || SichtWiederholung(vx, vy))
		return 0;
	(void)SceneCels(vx, vy, cels, MaxSceneCels, &z);
	if (z == SichtUnbekannt) return 0;
	if (vx == MaxSichtweite && vy == MaxSichtweite) {
		xl = Spieler.x; yl = Spieler.y;
	} else if (!SceneTileInWorld(vx, vy, &xl, &yl))
		return 0;
	return FalleBekanntAm(xl, yl);
}

unsigned SceneCels(unsigned x, unsigned y, unsigned *out, unsigned max,
		   unsigned char *zustand)
{
	unsigned xl, yl, n = 0, nr;
	unsigned char z = SichtUnbekannt;

	if (zustand) *zustand = z;
	if (max == 0) return 0;

	/* Eine Wiederholung zeigt das Gelaende gedaempft wie Erinnertes und
	   nichts darauf (Lew Palm, 2026-10-12): der Held und ein Monster
	   stuenden sonst zweimal da. Was der Spieler von dem Feld nicht
	   kennt, ist auch dort unbekannt. */
	if (SichtWiederholung(x, y)) {
		if (SceneTileInWorld(x, y, &xl, &yl)
		 && (LevelKarte & Level[xl][yl].Spezial)) {
			out[n++] = Level[xl][yl].Feld;
			z = SichtErinnert;
		}
		if (zustand) *zustand = z;
		return n;
	}
	/* Und jenseits des Rands eines nicht zyklischen Levels ist nichts.
	   Der Sichtbereich rechnet seine Felder modulo, wie Kirchners; dort
	   kam der Spieler nie so nahe an den Rand, dass es zu sehen war
	   (AtLevelEdge). Seit das Fenster mehr Welt zeigt (L6), zeigte ein
	   schmales Level jenseits des Rands seine andere Seite, und was dort
	   "sichtbar" war, kam auf die Karte (gefunden 2026-10-12). */
	if ((x != MaxSichtweite || y != MaxSichtweite)
	 && !SceneTileInWorld(x, y, &xl, &yl))
		return 0;

	if (LevelBekannt & SichtBereich[x][y].Spezial) {
		z = SichtSichtbar;
		SichtLevelUmrechnung(x, y, &xl, &yl);
		out[n++] = SichtBereich[x][y].Feld;
		if (x != MaxSichtweite || y != MaxSichtweite) {
			if (n < max && (LevelGegenstand & SichtBereich[x][y].Spezial))
				out[n++] = GegenSpriteNummer(
					&Gegenstand[FindGegenstand(xl, yl)]);
			if (n < max && (LevelMonster & SichtBereich[x][y].Spezial)) {
				/* Ein toter Eintrag (Status 0), dessen Bit der
				   naechste Monsterzug abraeumt, ist keiner:
				   FindMonster liefert 0, und Monster[0] ist
				   niemand. MonsterGesehen folgt dem. */
				nr = FindMonster(xl, yl);
				if (nr && MonsterUnsichtbar & ~Monster[nr].Spezial)
					out[n++] = 256 + Monster[nr].Typ;
			}
		}
	} else if (SceneTileInWorld(x, y, &xl, &yl)
		&& (LevelKarte & Level[xl][yl].Spezial)) {
		/* Erinnert: der Boden, wie er jetzt ist. Was darauf steht,
		   sieht der Spieler von hier aus nicht -- ein Monster ist
		   laengst weitergegangen, und ob der Ring noch daliegt, weiss
		   er auch nicht. Dass der Boden der *heutige* ist und nicht
		   der erinnerte, ist eine bewusste Vereinfachung: das Modell
		   merkt sich kein Aussehen, sondern nur, dass hier jemand
		   war. */
		z = SichtErinnert;
		out[n++] = Level[xl][yl].Feld;
	}

	/* Der Spieler steht auf seiner Kachel, auch auf einer dunklen -- und
	   sich selbst sieht man immer. Ohne das Letztere wuerde er auf einem
	   Feld, das keine Sichtweite hat, als Unbekannt-Kachel gezeichnet:
	   ein schwarzes Quadrat, wo der Spieler sein sollte. Drei
	   Golden-Bilder haben genau das gemeldet. */
	if (x == MaxSichtweite && y == MaxSichtweite && n < max) {
		if (SReitet & Spieler.Status)
			out[n++] = 256 + Spieler.ReitTier.Typ;
		else
			out[n++] = 512 + Spieler.Sprite;
		z = SichtSichtbar;
	}
	if (zustand) *zustand = z;
	return n;
}

void SetNewSprite(unsigned x, unsigned y)
{
	/* Setzt im Sichtbereich x, y neues Sprite und updated OldScreen */
	unsigned Nummer, cels[MaxSceneCels], n;
	unsigned char zustand;

	n = SceneCels(x, y, cels, MaxSceneCels, &zustand);
	/* Was der Spieler sieht, hat er gesehen. Hier und nicht in
	   SceneCels: dies ist der Zug, jenes ist das Zeichnen.

	   Auch die Kachel, auf der er steht. Bis vor kurzem bekam sie das
	   Bit nie, weil sie im alten Code den frueheren Zweig nahm; beim
	   Weggehen holte der naechste Zug es nach, also fiel es nicht auf.
	   Mit einem sichtbaren Gedaechtnis waere es ein Loch in der
	   eigenen Karte. */
	if (zustand == SichtSichtbar) {
		unsigned xl, yl;
		SichtLevelUmrechnung(x, y, &xl, &yl);
		if (InWorld(xl, yl))
			Level[xl][yl].Spezial |= LevelKarte;
	}
	/* Gezeichnet wird das oberste -- aber nur, was der Spieler jetzt
	   sieht. Der Mono-Pfad ist der Old-School-Renderer und kennt genau
	   zwei Zustaende: alles Nichtsichtbare ist die Unbekannt-Kachel,
	   auch das Erinnerte. Das gedaempfte Gedaechtnis zeichnet der
	   Kachel-Renderer. */
	Nummer = (zustand == SichtSichtbar && n) ? cels[n - 1] : 513;
	if (Nummer != OldScreen[x][y]) {
		/* Gezeichnet wird die Kachel von der Kachelebene; hier wird
		   nur festgehalten, welches Bild dort steht -- daran haengt,
		   wann eine umgedrehte Kachel zurueckfaellt. */
		UmgedrehtLoeschen(x, y);
		OldScreen[x][y] = Nummer;
		BildGeaendert();
	}
}

void SetOldSprite(unsigned x, unsigned y)
/* Die Sichtkachel x, y zeigt wieder ihr Bild (OldScreen): umgedreht ist
   sie danach nicht mehr. Gezeichnet wird sie von der Kachelebene. */
{
	SichtKachelNeu(x, y);
}


void FillRectangle(int x0, int y0, int x1, int y1, SpriteType *ref_Sprite)
{
#define Sprite (*ref_Sprite)
	int x, y;
	for (x = x0; x <= x1; x++)
		for (y = y0; y <= y1; y++)
			SetSprite(x, y, &Sprite);
#undef Sprite
}

/* Eine Kachel kurz umdrehen und danach der Farbebene zurueckgeben.
 *
 * InvertFeld nimmt sie heraus (InvalidateTile), weil ihre Pixel nicht mehr
 * das Sprite sind, das die Kachelkarte nennt. Zweimal invertieren stellt
 * die *Pixel* wieder her -- die Kachelkarte nicht. Und SetNewSprite
 * zeichnet nur neu, wenn sich die Nummer geaendert hat, also wird
 * SetSprite fuer eine Kachel mit gleichbleibendem Inhalt nie wieder
 * gerufen und ihre Bank nie wieder gesetzt.
 *
 * Solange der Kachelrenderer ueber alles malte, fiel das nicht auf. Seit
 * er Kacheln ohne Bank absichtlich der Mono-Ebene ueberlaesst -- damit der
 * Flugweg eines Geschosses ueberhaupt sichtbar ist --, blieb dort fuer
 * immer Mono stehen: ein heller, unbeleuchteter Fleck. Und weil er an der
 * *Bildschirmzelle* haengt und nicht an der Weltkachel, wanderte er beim
 * Weitergehen mit; auf der Kachel des Spielers klebte er dauerhaft.
 *
 * SetOldSprite zeichnet bedingungslos und geht durch SetSprite, das die
 * Kachelkarte wieder fuellt. Es steht hier und nicht bei den Aufrufern,
 * damit keiner es vergessen kann -- eine Regel, die manchmal feuert, ist
 * eine, die jemand vergisst. Ein *einfaches* InvertFeld bleibt davon
 * unberuehrt: HASCS IIIs #INVERT laesst die Kachel absichtlich umgedreht,
 * und dann gehoert sie der Mono-Ebene zu Recht.
 *
 * Koordinaten sind Sichtbereichskoordinaten, wie bei SetOldSprite. */
/* Welches Feld gerade in BlinkeFeld steht: fuer seine ganze Dauer, nicht
   nur fuer die Frist des Blitzes. Die endet vor dem Zurueckdrehen, und
   jedes Bild in der Luecke zeigte unter der neuen Grafik Kirchners
   Negativ -- am Handy eine flackernde Spur hinter jedem Schuss (Lew
   Palm, 2026-10-17). */
static int BlinktVx = -1, BlinktVy = -1;

int SichtBlinktAm(unsigned vx, unsigned vy)
{
	return (int)vx == BlinktVx && (int)vy == BlinktVy;
}

void BlinkeFeld(unsigned vx, unsigned vy, unsigned ms)
{
	/* Derselbe Vorgang, der Kachelebene gemeldet: dort wird er als
	   Licht gemalt statt als umgedrehter Klotz. Welche der beiden
	   Rueckmeldungen der Spieler sieht, entscheidet, ob die
	   Kachelebene laeuft -- siehe Global.h. */
	TrefferBlitz(vx, vy, ms);
	BlinktVx = (int)vx; BlinktVy = (int)vy;
	InvertSicht(vx, vy);
	WaitTime(ms);
	InvertSicht(vx, vy);
	BlinktVx = BlinktVy = -1;
	SetOldSprite(vx, vy);
}

/* Ob der Schuss ueber Sichtkachel (x, y) weiterfliegt. Ein Monster dort
   haelt ihn auf und ist getroffen (*hit), sofern es nicht immun ist --
   jedes auf dem Weg im Modus mode, sonst nur das am Ziel (zx, zy). */
static int SichtFrei(unsigned x, unsigned y, int mode, unsigned zx,
                     unsigned zy, int *hit)
{
	int sf; unsigned i, xl, yl;
	sf = TRUE;
	if (mode || (x == zx && y == zy)) {
		if (LevelMonster & SichtBereich[x][y].Spezial) {
			SichtLevelUmrechnung(x, y, &xl, &yl);
			i = FindMonster(xl, yl);
			if (i) {   /* ein toter Eintrag haelt nichts auf */
				sf = MonsterImmun & Monster[i].Spezial;
				*hit = !sf;
			}
		}
	}
	sf = sf && FeldDurchsichtig & Felder[SichtBereich[x][y].Feld].Spezial;
	sf = sf && (x != MaxSichtweite || y != MaxSichtweite);
	return sf;
}

int MakeShoot(unsigned *ref_qx, unsigned *ref_qy, unsigned zx, unsigned zy, unsigned time,
		int mode)
{
#define qx (*ref_qx)
#define qy (*ref_qy)
	int x0, y0, x1, y1, dx, dy, ix, iy, ax, ay, of, ct;
	/*unsigned mx, my, i; BITSET mb; char mch;*/
	int ausserhalb, hit;

/* Führt Schuß im Sichtbereich durch von qx, qy in Richtung zx, zy */

	x0 = qx; y0 = qy;
	x1 = zx; y1 = zy;
	ax = 0; ay = 0;
	if (x1 >= x0) { dx = x1 - x0; ix = 1; }
	else { dx = x0 - x1; ix = -1; }
	if (y1 >= y0) { dy = y1 - y0; iy = 1; }
	else { dy = y0 - y1; iy = -1; }
	if (dx < dy) {
		ct = dx; dx = dy; dy = ct; ay = ix; ax = iy; ix = 0; iy = 0;
	}
	/*i = 0;*/
	x0 = qx; y0 = qy;
	of = dx / 2;
	hit = FALSE;
	do {
		x0 += ix; y0 += ax; of += dy;
		if (of >= dx) {
			of -= dx; x0 += ay; y0 += iy;
		}
		BlinkeFeld(x0, y0, time); /* Zeichnen -- und zurueckgeben */
		ausserhalb = x0 == 0 || y0 == 0 
			|| x0 == MaxSichtmal2 || y0 == MaxSichtmal2;
	} while (SichtFrei(x0, y0, mode, zx, zy, &hit) && !ausserhalb);
	qx = x0;
	qy = y0;
	return hit;
#undef qx
#undef qy
}


void RestoreScreen(void)
/* Stellt den normalen Spiel-Bildschirm wieder her: das Fenster ist zu,
   und die Welt ist zu sehen. Gezeichnet wird sie aus ihren Modellen --
   die Kachelebene, die Anzeige (PLAN-UI L5); in den alten Schirm malte
   das hier bis Schritt 7 Rahmen, Welt, Anzeige und Textfenster, die
   niemand mehr sah. Keine Sichtkachel steht danach umgedreht, wie im
   Original, das jede Kachel neu setzte. */
{
	unsigned x, y;
	FensterLeinwandSchliessen();
	for (x = 0; x <= MaxSichtmal2; x++)
		for (y = 0; y <= MaxSichtmal2; y++)
			SetOldSprite(x, y);
	BildGeaendert();
	ScreenReserved = FALSE;
	WorldVisible = TRUE;
	DScreenActive = 0;
}


/* Der Editor zeigt kein Spielfeld, auch wenn eins zu sehen war: ein Spiel
   aus dem Editor heraus, ein dort getesteter Dialog. Ohne das stand er
   danach im Layout der Spielansicht. */
void SpielfeldAusDemBild(void)
{
	WorldVisible = FALSE;
}

void ClearScreenNoGame(void)
/* Wie RestoreScreen, aber ohne Spielbildschirm — für Masken vor dem Spiel */
{
	FensterLeinwandSchliessen();
	Cls();
	SceneEditor.an = 0;   /* eine Maske vor dem Spiel ist kein Editor */
	ScreenReserved = FALSE;
	WorldVisible = FALSE;   /* geraeumt, aber ohne Spielfeld */
	DScreenActive = 0;
}


void ReserveScreen(unsigned x1, unsigned y1, unsigned x2, unsigned y2)
/* malt Rahmen und löscht Bildschirmausschnitt */
{
	unsigned x, y;
	if (x2 == 0 && y2 == 0)
		return;
	/* Ein Formular gehoert zu dem Fenster, das nach ihm geoeffnet wird
	   (Formular.h): ein neues Fenster mit demselben Rechteck erbt keines. */
	FormularWeg();
	/* Das Fenster bekommt seine eigene Leinwand, bevor der Rahmen
	   gezogen wird: alles, was in sein Rechteck faellt, steht auch dort,
	   und gesetzt wird es nur aus ihr (PLAN-UI L5, Schritt 5). */
	FensterLeinwandOeffnen(x1, y1, x2, y2);
	SetSprite(x1, y1, &SystemSprite[25]); /* links oben */
	SetSprite(x1, y2, &SystemSprite[27]); /* links unten */
	SetSprite(x2, y1, &SystemSprite[26]); /* rechts oben */
	SetSprite(x2, y2, &SystemSprite[28]); /* rechts unten */
	for (x = x1+1; x <= x2-1; x++) {
		SetSprite(x, y1, &SystemSprite[29]);
		SetSprite(x, y2, &SystemSprite[30]);
	}
	for (y = y1+1; y <= y2-1; y++) {
		SetSprite(x1, y, &SystemSprite[32]);
		SetSprite(x2, y, &SystemSprite[31]);
	}
	FillRectangle(x1+1, y1+1, x2-1, y2-1, &SystemSprite[0]);
	ScreenReserved = TRUE;
	/* Wo das Fenster steht, in Kacheln.
	 *
	 * Damit muss die Weltflaeche nicht mehr abgeschaltet werden, nur
	 * weil ein Fenster offen ist: sie behaelt ihr Licht, und das
	 * Fenster wird danach aus der Mono-Ebene darueber wiederhergestellt.
	 * Vorher fiel bei jedem Dialog die ganze Stimmung weg -- kein
	 * Licht, kein Gedaechtnis, keine Waerme --, und der Sprung war
	 * irritierender als der Dialog. */
	FensterX1 = x1; FensterY1 = y1;
	FensterX2 = x2; FensterY2 = y2;
}


unsigned GegenSpriteNummer(const GegenstandTyp *g)
{
	if (g->SpriteBank == SpriteBankFelder && g->Sprite < 256)
		return g->Sprite;            /* terrain band */
	return 512 + g->Sprite;              /* system band */
}

/* A sprite index out of a file, taken to a bank that is MaxSprites long.
   Jenseits des Flusses level 4 counts 160 items and one of them is noise --
   kind 33827 at (26,11), pointing at sprite 6295 -- on a tile the level flags
   as carrying an item, so the engine draws it. The terrain band used to be
   entered with anything under 256, which is also past the end. */
SpriteType *SpriteInBank(SpriteArrayType bank, unsigned index)
{
	return &bank[index < MaxSprites ? index : 0];
}

/* Der Editor und SaveImage griffen hier je fuer sich und unbesehen in
   die Baenke (Review N6) -- mit Zahlen aus der Datei, und einen
   Gegenstand immer in der Systembank, auch den eines HASCS-I-Spiels, der
   aus der Gelaendebank kommt. Ein Feld, das ein Monster oder einen
   Gegenstand meldet, ohne dass einer dasteht, zeigt sein Gelaende. */
SpriteType *KartenSpriteBei(unsigned x, unsigned y)
{
	unsigned n;
	if (LevelMonster & Level[x][y].Spezial) {
		n = FindMonster(x, y);
		if (n) return SpriteInBank(MonsterSprite, Monster[n].Typ);
	} else if (LevelGegenstand & Level[x][y].Spezial) {
		n = FindGegenstand(x, y);
		if (n) return GetItemSprite(&Gegenstand[n]);
	}
	return SpriteInBank(FelderSprite, Level[x][y].Feld);
}

SpriteType *GetItemSprite(GegenstandTyp *item)
{
	unsigned nr = GegenSpriteNummer(item);
	if (nr < 256)
		return SpriteInBank(FelderSprite, nr);
	return SpriteInBank(SystemSprite, nr - 512);
}

/* Welches Feld der Symbolreihe liegt auf dieser Kachel des alten Rasters.
   Eine Funktion und keine zweite Zahlenreihe -- wer die Reihe
   verschiebt, verschiebt den Klick mit. */
int MenueFeldBei(unsigned x, unsigned y)
{
	unsigned i;
	if (y < MenueZeile || y >= MenueZeile + MenueFeldHoehe) return -1;
	if (x < MenueSpalte) return -1;
	i = (x - MenueSpalte) / MenueFeldBreite;
	return i < MenueFelder ? (int)i : -1;
}

void MenueFeldKachel(unsigned i, unsigned *x, unsigned *y)
{
	*x = MenueSpalte + i * MenueFeldBreite;
	*y = MenueZeile;
}

/* Was ueber einen Gegenstand gesagt wird, Stueck fuer Stueck: Texte, die
 * noch eine #NNN#-Nummer sein duerfen, und Zahlen. Eine Stelle fuer zwei
 * Leser -- PrintGegenstand schreibt die Stuecke in den alten Schirm, die
 * Anzeige (L2) setzt sie zu einer Zeile zusammen. Zwei Abschriften
 * dieses switch liefen auseinander, ohne dass es jemand merkt. */
typedef struct {
	void (*text)(const char *s, void *k);
	void (*zahl)(unsigned n, void *k);
	void *k;
} GegenAusgabe;

const char *GegenstandArtWort(unsigned kennNummer)
{
	switch (kennNummer) {
	case GRing:        return "Ring";
	case GZauberstab:  return "Zauberstab";
	case GPergament:   return "Pergament";
	case GPhiole:      return "Phiole";
	case GWaffe:       return "Waffe";
	case GRuestung:    return "Rüstung";
	case GGold:        return "Gold";
	case GSchluessel:  return "Schlüssel";
	case GNahrung:     return "Nahrung";
	case GLicht:       return "Licht";
	default:           return "Gegenstand";
	}
}

const char *GegenstandName(const GegenstandTyp *g)
{
	const char *s = g->Name;
	while (*s == ' ') s++;
	return *s ? g->Name : GegenstandArtWort(g->KennNummer);
}

static void GegenstandTeile(const GegenstandTyp *gp, const GegenAusgabe *o)
{
#define Print(s)        o->text((s), o->k)
#define PrintCard(n, l) o->zahl((n), o->k)
	GegenstandTyp g = *gp;
	unsigned x;
	if (g.KennNummer == 0) return; /* leer */
	if (GErkannt & g.Flags) {
		if (GMagisch & g.Flags) Print("#424#");
		if (GVerflucht & g.Flags) Print("#425#");
	}
	switch (g.KennNummer) {
	case GRing      : if (GErkannt & g.Flags) {
				Print((char *)GegenstandName(&g));
				/* Only when there is something to say, as with
				   Pergament and Phiole below. A HASCS I ring
				   carries no duration at all, and "Ring 0"
				   tells the player nothing. */
				/* Kirchners Zahl, wo sie Schritte von 10 % je Zug
				   zaehlt; ein HASCS-I-Ring hat einen zu 1 %, und
				   "Ring 1" sagte "gleich weg" (die Beschreibung im
				   Rucksack nennt die Zuege). */
				if (g.RingDauer > 0 && Rules.RingZehrtProzent >= 10) {
					Print(" "); PrintCard(g.RingDauer, 1);
				}
			} else
				Print("#420#");
			break;
	case GZauberstab: if (GErkannt & g.Flags) {
				Print((char *)GegenstandName(&g));
				/* ZStabAbw is the chance per use that the wand
				   burns out, and `Zufall(100) <= 0` is never
				   true -- so 0 is a wand that lasts for ever
				   and "0%" read as one that was spent. */
				if (g.ZStabAbw > 0) {
					Print(" ");
					PrintCard(g.ZStabAbw, 1);
					Print("%");
				}
			} else
				Print("#421#");
			break;
	case GPergament : if (GErkannt & g.Flags) {
				Print((char *)GegenstandName(&g));
				if (g.PergamentAnwendungen > 0) {
					Print(" ");
					PrintCard(g.PergamentAnwendungen, 1);
				}
			} else
				Print("#422#");
			break;
	case GPhiole    : if (GErkannt & g.Flags) { 
				Print((char *)GegenstandName(&g)); 
				if (g.PhioleAnwendungen > 0) {
					Print(" ");
					PrintCard(g.PhioleAnwendungen, 1);
				}
			} else
				Print("#423#");
			break;
	case GWaffe:
	case GRuestung  : Print((char *)GegenstandName(&g));
			if (g.KennNummer == GWaffe) x = g.WaffenAnwendungen;
			else x = g.RuestAnwendungen;
			if (x > 0 && GErkannt & g.Flags) {
				Print(" "); PrintCard(x, 1);
			}
			break;
	case GGold      : Print((char *)GegenstandName(&g));
			if (GErkannt & g.Flags) {
				Print(" ");
				PrintCard(g.Gold, 1);
			}
			break;
	case GSchluessel: Print((char *)GegenstandName(&g));
			break;
	case GNahrung   : Print((char *)GegenstandName(&g));
			if (GErkannt & g.Flags) {
				Print(" ");
				PrintCard(g.Nahrung, 1);
			}
			break;
	case GLicht     : Print((char *)GegenstandName(&g));
			/* 0 is a light MinusLicht never touches, so it has
			   no remaining duration to show. Most of the corpus
			   is like that -- 109 of the 117 HASCS II lights. */
			if (GErkannt & g.Flags && g.LichtDauer > 0) {
				Print(" ");
				PrintCard(g.LichtDauer, 1);
			}
			break;
	default: /* Irgendein Gegenstand */
		Print((char *)GegenstandName(&g));
		if (GErkannt & g.Flags && g.DialogAnzahl > 0) {
			Print(" "); PrintCard(g.DialogAnzahl, 1);
		}
	} /* switch */
#undef Print
#undef PrintCard
}

static void DruckText(const char *s, void *k) { (void)k; Print((char *)s); }
static void DruckZahl(unsigned n, void *k)    { (void)k; PrintCard(n, 1); }

void PrintGegenstand(GegenstandTyp g)
/* Ausgabe eines Gegenstandes */
{
	GegenAusgabe o = { DruckText, DruckZahl, NULL };
	GegenstandTeile(&g, &o);
}

typedef struct { char *buf; size_t size; } GegenPuffer;

static void PufferText(const char *s, void *k)
{
	GegenPuffer *p = k;
	char t[256];
	TextNachschlagen(s, t, sizeof t);
	ConcatN(p->buf, p->size, p->buf, t);
}

static void PufferZahl(unsigned n, void *k)
{
	char t[24];
	snprintf(t, sizeof t, "%u", n);
	PufferText(t, k);
}

void GegenstandText(const GegenstandTyp *g, char *buf, size_t size)
{
	GegenPuffer p = { buf, size };
	GegenAusgabe o = { PufferText, PufferZahl, &p };
	if (!size) return;
	buf[0] = '\0';
	GegenstandTeile(g, &o);
}

/* Hilfsprozeduren ********************************************************/

static unsigned max(unsigned a, unsigned b)
{
	if (a > b)
		return a;
	else
		return b;
}

/* Spieler **************************************************************/

unsigned W6(unsigned i)
{
	unsigned j, s;
	s = 0;
	for (j = 1; j <= i; j++) s += Zufall(6);
	return s;
}

int SchutzWurf(unsigned x)
{
	return Zufall(20) <= x;
}

/* Gefundene Fallen (Global.h). Das Bit liegt im Flag der Falle, das
   sonst nur Bit 0 kennt (Game.c, Falle: den Feldnamen nennen); keine
   Falle im Korpus traegt es von sich aus
   (test_keine_falle_im_korpus_ist_von_anfang_an_gemerkt). */
void FalleMerken(ParameterTyp *p)
{
	if (p->Art == FFalle) p->Flag |= FalleGemerkt;
}

void FalleFeldRaeumen(unsigned x, unsigned y)
{
	unsigned f;
	if (!ValidCoord(x, y) || !Rules.FalleBoden) return;
	f = Level[x][y].Feld;
	if (f < MaxSprites && Felder[f].ParameterArt == FFalle)
		FeldWechseln(x, y, Rules.FalleBoden);
}

char *FeldNameGesehen(unsigned x, unsigned y)
{
	unsigned f = Level[x][y].Feld;
	if (Rules.FalleBoden && f < MaxSprites && Felder[f].ParameterArt == FFalle
	    && !FalleBekanntAm(x, y))
		return Felder[Rules.FalleBoden].Name;
	return Felder[f].Name;
}

int FalleBekanntAm(unsigned x, unsigned y)
{
	unsigned i;
	if (!ValidCoord(x, y) || !(LevelParameter & Level[x][y].Spezial))
		return 0;
	i = FindParameter(x, y);
	return i && Parameter[i].Art == FFalle
	    && (Parameter[i].Flag & FalleGemerkt) != 0;
}


/* Was ein Monster gerade hinter sich hat: sein letzter Schritt (fuers
 * Gleiten) und der letzte Treffer (fuer den Stoss). Siehe Global.h.
 *
 * *Ein* Datensatz fuer beides, und nicht zwei parallele Felder. Er
 * haengt am Index, und Indizes werden neu vergeben -- jedes weitere
 * Feld daneben waere eine weitere Stelle, die beim Umbau der Liste
 * vergessen werden kann (Pitfall 72). */
static struct {
	unsigned x, y;             /* woher der Schritt kam */
	unsigned long start;
	int da;
	int sx, sy;                /* wohin der Treffer stiess */
	unsigned long sVon, sBis;
	/* Wo es den Helden zuletzt sah (Lew Palm, 2026-10-22), wie viele
	   Zuege es dort schon sucht und wie viele es ihn nicht mehr sah. */
	unsigned spurX, spurY, suchen, blind;
	int spurDa;
} MonsterHer[MaxMonster + 1];

/* Ein Platz ohne Vergangenheit. Eine Stelle, damit ein neues Feld im
   Datensatz nicht an drei Orten nachgetragen werden muss. */
static void HerkunftLeeren(unsigned nr)
{
	if (nr > MaxMonster) return;
	memset(&MonsterHer[nr], 0, sizeof MonsterHer[nr]);
}

void MonsterSpurSetzen(unsigned nr, unsigned x, unsigned y)
{
	if (nr == 0 || nr > MaxMonster) return;
	MonsterHer[nr].spurX = x;
	MonsterHer[nr].spurY = y;
	MonsterHer[nr].spurDa = 1;
	MonsterHer[nr].suchen = 0;
	MonsterHer[nr].blind = 0;
}

int MonsterSpur(unsigned nr, unsigned *x, unsigned *y)
{
	if (nr == 0 || nr > MaxMonster || !MonsterHer[nr].spurDa) return 0;
	*x = MonsterHer[nr].spurX;
	*y = MonsterHer[nr].spurY;
	return 1;
}

unsigned MonsterSpurZug(unsigned nr, int amPunkt)
{
	if (nr == 0 || nr > MaxMonster) return 0;
	MonsterHer[nr].blind++;
	if (amPunkt) MonsterHer[nr].suchen++;
	return amPunkt ? MonsterHer[nr].suchen : MonsterHer[nr].blind;
}

void MonsterSpurVergessen(unsigned nr)
{
	if (nr == 0 || nr > MaxMonster) return;
	MonsterHer[nr].spurDa = 0;
	MonsterHer[nr].suchen = MonsterHer[nr].blind = 0;
}

void MonsterKamVon(unsigned nr, unsigned x, unsigned y)
{
	if (nr == 0 || nr > MaxMonster) return;
	MonsterHer[nr].x = x;
	MonsterHer[nr].y = y;
	MonsterHer[nr].start = SceneUhr();
	MonsterHer[nr].da = 1;
	/* Und den Bildtakt so lange wachhalten, wie der Schritt dauert.
	 *
	 * Ohne das gleitet ein Monster nur, solange *die Kamera* gleitet --
	 * und die faengt frueher an: MakeSichtBereich laeuft im Spielzug
	 * vor MonsterBewegung. Wenn die Kamerafrist ablaeuft, faellt der
	 * Takt von sechzehn auf dreiundachtzig Millisekunden (Flackern)
	 * oder ganz weg, und das letzte Stueck des Monsterschritts wird
	 * nicht mehr gezeichnet: es steht kurz vor dem Ziel, pausiert
	 * sichtbar und rutscht dann hinein. Gemeldet aus dem laufenden
	 * Spiel. Eine Frist laeuft von selbst ab, kostet im Leerlauf also
	 * nichts. */
	AnimationBis((unsigned long)SDL_GetTicks() + MonsterGleitMs);
}

void MonsterHerkunftVergessen(void)
{
	unsigned i;
	for (i = 0; i <= MaxMonster; i++) HerkunftLeeren(i);
}

/* Ein Monster aus der Liste nehmen -- **die** Stelle, die sie aufrueckt.
 *
 * `Monster[]` ist dicht gepackt, also ruecken beim Entfernen alle
 * darueberliegenden Eintraege eine Stelle herunter. `MonsterHer[]` liegt
 * parallel dazu und wird ueber denselben Index angesprochen, muss also
 * mitwandern -- sonst traegt nach jedem Kill jedes Monster oberhalb des
 * toten die Herkunft seines Vorgaengers, und ein Nachbar, der sich nie
 * bewegt hat, gleitet los. Gemessen: rest 1,00 ueber (1,-1).
 *
 * Das Aufruecken stand an zwei Stellen -- hier und im Aufsitz-Pfad in
 * Spieler.c, der das Reittier aus derselben Liste nimmt --, und beide
 * kannten die Herkunft nicht. Eine Regel, die an zwei Stellen steht, ist
 * eine, die an der dritten fehlt; darum steht sie jetzt nur noch hier. */
/* Eine Vorlage ans Ende der Liste haengen -- der Nachschub des
 * Generators in Monster.c.
 *
 * Er steht hier und nicht dort, weil er auf einen *Index* schreibt und
 * damit derselben Regel unterliegt wie NewMonster: der Platz wird
 * wiederverwendet, die Herkunft nicht. Gefunden hat diese Stelle nicht
 * das Nachdenken, sondern `make check-monsterliste`.
 *
 * Liefert den neuen Index oder 0, wenn kein Platz mehr ist. */
unsigned MonsterVorlageAnhaengen(unsigned von)
{
	if (von == 0 || von > AnzahlMonster) return 0;
	if (AnzahlMonster >= MaxMonster) return 0;
	AnzahlMonster++;
	Monster[AnzahlMonster] = Monster[von];
	HerkunftLeeren(AnzahlMonster);
	return AnzahlMonster;
}

unsigned MonsterAbsetzen(const MonsterTyp *m)
{
	/* Das Original ueberschreibt bei voller Liste den letzten Eintrag
	   (HASCS_II.204/HASCSSPI.MOD:405-408); der Port nimmt niemanden
	   aus dem Level, und wer absetzt, muss die 0 beachten (Lew Palm,
	   2026-10-09). */
	if (AnzahlMonster >= MaxMonster)
		return 0;
	AnzahlMonster++;
	Monster[AnzahlMonster] = *m;
	/* Der Platz hatte einen Vorbesitzer, das Tier hat dessen
	   Herkunft nicht (N16, Review 2026-10-09). */
	HerkunftLeeren(AnzahlMonster);
	return AnzahlMonster;
}

void MonsterAusListeNehmen(unsigned nr)
{
	unsigned i;
	if (nr == 0 || nr > AnzahlMonster) return;
	for (i = nr; i < AnzahlMonster; i++) {
		Monster[i] = Monster[i + 1];
		MonsterHer[i] = MonsterHer[i + 1];
	}
	HerkunftLeeren(AnzahlMonster);
	AnzahlMonster--;
}

float MonsterGleitRest(unsigned nr, int *dx, int *dy)
{
	unsigned long jetzt, seit;

	if (dx) *dx = 0;
	if (dy) *dy = 0;
	if (nr == 0 || nr > MaxMonster || !MonsterHer[nr].da) return 0.0f;

	jetzt = SceneUhr();
	seit = jetzt - MonsterHer[nr].start;
	if (seit >= MonsterGleitMs) { MonsterHer[nr].da = 0; return 0.0f; }

	/* Die Strecke, die er gegangen ist. Mehr als eine Kachel heisst:
	   das war kein Schritt, sondern ein Teleport oder der Sprung ueber
	   den Rand eines zyklischen Levels -- da gibt es nichts
	   nachzuziehen. Dieselbe Schranke wie beim Gleiten der Kamera. */
	{
		int ax = (int)Monster[nr].x - (int)MonsterHer[nr].x;
		int ay = (int)Monster[nr].y - (int)MonsterHer[nr].y;
		if (ax < -1 || ax > 1 || ay < -1 || ay > 1
		 || (ax == 0 && ay == 0)) {
			MonsterHer[nr].da = 0;
			return 0.0f;
		}
		if (dx) *dx = ax;
		if (dy) *dy = ay;
	}
	return 1.0f - (float)seit / (float)MonsterGleitMs;
}

static unsigned long StossZaehler;
static int StossLetztX, StossLetztY;

unsigned long MonsterStoesse(int *dx, int *dy)
{
	if (dx) *dx = StossLetztX;
	if (dy) *dy = StossLetztY;
	return StossZaehler;
}

void MonsterStoss(unsigned nr, int dx, int dy, unsigned ms)
{
	if (nr == 0 || nr > MaxMonster || ms == 0) return;
	if (dx == 0 && dy == 0) return;
	StossZaehler++;
	StossLetztX = dx;
	StossLetztY = dy;
	MonsterHer[nr].sx = dx;
	MonsterHer[nr].sy = dy;
	MonsterHer[nr].sVon = SceneUhr();
	MonsterHer[nr].sBis = MonsterHer[nr].sVon + ms;
	/* Und den Bildtakt so lange wachhalten, wie der Stoss dauert --
	   wer eine Bewegung anfaengt, setzt seine eigene Frist
	   (Pitfall 70). */
	AnimationBis(MonsterHer[nr].sBis);
}

float MonsterStossRest(unsigned nr, int *dx, int *dy)
{
	unsigned long jetzt;

	if (dx) *dx = 0;
	if (dy) *dy = 0;
	if (nr == 0 || nr > MaxMonster || MonsterHer[nr].sBis == 0)
		return 0.0f;

	jetzt = SceneUhr();
	if (jetzt >= MonsterHer[nr].sBis) {
		MonsterHer[nr].sBis = 0;
		return 0.0f;
	}
	if (dx) *dx = MonsterHer[nr].sx;
	if (dy) *dy = MonsterHer[nr].sy;
	return 1.0f - (float)(jetzt - MonsterHer[nr].sVon)
	            / (float)(MonsterHer[nr].sBis - MonsterHer[nr].sVon);
}

/* Der Treffer-Blitz. Siehe Global.h. */
static struct { int vx, vy; unsigned long von, bis; } Blitz;

static unsigned long BlitzZaehler;

unsigned long TrefferBlitze(int *vx, int *vy)
{
	if (vx) *vx = Blitz.vx;
	if (vy) *vy = Blitz.vy;
	return BlitzZaehler;
}

static struct { int dx, dy; unsigned long von, bis, zahl; } SpStoss;

void SpielerStoss(int dx, int dy, unsigned ms)
{
	if (ms == 0 || (dx == 0 && dy == 0)) return;
	SpStoss.dx = dx < 0 ? -1 : dx > 0;
	SpStoss.dy = dy < 0 ? -1 : dy > 0;
	SpStoss.von = SceneUhr();
	SpStoss.bis = SpStoss.von + ms;
	SpStoss.zahl++;
	AnimationBis(SpStoss.bis);   /* eigene Frist, Pitfall 70 */
}

float SpielerStossRest(int *dx, int *dy)
{
	unsigned long jetzt = SceneUhr();
	if (dx) *dx = 0;
	if (dy) *dy = 0;
	if (SpStoss.bis == 0) return 0.0f;
	if (jetzt >= SpStoss.bis) { SpStoss.bis = 0; return 0.0f; }
	if (dx) *dx = SpStoss.dx;
	if (dy) *dy = SpStoss.dy;
	return 1.0f - (float)(jetzt - SpStoss.von)
	            / (float)(SpStoss.bis - SpStoss.von);
}

unsigned long SpielerStoesse(int *dx, int *dy)
{
	if (dx) *dx = SpStoss.dx;
	if (dy) *dy = SpStoss.dy;
	return SpStoss.zahl;
}

static struct {
	unsigned lx, ly, wert;
	ZahlArt art;
	unsigned long von, bis;
} Zahlen[SchadenszahlMax];
static unsigned NaechsteZahl;
static unsigned long ZahlenGesetzt;
static unsigned LetzteZahl;
static ZahlArt LetzteZahlArt;

int MonsterAggressiv(unsigned status)
{
	return status == 1 || status == 7 || status == 9;
}

int MonsterGesehen(unsigned x, unsigned y)
{
	unsigned c[MaxSceneCels], k, m, vx, vy;
	unsigned char z;
	if (!ValidCoord(x, y)) return FALSE;
	if (!(LevelMonster & Level[x][y].Spezial)) return FALSE;
	if (!LevelSichtUmrechnung(x, y, &vx, &vy)) return FALSE;
	m = SceneCels(vx, vy, c, MaxSceneCels, &z);
	if (z != SichtSichtbar) return FALSE;
	for (k = 0; k < m; k++)
		if (c[k] >= 256 && c[k] < 512) return TRUE;
	return FALSE;
}

static int cmp_u32(const void *a, const void *b)
{
	uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
	return (x > y) - (x < y);
}

unsigned ErsatzInBanken(unsigned *verschieden, unsigned *varianten,
                        unsigned *felder)
{
	static uint32_t h[4 * MaxSprites];
	SpriteType *bank[4] = { FelderSprite, MonsterSprite, SystemSprite, GegenSprite };
	unsigned n = 0, i, b, mit = 0, var = 0, eigene = 0;
	/* i < MaxSprites: jede Bank hat das Bild, ohne Umweg ueber
	   SpriteInBank, dessen Klemme hier nichts zu klemmen hat. */
	for (b = 0; b < 4; b++)
		for (i = 0; i < MaxSprites; i++)
			h[n++] = SpriteContentHash(bank[b][i]);
	qsort(h, n, sizeof h[0], cmp_u32);
	for (i = 0, b = 0; i < n; i++) {
		if (i > 0 && h[i] == h[i - 1]) continue;
		b++;
		if (ColorSpriteNachHash(h[i])) {
			mit++;
			var += (unsigned)SpriteVariantenZahl(h[i]);
		}
	}
	for (i = 0; i < MaxSprites; i++)
		if (FeldErsatz(i)) eigene++;
	if (verschieden) *verschieden = b;
	if (varianten) *varianten = var;
	if (felder) *felder = eigene;
	return mit;
}

/* Was InfoFeld (Spieler.c) von Hand ausloest: ein Dialog, ein Bild oder
   ein Ton, der nicht von selbst kommt. */
static int IstVonHand(const ParameterTyp *p)
{
	return (p->Art == FDialog || p->Art == FBild || p->Art == FSound)
	    && p->automatisch == 0;
}

/* Ein Feld unter oder neben dem Helden, das einen solchen Parameter
   traegt -- erst das eigene, dann die Nachbarn im Uhrzeigersinn ab oben. Ueber die Sichtkacheln, damit ein zyklisches
   Level an seiner Naht mitzaehlt. Nur ein Feld, auf dem keine Figur und
   kein Gegenstand liegt: dort meinte ein Rechtsklick die oder das. */
static int KontextVonHand(unsigned *zx, unsigned *zy)
{
	static const int d[9][2] = {
		{ 0, 0 }, { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 },
		{ 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }
	};
	unsigned k, x, y;
	for (k = 0; k < 9; k++) {
		SichtLevelUmrechnung((unsigned)((int)MaxSichtweite + d[k][0]),
		                     (unsigned)((int)MaxSichtweite + d[k][1]), &x, &y);
		if (!ValidCoord(x, y)
		 || !(LevelParameter & Level[x][y].Spezial)
		 || (LevelMonster | LevelGegenstand) & Level[x][y].Spezial)
			continue;
		if (IstVonHand(&Parameter[FindParameter(x, y)])) {
			*zx = x; *zy = y;
			return 1;
		}
	}
	return 0;
}

unsigned KontextAktionen(KontextAktion *aus, unsigned max)
{
	unsigned n = 0, zx, zy;
	/* Wer reitet, klettert nicht (LeiterBenutz); Absteigen steht dann in
	   der Leiste (Lew Palm, 2026-10-21). */
	if (!(SReitet & Spieler.Status) && ValidCoord(Spieler.x, Spieler.y)
	 && LevelParameter & Level[Spieler.x][Spieler.y].Spezial) {
		unsigned art = Parameter[FindParameter(Spieler.x, Spieler.y)].Art;
		if ((art == FLeiterBeide || art == FLeiterHoch) && n < max) {
			aus[n].feld = 0; aus[n].zielX = aus[n].zielY = 0; n++;
		}
		if ((art == FLeiterBeide || art == FLeiterRunter) && n < max) {
			aus[n].feld = 1; aus[n].zielX = aus[n].zielY = 0; n++;
		}
	}
	if (n < max && KontextVonHand(&zx, &zy)) {
		aus[n].feld = KontextUntersuchen; aus[n].zielX = zx; aus[n].zielY = zy; n++;
	}
	return n;
}

static int AufsitzZielDa;
static unsigned AufsitzZielX, AufsitzZielY;

BITSET KontextWaehlen(const KontextAktion *a, unsigned *tx, unsigned *ty)
{
	if (a->feld >= KontextUntersuchen)
		return LevelSichtUmrechnung(a->zielX, a->zielY, tx, ty)
		     ? MausRechts | MausSicht : 0;
	MenueFeldKachel((unsigned)a->feld, tx, ty);
	return MausLinks;
}

static int LupeIstAn, MundIstAn;

void LupeSetzen(int an)
{
	LupeIstAn = an != 0;
	if (LupeIstAn) MundIstAn = 0;
}
int LupeAktiv(void) { return LupeIstAn; }

void MundSetzen(int an)
{
	MundIstAn = an != 0;
	if (MundIstAn) LupeIstAn = 0;
}
int MundAktiv(void) { return MundIstAn; }

BITSET MundNimmt(BITSET mt)
{
	if (!MundIstAn || !(MausLinks & mt)) return mt;
	MundIstAn = 0;
	return (mt & ~(BITSET)MausLinks) | MausRechts | MausSprechen;
}

BITSET LupeNimmt(BITSET mt)
{
	if (!LupeIstAn || !(MausLinks & mt)) return mt;
	LupeIstAn = 0;
	return (mt & ~(BITSET)MausLinks) | MausRechts | MausAnsehen;
}

void AufsitzZielSetzen(unsigned x, unsigned y)
{
	AufsitzZielDa = 1;
	AufsitzZielX = x;
	AufsitzZielY = y;
}

int AufsitzZielNehmen(unsigned *x, unsigned *y)
{
	int da = AufsitzZielDa;
	AufsitzZielDa = 0;
	if (da) { *x = AufsitzZielX; *y = AufsitzZielY; }
	return da;
}

void AufsitzZielVergessen(void) { AufsitzZielDa = 0; }

void Schadenszahl(unsigned lx, unsigned ly, unsigned wert, ZahlArt art)
{
	unsigned i;
	if (!(lx == Spieler.x && ly == Spieler.y) && !MonsterGesehen(lx, ly))
		return;
	i = NaechsteZahl;
	NaechsteZahl = (NaechsteZahl + 1) % SchadenszahlMax;
	Zahlen[i].lx = lx;
	Zahlen[i].ly = ly;
	Zahlen[i].wert = wert;
	Zahlen[i].art = art;
	Zahlen[i].von = SceneUhr();
	Zahlen[i].bis = Zahlen[i].von + SchadenszahlMs;
	ZahlenGesetzt++;
	LetzteZahl = wert;
	LetzteZahlArt = art;
	AnimationBis(Zahlen[i].bis);   /* eigene Frist, Pitfall 70 */
	/* Wo ein Schlag sitzt, fliegen Funken -- auch einer, den etwas
	   abhielt; ein Fehlschlag trifft nichts. */
	if (art == ZahlMagie) Partikel(lx, ly, PartikelMagie);
	else if (art != ZahlDaneben) Partikel(lx, ly, PartikelFunken);
}

static struct {
	unsigned lx, ly, keim;
	PartikelArt art;
	unsigned long von, bis;
} Teilchen[PartikelMax];
static unsigned NaechstesTeilchen;
static unsigned long TeilchenGesetzt;
static PartikelArt LetztesTeilchen;

void Partikel(unsigned lx, unsigned ly, PartikelArt art)
{
	unsigned i = NaechstesTeilchen, ms;
	NaechstesTeilchen = (NaechstesTeilchen + 1) % PartikelMax;
	ms = art == PartikelFunken ? PartikelFunkenMs
	   : art == PartikelMagie ? PartikelMagieMs : PartikelSchrittMs;
	Teilchen[i].lx = lx;
	Teilchen[i].ly = ly;
	Teilchen[i].art = art;
	Teilchen[i].keim = (unsigned)TeilchenGesetzt * 2654435761u + lx * 40503u + ly;
	Teilchen[i].von = SceneUhr();
	Teilchen[i].bis = Teilchen[i].von + ms;
	TeilchenGesetzt++;
	LetztesTeilchen = art;
	AnimationBis((unsigned long)SDL_GetTicks() + ms);   /* Pitfall 70 */
}

int PartikelLesen(unsigned i, unsigned *lx, unsigned *ly, PartikelArt *art,
                  float *alter, unsigned *keim)
{
	unsigned long jetzt = SceneUhr();
	if (i >= PartikelMax || Teilchen[i].bis == 0) return 0;
	if (jetzt >= Teilchen[i].bis || jetzt < Teilchen[i].von) {
		if (jetzt >= Teilchen[i].bis) Teilchen[i].bis = 0;
		return 0;
	}
	*lx = Teilchen[i].lx; *ly = Teilchen[i].ly;
	*art = Teilchen[i].art; *keim = Teilchen[i].keim;
	*alter = (float)(jetzt - Teilchen[i].von)
	       / (float)(Teilchen[i].bis - Teilchen[i].von);
	return 1;
}

unsigned long PartikelGesetzt(PartikelArt *letzte)
{
	if (letzte) *letzte = LetztesTeilchen;
	return TeilchenGesetzt;
}

int SchadenszahlLesen(unsigned i, unsigned *lx, unsigned *ly, unsigned *wert,
                      ZahlArt *art, float *alter, unsigned *stapel)
{
	unsigned long jetzt = SceneUhr();
	unsigned j, n = 0;
	if (i >= SchadenszahlMax || Zahlen[i].bis == 0) return 0;
	if (jetzt >= Zahlen[i].bis) { Zahlen[i].bis = 0; return 0; }
	for (j = 0; j < SchadenszahlMax; j++)
		if (j != i && Zahlen[j].bis > jetzt
		 && Zahlen[j].lx == Zahlen[i].lx && Zahlen[j].ly == Zahlen[i].ly
		 && Zahlen[j].von > Zahlen[i].von)
			n++;
	*lx = Zahlen[i].lx; *ly = Zahlen[i].ly;
	*wert = Zahlen[i].wert; *art = Zahlen[i].art;
	*alter = (float)(jetzt - Zahlen[i].von)
	       / (float)(Zahlen[i].bis - Zahlen[i].von);
	*stapel = n;
	return 1;
}

unsigned long Schadenszahlen(unsigned *wert, ZahlArt *art)
{
	if (wert) *wert = LetzteZahl;
	if (art) *art = LetzteZahlArt;
	return ZahlenGesetzt;
}

void TrefferBlitz(unsigned vx, unsigned vy, unsigned ms)
{
	if (ms == 0) return;
	BlitzZaehler++;
	Blitz.vx = (int)vx;
	Blitz.vy = (int)vy;
	Blitz.von = SceneUhr();
	Blitz.bis = Blitz.von + ms;
	/* Und den Bildtakt so lange wachhalten, wie der Blitz dauert. Wer
	   eine Bewegung anfaengt, setzt seine eigene Frist -- ohne das wird
	   ihr Ende nicht mehr gezeichnet (Pitfall 70). */
	AnimationBis(Blitz.bis);
}

float TrefferBlitzRest(unsigned vx, unsigned vy)
{
	unsigned long jetzt;

	if (Blitz.bis == 0) return 0.0f;
	if ((int)vx != Blitz.vx || (int)vy != Blitz.vy) return 0.0f;
	jetzt = SceneUhr();
	if (jetzt >= Blitz.bis) { Blitz.bis = 0; return 0.0f; }
	return 1.0f - (float)(jetzt - Blitz.von)
	            / (float)(Blitz.bis - Blitz.von);
}

unsigned SetLightRange()
{
	unsigned s;
	if (SLicht & Spieler.Status) /* magisches Licht */
		return Spieler.Sichtweite;
	s = LvlBaseSight;
	if (Spieler.rechteHand.KennNummer == GLicht)
		s = max(Spieler.rechteHand.LichtWeite, s);
	if (Spieler.linkeHand.KennNummer == GLicht)
		s = max(Spieler.linkeHand.LichtWeite, s);
	/* Everything above is in the game's own scale -- the level's number
	   and the lamp's are comparable only there. The translation into the
	   view HASCS IV draws happens once, here, at the end. */
	return SightFromGame(s);
}


void SetOneLight(int x, int y, int w, int on)
{
	int i, j; unsigned k, l;

	for (i = x-w; i <= x+w; i++)
		for (j = y-w; j <= y+w; j++) {
			NormalKoords(i, j, &k, &l);
			if (on)
				Level[k][l].Spezial |= LevelSichtbar;
			else
				Level[k][l].Spezial &= ~LevelSichtbar;
		}
}


void SetLightLevel(int clear)
{
	unsigned x, y, i;
	if (clear)
		for (x = 0; x <= LevelBreite; x++)
			for (y = 0; y <= LevelHoehe; y++)
				Level[x][y].Spezial &= ~LevelSichtbar;
	for (i = 1; i <= AnzahlParameter; i++)
		if (Parameter[i].Art == FLicht)
			SetOneLight(Parameter[i].x, Parameter[i].y, Parameter[i].Weite, TRUE);
}


unsigned GetBasiswert(unsigned n)
{
	switch (n) {
	case 0 : return Spieler.St;
	case 1 : return Spieler.Ge;
	case 2 : return Spieler.Ko;
	case 3 : return Spieler.In;
	case 4 : return Spieler.Zt;
	case 5 : return Spieler.Ch;
	default: return 0;
	}
}

void ChangeBasiswert(unsigned n, int x)
{
	int z;
	z = (int)GetBasiswert(n) + x;
	if (z < 0) z = 0;
	switch (n) {
	case 0 : Spieler.St = z; break;
	case 1 : Spieler.Ge = z; break;
	case 2 : Spieler.Ko = z; break;
	case 3 : Spieler.In = z; break;
	case 4 : Spieler.Zt = z; break;
	case 5 : Spieler.Ch = z; break;
	}
}

/************************************************************************/

unsigned FindMonster(unsigned mx, unsigned my)
{
	unsigned i;
	for (i = 1; i <= AnzahlMonster; i++)
		if (Monster[i].x == mx && Monster[i].y == my)
			if (Editor || (Monster[i].Status > 0 && Monster[i].Status < 1000))
				return i;
	return 0;
}

void DeleteMonster(unsigned mx, unsigned my)
{
	unsigned i, sx, sy;
	i = FindMonster(mx, my);
	if (i != 0) {
		if (mx <= LevelBreite && my <= LevelHoehe) {
			if (LevelSichtUmrechnung(mx, my , &sx, &sy)) {
				SichtBereich[sx][sy].Spezial &= ~LevelMonster;
				if (!ScreenReserved)
					SetNewSprite(sx, sy);
			}
			Level[mx][my].Spezial &= ~LevelMonster;
		}
		MonsterAusListeNehmen(i);
	}
}

unsigned FindGegenstand(unsigned x, unsigned y)
{
	unsigned i;
	for (i = AnzahlGegen; i >= 1; i--)
		if (Gegenstand[i].x == x && Gegenstand[i].y == y)
			return i;
	return 0;
}

void DeleteGegenstand(unsigned gx, unsigned gy)
{
	unsigned i, sx, sy; int last;
	i = FindGegenstand(gx, gy);
	if (i != 0) {
		while (i < AnzahlGegen) {
			Gegenstand[i] = Gegenstand[i+1];
			i++;
		}
		AnzahlGegen--;
		last = FindGegenstand(gx, gy) == 0;
		if (gx <= LevelBreite && gy <= LevelHoehe) {
			if (LevelSichtUmrechnung(gx, gy , &sx, &sy)) {
				if (last)
					SichtBereich[sx][sy].Spezial &= ~LevelGegenstand;
				if (!ScreenReserved)
					SetNewSprite(sx, sy);
			}
			if (last)
				Level[gx][gy].Spezial &= ~LevelGegenstand;
		}
	}
}

unsigned FindParameter(unsigned x, unsigned y)
{
	unsigned i;
	for (i = 1; i <= AnzahlParameter; i++)
		if (Parameter[i].x == x && Parameter[i].y == y)
			return i;
	return 0;
}

void DeleteParameter(unsigned px, unsigned py)
{
	unsigned i, sx, sy;
	i = FindParameter(px, py);
	if (i != 0) {
		if (px <= LevelBreite && py <= LevelHoehe) {
			if (LevelSichtUmrechnung(px, py , &sx, &sy))
				SichtBereich[sx][sy].Spezial &= ~LevelParameter;
			Level[px][py].Spezial &= ~LevelParameter;
		}
		while (i < AnzahlParameter) {
			Parameter[i] = Parameter[i+1];
			i++;
		}
		AnzahlParameter--;
	}
}

void NewMonster(unsigned mx, unsigned my, MonsterTyp *ref_m)
{
#define m (*ref_m)
	unsigned sx, sy;
	if (AnzahlMonster < MaxMonster && InWorld(mx, my)) {
		AnzahlMonster++;
		Monster[AnzahlMonster] = m;
		Monster[AnzahlMonster].x = mx;
		Monster[AnzahlMonster].y = my;
		/* Ein Platz wird wiederverwendet, eine Herkunft nicht: was
		   der Vorbesitzer des Index hinterlassen hat, gehoert nicht
		   diesem Wesen. Sonst gleitet es in dem Bild, in dem es
		   erscheint, aus dem Nichts herein. */
		HerkunftLeeren(AnzahlMonster);
		Level[mx][my].Spezial |= LevelMonster;
		if (LevelSichtUmrechnung(mx, my, &sx, &sy)) {
			SichtBereich[sx][sy].Spezial |= LevelMonster;
			if (!ScreenReserved)
				SetNewSprite(sx, sy);
		}
	}
#undef m
}

void NewGegenstand(unsigned gx, unsigned gy, GegenstandTyp *ref_g)
{
#define g (*ref_g)
	unsigned sx, sy;
	if (AnzahlGegen < MaxGegen && InWorld(gx, gy)) {
		AnzahlGegen++;
		Gegenstand[AnzahlGegen] = g;
		Gegenstand[AnzahlGegen].x = gx;
		Gegenstand[AnzahlGegen].y = gy;
		Level[gx][gy].Spezial |= LevelGegenstand;
		if (LevelSichtUmrechnung(gx, gy, &sx, &sy)) {
			SichtBereich[sx][sy].Spezial |= LevelGegenstand;
			if (!ScreenReserved)
				SetNewSprite(sx, sy);
		}
	}
#undef g
}

void NewParameter(unsigned px, unsigned py, ParameterTyp *ref_p)
{
#define p (*ref_p)
	unsigned sx, sy;
	if (AnzahlParameter < MaxPar && InWorld(px, py)) {
		AnzahlParameter++;
		Parameter[AnzahlParameter] = p;
		Parameter[AnzahlParameter].x = px;
		Parameter[AnzahlParameter].y = py;
		Level[px][py].Spezial |= LevelParameter;
		if (LevelSichtUmrechnung(px, py, &sx, &sy))
			SichtBereich[sx][sy].Spezial |= LevelParameter;
	}
#undef p
}

/* Eine Tuer braucht keine Daten, nur ihre drei Bilder -- wie der Lader
   sie fuer eine Tuer von Anfang an anlegt. Fuer jede andere Art nichts. */
static void TuerAnlegen(unsigned x, unsigned y, unsigned art)
{
	ParameterTyp p;
	if (art != FTuerOffen && art != FTuerZu && art != FTuerVerschlossen)
		return;
	memset(&p, 0, sizeof p);
	p.Art = art;
	p.SpriteOffen = 14;
	p.SpriteZu = 15;
	p.SpriteVerschlossen = 18;
	NewParameter(x, y, &p);
}

void FeldBedeutungenAbgleichen(void)
{
	unsigned i, x, y, art;
	int bedeutet = FALSE;
	for (i = 0; i < MaxSprites && !bedeutet; i++)
		bedeutet = Felder[i].ParameterArt != 0;
	if (!bedeutet) return;      /* HASCS II und III: nichts zu tun */
	for (i = 1; i <= AnzahlParameter; i++) {
		unsigned f = Level[Parameter[i].x][Parameter[i].y].Feld;
		Parameter[i].Art = f < MaxSprites ? Felder[f].ParameterArt : 0;
		/* Eine Falle hat hier keinen Zaehler: was der Lader bis zum
		   2026-11-17 als Anzahl 1 schrieb, steht so im Spielstand. */
		if (Parameter[i].Art == FFalle) Parameter[i].Anzahl = 0;
	}
	for (x = 0; x <= LevelBreite; x++)
		for (y = 0; y <= LevelHoehe; y++) {
			if (LevelParameter & Level[x][y].Spezial) continue;
			art = Level[x][y].Feld < MaxSprites
			    ? Felder[Level[x][y].Feld].ParameterArt : 0;
			TuerAnlegen(x, y, art);
		}
}

int FeldWechseln(unsigned x, unsigned y, unsigned feld)
{
	unsigned alt, art;
	if (!ValidCoord(x, y)) return FALSE;
	alt = Level[x][y].Feld;
	Level[x][y].Feld = feld;
	art = feld < MaxSprites ? Felder[feld].ParameterArt : 0;
	if (!art && !(alt < MaxSprites && Felder[alt].ParameterArt))
		return FALSE;
	if (LevelParameter & Level[x][y].Spezial) {
		/* Die Daten (Ziel, Schaden, ...) bleiben stehen; ein Feld, das
		   wieder wird, was es war, tut wieder, was es tat. */
		Parameter[FindParameter(x, y)].Art = art;
	} else
		TuerAnlegen(x, y, art);
	/* Eine Falle, ein Teleport ohne Satz auf dem Feld: auch das Original
	   haette nichts zu lesen. Das Feld bleibt, was es zeigt, und tut
	   nichts. */
	return TRUE;
}

/************************************************************************/

/* Gleich aufsteigen, oder den Aufstieg fuer einen Lehrmeister aufheben?
   Gefragt wird nur in einem Spiel, das einen hat (Rules.Stufe.Frage,
   LehrmeisterImSpiel), und in HASCS IVs eigenen Worten, ohne Wuerfel
   (Lew Palm, 2026-10-15) -- Kirchners "Sofort steigern ?" mit JA/NEIN
   sagte nicht, worum es ging. Ein Literal, keine geliehene Textnummer
   (pitfall 28). */
static int FrageSteigern(void)
{
	unsigned ja; int yes;
	const int en = TexteEnglisch;
	NewScreen(9, 8, 22, 9, "");
	AddObject(2, 2, 18, 1, en ? "Your experience has ripened."
	                          : "Deine Erfahrung ist gereift.", Centered);
	AddObject(2, 4, 18, 1, en ? "Will you grow from it now,"
	                          : "Willst du gleich daran wachsen", Centered);
	AddObject(2, 5, 18, 1, en ? "or seek a master's teaching?"
	                          : "oder die Lehre eines Meisters", Centered);
	if (!en) AddObject(2, 6, 18, 1, "suchen?", Centered);
	ja = AddObject(2, 7, 8, 1, en ? "NOW" : "GLEICH", BigText|Outlined|Exit);
	AddObject(12, 7, 8, 1, en ? "MASTER" : "MEISTER", BigText|Outlined|Exit);
	DrawScreen(); yes = HandleScreen() == ja; RestoreScreen();
	return yes;
}

void Erfahrung(unsigned Punkte)
{
	unsigned g, p, t;

	Spieler.EP += Punkte;
	/* Von 0 aus verdoppelt sich keine Schwelle: die HASCS-I-Wiederbelebung
	   halbiert EPnext, und nach sieben Toden ohne Aufstieg ist es 0 --
	   das Original hinge hier wie der Port bis 2026-10-09. Ab 1 geht die
	   Verdopplung weiter, ein Aufstieg je Verdopplung, wie sonst auch. */
	if (Spieler.EPnext == 0) Spieler.EPnext = 1;
	/* Wie gestiegen wird, ist eine Regel der Generation (Rules.Stufe):
	   HASCS I fragt nicht und steigt einmal je Aufruf, HASCS II und III
	   fragen und steigen je ueberschrittener Schwelle. Bis zum Review
	   vom 2026-10-09 (M1) bekam jedes Spiel die spaetere Regel, und ein
	   Spiel ohne Charisma konnte es mit #15# gesteigert bekommen. */
	while (Spieler.EP >= Spieler.EPnext) {
		Spieler.EPnext = 2 * Spieler.EPnext;
		if (!Rules.Stufe.Frage || FrageSteigern()) {
			const StufeTyp *st = &Rules.Stufe;
			unsigned k, n, attribute = Rules.HasCharisma ? 6 : 5;
			int hatG = FALSE, hatP = FALSE;
			Spieler.Grad++;
			g = 0; p = 0; t = 0;
			for (k = 0; k < StufeWuerfe; k++) {
				switch (st->Folge[k]) {
				case StufeWurfAttribut:
					g = Zufall(attribute) - 1; hatG = TRUE; break;
				case StufeWurfBonus:
					p = Zufall(2); hatP = TRUE; break;
				case StufeWurfTP:
					t = (unsigned)st->TP.Base;
					for (n = 0; n < st->TP.Dice; n++)
						t += Zufall(st->TP.Sides);
					if (st->TPKoTeiler)
						t += Zufall(Spieler.Ko) / st->TPKoTeiler;
					break;
				}
				/* Das Attribut steigt, sobald es und sein Bonus
				   geworfen sind: ein TP-Wurf danach liest das neue
				   Ko (HASCS_II.204/HASCSGLO.MOD:611-613). */
				if (hatG && hatP) {
					ChangeBasiswert(g, p);
					hatG = hatP = FALSE;
				}
			}
			if (st->KoHebtTPMax && g == 2) t += p;
			Spieler.TPMax += t;
			if (st->TPAuchAktuell) Spieler.TP += t;
			BeginOutput();
			Print("#453#"); PrintCard(Spieler.Grad, 1);
			Print("#454#"); PrintCard(t, 1); Print(", ");
			switch (g) {
			case 0 : Print("#10#"); break;
			case 1 : Print("#11#"); break;
			case 2 : Print("#12#"); break;
			case 3 : Print("#13#"); break;
			case 4 : Print("#14#"); break;
			case 5 : Print("#15#"); break;
			}
			Print("#455#"); PrintCard(p, 1);
			EndOutput();
		} else
			Spieler.Lernen++; /* neue Lernmöglichkeit */
		BildGeaendert();
		if (!Rules.Stufe.JeSchwelle) break;
	}
	BildGeaendert();
}
	
void TrefferPunkte(unsigned Punkte, int Plus)
{
	if (Plus) { /* Dazuzählen */
		Spieler.TP += Punkte;
		if (Spieler.TP > Spieler.TPMax) Spieler.TP = Spieler.TPMax;
		BildGeaendert();
	} else {
		Spieler.Status &= ~SAusruhen; /* Aufwachen !!! */
		if (Punkte > Spieler.TP) {
			Spieler.Status |= STot; /* Exitus ... */
			Spieler.TP = 0;
			BildGeaendert();
		} else {
			Spieler.TP -= Punkte;
			BildGeaendert();
		}
	}
}


/* Der erste freie Platz, 0 wenn keiner frei ist.
   Belegt heisst KennNummer ungleich 0 -- der Rucksack zaehlt sich ueber
   seine Plaetze, nicht ueber Spieler.AnzGegenstaende, den NimmGegenstand
   nie erhoeht. Exportiert, weil die Dialogaktionen dieselbe Frage haben. */
/* Der gewaehlte Platz der offenen Rucksackmaske (Rucksack.h). Hier, weil
   Puppet ihn meldet und Puppet auch ohne Rucksack.c gebunden wird. */
unsigned RucksackWahl;

unsigned RucksackFrei(void)
{
	unsigned i;
	for (i = 1; i <= MaxRuck; i++)
		if (Spieler.Rucksack[i].KennNummer == 0)
			return i;
	return 0;
}

/* Wie viele Plaetze frei sind. */
unsigned RucksackFreieAnzahl(void)
{
	unsigned i, n = 0;
	for (i = 1; i <= MaxRuck; i++)
		if (Spieler.Rucksack[i].KennNummer == 0)
			n++;
	return n;
}

/* --- Der Schluesselbund, siehe Global.h -------------------------------- */

void SchluesselBundLeeren(void)
{
	AnzahlSchluessel = 0;
	if (SchluesselBund)
		memset(SchluesselBund, 0,
		       (size_t)(CapSchluessel + 1) * sizeof(GegenstandTyp));
}

/* Passt dieser Schluessel auf die Tuer bei (x, y)?
   Genau die Probe des Originals (HASCS_II.204/HASCSSPI.MOD:465-472,
   HASCSIII/250295/HASCSSPI.I:705-708): ein Musterschluessel (Spezial-Bit 0)
   nennt bis zu drei **Feldnummern** und passt damit auf jede Tuer dieser
   Art im ganzen Spiel; ein gewoehnlicher nennt einen Ort. Die drei Felder
   heissen bei beiden gleich, meinen aber Verschiedenes -- wer sie beim
   Musterschluessel gegen x, y und Level haelt, baut einen Schluessel, der
   auf nichts passt. */
static int SchluesselPasstAuf(const GegenstandTyp *k,
                              unsigned x, unsigned y, unsigned level)
{
	if (k->KennNummer != GSchluessel) return FALSE;
	if ((1 << 0) & k->Spezial) {   /* Musterschluessel */
		unsigned f;
		if (!InWorld(x, y)) return FALSE;
		f = Level[x][y].Feld;
		return f == k->SchluesselX || f == k->SchluesselY
		    || f == k->SchluesselLevel;
	}
	return x == k->SchluesselX && y == k->SchluesselY
	    && level == k->SchluesselLevel;
}

int SchluesselImBund(unsigned x, unsigned y, unsigned level)
{
	unsigned i;
	for (i = 1; i <= AnzahlSchluessel; i++)
		if (SchluesselPasstAuf(&SchluesselBund[i], x, y, level))
			return TRUE;
	return FALSE;
}

/* Wohin dieser Schluessel passt, in einer Zeile. FALSE, wenn das nichts
   ist, wonach man fragen kann.

   Ein gewoehnlicher Schluessel nennt ein Schloss -- Koordinaten und Ebene.
   Ein Musterschluessel nennt keine Stelle, sondern bis zu drei Feldarten:
   er passt auf jede Tuer dieser Art, wo immer sie steht (SchluesselPasstAuf).
   Ein unbelegter der drei Plaetze bleibt ungenannt, denn dort ist 0 "nichts"
   und keine Feldnummer. */
int SchluesselBeschriftung(const GegenstandTyp *k, char *aus, size_t n)
{
	if (!k || !aus || n == 0) return FALSE;
	aus[0] = '\0';
	if (k->KennNummer != GSchluessel) return FALSE;

	if ((1 << 0) & k->Spezial) {
		unsigned f[3], i;
		char puf[64];
		int o;
		f[0] = k->SchluesselX; f[1] = k->SchluesselY;
		f[2] = k->SchluesselLevel;
		o = snprintf(puf, sizeof puf, "Muster:");
		for (i = 0; i < 3; i++)
			if (f[i] != 0 && o > 0 && (size_t)o < sizeof puf)
				o += snprintf(puf + o, sizeof puf - (size_t)o,
				              " %u", f[i]);
		snprintf(aus, n, "%s", puf);
		return TRUE;
	}
	snprintf(aus, n, "%u,%u Ebene %u",
	         k->SchluesselX, k->SchluesselY, k->SchluesselLevel);
	return TRUE;
}

/* Die Zeile, mit der die Rucksackmaske auf den Bund zeigt. Ein leerer Bund
   bekommt keine: eine Schaltflaeche, hinter der nichts liegt, ist eine
   Luege. Die Beschriftung ist ein Literal -- keines der 27 Spiele definiert
   eine Textnummer dafuer, und eine geliehene waere Pitfall 28. */
int SchluesselbundZeile(char *aus, size_t n)
{
	if (!aus || n == 0) return FALSE;
	aus[0] = '\0';
	if (AnzahlSchluessel == 0) return FALSE;
	snprintf(aus, n, "Schlüsselbund (%u)", AnzahlSchluessel);
	return TRUE;
}

static unsigned FeldVorX = ~0u, FeldVorY = ~0u, FeldVorLevel = ~0u;

int FeldNeuBetreten(void)
{
	int neu = Spieler.x != FeldVorX || Spieler.y != FeldVorY
	       || Spieler.LevelNumber != FeldVorLevel;
	FeldVorX = Spieler.x; FeldVorY = Spieler.y; FeldVorLevel = Spieler.LevelNumber;
	return neu;
}

void FeldVergessen(void)
{
	FeldVorX = FeldVorY = FeldVorLevel = ~0u;
}

void SchluesselGestalt(GegenstandTyp *k)
{
	const GegenstandTyp *v = NULL;
	unsigned i;
	if (k->Sprite != 0 || k->Name[0]) return;
	for (i = 1; i <= AnzahlSchluessel && !v; i++)
		if (SchluesselBund[i].Sprite != 0) v = &SchluesselBund[i];
	for (i = 1; i <= AnzahlGegen && !v; i++)
		if (Gegenstand[i].KennNummer == GSchluessel && Gegenstand[i].Sprite != 0)
			v = &Gegenstand[i];
	if (v) {
		k->Sprite = v->Sprite;
		k->SpriteBank = v->SpriteBank;
		memcpy(k->Name, v->Name, sizeof k->Name);
	}
	if (!k->Name[0]) snprintf(k->Name, sizeof k->Name, "Schlüssel");
}

int SchluesselAufnehmen(const GegenstandTyp *k, int entdoppeln)
{
	unsigned i;

	if (!k || k->KennNummer != GSchluessel) return FALSE;

	if (entdoppeln)
		for (i = 1; i <= AnzahlSchluessel; i++)
			if (SchluesselBund[i].SchluesselX == k->SchluesselX
			 && SchluesselBund[i].SchluesselY == k->SchluesselY
			 && SchluesselBund[i].SchluesselLevel == k->SchluesselLevel)
				return TRUE;   /* hat er schon */

	if (AnzahlSchluessel + 1 > CapSchluessel) {
		unsigned neu = CapSchluessel ? CapSchluessel * 2 : 16;
		GegenstandTyp *p = realloc(SchluesselBund,
		                           (size_t)(neu + 1) * sizeof *p);
		if (!p) return FALSE;
		memset(p + CapSchluessel + 1, 0,
		       (size_t)(neu - CapSchluessel) * sizeof *p);
		SchluesselBund = p;
		CapSchluessel = neu;
	}
	SchluesselBund[++AnzahlSchluessel] = *k;
	return TRUE;
}

int NimmGegenstand(unsigned px, unsigned py, int Einmal, GegenstandTyp *ref_r)
{
#define r (*ref_r)
	unsigned Nummer, i; int loeschen/*, erkannt*/;
	loeschen = TRUE;
	Nummer = FindGegenstand(px, py);
	if (Nummer == 0) {
		memset(&r, 0, sizeof r);
		return FALSE;
	}
	r = Gegenstand[Nummer];

	if (GChance & r.Flags) {
		r.Flags &= ~GChance; r.Flags |= GErkannt;
		if (((GMagisch|GVerflucht) & r.Flags) != 0)
			if (!SchutzWurf(Spieler.In)) {
				if (Rules.IdentifyRerollClasses & Spieler.Typ) {
					if (!SchutzWurf(Spieler.In))
						r.Flags &= ~GErkannt;
				} else
					r.Flags &= ~GErkannt;
			}
	}

	Gegenstand[Nummer] = r;

	if (r.KennNummer == GGold)
		Spieler.Gold += r.Gold;

	else if (r.KennNummer == GNahrung && r.Spezial == 0) {
		if (Spieler.Nahrung + r.Nahrung <= MaxNahrung)
			Spieler.Nahrung += r.Nahrung;
		else {
			if (Einmal && Spieler.Nahrung < MaxNahrung)
				Gegenstand[Nummer].Nahrung =
					Gegenstand[Nummer].Nahrung - (MaxNahrung - Spieler.Nahrung);
			Spieler.Nahrung = MaxNahrung; loeschen = FALSE;
		}
	} else if (r.KennNummer == GSchluessel) {
		/* An den Bund, nicht in den Rucksack -- siehe Global.h.
		   Ohne Entdoppeln: das Original entdoppelt beim Aufheben vom
		   Boden auch nicht (HASCSGLO.MOD:556-565), und das ist kein
		   Versehen -- dort liegen zwei verschiedene Schluessel. */
		if (!SchluesselAufnehmen(&r, FALSE))
			loeschen = FALSE;

	} else {
		/* Ueber RucksackFrei(), nicht ueber eine zweite Schleife:
		   dieselbe Frage zweimal zu beantworten ist, wie DSchluessel
		   und DTestRucksack auseinanderlaufen konnten. */
		i = RucksackFrei();
		if (i)
			Spieler.Rucksack[i] = r;
		else
			loeschen = FALSE;
	}

	if (loeschen && Einmal)
		DeleteGegenstand(px, py);

	return loeschen;
#undef r
}


/* Ob ein Feld ein Ding nimmt -- die Bedingung von LegeGegenstand, ohne
   es hinzulegen, damit das Ablegen die Felder zeigen kann, die es
   nehmen (WahlFeldFrei). */
static int NimmtGegenstand(unsigned px, unsigned py)
{
	return FeldBegehbar & Felder[Level[px][py].Feld].Spezial
	    && !(LevelGegenstand & Level[px][py].Spezial)
	    && !(LevelMonster & Level[px][py].Spezial)
	    && AnzahlGegen < MaxGegen;
}

static int WahlArtJetzt = WahlKeine, WahlTeilJetzt = -1;

void WahlSetzen(int art, int teil)
{
	WahlArtJetzt = art;
	WahlTeilJetzt = art == WahlKeine ? -1 : teil;
	BildGeaendert();
}
int WahlArt(void) { return WahlArtJetzt; }
int WahlTeil(void) { return WahlTeilJetzt; }

ZielBildTyp ZielBild;
int ZielAktiv(void) { return ZielBild.aktiv; }

int WahlFeldFrei(int vx, int vy)
{
	unsigned x, y;
	if (WahlArtJetzt != WahlAblegen
	 || vx < (int)MaxSichtweite - 1 || vx > (int)MaxSichtweite + 1
	 || vy < (int)MaxSichtweite - 1 || vy > (int)MaxSichtweite + 1)
		return 0;
	SichtLevelUmrechnung((unsigned)vx, (unsigned)vy, &x, &y);
	return ValidCoord(x, y) && NimmtGegenstand(x, y);
}

int LegeGegenstand(unsigned px, unsigned py, GegenstandTyp r)
{
	/* What a tile will take. A tile carries one LevelGegenstand bit and
	   FindGegenstand stops at the first match, so a second item put on
	   an occupied tile is lost -- the original refuses that
	   (HASCSGLO.MOD:724) and the port had dropped the check. The monster
	   is HASCS IV's own: the original allows it, and an item under a
	   monster that never moves cannot be picked up again. */
	if (NimmtGegenstand(px, py)) {
		NewGegenstand(px, py, &r);
		return TRUE;
	} else
		return FALSE;
}


/* Koordinatenumrechnungen ************************************************/

void NormalKoords(int xh, int yh, unsigned *ref_i, unsigned *ref_j)
/* Clippt/wrapt Koordinaten ins Level */

{
#define i (*ref_i)
#define j (*ref_j)
	if (LvlCyclic) {
		/* Proper modulo for negative numbers:
		 * ((x % m) + m) % m handles all negative dividends.
		 * The old code failed when xh < -(LevelBreite+1) due to
		 * signed-to-unsigned promotion in C's % operator.
		 * Found by M2 oracle test. */
		int bw = (int)(LevelBreite + 1);
		int bh = (int)(LevelHoehe + 1);
		i = ((xh % bw) + bw) % bw;
		j = ((yh % bh) + bh) % bh;
	} else {
		/* Non-cyclic: clamp to level bounds */
		if (xh < 0) i = 0;
		else if (xh > (int)LevelBreite) i = LevelBreite;
		else i = xh;
		if (yh < 0) j = 0;
		else if (yh > (int)LevelHoehe) j = LevelHoehe;
		else j = yh;
	}
#undef i
#undef j
}

void SichtLevelUmrechnung(unsigned x, unsigned y, unsigned *ref_i, unsigned *ref_j)
{
#define i (*ref_i)
#define j (*ref_j)
	int xh = (int)Spieler.x + (int)x - (int)MaxSichtweite;
	int yh = (int)Spieler.y + (int)y - (int)MaxSichtweite;
	if (LvlCyclic) {
		int bw = (int)(LevelBreite + 1);
		int bh = (int)(LevelHoehe + 1);
		i = ((xh % bw) + bw) % bw;
		j = ((yh % bh) + bh) % bh;
	} else {
		if (xh < 0) i = 0;
		else if (xh > (int)LevelBreite) i = LevelBreite;
		else i = xh;
		if (yh < 0) j = 0;
		else if (yh > (int)LevelHoehe) j = LevelHoehe;
		else j = yh;
	}
#undef i
#undef j
}

/* Wo das Feld (x, y) im Sichtbereich steht. Kirchner rechnete modulo der
   Levelbreite, und solange die Sicht schmaler als jedes Level war, gab es
   nur eine Stelle. Seit das Fenster breiter sein kann als ein Level
   (2026-10-12), steht ein Feld eines zyklischen Levels mehrmals im
   Sichtbereich, und die Rechnung traf die Wiederholung -- der Blitz und
   die Schadenszahl stuenden neben dem Monster. Gemeint ist das Original,
   die naechste Stelle (SichtWiederholung zieht dieselbe Grenze).

   Ist das Level wenigstens so breit wie der Sichtbereich, ist das genau
   Kirchners Modulo -- es gibt dann nur eine Stelle --, auch in einem nicht
   zyklischen Level, wie das Original es tut. Das ist kein Detail: die
   Monster entscheiden hierueber, wohin sie gehen und ob sie den Spieler
   sehen, und test_oracle_vs_c_levelsicht haelt es gegen das Original. */
int LevelSichtUmrechnung(unsigned x, unsigned y, unsigned *ref_i, unsigned *ref_j)
{
#define i (*ref_i)
#define j (*ref_j)
	int dx = (int)x - (int)Spieler.x, dy = (int)y - (int)Spieler.y;
	int w = (int)LevelBreite + 1, h = (int)LevelHoehe + 1;
	dx = ((dx % w) + w) % w;
	if (dx > w / 2) dx -= w;
	dy = ((dy % h) + h) % h;
	if (dy > h / 2) dy -= h;
	if (dx >= -(int)MaxSichtweite && dx <= (int)MaxSichtweite
	 && dy >= -(int)MaxSichtweite && dy <= (int)MaxSichtweite) {
		i = (unsigned)((int)MaxSichtweite + dx);
		j = (unsigned)((int)MaxSichtweite + dy);
		return TRUE;
	} else return FALSE;
#undef i
#undef j
}

void InitGlobal(void)
{
	ScreenReserved = Editor;
}


/*
 * EP for a kill. One expression for both originals:
 *   V1     Monster.Schaden * dealt / 2
 *   V2/V3  (Trefferwurf + Schaden*2 + Bonus*3) / 10 * dealt
 * They differ in the weights and in where the integer division falls, which
 * is what DivideLast records -- rounding the other way changes the number.
 */
unsigned RulesExperience(unsigned tohit, unsigned schaden,
                         unsigned bonus, unsigned dealt)
{
	unsigned w = Rules.XP.ToHitWeight  * tohit
	           + Rules.XP.DamageWeight * schaden
	           + Rules.XP.BonusWeight  * bonus;
	unsigned div = Rules.XP.Divisor ? Rules.XP.Divisor : 1;

	if (!Rules.XP.DivideLast)
		w /= div;
	w *= dealt;
	if (Rules.XP.DivideLast)
		w /= div;
	return w;
}

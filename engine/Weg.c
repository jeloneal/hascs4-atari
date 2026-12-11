/* Klicken und hinlaufen -- siehe Weg.h. */
#include "compat.h"
#include <string.h>
#include "Global.h"
#include "Output.h"
#include "Graphics.h"
#include "Weg.h"
#include "System.h"

/* Gesucht wird in einem Fenster um den Spieler: das Ziel liegt im
   Sichtbereich, und ein Umweg darf ein gutes Stueck darueber
   hinausgehen. */
#define WegRand     16
#define WegMaxSeite (2 * (20 + WegRand) + 1)
#define WegMaxLaenge (WegMaxSeite * WegMaxSeite)

/* Fensterkoordinate (relativ zum Spieler) -> Levelfeld. */
static int Feld(int dx, int dy, unsigned *xl, unsigned *yl)
{
	int x = (int)Spieler.x + dx, y = (int)Spieler.y + dy;
	if (LvlCyclic) { NormalKoords(x, y, xl, yl); return TRUE; }
	if (x < 0 || y < 0 || x > (int)LevelBreite || y > (int)LevelHoehe)
		return FALSE;
	*xl = (unsigned)x; *yl = (unsigned)y;
	return TRUE;
}

/* Abstand von (ax,ay) nach (bx,by) je Achse, ueber den Rand eines
   zyklischen Levels auf dem kuerzeren Weg. */
static void Abstand(unsigned ax, unsigned ay, unsigned bx, unsigned by,
                    int *dx, int *dy)
{
	*dx = (int)bx - (int)ax;
	*dy = (int)by - (int)ay;
	if (LvlCyclic) {
		int bw = (int)LevelBreite + 1, bh = (int)LevelHoehe + 1;
		if (*dx >  bw / 2) *dx -= bw;
		if (*dx < -bw / 2) *dx += bw;
		if (*dy >  bh / 2) *dy -= bh;
		if (*dy < -bh / 2) *dy += bh;
	}
}

/* Was der Spieler nicht sieht -- ein unsichtbares Monster, eines im
   Dunkeln oder hinter der Wand --, darf der Gang nicht wissen: ein Umweg
   oder ein Halt verriete es. Darum MonsterGesehen (Global.c). */

/* Ob ein Feld diesem Helden jetzt schadet, wenn er es zu Fuss betritt:
   dieselben Bedingungen wie beim Betreten (DoGame, Game.c) -- Lava ohne
   Feuerschutz, Wasser ohne Schwimmen, ein Hungerfeld, solange der Hunger
   an ist. Wer reitet, den traegt sein Tier (Lew Palm, 2026-10-26: der
   Gang soll darum herumgehen). */
static int Schadet(BITSET ft)
{
	if (SReitet & Spieler.Status) return FALSE;
	if (FeldLava & ft && !(SFeuer & Spieler.Status)) return TRUE;
	if (FeldWasser & ft && !(SSchwimmt & Spieler.Status)) return TRUE;
	if (Hunger && FeldHunger & ft) return TRUE;
	return FALSE;
}

/* Kann der Spieler das Feld betreten -- als Plan: kein Wurf, keine
   Folgen. Was SpielerFrei (Spieler.c) wuerfelt (der Sumpf) oder
   MonsterFrei anstoesst (eine Tuer), wird hier nur gefragt. Was schadet,
   betritt der Gang nur als Ziel -- oder, mit `gefahr`, um zu wissen, ob
   es nur so einen Weg gaebe. */
static int Betretbar(unsigned x, unsigned y, int ziel, int sumpf, int gefahr)
{
	BITSET ft, sp;
	if (!ValidCoord(x, y)) return FALSE;
	sp = Level[x][y].Spezial;
	ft = Felder[Level[x][y].Feld].Spezial;
	if (!(LevelKarte & sp)) return FALSE;          /* nie gesehen */
	if (MonsterGesehen(x, y)) return FALSE;        /* hiesse angreifen */
	if (LevelGegenstand & sp && !ziel) return FALSE; /* hiesse aufheben */
	if (LevelParameter & sp) {
		unsigned i = FindParameter(x, y);
		if (Parameter[i].Art == FTuerZu) return TRUE;   /* wird geoeffnet */
		if (Parameter[i].Art == FTuerVerschlossen) return FALSE;
	}
	if (SReitet & Spieler.Status) {
		BITSET art = Spieler.ReitTier.Spezial;
		if (MonsterWasser & art) return (FeldWasser & ft) != 0;
		if (MonsterFlieg & art) return ((FeldWasser | FeldBegehbar) & ft) != 0;
		return FeldBegehbar & ft && !(FeldLava & ft) && !(FeldWasser & ft)
		    && (sumpf || !(FeldSumpf & ft));
	}
	if (FeldSumpf & ft && !sumpf) return FALSE;
	/* Eine Falle, die er kennt, meidet er wie ein Feld, das schadet;
	   eine unbekannte nicht -- das verriete sie. */
	if (!ziel && !gefahr && (Schadet(ft) || FalleBekanntAm(x, y)))
		return FALSE;
	if (FeldBegehbar & ft) return TRUE;
	if (FeldWasser & ft) return (SSchwimmt & Spieler.Status) != 0;
	return FALSE;
}

/* Breitensuche vom Spieler aus, acht Nachbarn, jeder Schritt gleich teuer
   -- so zaehlt auch das Original einen Zug. Gerade Schritte zuerst, damit
   ein Weg keinen Zickzack macht, wo es einen geraden gibt. */
static unsigned Suche(unsigned zx, unsigned zy, unsigned *wx, unsigned *wy,
                      unsigned max, int sumpf, int gefahr)
{
	static short vorher[WegMaxSeite][WegMaxSeite];
	static short qx[WegMaxLaenge], qy[WegMaxLaenge];
	static const int rx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	static const int ry[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	int r = (int)MaxSichtweite + WegRand, seite = 2 * r + 1;
	int ziel_dx, ziel_dy, x, y;
	unsigned kopf = 0, ende = 0, n, i;

	if (seite > WegMaxSeite) { r = (WegMaxSeite - 1) / 2; seite = WegMaxSeite; }
	Abstand(Spieler.x, Spieler.y, zx, zy, &ziel_dx, &ziel_dy);
	if (ziel_dx < -r || ziel_dx > r || ziel_dy < -r || ziel_dy > r) return 0;
	if ((ziel_dx == 0 && ziel_dy == 0) || !Betretbar(zx, zy, TRUE, sumpf, gefahr))
		return 0;

	for (x = 0; x < seite; x++)
		for (y = 0; y < seite; y++) vorher[x][y] = -1;
	vorher[r][r] = (short)(r * seite + r);
	qx[ende] = (short)r; qy[ende] = (short)r; ende++;
	while (kopf < ende) {
		int cx = qx[kopf], cy = qy[kopf], k;
		kopf++;
		if (cx - r == ziel_dx && cy - r == ziel_dy) break;
		for (k = 0; k < 8; k++) {
			int nx = cx + rx[k], ny = cy + ry[k];
			unsigned xl, yl;
			if (nx < 0 || ny < 0 || nx >= seite || ny >= seite) continue;
			if (vorher[nx][ny] >= 0) continue;
			if (!Feld(nx - r, ny - r, &xl, &yl)) continue;
			if (!Betretbar(xl, yl, nx - r == ziel_dx && ny - r == ziel_dy, sumpf,
			               gefahr))
				continue;
			vorher[nx][ny] = (short)(cy * seite + cx);
			qx[ende] = (short)nx; qy[ende] = (short)ny; ende++;
		}
	}
	x = r + ziel_dx; y = r + ziel_dy;
	if (vorher[x][y] < 0) return 0;

	/* Rueckwaerts zaehlen, dann vorwaerts eintragen. */
	n = 0;
	{
		int px = x, py = y;
		while (px != r || py != r) {
			int v = vorher[px][py];
			px = v % seite; py = v / seite;
			n++;
		}
	}
	if (n > max) return 0;
	i = n;
	while (x != r || y != r) {
		int v = vorher[x][y];
		i--;
		Feld(x - r, y - r, &wx[i], &wy[i]);
		x = v % seite; y = v / seite;
	}
	return n;
}

/* Sumpf haelt auf: ein Schritt hinein scheitert mal, und der Gang endet
   an der Meldung. Also erst ohne, und nur wenn es so keinen gibt, mit. */
unsigned WegSuchen(unsigned zx, unsigned zy, unsigned *wx, unsigned *wy,
                   unsigned max)
{
	unsigned n = Suche(zx, zy, wx, wy, max, FALSE, FALSE);
	return n ? n : Suche(zx, zy, wx, wy, max, TRUE, FALSE);
}

/* --- Der Gang ---------------------------------------------------------- */

#define WegMaxSchritte 512

static struct {
	int an;
	unsigned n, i;
	unsigned x[WegMaxSchritte], y[WegMaxSchritte];
	unsigned level;
	unsigned tp;
	unsigned long meldungen, fenster;
	unsigned monster, daneben;
	unsigned vorX, vorY;  /* wo er vor dem letzten Schritt stand */
	int nochmal;          /* der letzte Schritt oeffnete eine Tuer */
} W;

/* Warum der letzte Gang endete -- Puppet meldet es (weg_grund). */
const char *WegGrund = "";

static int Ende(const char *grund)
{
	W.an = FALSE;
	WegGrund = grund;
	return FALSE;
}

/* Ob auf (x, y) ein aggressives Monster steht, das der Spieler sieht. Nur
   ein solches haelt einen Gang an: ein friedliches, scheues oder
   regungsloses, das in den Blick kommt, laesst ihn weitergehen (Lew Palm,
   2026-10-19). */
static int AggressivGesehen(unsigned x, unsigned y)
{
	unsigned i;
	if (!MonsterGesehen(x, y)) return FALSE;
	i = FindMonster(x, y);
	return i > 0 && MonsterAggressiv(Monster[i].Status);
}

/* Wie viele aggressive Monster der Spieler gerade sieht -- die Figur auf
   seinem eigenen Feld (sein Reittier) nicht. */
static unsigned SichtbareMonster(void)
{
	int dx, dy;
	unsigned n = 0;
	for (dx = -(int)MaxSichtweite; dx <= (int)MaxSichtweite; dx++)
		for (dy = -(int)MaxSichtweite; dy <= (int)MaxSichtweite; dy++) {
			unsigned xl, yl;
			if (!dx && !dy) continue;
			if (Feld(dx, dy, &xl, &yl) && AggressivGesehen(xl, yl)) n++;
		}
	return n;
}

static unsigned MonsterDaneben(void)
{
	int dx, dy;
	unsigned n = 0;
	for (dx = -1; dx <= 1; dx++)
		for (dy = -1; dy <= 1; dy++) {
			unsigned xl, yl;
			if (!dx && !dy) continue;
			if (Feld(dx, dy, &xl, &yl) && AggressivGesehen(xl, yl)) n++;
		}
	return n;
}

int WegLaeuft(void) { return W.an; }

void WegAbbrechen(void) { if (W.an) WegGrund = "Eingabe"; W.an = FALSE; }

int WegEingabe(unsigned *mx, unsigned *my, BITSET *mt, char *ch)
{
	WaitInputMitKlick(mx, my, mt, ch, WegTaktMs);
	if (*mt == 0 && *ch == '\0')
		return WegWeiter(mx, my) ? 1 : 0;
	WegAbbrechen();
	if (*mt != 0) {
		WegGrund = "Klick";
		*mt = 0;
		return 2;
	}
	return -1;
}

int WegStarten(unsigned vx, unsigned vy)
{
	unsigned zx, zy;
	int dx = (int)vx - (int)MaxSichtweite, dy = (int)vy - (int)MaxSichtweite;
	W.an = FALSE;
	if (vx > MaxSichtmal2 || vy > MaxSichtmal2) return FALSE;
	if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) return FALSE;
	if (!Feld(dx, dy, &zx, &zy)) return FALSE;
	W.n = WegSuchen(zx, zy, W.x, W.y, WegMaxSchritte);
	if (W.n == 0) {
		/* Ginge es nur durch das, was schadet, geht er nicht los -- auch
		   nicht den einen Schritt des Originals, der ihn hineinstellen
		   koennte --, und er sagt warum. Literal (Pitfall 28). */
		if (Suche(zx, zy, W.x, W.y, WegMaxSchritte, TRUE, TRUE) == 0)
			return FALSE;
		BeginOutput();
		Print(TexteEnglisch ? "No safe way there."
		                    : "Dorthin führt kein Weg ohne Gefahr.");
		EndOutput();
		WegGrund = "Gefahr";
		return -1;
	}
	W.i = 0;
	W.level = Spieler.LevelNumber;
	W.tp = Spieler.TP;
	W.meldungen = MeldungenGeschrieben;
	W.fenster = FensterGeoeffnet;
	W.monster = SichtbareMonster();
	W.daneben = MonsterDaneben();
	W.nochmal = FALSE;
	W.an = TRUE;
	WegGrund = "";
	return TRUE;
}

int WegWeiter(unsigned *vx, unsigned *vy)
{
	unsigned ex, ey, nx, ny;
	int dx, dy, tuer = FALSE;
	if (!W.an) return FALSE;
	if (Spieler.LevelNumber != W.level) return Ende("Level");
	/* Ein Fenster -- Dialog, Inschrift, Bild -- will gelesen werden. */
	if (FensterGeoeffnet != W.fenster) return Ende("Fenster");
	/* Wo er jetzt stehen sollte. Steht er noch, wo er vor dem Schritt
	   stand, und ist dort jetzt eine offene Tuer, hat der Schritt sie
	   geoeffnet: denselben noch einmal, einmal -- und die Meldung
	   "geoeffnet" ist dann seine eigene. */
	if (W.i > 0) {
		ex = W.x[W.i - 1]; ey = W.y[W.i - 1];
		if (Spieler.x != ex || Spieler.y != ey) {
			if (!W.nochmal && Spieler.x == W.vorX && Spieler.y == W.vorY
			 && LevelParameter & Level[ex][ey].Spezial
			 && Parameter[FindParameter(ex, ey)].Art == FTuerOffen) {
				tuer = TRUE;
				W.nochmal = TRUE;
				W.i--;
			} else
				return Ende(MeldungenGeschrieben != W.meldungen ? "Meldung" : "Ort");
		} else
			W.nochmal = FALSE;
	}
	/* Etwas ist geschehen: dann sieht der Spieler hin, bevor er weitergeht. */
	if (Spieler.TP < W.tp) return Ende("Schaden");
	if (MeldungenGeschrieben != W.meldungen && !tuer) return Ende("Meldung");
	if (SichtbareMonster() > W.monster) return Ende("Monster");
	if (MonsterDaneben() > W.daneben) return Ende("Monster daneben");
	W.tp = Spieler.TP;
	W.meldungen = MeldungenGeschrieben;
	if (W.i >= W.n) return Ende("angekommen");
	nx = W.x[W.i]; ny = W.y[W.i];
	if (!Betretbar(nx, ny, W.i + 1 == W.n, TRUE, FALSE)) return Ende("Feld");
	Abstand(Spieler.x, Spieler.y, nx, ny, &dx, &dy);
	if (dx < -1 || dx > 1 || dy < -1 || dy > 1) return Ende("Feld");
	*vx = (unsigned)((int)MaxSichtweite + dx);
	*vy = (unsigned)((int)MaxSichtweite + dy);
	W.vorX = Spieler.x; W.vorY = Spieler.y;
	W.i++;
	/* Der letzte Schritt beendet den Gang, sobald er getan ist. */
	return TRUE;
}

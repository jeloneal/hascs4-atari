/* Monster module */
#include "compat.h"
#include "Monster.h"

#include "System.h"
#include "Output.h"
#include "Graphics.h"
#include "Global.h"
#include "GameScanner.h"
#include "Dialog.h"


unsigned long MonsterUmwege, MonsterKlugeSchritte;

static int sign(int i)
{
	if (i < 0) return -1;
	else if (i > 0) return 1;
	else return 0;
}

/* Monster auf einem Feld löschen ****************************************/

static void ClearMonster(unsigned x, unsigned y)
{
	unsigned xs, ys, Sprite;
	if (!ValidCoord(x, y))
		return; /* OOB entity — skip safely */
	Level[x][y].Spezial &= ~LevelMonster;
	if (LevelSichtUmrechnung(x, y, &xs, &ys)) {
		if (LevelBekannt & SichtBereich[xs][ys].Spezial) {
			if (LevelGegenstand & SichtBereich[xs][ys].Spezial) {
				unsigned gi = FindGegenstand(x, y);
				SichtKachelNeu(xs, ys);
				OldScreen[xs][ys] =
					GegenSpriteNummer(&Gegenstand[gi]);
			} else {
				Sprite = SichtBereich[xs][ys].Feld;
				SichtKachelNeu(xs, ys);
				OldScreen[xs][ys] = Sprite;
			}
		}
		SichtBereich[xs][ys].Spezial &= ~LevelMonster;
	}
}

/* Monster neu setzen ****************************************************/

static void MonsterParameter(MonsterTyp *ref_m)
{
#define m (*ref_m)
	ParameterTyp p; unsigned s;
	p = Parameter[FindParameter(m.x, m.y)];
	switch (p.Art) {
	case FTeleport :
		if (p.ZielLevel == Spieler.LevelNumber) {
			ClearMonster(m.x, m.y);
			m.x = p.ZielX; m.y = p.ZielY;
		}
		break;
	case FFalle :
		s = W6(p.Schaden);
		if (p.Anzahl > 0) {
			p.Anzahl--;
			if (p.Anzahl == 0)
				p.Art = 0;
		}
		if (s > m.TP) {
			m.TP = 0;
			m.Status = 0;
		} else
			m.TP -= s;
		break;
	case FMonsterStatus :
		if ((m.Typ == p.alterTyp || p.alterTyp == 0)
		 && (m.Status == p.alterStatus || p.alterStatus == 0))
			m.Status = p.neuerStatus;
		break;
	}
#undef m
}

static int ImSpielblick(unsigned sx, unsigned sy);

static void ShowMonster(unsigned i)
{
	unsigned xs, ys;
	if (Monster[i].Status > 0 && Monster[i].Status < 1000) {
		if (!ValidCoord(Monster[i].x, Monster[i].y))
			return; /* OOB entity — skip safely */
		if (LevelParameter & Level[Monster[i].x][Monster[i].y].Spezial) {
			MonsterParameter(&Monster[i]);
			if (Monster[i].Status == 0) {
				ClearMonster(Monster[i].x, Monster[i].y);
				WaitTime(0);
				return;
			}
		}
		Level[Monster[i].x][Monster[i].y].Spezial |= LevelMonster;
		if (LevelSichtUmrechnung(Monster[i].x, Monster[i].y, &xs, &ys)) {
			SichtBereich[xs][ys].Spezial |= LevelMonster;
			if (LevelBekannt & SichtBereich[xs][ys].Spezial) {
				if (MonsterUnsichtbar & ~Monster[i].Spezial
				  && OldScreen[xs][ys] != 256 + Monster[i].Typ)
				{
					SichtKachelNeu(xs, ys);
					OldScreen[xs][ys] = 256 + Monster[i].Typ;
					WaitTime(0); /* anzeigen */
				}
				/* Angesprochen wird, wer in der Sicht des Spiels
				   steht, nicht des Fensters: ein breites Fenster
				   sieht weit, und die Tuerme in Ueber Nedimor, alle
				   20 Felder, sprachen fast immer -- ihr Dialog
				   laehmt, verwirrt, schlaefert ein (Lew Palm,
				   2026-10-13). Wie beim Fliehen (ImSpielblick). */
				if (Monster[i].Sprich > 1000 && Monster[i].Sprich < 2000
				  && SUnsichtbar & ~Spieler.Status
				  && ImSpielblick(xs, ys)) /* ansprechen */
				{
					Monster[i].Sprich -= 1000;
					DoMonsterDialog(Monster[i].Sprich, &Monster[i]);
				}
			}
		}
	} else if (Monster[i].Status == 0) {
		ClearMonster(Monster[i].x, Monster[i].y);
		WaitTime(0);
	}
}

/* Monster pariert? *****************************************************/ 

int MonsterParade(MonsterTyp *ref_m, GegenstandTyp *ref_w, unsigned Treffer)
{
#define m (*ref_m)
#define w (*ref_w)
	if (MonsterPariert & ~m.Spezial)
		return FALSE;
	if (GMagisch & w.Spezial && MonsterMagisch & ~m.Spezial)
		return FALSE;
	else
		return Zufall(20) + m.Trefferwurf >= Treffer;
#undef m
#undef w
}

/* Monster bekommt was ab ***********************************************/ 

int HitMonster(MonsterTyp *ref_m, unsigned Damage)
{
	return HitMonsterArt(ref_m, Damage, ZahlTreffer);
}

int HitMonsterArt(MonsterTyp *ref_m, unsigned Damage, ZahlArt art)
{
#define m (*ref_m)
	unsigned xs, ys, j, /*Reaktion, */OldTyp; int Dead;
	Dead = FALSE;
	/* Vor dem Blitz, solange das Monster noch steht: danach koennte es
	   tot und die Kachel leer sein. */
	Schadenszahl(m.x, m.y, Damage, Damage == 0 ? ZahlAbgewehrt : art);
	if (LevelSichtUmrechnung(m.x, m.y, &xs, &ys)) {
		/* Der Stoss geht vom Schlaeger weg, und er wird *vor* dem
		   Blitz gesetzt: BlinkeFeld wartet blockierend, und was
		   danach kaeme, faende die Rueckmeldung schon vorbei.
		   Beides zusammen ist die Trefferrueckmeldung -- der Blitz
		   sagt wo, der Stoss sagt was. Nur fuer ein sichtbares
		   Monster, aus demselben Grund wie der Blitz. */
		unsigned nr = FindMonster(m.x, m.y);
		if (nr != 0)
			MonsterStoss(nr,
				(m.x > Spieler.x) - (m.x < Spieler.x),
				(m.y > Spieler.y) - (m.y < Spieler.y),
				MonsterStossMs);
		BlinkeFeld(xs, ys, 300);
	}
	OldTyp = m.Typ;
	if (m.TP >= Damage) {
		m.TP -= Damage;
		m.Status = 1;
		if (m.TP < 2 && Zufall(2) == 1) m.Status = 4;
		if (m.Sprich > 2000 && m.Sprich < 3000)
			DoMonsterDialog(m.Sprich - 2000, &m);
	} else { /* schon tot... */
		if (m.Sprich > 3000 && m.Sprich < 4000)
			DoMonsterDialog(m.Sprich - 3000, &m);
		DeleteMonster(m.x, m.y);
		Dead = TRUE;
	}

	if (LvlMonAllAlert) {
		for (j = 1; j <= AnzahlMonster; j++)
			if (Monster[j].Status > 1 && Monster[j].Status < 1000)
				Monster[j].Status = 7;
	} else if (LvlMonTypeAlert)
		for (j = 1; j <= AnzahlMonster; j++)
			if (Monster[j].Typ == OldTyp
			 && Monster[j].Status > 1
			 && Monster[j].Status < 1000)
				Monster[j].Status = 7;

	return Dead;
#undef m
}

/* Schutzwurf eines Monsters *********************************************/

int MonsterSchutzwurf(MonsterTyp *ref_m)
{
#define m (*ref_m)
	unsigned w;
	w = m.Schaden + m.Bonus * 2;
	if (MonsterMagisch & m.Spezial) w = w * 2; /* magisch */
	if (w > 90) w = 90; /* maximal 95% */
	return Zufall(100) <= w;
#undef m
}

/* Feld auf begehbar überprüfen ******************************************/

/* Sperrt der Randstreifen eines nicht zyklischen Levels (xl, yl) fuer
   dieses Monster? */
static int RandSperrt(const MonsterTyp *m, unsigned xl, unsigned yl)
{
	unsigned rand = Rules.OriginalSightMax;
	if (LvlCyclic) return FALSE;
	if (xl < rand || yl < rand
	  || (LevelBreite - xl) < rand || (LevelHoehe - yl) < rand)
		return m->x != Spieler.x || m->y != Spieler.y;
	return FALSE;
}

/* Kann dieses Monster das Gelaende von (xl, yl) betreten? Der Teil von
   MonsterFrei, der nur nach dem Feld fragt. Mit `wuerfeln` entscheidet
   ein Sumpf mit dem Zufall des Spiels, wie im Original; ohne gilt er als
   betretbar und es wird nicht gewuerfelt -- die Zufallsfolge gehoert den
   Kaempfen. */
static int GelaendeFrei(const MonsterTyp *m, unsigned xl, unsigned yl,
                        int wuerfeln)
{
	BITSET FeldTyp = Felder[Level[xl][yl].Feld].Spezial;
	int frei;
	if (FeldAntiMonster & FeldTyp)
		return FALSE;
	if (MonsterWasser & m->Spezial) {
		frei = FeldWasser & FeldTyp;
		if (FeldSumpf & FeldTyp && wuerfeln)
			frei = frei && Zufall(10) < 6;
	} else if (MonsterFeuer & m->Spezial) {
		frei = FeldLava & FeldTyp;
		if (FeldSumpf & FeldTyp && wuerfeln)
			frei = frei && Zufall(10) < 6;
	} else if (MonsterFlieg & m->Spezial)
		frei = FeldWasser & FeldTyp || FeldBegehbar & FeldTyp;
	else if (MonsterGeist & m->Spezial)
		frei = TRUE;
	else
		frei = FeldBegehbar & FeldTyp && FeldLava & ~FeldTyp
			&& FeldWasser & ~FeldTyp;
	return frei != 0;
}

int MonsterFrei(MonsterTyp *ref_m, unsigned xl, unsigned yl)
{
#define m (*ref_m)
	int frei;
	unsigned i;
	if (!ValidCoord(xl, yl))
		return FALSE; /* OOB — not walkable */
	if (xl == Spieler.x && yl == Spieler.y)
		return (m.Status == 1 || m.Status == 7)
			&& SVersteinert & ~Spieler.Status;
	else if (LevelMonster & Level[xl][yl].Spezial)
		return FALSE;
	else if (!LvlCyclic) { /* nicht zyklisch */
		/* Der Streifen am Rand, den ein frei laufendes Monster nicht
		   betritt. Das Original misst ihn in MaxSichtweite
		   (HASCS_II.204/HASCSMON.MOD:156-161) -- und das war dort eine
		   Konstante: 8 in HASCS I und II (HASCSGLO.DEF:62), 11 in
		   HASCS III (HASCSGLO.D:64). In HASCS IV ist MaxSichtweite
		   eine Variable des *Zeichnens* und steht fuer jedes Spiel auf
		   dem groessten Wert, den der Schirm hergibt; hier steht aber
		   eine Regel. Der Port hatte die 11 als Zahl im Code -- also
		   genau die Verwechslung, die AtLevelEdge schon einmal
		   gekostet hat (Game.c:411). Die spieleigene Zahl ist
		   Rules.OriginalSightMax.

		   Ausgenommen bleibt, wie im Original, die Figur, auf welcher
		   der Spieler sitzt: ein Reittier darf ueberall hin, wo sein
		   Reiter hin darf. Damit das greift, muss das Tier auch
		   mitgefuehrt werden -- siehe SpielerBewegung. */
		if (RandSperrt(&m, xl, yl))
			return FALSE;
	}

	frei = GelaendeFrei(&m, xl, yl, TRUE);
	if (!frei) /* vielleicht eine Tür ? */
		if (MonsterTuer & m.Spezial
			&& LevelParameter & Level[xl][yl].Spezial)
		{
			i = FindParameter(xl, yl);
			if (Parameter[i].Art == FTuerZu) {
				Level[xl][yl].Feld = Parameter[i].SpriteOffen;
				Parameter[i].Art = FTuerOffen;
			}
		}
	return frei;
#undef m
}

/* Sieht das Monster den Spieler ? **************************************/

/* Liegt Sichtkachel (sx, sy) innerhalb der Sichtweite, die das Spiel
   selbst kennt? Der Sichtbereich ist so gross wie das Fenster (PLAN-UI
   L6) und bei einem breiten Fenster weit groesser als die 8 oder 11 Felder
   des Originals; was ein Monster tut, darf daran nicht haengen. */
static int ImSpielblick(unsigned sx, unsigned sy)
{
	const unsigned c = MaxSichtweite, w = Rules.OriginalSightMax;
	return !w || ((sx > c ? sx - c : c - sx) <= w
	           && (sy > c ? sy - c : c - sy) <= w);
}

/* Wie weit der Held zu sehen ist, und ob ueberhaupt (Lew Palm,
   2026-10-22): gesehen wird, wer beleuchtet ist. Mit eigenem Licht -- eine
   brennende Fackel in der Hand, magisches Licht -- oder unter einer
   gesetzten Lampe 11 Felder weit: ein Licht sieht man von weiter, als es
   reicht. Nur im Licht des Levels so weit, wie es reicht, hoechstens 11;
   ein Level, das das Maximum seines Spiels nennt, ist taghell (so liest es
   SightFromGame auch). Unbeleuchtet 0. */
#define MonsterSichtWeite 11

static unsigned HeldSichtbarWeite(void)
{
	const unsigned c = MaxSichtweite;
	if (SLicht & Spieler.Status
	 || (Spieler.rechteHand.KennNummer == GLicht && Spieler.rechteHand.LichtWeite > 0)
	 || (Spieler.linkeHand.KennNummer == GLicht && Spieler.linkeHand.LichtWeite > 0))
		return MonsterSichtWeite;
	if (SichtWarm && c < SichtLichtSpan
	 && SichtWarm[(size_t)c * SichtLichtSpan + c] > 0)
		return MonsterSichtWeite;
	if (LvlBaseSight == 0) return 0;
	if (Rules.OriginalSightMax && LvlBaseSight >= Rules.OriginalSightMax)
		return MonsterSichtWeite;
	return LvlBaseSight < MonsterSichtWeite ? LvlBaseSight : MonsterSichtWeite;
}

/* Eine Regel fuer alle drei Generationen statt Kirchners drei (HASCS I:
   das Feld, das der Spieler sieht; HASCS II: die Sichtlinie, auch aus dem
   Dunkeln; HASCS III: eins von beiden nach dem Licht des Levels). Ein
   Monster sieht den Spieler, wenn eine Sichtlinie besteht -- LevelSpieler,
   "von diesen Feldern wird der Spieler gesehen" (HASCSGLO.DEF:184), von
   MakeLine gesetzt -- und der Spieler in dieser Entfernung zu sehen ist.
   Direkt daneben bemerkt es ihn immer. */
int MonsterSiehtSpieler(unsigned sx, unsigned sy)
{
	const unsigned c = MaxSichtweite;
	unsigned dx = sx > c ? sx - c : c - sx, dy = sy > c ? sy - c : c - sy;
	unsigned d = dx > dy ? dx : dy;
	if (d <= 1) return TRUE;
	if (!(LevelSpieler & SichtBereich[sx][sy].Spezial)) return FALSE;
	return d <= HeldSichtbarWeite();
}

/* Kluge Wegfindung ******************************************************/

/* Eine Entfernungskarte um ein Ziel, je Bewegungsart eines Monsters:
   wie viele Schritte von jedem Feld bis dorthin, fuer ein Monster, das
   geht, schwimmt, fliegt oder durch Waende geht. Das Ziel ist der
   Spieler oder der Punkt, an dem ein Verfolger ihn zuletzt sah. Sie
   gilt fuer einen Monsterzug -- der Spieler steht still, solange die
   Monster ziehen -- und wird in MonsterBewegung verworfen. Andere
   Monster stehen nicht darin: sie ziehen selbst, und ein Gang, den
   eines versperrt, ist im naechsten Zug frei. */
#define WegRadius 24
#define WegSeite  (2 * WegRadius + 1)
#define WegWeit   0xFFFFu
#define WegArten  8

static const BITSET WegArtBits = MonsterWasser | MonsterFeuer | MonsterFlieg
                               | MonsterGeist | MonsterTuer;
typedef struct {
	int belegt;
	BITSET art;
	unsigned zx, zy;                 /* das Ziel, die Mitte der Karte */
	unsigned short d[WegSeite][WegSeite];
} WegKarteTyp;
static WegKarteTyp WegKarten[WegArten];

/* Kann ein Monster dieser Art das Feld betreten -- als Plan, ohne die
   Folgen von MonsterFrei: keine Tuer wird geoeffnet, kein Sumpf
   gewuerfelt. Eine geschlossene Tuer ist fuer ein Monster, das Tueren
   oeffnet, ein Weg; es oeffnet sie, wenn es davorsteht. */
static int WegBetretbar(BITSET art, unsigned xl, unsigned yl)
{
	BITSET ft;
	if (!ValidCoord(xl, yl)) return FALSE;
	if (!LvlCyclic) {
		unsigned rand = Rules.OriginalSightMax;
		if (xl < rand || yl < rand
		 || (LevelBreite - xl) < rand || (LevelHoehe - yl) < rand)
			return FALSE;
	}
	ft = Felder[Level[xl][yl].Feld].Spezial;
	if (FeldAntiMonster & ft) return FALSE;
	if (MonsterWasser & art) {
		if (FeldWasser & ft) return TRUE;
	} else if (MonsterFeuer & art) {
		if (FeldLava & ft) return TRUE;
	} else if (MonsterFlieg & art) {
		if ((FeldWasser | FeldBegehbar) & ft) return TRUE;
	} else if (MonsterGeist & art)
		return TRUE;
	else if (FeldBegehbar & ft && !(FeldLava & ft) && !(FeldWasser & ft))
		return TRUE;
	if (MonsterTuer & art && LevelParameter & Level[xl][yl].Spezial) {
		unsigned i = FindParameter(xl, yl);
		return Parameter[i].Art == FTuerZu;
	}
	return FALSE;
}

/* Fensterkoordinate -> Levelkoordinate; FALSE, wo kein Level ist. */
static int WegFeld(const WegKarteTyp *k, int wx, int wy,
                   unsigned *xl, unsigned *yl)
{
	int x = (int)k->zx + wx - WegRadius;
	int y = (int)k->zy + wy - WegRadius;
	if (LvlCyclic) { NormalKoords(x, y, xl, yl); return TRUE; }
	if (x < 0 || y < 0 || x > (int)LevelBreite || y > (int)LevelHoehe)
		return FALSE;
	*xl = (unsigned)x; *yl = (unsigned)y;
	return TRUE;
}

/* Levelkoordinate -> Fensterkoordinate, ueber den Rand eines zyklischen
   Levels hinweg auf dem kuerzeren Weg. */
static int WegFenster(unsigned zx, unsigned zy, unsigned xl, unsigned yl,
                      int *wx, int *wy)
{
	int dx = (int)xl - (int)zx, dy = (int)yl - (int)zy;
	if (LvlCyclic) {
		int bw = (int)LevelBreite + 1, bh = (int)LevelHoehe + 1;
		if (dx >  bw / 2) dx -= bw;
		if (dx < -bw / 2) dx += bw;
		if (dy >  bh / 2) dy -= bh;
		if (dy < -bh / 2) dy += bh;
	}
	if (dx < -WegRadius || dx > WegRadius
	 || dy < -WegRadius || dy > WegRadius) return FALSE;
	*wx = dx + WegRadius; *wy = dy + WegRadius;
	return TRUE;
}

static void WegKartenVerwerfen(void)
{
	unsigned k;
	for (k = 0; k < WegArten; k++) WegKarten[k].belegt = FALSE;
}

/* Breitensuche vom Ziel (zx, zy) aus, acht Nachbarn, jeder Schritt
   gleich teuer -- so zaehlt auch das Original einen Zug. */
static const WegKarteTyp *WegKarte(BITSET art, unsigned zx, unsigned zy)
{
	static short qx[WegSeite * WegSeite], qy[WegSeite * WegSeite];
	WegKarteTyp *k = NULL;
	unsigned i, kopf = 0, ende = 0;
	art &= WegArtBits;
	for (i = 0; i < WegArten; i++)
		if (WegKarten[i].belegt && WegKarten[i].art == art
		 && WegKarten[i].zx == zx && WegKarten[i].zy == zy)
			return &WegKarten[i];
	for (i = 0; i < WegArten; i++)
		if (!WegKarten[i].belegt) { k = &WegKarten[i]; break; }
	if (!k) { WegKartenVerwerfen(); k = &WegKarten[0]; }
	k->belegt = TRUE;
	k->art = art;
	k->zx = zx; k->zy = zy;
	memset(k->d, 0xFF, sizeof k->d);
	k->d[WegRadius][WegRadius] = 0;
	qx[ende] = WegRadius; qy[ende] = WegRadius; ende++;
	while (kopf < ende) {
		int x = qx[kopf], y = qy[kopf], dx, dy;
		unsigned short d = k->d[x][y];
		kopf++;
		for (dx = -1; dx <= 1; dx++)
			for (dy = -1; dy <= 1; dy++) {
				int nx = x + dx, ny = y + dy;
				unsigned xl, yl;
				if (!dx && !dy) continue;
				if (nx < 0 || ny < 0 || nx >= WegSeite || ny >= WegSeite)
					continue;
				if (k->d[nx][ny] != WegWeit) continue;
				if (!WegFeld(k, nx, ny, &xl, &yl)) continue;
				if (!WegBetretbar(art, xl, yl)) continue;
				k->d[nx][ny] = (unsigned short)(d + 1);
				qx[ende] = (short)nx; qy[ende] = (short)ny; ende++;
			}
	}
	return k;
}

/* Eine Zahl 0..99 aus Monster, Ort und Zug -- dieselbe Lage gibt dieselbe
   Zahl, und kein Wurf des Spiels wird verbraucht. */
static unsigned WegLaune(unsigned i, unsigned x, unsigned y)
{
	unsigned long h = 2166136261u;
	unsigned long w[4] = { i, x, y, Spieler.Moves };
	unsigned k;
	for (k = 0; k < 4; k++) {
		h ^= w[k] & 0xFFFFFFFFu;
		h = (h * 16777619u) & 0xFFFFFFFFu;
		h ^= h >> 13;
	}
	return (unsigned)(h % 100);
}

/* Wie oft von hundert Schritten ein kluges Monster den dummen macht:
   bei MonsterKlugAb fast jeder dritte, bei 20 keiner. */
static unsigned WegIrrtum(unsigned iq)
{
	return iq >= 20 ? 0 : (20 - iq) * 2;
}

/* Monster bewegen sich *************************************************/

/* Ob die Waffe r einen Hieb mit dem Angriffswert Angriff pariert; s ist
   der Schaden des Hiebs -- je hoeher ueber dem der Waffe, desto eher
   zerbricht sie dabei. */
static int Parade(GegenstandTyp *ref_r, unsigned Angriff, unsigned s)
{
#define r (*ref_r)

#define ParadeMoeglich (1<<4)
#define ParadeHalbe (1<<5)
	int pariert; unsigned as;
	pariert = FALSE;
	if (r.KennNummer == GWaffe)
		if (ParadeMoeglich & r.Spezial) {
			if (ParadeHalbe & r.Spezial)
				pariert = Zufall(15) + Spieler.Ge >= Angriff;
			else
				pariert = Zufall(20) + Spieler.Ge >= Angriff;
			as = Zufall(r.WaffenSchaden) + r.WaffenBonus;
			if (pariert) {
				if (s > as && Zufall(200) <= s - as) {
					r.KennNummer = 0;
					BildGeaendert();
				} else if (r.WaffenAnwendungen > 0) {
					r.WaffenAnwendungen--;
					if (r.WaffenAnwendungen == 0)
						r.KennNummer = 0;
					BildGeaendert();
				}
			}
		}
	return pariert;
#undef r
}

static void GreifAn(unsigned i, unsigned WM)
{
	unsigned Wurf, a, s;

	Wurf = Zufall(20);
	if (SAusruhen & Spieler.Status)
		Wurf = 20;
	if (Wurf + Monster[i].Trefferwurf >= 20 + WM && Wurf != 1) {
		if (Monster[i].Schaden > 0)
			s = Zufall(Monster[i].Schaden) + Monster[i].Bonus;
		else
			s = 0;
		if (Wurf == 20) s = s * 2; /* natürliche 20 */
		/* Parademöglichkeiten testen: */
		if (Parade(&Spieler.rechteHand, Wurf + Monster[i].Trefferwurf, s)
			&& SAusruhen & ~Spieler.Status)
		{
			Schadenszahl(Spieler.x, Spieler.y, 0, ZahlAbgewehrt);
			BeginOutput();
			Print(Monster[i].Name);
			Print("#801#"); /* pariert */
			EndOutput();
			if (Spieler.rechteHand.KennNummer == 0)
				OutputText("#807#");
		} else if (Parade(&Spieler.linkeHand, Wurf + Monster[i].Trefferwurf, s)
			&& SAusruhen & ~Spieler.Status)
		{
			Schadenszahl(Spieler.x, Spieler.y, 0, ZahlAbgewehrt);
			BeginOutput();
			Print(Monster[i].Name);
			Print("#801#"); /* pariert */
			EndOutput();
			if (Spieler.linkeHand.KennNummer == 0)
				OutputText("#807#");
		} else { /* leider nicht pariert ... */
			a = 0;
			if (Spieler.Ruestung.KennNummer == GRuestung)
				if (GMagisch & Spieler.Ruestung.Flags
				 || MonsterMagisch & ~Monster[i].Spezial)
					a = Zufall(Spieler.Ruestung.RuestSchutz) +
						     Spieler.Ruestung.RuestBonus;
			if (SSchild & Spieler.Status) /* Zauberschild */
				a += Zufall(15);
			if (SSchutz & Spieler.Status)
				s = 0;  /* Ring Schutz */
			if (s > a) { /* Getroffen und Schaden durchgekommen */
				/* Dieselbe Rueckmeldung wie beim Treffer
				   des Spielers (HitMonster): seine Kachel
				   blitzt, und er weicht vom Angreifer
				   zurueck. Hier stand eine Umkehr von Hand
				   mit der Textausgabe dazwischen -- die
				   Kachelebene erfuhr nichts davon, und zu
				   sehen war das alte Schwarzweiss-Sprite,
				   verkehrt herum (Lew Palm, 2026-10-07).
				   Der Text kommt jetzt nach dem Blitz, wie
				   beim Monster. */
				{
					unsigned mx, my;
					int dx = 0, dy = 0;
					if (LevelSichtUmrechnung(Monster[i].x,
					        Monster[i].y, &mx, &my)) {
						dx = (int)MaxSichtweite - (int)mx;
						dy = (int)MaxSichtweite - (int)my;
					}
					SpielerStoss(dx, dy, MonsterStossMs);
				}
				Schadenszahl(Spieler.x, Spieler.y, s - a,
				             Wurf == 20 ? ZahlErlittenKritisch
				                        : ZahlErlitten);
				BlinkeFeld(MaxSichtweite, MaxSichtweite, 300);
				BeginOutput();
				Print(Monster[i].Name);
				Print("#802#");
				PrintCard(s - a, 1);
				Print("#803#");
				EndOutput();
				TrefferPunkte(s - a, FALSE);
				WaitTime(0);
			} else {
				/* Die Ruestung (oder der Ring) haelt. */
				Schadenszahl(Spieler.x, Spieler.y, 0, ZahlAbgewehrt);
				BeginOutput();
				Print(Monster[i].Name);
				Print("#805#");
				EndOutput();
			}
			if (Spieler.Ruestung.KennNummer == GRuestung) {
				if (s > a && Zufall(500) <= s - a) {
					OutputText("#804#");
					Spieler.Ruestung.KennNummer = 0;
					BildGeaendert();
				} else if (Spieler.Ruestung.RuestAnwendungen > 0) {
					Spieler.Ruestung.RuestAnwendungen--;
					if (Spieler.Ruestung.RuestAnwendungen == 0) {
						OutputText("#804#");
						Spieler.Ruestung.KennNummer = 0;
					}
					BildGeaendert();
				}
			}
		}
	} else {
		Schadenszahl(Spieler.x, Spieler.y, 0, ZahlDaneben);
		BeginOutput();
		Print(Monster[i].Name);
		Print("#806#");
		EndOutput();
	}
	WaitTime(0); /* ausgeben */
}

static void MonsterGeht(unsigned i, unsigned zx, unsigned zy)
{
	/*unsigned xs, ys, Sprite*/;
	if (zx == Spieler.x && zy == Spieler.y)
		GreifAn(i, 0);
	else {
		/* Woher es kam, fuer das Gleiten -- vor dem
		   Umsetzen, sonst ist die alte Stelle weg. */
		MonsterKamVon(i, Monster[i].x, Monster[i].y);
		ClearMonster(Monster[i].x, Monster[i].y);
		Monster[i].x = zx;
		Monster[i].y = zy;
	}
}

/* Wird ein noch friedliches Monster in diesem Zug feindlich?
   Der Wurf ist in beiden Originalen derselbe und haengt am Charisma
   des Spielers -- je weniger, desto eher. HASCS II prueft ausserdem
   den Ring der Stille (HASCS_II.204/HASCSMON.MOD:516-522), HASCS I
   ueber SpielerRing(5) (HASCS_I.2_0/HASCSMON.MOD:272); HASCS III
   kennt den Ring nicht mehr, und ein Spiel ohne ihn merkt davon
   nichts, weil kein getragener Ring die Wirkung traegt. */
static int WirdVonSelbstFeindlich(void)
{
	if (Spieler.Ring.KennNummer == GRing
	 && (RingStille & Spieler.Ring.RingSonder))
		return FALSE;
	/* Wie gewuerfelt wird, steht in Rules -- HASCS I flach mit
	   Zufall(100) = 1 (HASCSMON.MOD:272), HASCS II und III mit
	   Zufall(1000) > 980 + Ch (HASCSMON.MOD:519). Der Port nahm
	   die spaetere Form fuer alle drei, und damit war fuer ein
	   HASCS-I-Spiel auch die Chance falsch. */
	{
		unsigned wurf = Zufall(Rules.FeindlichSeiten);
		unsigned schwelle = Rules.FeindlichSchwelle
			+ (Rules.FeindlichMitCharisma ? Spieler.Ch : 0);
		return Rules.FeindlichGleich ? wurf == schwelle
		                             : wurf >  schwelle;
	}
}

static void ZufallsBewegung(unsigned i)
{
	int mx, my; unsigned xl, yl;
	mx = Monster[i].x;
	my = Monster[i].y;
	switch (Zufall(3)) {
		case 1 : mx++; break; case 2 : mx--; break;
	}
	switch (Zufall(3)) {
		case 1 : my++; break; case 2 : my--; break;
	}
	NormalKoords(mx, my, &xl, &yl);
	if (MonsterFrei(&Monster[i], xl, yl)) 
		MonsterGeht(i, xl, yl);
}

static void WegBewegung(unsigned i)
{
	unsigned zx,zy; int mx,my;
	if (LevelSichtUmrechnung(Monster[i].x,Monster[i].y,&zx,&zy)
	 && ImSpielblick(zx, zy)) {
		mx = Monster[i].x; my = Monster[i].y;
		if (zx > MaxSichtweite) mx++;
		else if (zx < MaxSichtweite) mx--;
		if (zy > MaxSichtweite) my++;
		else if (zy < MaxSichtweite) my--;
		NormalKoords(mx, my, &zx, &zy);
		if (MonsterFrei(&Monster[i], zx, zy))
			MonsterGeht(i, zx, zy);
		else
			ZufallsBewegung(i);
	} else ZufallsBewegung(i);
}

/* Der kluge Schritt: auf der Entfernungskarte um (zx, zy) bergab --
   den Spieler oder den Punkt, an dem es ihn zuletzt sah. TRUE, wenn
   das Monster damit seinen Zug hatte -- auch wenn es stehen blieb,
   weil vor ihm gerade ein anderes steht oder eine Tuer aufgeht.
   FALSE, wo die Karte nichts weiss (zu weit weg, kein Weg); dann
   laeuft es wie im Original. */
static int KlugeBewegung(unsigned i, unsigned zx, unsigned zy)
{
	const WegKarteTyp *k;
	int mx, my, dx, dy, irrt;
	unsigned d, best, xl, yl, versuch;
	if (MonsterKlassisch
	 || Monster[i].Werte[MWIntelligenz] < MonsterKlugAb)
		return FALSE;
	if (!WegFenster(zx, zy, Monster[i].x, Monster[i].y, &mx, &my))
		return FALSE;
	k = WegKarte(Monster[i].Spezial, zx, zy);
	d = k->d[mx][my];
	if (d == WegWeit || d == 0) return FALSE;
	irrt = WegLaune(i, Monster[i].x, Monster[i].y)
	     < WegIrrtum(Monster[i].Werte[MWIntelligenz]);
	/* Bis zu drei Anlaeufe: das beste Feld, dann das naechstbeste
	   mit derselben Entfernung -- ein Monster, das hinter einem
	   anderen steht, geht daneben vorbei statt zu warten. */
	for (versuch = 0; versuch < 3; versuch++) {
		int bx = -1, by = -1;
		unsigned ziel = irrt ? d : d - 1;
		best = WegWeit;
		for (dx = -1; dx <= 1; dx++)
			for (dy = -1; dy <= 1; dy++) {
				int nx = mx + dx, ny = my + dy;
				unsigned nd, h;
				if (!dx && !dy) continue;
				if (nx < 0 || ny < 0 || nx >= WegSeite
				 || ny >= WegSeite) continue;
				nd = k->d[nx][ny];
				if (nd != ziel) continue;
				if (!WegFeld(k, nx, ny, &xl, &yl)) continue;
				if (versuch > 0 && !MonsterFrei(&Monster[i], xl, yl))
					continue;
				/* Unter gleich guten das, wohin die Luftlinie
				   zeigt, dann nach der Laune -- kein Wurf. */
				h = (unsigned)(ABS(nx - WegRadius) + ABS(ny - WegRadius)) * 100
				  + WegLaune(i + 7, xl, yl);
				if (h < best) { best = h; bx = nx; by = ny; }
			}
		if (bx < 0) {
			if (irrt) { irrt = FALSE; continue; }
			break;
		}
		WegFeld(k, bx, by, &xl, &yl);
		if (versuch > 0 || MonsterFrei(&Monster[i], xl, yl)) {
			if (irrt) MonsterUmwege++;
			else MonsterKlugeSchritte++;
			MonsterGeht(i, xl, yl);
			return TRUE;
		}
	}
	return TRUE;      /* der Weg ist da, gerade versperrt: warten */
}

/* Wie lange ein Verfolger am letzten Punkt sucht, und wie lange er
   ueberhaupt einer Spur folgt, die er nicht erreicht. */
#define SpurSuchZuege 4
#define SpurBlindZuege 20

/* Ein Schritt geradewegs auf (px, py) zu, wie Kirchners Verfolgen: erst
   schraeg, dann entlang der laengeren Achse. TRUE, wenn er ging. */
static int SchrittZu(unsigned i, unsigned px, unsigned py)
{
	unsigned mx = Monster[i].x, my = Monster[i].y, lx, ly;
	int dx = (int)px - (int)mx, dy = (int)py - (int)my;
	if (LvlCyclic) {
		if (ABS(dx) > (int)LevelBreite / 2) dx = -dx;
		if (ABS(dy) > (int)LevelHoehe / 2) dy = -dy;
	}
	NormalKoords((int)mx + sign(dx), (int)my + sign(dy), &lx, &ly);
	if (MonsterFrei(&Monster[i], lx, ly)) { MonsterGeht(i, lx, ly); return TRUE; }
	if (ABS(dx) > ABS(dy) && MonsterFrei(&Monster[i], lx, my)) {
		MonsterGeht(i, lx, my); return TRUE;
	}
	if (ABS(dy) > ABS(dx) && MonsterFrei(&Monster[i], mx, ly)) {
		MonsterGeht(i, mx, ly); return TRUE;
	}
	return FALSE;
}

static void ZielBewegung(unsigned i, int aggressiv)
{
	unsigned zx, zy, mx, my, lx, ly; int dx, dy; int /*hit,*/ ms;
	if (((SUnsichtbar | SVersteinert) & Spieler.Status) != 0) {
		ZufallsBewegung(i);
		return;
	}
	ms = FALSE; zx = 0; zy = 0;
	if (LevelSichtUmrechnung(Monster[i].x, Monster[i].y, &zx, &zy)) {
		ms = MonsterSiehtSpieler(zx, zy);
		if (ms) MonsterSpurSetzen(i, Spieler.x, Spieler.y);
		if (ms && aggressiv && MonsterFern & Monster[i].Spezial)
			if (Zufall(2) == 1) {
				/*hit =*/ MakeShoot(&zx, &zy, MaxSichtweite, MaxSichtweite, 100, TRUE);
				if (zx == MaxSichtweite && zy == MaxSichtweite)
					GreifAn(i, 2); /* WM - 2 auf Fernkampf */
				return;
			}
	}
	/* Wen es nicht sieht, den jagt es nicht mehr ins Blaue (Lew Palm,
	   2026-10-22): bei Kirchner jagte ein angegriffenes Monster (Status
	   1) auch ohne Sicht, in HASCS III durch das ganze Level. Jetzt geht
	   es zum Punkt, an dem es den Helden zuletzt sah, sucht dort ein paar
	   Zuege und vergisst ihn -- feindlich bleibt es. */
	if (!ms) {
		unsigned px, py;
		if (!MonsterSpur(i, &px, &py)) { ZufallsBewegung(i); return; }
		if (Monster[i].x == px && Monster[i].y == py) {
			if (MonsterSpurZug(i, TRUE) >= SpurSuchZuege)
				MonsterSpurVergessen(i);
			ZufallsBewegung(i);
			return;
		}
		if (MonsterSpurZug(i, FALSE) > SpurBlindZuege) {
			MonsterSpurVergessen(i);
			ZufallsBewegung(i);
			return;
		}
		if (KlugeBewegung(i, px, py)) return;
		if (!SchrittZu(i, px, py)) ZufallsBewegung(i);
		return;
	}
	{
		if (KlugeBewegung(i, Spieler.x, Spieler.y)) return;
		mx = Monster[i].x; my = Monster[i].y;
		dx = (int)Spieler.x - (int)mx;
		dy = (int)Spieler.y - (int)my;
		if (LvlCyclic) {
			if (ABS(dx) > LevelBreite / 2) dx = -dx;
			if (ABS(dy) > LevelHoehe / 2) dy = -dy;
		}
		NormalKoords((int)mx+sign(dx),
			(int)my+sign(dy), &lx, &ly);
		if (MonsterFrei(&Monster[i], lx, ly)) {
			MonsterGeht(i, lx, ly);
			return;
		} else if (ABS(dx) > ABS(dy) 
			&& MonsterFrei(&Monster[i], lx, my))
		{
			MonsterGeht(i, lx, my);
			return;
		} else if (ABS(dy) > ABS(dx)
			&& MonsterFrei(&Monster[i], mx, ly))
		{
			MonsterGeht(i, mx, ly);
			return;
		}
	}
	ZufallsBewegung(i);
}

static void RichtungsBewegung(unsigned i)
{
	int mx, my; unsigned xl, yl;
	mx = Monster[i].x;
	my = Monster[i].y;
	switch (Monster[i].Status) {
	case 11 : mx++; break;
	case 12 : mx++; my++; break;
	case 13 : my++; break;
	case 14 : mx--; my++; break;
	case 15 : mx--; break;
	case 16 : mx--; my--; break;
	case 17 : my--; break;
	case 18 : mx++; my--; break;
	}
	NormalKoords(mx, my, &xl, &yl);
	/* An der Randsperre verlaesst er das Level (Lew Palm, 2026-10-22):
	   wer stur in eine Richtung laeuft, soll irgendwohin -- der
	   Piratenadmiral in Agent des Herzogs "eilt die Treppen hinauf" und
	   stand als Statue darauf, Rosella blieb im einzigen Ausgang des
	   Gewoelbes stehen. Nur, wo das Gelaende ohne die Sperre begehbar
	   waere: vor einer Mauer bleibt er stehen wie bei Kirchner. Status 0
	   ist Kirchners eigenes Verschwinden (eine Falle tut es so):
	   ShowMonster raeumt die Kachel, die Liste rueckt nicht auf, und
	   gewuerfelt wird nicht. */
	if (ValidCoord(xl, yl) && RandSperrt(&Monster[i], xl, yl)
	 && !(LevelMonster & Level[xl][yl].Spezial)
	 && (xl != Spieler.x || yl != Spieler.y)
	 && GelaendeFrei(&Monster[i], xl, yl, FALSE)) {
		Monster[i].Status = 0;
		return;
	}
	if (MonsterFrei(&Monster[i], xl, yl))
		MonsterGeht(i, xl, yl);
}

static void Aktivierung(unsigned i)
{
	unsigned xl, yl;
	/* Es wacht auf, wenn es den Helden sieht (Lew Palm, 2026-10-22) --
	   nicht mehr, wenn der Held sein Feld sieht: wer im Dunkeln steht,
	   weckt niemanden. */
	if (LevelSichtUmrechnung(Monster[i].x,Monster[i].y,&xl,&yl)
	 && MonsterSiehtSpieler(xl, yl))
		Monster[i].Status = 7;
}

static void Generator(unsigned i)
{
	unsigned sx, sy;
	if ((LevelMaxMonster > 0 && AnzahlMonster >= LevelMaxMonster)
		|| AnzahlMonster >= MaxMonster)
		return;
	if (!ValidCoord(Monster[i].x, Monster[i].y))
		return; /* OOB entity — skip safely */
	if (LevelMonster & Level[Monster[i].x][Monster[i].y].Spezial || Zufall(1000) > Monster[i].Sprich)
		return;
	if (LevelSichtUmrechnung(Monster[i].x, Monster[i].y, &sx, &sy))
		if (LevelBekannt & SichtBereich[sx][sy].Spezial
		 || (sx == MaxSichtweite && sy == MaxSichtweite))
			return;
	unsigned neu = MonsterVorlageAnhaengen(i);
	if (neu == 0) return;
	Monster[neu].Status = Monster[i].Status % 1000;
	Monster[neu].Sprich = Monster[i].Bonus / 256;
	Monster[neu].Bonus = Monster[i].Bonus % 256;
}

void MonsterBewegung(void)
{
	unsigned i, nochmal;

	WegKartenVerwerfen();
	for (i = 1; i <= AnzahlMonster; i++) {
		if (MonsterSchnell & Monster[i].Spezial)
			nochmal = 2;
		else if (MonsterLangsam & Monster[i].Spezial)
			nochmal = Zufall(2) - 1;
		else
			nochmal = 1;
		while (nochmal > 0) {
			switch (Monster[i].Status) {
			case 1 : ZielBewegung(i, TRUE); break;
			case 2 : ZufallsBewegung(i);
				if (WirdVonSelbstFeindlich())
					Monster[i].Status = 7;
				break;
			case 3 : if (WirdVonSelbstFeindlich())
					Monster[i].Status = 7;
				break;
			case 4 : WegBewegung(i);
				if (Zufall(20) == 1) Monster[i].TP++;
				if (WirdVonSelbstFeindlich())
					Monster[i].Status = 7;
				break;
			case 6 : ZufallsBewegung(i); break;
			case 7 : ZielBewegung(i, TRUE);
				/* if (Zufall(1000) < Spieler.Ch)
					   Monster[i].Status = Zufall(2) + 1;
				 */
				break;
			case 8 : WegBewegung(i); break;
			case 9 : if (((SUnsichtbar|SVersteinert) & Spieler.Status) == 0)
					Aktivierung(i);
				break;
			case 10 : ZielBewegung(i, FALSE); break;
			case 11 ... 18 : RichtungsBewegung(i); break;
			default:
				if (Monster[i].Status >= 1000) Generator(i);
			}
			ShowMonster(i);
			nochmal--;
		}
	}
}


/* Monster nur zeigen ****************************************************/

void KeineMonsterBewegung(void)
{
	unsigned i;
	for (i = 1; i <= AnzahlMonster; i++)
		ShowMonster(i);
}


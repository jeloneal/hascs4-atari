/* Game module */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include "Game.h"
#include "Weg.h"

#include "System.h"
#include "Graphics.h"
#include "Output.h"
#include "Global.h"
#include "SceneRender.h"
#include "Monster.h"
#include "Spieler.h"
#include "Disk.h"
#include "Magic.h"
#include "Dialog.h"
#include "Sound.h"
#include "GameScanner.h"

static unsigned Rueckgabe, oldx, oldy, Weite;
/* Wie weit das Level selbst leuchtet, in der Skala, die HASCS IV zeichnet.
   Neben Weite, weil es etwas anderes ist: Weite sagt, wie weit der Blick
   reicht, Grundweite, wie weit das Licht reicht. */
static unsigned Grundweite;
/* Wie hell das Grundlicht eines Levels ist: Grundhelligkeit, Global.h. */

/* Was eine bekannte Kachel behaelt, die nichts beleuchtet. Nicht 0: eine
   Kachel, die der Spieler *sieht*, muss lesbar bleiben -- sie ist ihm ja
   gezeigt worden, meist weil eine Lampe in der Naehe steht. Aber weit
   genug unter Grundhelligkeit, dass eine Lampe daneben den Ton angibt und
   ihr Flackern ankommt: 70 laesst 73 % Luft nach oben, 217 liess 15 %. */
#define Restlicht 70   /* 0,85 von 255 */
/* The distinct slopes a sight ray can take, built from the view radius.
   There are at most (R+1)*R of them before duplicates are dropped -- 93
   survive at radius 11 -- so the table is sized from the radius rather than
   from that number, and rebuilt whenever the radius moves. A table built
   for a bigger view walks a ray straight out of a smaller array, which is a
   segmentation fault and was one. */
static void FindeSteigungen(void);

static int *dx, *dy;
static unsigned AnzahlSteigungen;
static unsigned SteigungenFuerRadius;   /* 0 = none built yet */


/* Die Phase der Fackel in der eigenen Hand.
 *
 * Fest, und nicht aus der Position gehasht wie bei einem gesetzten Licht.
 * Eine getragene Fackel ist *eine* Flamme, die mitwandert -- haengt ihre
 * Phase an den Koordinaten, springt sie bei jedem Schritt an eine andere
 * Stelle ihrer Kurve, und das liest sich als Zucken und nicht als
 * Flackern. Die Zahl selbst ist beliebig, nur nicht 0. */
#define HandFackelPhase 137

/* Eine Feuerquelle in die Waermekarte eintragen; 1 wenn sie eine Kachel
 * des Sichtbereichs ueberhaupt erreicht hat.
 *
 * Die Quelle steht in *Level*koordinaten, nicht in Sichtbereichs-
 * koordinaten: sie darf ausserhalb des Sichtfelds liegen, und in einem
 * zyklischen Level ist der kuerzeste Weg zu ihr nicht der, den eine
 * Differenz von Bildschirmspalten ergibt. Darum wird jede Sichtkachel
 * zurueckgerechnet und dort verglichen.
 *
 * Die Phase gehoert der Quelle. Wo zwei Quellen dieselbe Kachel erreichen,
 * gewinnt die naehere -- mit ihrer Waerme *und* ihrer Phase, denn eine
 * Kachel flackert im Takt des Feuers, das sie beleuchtet. */
static int WaermeQuelle(unsigned qx, unsigned qy, int weite,
                        unsigned char phase)
{
	unsigned sx, sy;
	int getroffen = 0;

	if (weite <= 0) return 0;
	for (sx = 0; sx <= MaxSichtmal2; sx++)
		for (sy = 0; sy <= MaxSichtmal2; sy++) {
			unsigned xl, yl;
			int ax, ay, d;
			unsigned long t;
			size_t i;
			SichtLevelUmrechnung(sx, sy, &xl, &yl);
			ax = (int)xl - (int)qx;
			ay = (int)yl - (int)qy;
			if (ax < 0) ax = -ax;
			if (ay < 0) ay = -ay;
			d = ax > ay ? ax : ay;
			if (d > weite) continue;
			t = (unsigned long)d * 255 / (unsigned)weite;
			t = 255 - t * t / 255;
			if (t > 255) t = 255;
			i = (size_t)sx * SichtLichtSpan + sy;
			if (SichtWarm[i] < t) {
				SichtWarm[i] = (unsigned char)t;
				SichtWarmPhase[i] = phase;
				getroffen = 1;
			}
		}
	return getroffen;
}

/* Wie weit das Feuer in der eigenen Hand reicht, 0 wenn keines brennt.
 *
 * Nur ein GLicht-Gegenstand zaehlt. Magisches Licht (SLicht) ist kein
 * Feuer: es hat keine Quelle, die man halten koennte, waermt nicht und
 * flackert nicht -- SetLightRange nennt es selbst "magisches Licht" und
 * laesst die Sichtweite unangetastet.
 *
 * Die Reichweite geht durch SightFromGame, wie bei der Sichtweite, die
 * dieselbe Fackel bestimmt. Sonst endete die Waerme dort, wo das Spiel
 * ihr Ende meldet, und das Licht erst bei dem, was HASCS IV zeichnet --
 * ein sichtbarer Ring um den Spieler, innen warm und aussen neutral. */
static int HandFeuerWeite(void)
{
	unsigned w = 0;

	if (Spieler.rechteHand.KennNummer == GLicht
	 && Spieler.rechteHand.LichtWeite > w)
		w = Spieler.rechteHand.LichtWeite;
	if (Spieler.linkeHand.KennNummer == GLicht
	 && Spieler.linkeHand.LichtWeite > w)
		w = Spieler.linkeHand.LichtWeite;
	return (int)SightFromGame(w);
}

static void CopySichtBereich(void)
{
	unsigned x, y, xl, yl;
	for (x = 0; x <= MaxSichtmal2; x++)
		for (y = 0; y <= MaxSichtmal2; y++) {
			SichtLevelUmrechnung(x, y, &xl, &yl);
			SichtBereich[x][y] = Level[xl][yl];
		}
}

static void PrintSichtBereich(void)
{
	unsigned x, y;
	for (x = 0; x <= MaxSichtmal2; x++)
		for (y = 0; y <= MaxSichtmal2; y++)
			SetNewSprite(x, y);
}

/* 1 - (Abstand/Weite)^2, in 0..255. Quadratisch, weil ein linearer
   Abfall am Rand zu hart abreisst; die Mitte bleibt voll hell. */
static void SetzeLicht(unsigned x, unsigned y, int abstand)
{
	unsigned long t;
	unsigned char h;
	if (!SichtLicht || x >= SichtLichtSpan || y >= SichtLichtSpan)
		return;
	/* Im Grundlicht ist es gleich hell, ohne Abfall -- auch auf
	   der eigenen Kachel. Ohne diese Bedingung stand mitten im
	   Tageslicht ein heller Fleck auf dem Spieler: 255 gegen
	   217 ringsum, weil "Abstand 0" den Grundlicht-Zweig
	   uebersprang.

	   Sie steht zuerst, und *das* ist der Unterschied. Vorher
	   fragte der erste Zweig nur, ob der Spieler eine eigene
	   Lampe traegt, und setzte, wenn nicht, den *ganzen*
	   Sichtbereich auf Grundhelligkeit -- gleichgueltig, wie
	   weit das Grundlicht reicht. In einem Level mit Grundsicht
	   0 war damit alles zu 85 % hell, was der Spieler kannte.
	   Das trifft genau die Level, in denen es darauf ankommt:
	   von 30 Leveln mit gesetzten Lampen nennen 24 eine
	   Grundsicht von 0, 1, 2 oder 4 -- dort *sind* die Lampen
	   die Beleuchtung. Das Grab von Manuleos Level 1 hat 33 bei
	   Grundsicht 0. Weil Farbton und Flackern am Anteil des
	   Feuers am Licht haengen, blieb einer Lampe nirgends mehr
	   als 15 % Luft, und im Spiel flackerte nur noch die Fackel
	   in der eigenen Hand -- die Einzige, die ueberhaupt
	   Dunkelheit entstehen liess. */
	if (Grundweite > 0 && abstand <= (int)Grundweite)
		h = Grundhelligkeit;
	/* Kein eigenes Licht, und ausserhalb des Grundlichts: dann
	   leuchtet hier von selbst nichts. Sichtbar bleibt die
	   Kachel -- eine Lampe kann sie zeigen, und ihre Waerme
	   bringt sie im Renderer wieder ins Licht. */
	else if (Weite <= Grundweite) h = Restlicht;
	else if (Weite == 0 || abstand <= 0) h = 255;
	/* Tageslicht faellt nicht ab -- es endet.
	 *
	 * Hier kam die Helligkeit allein aus dem Strahlabstand, den
	 * diese Schleife fuer die *Sichtbarkeit* ohnehin mitzaehlt.
	 * Das war billig und falsch: es machte aus "so weit reicht
	 * dein Blick" ein "so hell ist es hier", und in einem Spiel
	 * ohne Lichtquellen -- Agent des Herzogs -- sah es aus wie
	 * Nacht mit einer Lampe auf dem Kopf.
	 *
	 * LvlBaseSight sagt, wie weit das Level selbst leuchtet.
	 * Innerhalb davon ist es hell, ohne Abfall; dahinter
	 * entscheidet die Lampe, und die faellt ab. Das Maximum der
	 * beiden ergibt sich von selbst, weil das Grundlicht
	 * ausserhalb seiner Weite gar nichts beitraegt.
	 *
	 * Gemessen ueber den Korpus, alle 302 Level (2026-10-04):
	 * 176 erleuchten sich bis zu ihrer eigenen Hoechstweite, 21
	 * sind stockfinster, und 105 liegen dazwischen -- der
	 * Zwischenfall ist haeufig.
	 * Dort steht am Rand des Grundlichts ein Sprung auf die
	 * Lampenkurve; ueber eine Kachel verteilt, weil der Renderer
	 * zwischen Eckwerten interpoliert. */
	else if (abstand >= (int)Weite) h = 1;   /* sichtbar, kaum hell */
	else {
		t = (unsigned long)abstand * 255 / Weite;
		t = 255 - t * t / 255;
		h = (unsigned char)(t > 255 ? 255 : t);
		if (h == 0) h = 1;
	}
	{
		size_t i = (size_t)x * SichtLichtSpan + y;
		if (SichtLicht[i] < h) SichtLicht[i] = h;
	}
}

static void MakeLine(int x0, int y0, int dx, int dy)
{
	int ix, iy, ax, ay, ct, of;
	ax = 0; ay = 0; ix = 1; iy = 1;
	if (dx < 0) { dx = -dx; ix = -1; }
	if (dy < 0) { dy = -dy; iy = -1; }
	if (dx < dy) {
		ct = dx; dx = dy; dy = ct; ay = ix; ax = iy; ix = 0; iy = 0;
	}
	of = dx / 2; ct = 1;

	while (dx >= ct) {
		x0 += ix; y0 += ax; of += dy;
		if (of >= dx) {
			of -= dx; x0 += ay; y0 += iy;
		}
		if (LevelSpieler & ~SichtBereich[x0][y0].Spezial) {
			SichtBereich[x0][y0].Spezial |= LevelSpieler;
			if (ct <= (int)Weite
			 || (LevelSichtbar & SichtBereich[x0][y0].Spezial
			  && SLicht & ~Spieler.Status))
				SichtBereich[x0][y0].Spezial |= LevelBekannt;
		}
		/* Die Helligkeit dieser Kachel, aus dem Strahlabstand,
		   den diese Schleife ohnehin mitzaehlt. Mehrere
		   Strahlen treffen dieselbe Kachel -- der kuerzeste
		   gewinnt, also das Maximum.

		   Nur eine Zahl *neben* der Sichtbarkeit: welche
		   Kacheln bekannt sind, entscheidet weiterhin der
		   Zweig darueber, unveraendert. */
		if (LevelBekannt & SichtBereich[x0][y0].Spezial)
			SetzeLicht(x0, y0, ct);
		if (FeldDurchsichtig & ~Felder[SichtBereich[x0][y0].Feld].Spezial)
			return;
		ct++;
	}
}

void MakeSichtBereich(int Force)
{
	unsigned i;
	NahtPruefen();

	/* The radius is a variable and may have moved since the table was
	   built. Asking here rather than expecting a caller to remember is
	   what keeps a stale table from walking a ray out of the array. */
	if (SteigungenFuerRadius != MaxSichtweite)
		FindeSteigungen();

	if (!Force)
		if (Spieler.x == oldx && Spieler.y == oldy
		 && Spieler.Sichtweite == Weite) /* keine Änderungen */
			return;

	/* Ein Schritt laesst die Ansicht gleiten statt springen.
	 *
	 * Nur bei gewoehnlicher Bewegung (!Force): ein Levelwechsel oder ein
	 * Teleport setzt die Kamera neu, da gibt es nichts nachzuziehen. Und
	 * nur um hoechstens eine Kachel -- damit faellt auch der Sprung ueber
	 * den Rand eines zyklischen Levels heraus, der als riesiger Abstand
	 * ankommt.
	 *
	 * Die Simulation ist zu diesem Zeitpunkt fertig: Spieler.x steht
	 * schon auf dem neuen Feld. Nachgezogen wird das Bild. */
	{
		int dx = (int)Spieler.x - (int)oldx;
		int dy = (int)Spieler.y - (int)oldy;
		if (!Force && dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1
		 && (dx || dy)) {
			/* Das bisherige Lichtfeld aufheben, *bevor* es
			   ueberschrieben wird: der Renderer blendet
			   waehrend des Gleitens von ihm auf das neue
			   ueber, sonst steht die Beleuchtung des Ziels
			   schon im ersten Bild. */
			SichtVorherMerken(dx, dy);
			SceneKameraSchiebt(dx, dy, 90);
			/* Wo der Fuss auftritt: Staub, Spritzer oder nichts --
			   das sagt der Boden, und der Renderer fragt ihn. */
			Partikel(Spieler.x, Spieler.y, PartikelSchritt);
		} else {
			SichtVorherVergessen();
			SceneKameraStill();
		}
	}

	oldx = Spieler.x; oldy = Spieler.y;
	Weite = Spieler.Sichtweite;
	/* Das Grundlicht des Levels -- durch dieselbe Uebersetzung wie jede
	   andere Zahl, die ein Spiel ueber Sicht macht (SightFromGame). */
	Grundweite = SightFromGame(LvlBaseSight);

	CopySichtBereich();
	if (SichtLicht)
		memset(SichtLicht, 0,
		       (size_t)SichtLichtSpan * SichtLichtSpan);
	SetzeLicht(MaxSichtweite, MaxSichtweite, 0);
	for (i = 1; i <= AnzahlSteigungen; i++) {
		MakeLine(MaxSichtweite, MaxSichtweite, dx[i], dy[i]);
		MakeLine(MaxSichtweite, MaxSichtweite, -dx[i], -dy[i]);
		MakeLine(MaxSichtweite, MaxSichtweite, -dy[i], dx[i]);
		MakeLine(MaxSichtweite, MaxSichtweite, dy[i], -dx[i]);
	}
	/* Die gesetzten Lichter: fuer jede Sichtkachel der Abstand zur
	   naechsten Quelle, quadratisch abfallend. Das sind Daten, die die
	   Spiele seit 1994 tragen und die die Engine bisher nur als
	   Sichtbarkeitsbit gelesen hat. */
	if (SichtWarm) {
		unsigned pi;
		int brennt = 0, hw;
		memset(SichtWarm, 0,
		       (size_t)SichtLichtSpan * SichtLichtSpan);
		memset(SichtWarmPhase, 0,
		       (size_t)SichtLichtSpan * SichtLichtSpan);
		for (pi = 1; pi <= AnzahlParameter; pi++)
			if (Parameter[pi].Art == FLicht
			 && WaermeQuelle(Parameter[pi].x, Parameter[pi].y,
			                 (int)Parameter[pi].Weite,
			                 (unsigned char)
			                 ((Parameter[pi].x * 37
			                 + Parameter[pi].y * 91) & 0xFF)))
				brennt = 1;

		/* Und die Fackel in der eigenen Hand: dasselbe Feuer, nur
		   wandert seine Quelle mit. Bis hierher kam Waerme nur aus
		   dem, was ein Autor ins Level gesetzt hat -- wer selbst
		   durch einen dunklen Gang leuchtete, bekam keine, obwohl
		   das Einzige, was dort brannte, in seiner Hand war. */
		hw = HandFeuerWeite();
		if (WaermeQuelle(Spieler.x, Spieler.y, hw, HandFackelPhase))
			brennt = 1;

		/* Flackern nur, solange wirklich etwas brennt -- und was
		   die Engine im Leerlauf kostet, entscheidet damit das
		   Spiel, nicht der Renderer. */
		AnimationFlackert(brennt);
	}
	if (!SichtWarm) AnimationFlackert(0);

	PrintSichtBereich();

	if (Spieler.Sichtweite > 0
	 || LevelSichtbar & SichtBereich[MaxSichtweite][MaxSichtweite].Spezial)
		SichtBereich[MaxSichtweite][MaxSichtweite].Spezial |= LevelBekannt;
}


/* Spezialfelder **********************************************************/

static void Falle(ParameterTyp *ref_p)
{
#define p (*ref_p)
	unsigned i, s;
	s = 0;
	for (i = 1; i <= p.Schaden; i++)
		s += Zufall(6); /* Schaden auswürfeln */
	if (SAbenteurer & Spieler.Typ) s = s / 2;
	TrefferPunkte(s, FALSE);
	BeginOutput();
	if ((1 << 0) & p.Flag) {
		Print(Felder[Level[Spieler.x][Spieler.y].Feld].Name);
		Print("#304#");
	} else
		Print("#300#");
	if (s == 0) Print("#301#");
	else { PrintCard(s, 1); Print("#303#");
	}
	EndOutput();
	/* Wer hineingetreten ist, kennt sie (Global.h, FalleMerken). */
	FalleMerken(&p);
	if (p.Anzahl > 0) { /* Anzahl Wirkungen verringern */
		p.Anzahl--;
		if (p.Anzahl == 0) { /* Falle löschen */
			p.Art = 0;
			p.Flag &= ~FalleGemerkt;
			FalleFeldRaeumen(p.x, p.y);
		}
	}
#undef p
}

/* Is the player close enough to the edge of a non-cyclic level to count as
   leaving it?

   The original asks exactly this (HASCSGAM.MOD:444-449) and measures it in
   its own sight range, because the view could not show past the edge:
   8 tiles in HASCS I and II, 11 in HASCS III. The port used 11 for all of
   them -- right for the view, which HASCS IV deliberately draws the HASCS
   III way, and wrong for this, which decides where a player ends up. On
   Guram, an 80x70 village in Die Grosse Flut, the difference is 2144
   walkable tiles inside the band instead of 1408: half the map, and a
   player standing in a house is thrown out to the world map.

   Named rather than left inline in the loop, so it can be asked a question
   by a test. */
int AtLevelEdge(void)
{
	unsigned m = Rules.OriginalSightMax;
	if (LvlCyclic) return FALSE;
	return Spieler.x < m || Spieler.y < m
	    || (LevelBreite - Spieler.x) < m
	    || (LevelHoehe - Spieler.y) < m;
}

int Teleport(ParameterTyp *ref_p)
{
#define p (*ref_p)
	WaitTime(0); /* ausgeben */
	if (p.ZielLevel == 0) { /* gelöst ! */
		Spieler.LevelNumber = 0;
		return 1;
	}
	/* Das Reittier steht, wo der Reiter steht -- und erst, wenn er
	   dort angekommen ist. */
	if (!SpielerVersetzen(p.ZielLevel, p.ZielX, p.ZielY, "Teleport"))
		return 0;
	if (SReitet & Spieler.Status) {
		Spieler.ReitTier.x = p.ZielX;
		Spieler.ReitTier.y = p.ZielY;
	}
	return 1;
#undef p
}

static void Feldaenderung(ParameterTyp *ref_p)
{
#define p (*ref_p)
	unsigned i, a;
	if (!ValidCoord(p.FeldX, p.FeldY))
		return; /* OOB field change — skip safely */
	/* Sagt die Feldtabelle, was das Feld nun ist (HASCS I), folgt der
	   Parameter ihr; sonst setzt die Platte seine Art selbst. */
	if (!FeldWechseln(p.FeldX, p.FeldY, p.FeldNummer)
	 && LevelParameter & Level[p.FeldX][p.FeldY].Spezial) {
		i = FindParameter(p.FeldX, p.FeldY);
		a = Parameter[i].Art;
		Parameter[i].Art = p.ParNummer;
		if (a == FLicht) {
			SetOneLight(Parameter[i].x, Parameter[i].y, Parameter[i].Weite, FALSE);
			SetLightLevel(FALSE);
		} else if (p.ParNummer == FLicht)
			SetOneLight(Parameter[i].x, Parameter[i].y, Parameter[i].Weite, TRUE);
	}
	MakeSichtBereich(TRUE); /* neuer Sichtbereich */
#undef p
}

void Info(ParameterTyp *ref_p)
{
#define p (*ref_p)
	unsigned art, nummer;
	if (p.automatisch > 0) { /* Automatischer Text */
		/* Erst abzaehlen, dann ausloesen -- wie beide Originale
		 * (HASCS_II.204/HASCSGAM.MOD:300, HASCSIII/011195/HASCSGAM.I:221).
		 * p ist Parameter[c], und ein Dialog kann das Level wechseln:
		 * danach steht an p ein Parameter des *Ziel*levels. Bis zum
		 * 2026-10-09 zaehlte der Port nach dem Dialog ab und traf dann
		 * diesen -- dessen Zaehler sank, bei 1 verlor er seine Art --,
		 * waehrend das Ausgangslevel mit vollem Zaehler gespeichert war
		 * und die Einmal-Platte bei jeder Rueckkehr wieder feuerte.
		 *
		 * Die Reihenfolge war getauscht worden, weil das Abzaehlen bei
		 * Zaehler 1 die Art loescht, bevor der Dispatch sie liest. HASCS II
		 * laedt den Dialog vor dem Abzaehlen und fuehrt ihn danach aus,
		 * eine Platte mit Zaehler 1 feuert dort also genau einmal; HASCS III
		 * (Quelle 4.00) fragt die Art erst nach dem Abzaehlen und liesse
		 * sie stumm. Der Port folgt HASCS II: Art und Nummer werden vorher
		 * gemerkt, der Dispatch liest die Kopie. */
		art = p.Art;
		nummer = p.Nummer;
		if (p.Zaehler > 0) {
			p.Zaehler--;
			if (p.Zaehler == 0) {
				p.Art = 0;
			}
		}
		if (p.automatisch == 2)
			p.automatisch = 0;
		switch (art) {
		case FDialog : DoParameterDialog(nummer, &p); break;
		case FSound : PlaySoundN(nummer); break;
		case FBild  : ShowPicture(nummer, TRUE); break;
		}
	}
#undef p
}

/**************************************************************************/

/* Die Testtaste t (Lew Palm, 2026-10-07): nach ihr versetzt ein Klick
 * auf ein Feld im Sichtfenster den Spieler dorthin. Erlaubt ist jedes
 * Feld im Fenster, das begehbar ist und ohne Monster -- auch ein
 * verdecktes, hinter einer Mauer oder im Dunkeln (Lew Palm, 2026-10-09).
 * Sichtkachel (x,y) steht auf Schirmkachel (x+1,y+1), der Spieler auf der
 * Sichtkachel (r,r). */
int KlickTeleport(unsigned tx, unsigned ty)
{
	unsigned vx, vy;
	if (!SchirmAufSicht(tx, ty, &vx, &vy)) return FALSE;
	return SichtTeleport(vx, vy);
}

int SichtTeleport(unsigned svx, unsigned svy)
{
	ParameterTyp p;
	int vx = (int)svx, vy = (int)svy, wx, wy;
	unsigned x, y, feld;

	if (vx < 0 || vy < 0 || vx > (int)MaxSichtmal2 || vy > (int)MaxSichtmal2)
		return FALSE;
	wx = (int)Spieler.x + vx - (int)MaxSichtweite;
	wy = (int)Spieler.y + vy - (int)MaxSichtweite;
	if (!LvlCyclic && (wx < 0 || wy < 0
	                   || wx > (int)LevelBreite || wy > (int)LevelHoehe))
		return FALSE;
	NormalKoords(wx, wy, &x, &y);
	feld = Level[x][y].Feld;
	if (feld >= MaxSprites || !(FeldBegehbar & Felder[feld].Spezial))
		return FALSE;
	if (LevelMonster & Level[x][y].Spezial)
		return FALSE;
	memset(&p, 0, sizeof p);
	p.ZielX = x; p.ZielY = y; p.ZielLevel = Spieler.LevelNumber;
	Teleport(&p);
	MakeSichtBereich(TRUE);
	return TRUE;
}

static void MakeTeleport(void)
{
    ParameterTyp p;
    BeginOutput();
    p.ZielX = 0; Print("x="); InputCard(&p.ZielX, 4);
    Print("  ");
    p.ZielY = 0; Print("y="); InputCard(&p.ZielY, 4);
    Print("  ");
    p.ZielLevel = 0; Print("l="); InputCard(&p.ZielLevel, 4);
    EndOutput();
    Teleport(&p);
}

/**************************************************************************/

/* Steht auf dieser Sichtkachel etwas, das den Blick nimmt? Ausserhalb
   des Sichtbereichs: ja, dort endet er. */
static int Undurchsichtig(int x, int y)
{
	if (x < 0 || y < 0 || x > (int)MaxSichtmal2 || y > (int)MaxSichtmal2)
		return 1;
	return (Felder[SichtBereich[x][y].Feld].Spezial & FeldDurchsichtig) == 0;
}

/* Sieht der Spieler die Mitte der Sichtkachel (vx,vy)?
 *
 * Exakt gerechnet, in stetigen Koordinaten: die Strecke von der Mitte
 * seiner Kachel zur Mitte von (vx,vy), gegen die Quadrate der
 * undurchsichtigen Kacheln. Das ist dieselbe Frage, die ein
 * Sichtbarkeitspolygon beantwortet (PLAN-UI Schritt 8) -- nur braucht es
 * fuer *eine* Kachel kein Polygon, sondern nur die Strecke.
 *
 * `MakeLine` beantwortet sie anders: es schiesst Strahlen entlang einer
 * festen Steigungstabelle durch Kachelmitten und markiert, was sie
 * treffen. Die beiden Antworten muessen nicht uebereinstimmen, und wie
 * weit sie es tun, ist der erste Gegenstand von Schritt 8 -- gemessen
 * statt gehofft. Diese Funktion aendert am Spiel nichts; sie ist der
 * zweite Zeuge.
 *
 * Drei Festlegungen, jede mit Grund:
 *
 * - **Die Zielkachel blockiert sich nicht.** Eine Wand, auf die man
 *   schaut, ist sichtbar -- MakeLine haelt es ebenso, es markiert den
 *   Blocker und kehrt erst danach um.
 * - **Eine Ecke ist nur dicht, wenn beide Kacheln dort dicht sind.**
 *   Streift die Strecke genau einen Gitterpunkt, beruehrt sie das Innere
 *   keiner der beiden Kacheln daneben. Ist nur eine davon undurchsichtig,
 *   laeuft die Polygonkante genau durch diese Ecke und dahinter oeffnet
 *   sich ein Keil mit Flaeche -- man sieht vorbei. Sind beide dicht, ist
 *   dahinter nichts. (MakeLine entscheidet das anders, weil sein
 *   Bresenham-Lauf immer *eine* der beiden betritt. Genau solche
 *   Unterschiede soll die Messung zeigen, also wird die Regel hier nach
 *   der Geometrie gewaehlt und nicht nach dem Vorbild.)
 * - **Gerechnet wird entlang der Strecke**, an ihren Schnittpunkten mit
 *   den Gitterlinien, nicht ueber ein Kachelraster. Ein Raster muesste
 *   den Eckfall raten; die Schnittpunkte haben ihn als Gleichstand.
 */
int SichtFreiExaktPunkt(double zielx, double ziely)
{
	double px, py, dx, dy, tX, tY, tDX, tDY, t;
	int x, y, zx, zy, sx, sy;

	zx = (int)zielx; zy = (int)ziely;
	if (zielx < 0.0 || ziely < 0.0
	 || zx > (int)MaxSichtmal2 || zy > (int)MaxSichtmal2) return 0;
	x = (int)MaxSichtweite; y = (int)MaxSichtweite;
	if (x == zx && y == zy) return 1;

	px = (double)x + 0.5;
	py = (double)y + 0.5;
	dx = zielx - px;
	dy = ziely - py;

	sx = dx > 0 ? 1 : (dx < 0 ? -1 : 0);
	sy = dy > 0 ? 1 : (dy < 0 ? -1 : 0);
	/* 2.0 heisst "kommt auf dieser Strecke nicht mehr vor": der
	   Parameter laeuft von 0 bis 1. */
	tX = sx ? (((double)(x + (sx > 0 ? 1 : 0))) - px) / dx : 2.0;
	tY = sy ? (((double)(y + (sy > 0 ? 1 : 0))) - py) / dy : 2.0;
	tDX = sx ? 1.0 / (dx < 0 ? -dx : dx) : 2.0;
	tDY = sy ? 1.0 / (dy < 0 ? -dy : dy) : 2.0;

	for (;;) {
		if (tX < tY) {
			t = tX; x += sx; tX += tDX;
		} else if (tY < tX) {
			t = tY; y += sy; tY += tDY;
		} else {
			/* Genau durch einen Gitterpunkt. Dicht ist das nur,
			   wenn beide Nachbarn dort dicht sind. */
			t = tX;
			if (Undurchsichtig(x + sx, y) && Undurchsichtig(x, y + sy)
			 && !(x + sx == zx && y == zy)
			 && !(x == zx && y + sy == zy))
				return 0;
			x += sx; y += sy;
			tX += tDX; tY += tDY;
		}
		if (t >= 1.0) break;
		if (x == zx && y == zy) break;
		if (Undurchsichtig(x, y)) return 0;
	}
	return 1;
}

int SichtFreiExakt(unsigned vx, unsigned vy)
{
	if (vx > MaxSichtmal2 || vy > MaxSichtmal2) return 0;
	return SichtFreiExaktPunkt((double)vx + 0.5, (double)vy + 0.5);
}

/* Sieht der Spieler *irgendetwas* von dieser Kachel?
 *
 * Die zweite Lesart, und sie ist nicht die feinere Variante derselben
 * Frage, sondern eine andere: ein Polygon-Renderer schattiert eine
 * Kachel *teilweise*: Was zaehlt, ist, ob ueberhaupt ein Stueck von ihr
 * im Sichtfeld liegt. "Ist ihre Mitte zu sehen" ist strenger und wuerde
 * eine halb einsehbare Kachel ganz verschlucken.
 *
 * Genaehert durch die vier Ecken, ein Stueck nach innen gerueckt, damit
 * sie nicht auf den Gitterlinien selbst liegen. Vier Punkte sind nicht
 * die Flaeche -- eine Kachel, von der nur ein schmaler Streifen mitten
 * durch sichtbar ist, faellt durch --, aber der Fall braucht eine
 * Luecke, die schmaler ist als eine halbe Kachel und zugleich keine der
 * Ecken trifft. */
int SichtFreiExaktTeil(unsigned vx, unsigned vy)
{
	static const double e = 0.05;
	double bx, by;
	if (vx > MaxSichtmal2 || vy > MaxSichtmal2) return 0;
	bx = (double)vx; by = (double)vy;
	return SichtFreiExaktPunkt(bx + 0.5, by + 0.5)
	    || SichtFreiExaktPunkt(bx + e, by + e)
	    || SichtFreiExaktPunkt(bx + 1.0 - e, by + e)
	    || SichtFreiExaktPunkt(bx + e, by + 1.0 - e)
	    || SichtFreiExaktPunkt(bx + 1.0 - e, by + 1.0 - e);
}

/* Ein Zug mit einem Ring am Finger: mit Rules.RingZehrtProzent sinkt
   seine Dauer, bei 0 ist er weg; 0 von Anfang an heisst unbegrenzt.
   Auf Dateiebene wie MinusLicht, damit die Regel testbar ist. */
void RingZehren(void)
{
	if (Spieler.Ring.KennNummer != GRing) return;
	if (Spieler.Ring.RingDauer == 0) return;
	if (Zufall(100) > Rules.RingZehrtProzent) return;
	Spieler.Ring.RingDauer--;
	if (Spieler.Ring.RingDauer == 0) {
		OutputText("#338#");
		RingAblegen(&Spieler.Ring);
	}
	BildGeaendert();
}

/* One tick of a carried light burning down.
 *
 * A light with LichtDauer 0 has no limit and is left alone -- the whole
 * body sits inside that guard. HASCS II had the "is it spent now" test
 * outside it (HASCSGAM.MOD:424-436), which put out any light that started
 * at 0 -- none of HASCS II's 131 lights does, once its words are read in
 * their own order (Fmt.ItemWorteHascsII). HASCS III nested it
 * (HASCSGAM.I:325-337); HASCS IV follows HASCS III for all three.
 *
 * At file scope, not nested in DoGame, so the rule can be tested. */
void MinusLicht(GegenstandTyp *ref_Hand)
{
#define Hand (*ref_Hand)
	if (Zufall(10) == 1) /* 10% Chance */
		if (Hand.LichtDauer > 0) {
			Hand.LichtDauer--;
			if (Hand.LichtDauer == 0) {
				BeginOutput(); Print((char *)GegenstandName(&Hand)); Print("#320#"); EndOutput();
				Hand.KennNummer = 0;
				Spieler.Sichtweite = SetLightRange();
			}
			BildGeaendert();
		}
#undef Hand
}


/* Was ein Zug an Nahrung kostet und an Kraft bringt -- und was er kostet,
   wenn keine mehr da ist. Aus DoGame herausgezogen wie FeldBetreten, damit
   ein Test die Regel ruft, statt sie abzuschreiben. Das ist die Regel von
   HASCS III (HASCSIII/011195/HASCSGAM.I:425-436): Hunger kostet in einem
   von zehn Zuegen einen Punkt. HASCS I und II nehmen ihn in *jedem* Zug
   (HASCS_I.2_0/HASCSGAM.MOD:209-217, HASCS_II.204/HASCSGAM.MOD:547-558).
   Das ist bewusst nicht in Rules: HASCS IV laesst alle drei Generationen
   in einem von zehn Zuegen hungern, eine Bequemlichkeit fuer heutige
   Spieler (Lew Palm, 2026-10-09: "So lassen"). */
/* Ein Hungerfeld zehrt an der Nahrung, solange der Hunger an ist. */
void HungerFeldZehren(unsigned feldSpezial)
{
	if (Hunger && FeldHunger & feldSpezial && Spieler.Nahrung > 0) {
		Spieler.Nahrung--;
		BildGeaendert();
	}
}

/* Hunger kostet in einem von zehn Zuegen einen Trefferpunkt, in jeder
   Generation: HASCS I und II nahmen ihn in jedem Zug, HASCS III in einem
   von zehn, und HASCS IV nimmt die mildere Regel fuer alle (Lew Palm,
   2026-10-09, "So lassen") -- darum steht er nicht in Rules.
   Ausgeschaltet (Systemmenue) kostet ein Zug keine Nahrung, und ein
   leerer Magen schadet nicht. Gewuerfelt wird trotzdem, damit der Zufall
   des Spiels in derselben Folge bleibt. */
void ZugNahrung(void)
{
	if (Spieler.Nahrung > 0) {
		if (SAusruhen & ~Spieler.Status && SVersteinert & ~Spieler.Status) {
			if (Zufall(10) == 1 && Hunger) {
				Spieler.Nahrung--; BildGeaendert();
			}
			if (Zufall(200) <= Spieler.Ko && Spieler.TP < Spieler.TPMax) {/* Regeneration */
				Spieler.TP++; BildGeaendert();
			}
		}
	} else if (Spieler.Nahrung == 0 && Zufall(10) == 1 && Hunger) { /* Hunger ! */
		OutputText("#336#"); TrefferPunkte(1, FALSE);
	}
}


/* Was ein Feld tut, wenn der Spieler darauf steht: Falle, Teleport,
   Feldaenderung, Text, Bild, Ton. Aus DoGame herausgezogen, damit ein
   Test den echten Weg geht und nicht einen nachgebauten -- die
   Szenario-Suite baute ihn nach, und Feldaenderung fehlte darin. */
void FeldBetreten(void)
{
	/* Wo der Held beim letzten Mal stand: Text, Bild, Ton und Inschrift
	   kommen nur, wenn er das Feld betritt, nicht in jedem Zug, den er
	   darauf bleibt (Lew Palm, 2026-10-17: "Das stoert"). Die Originale
	   pruefen das Feld in jedem Zug (HASCS_II.204/HASCSGAM.MOD:531),
	   auch beim Warten und Rasten; eine HASCS-I-Inschrift kam dort gar
	   nicht von selbst. Fallen, Teleports und Feldaenderungen wirken
	   weiter in jedem Zug, wie dort. */
	unsigned c;
	int betreten = FeldNeuBetreten();
	if (!(LevelParameter & Level[Spieler.x][Spieler.y].Spezial)) return;
	c = FindParameter(Spieler.x, Spieler.y);
	switch (Parameter[c].Art) {
	case FFalle         : Falle(&Parameter[c]); break;
	case FTeleport      : Teleport(&Parameter[c]);
		MakeSichtBereich(TRUE);
		BildGeaendert();
		break;
	case FFeldAenderung : Feldaenderung(&Parameter[c]); break;
	case FDialog:
	case FBild:
	case FSound         : if (betreten) Info(&Parameter[c]); break;
	case FInschrift:
		if (betreten && LoadInschrift(Parameter[c].Nummer))
			DoInschrift();
		break;
	}
}

/* Mehr Welt auf breiten Schirmen (PLAN-UI Schritt 7, L6): der
 * Sichtbereich folgt dem Fenster, aber nur zwischen zwei Zuegen -- er wird
 * dafuer neu angelegt, und mitten in einem Zug hielte jemand Zeiger in
 * den alten. Die Regeln bleiben, was die Spiele sagen: wie weit Licht
 * reicht und wann ein Monster den Spieler bemerkt, misst nicht dieser
 * Radius (SightFromGame, Rules.OriginalSightMax). */
/* Beim Rasten zeichnet das Spiel hoechstens alle RastBildMs ein Bild
   (Lew Palm, 2026-10-16, am Handy: "Wenn ich raste, dann dauert es viel zu
   lange"). Ein Rastzug ohne Bild kostet fast nichts, ein Bild am Handy
   100 ms -- nach jedem Zug eines, und eine Rast ueber hundert Zuege dauerte
   zehn Sekunden. Was dazwischen geschieht, zeigt das naechste Bild. */
int RastBildFaellig(unsigned long *zuletzt, unsigned long jetzt)
{
	if (*zuletzt && jetzt >= *zuletzt && jetzt - *zuletzt < RastBildMs)
		return 0;
	*zuletzt = jetzt ? jetzt : 1;
	return 1;
}

int SichtFensterAnpassen(void)
{
	unsigned r = SichtRadiusFuerFenster();
	if (r == MaxSichtweite) return 0;
	if (!SichtAlloc(r)) return 0;
	Spieler.Sichtweite = SetLightRange();
	MakeSichtBereich(TRUE);
	if (WorldIsVisible()) RestoreScreen();
	return 1;
}

/* Das Kontextmenue zwischen zwei Zuegen (Lew Palm, 2026-10-20): was der
   Held hier tun kann, als Knoepfe neben ihm. Ein neues Bild nur, wenn
   sich etwas aendert. */
static KontextAktion Kontext[KontextMax];
static unsigned KontextZahl;
static int KontextReitet = -1;   /* was die Leiste zuletzt zeigt; -1 unbekannt */

/* Die Werkzeuge der kurzen Leiste, Lupe (Lew Palm, 2026-10-23) und Mund
   (2026-10-24): ein Tippen nimmt eines, ein zweites legt es weg, und
   eines nimmt das andere weg; gewaehlt sagt es, was jetzt kommt. */
/* Werkzeug und Knopf aendern sich zusammen: was danach kommt -- ein
   Menue, ein Gespraech --, steht sonst neben einem Werkzeug, das noch
   leuchtet. */
static void WerkzeugZeigen(void)
{
	LayoutLupeSetzen(LupeAktiv());
	LayoutMundSetzen(MundAktiv());
	BildGeaendert();
}

static void WerkzeugWeg(void)
{
	if (!LupeAktiv() && !MundAktiv()) return;
	LupeSetzen(0);
	MundSetzen(0);
	WerkzeugZeigen();
}

static void LupeWaehlen(void)
{
	LupeSetzen(!LupeAktiv());
	WerkzeugZeigen();
	if (LupeAktiv()) {
		BeginOutput();
		Print(TexteEnglisch ? "Tap what you want to look at."
		                    : "Tippe auf das, was du ansehen willst.");
		EndOutput();
	}
}

static void MundWaehlen(void)
{
	MundSetzen(!MundAktiv());
	WerkzeugZeigen();
	if (MundAktiv()) {
		BeginOutput();
		Print(TexteEnglisch ? "Tap whom you want to talk to."
		                    : "Tippe auf den, den du ansprechen willst.");
		EndOutput();
	}
}

static void KontextAnbieten(void)
{
	KontextAktion neu[KontextMax];
	int felder[KontextMax];
	unsigned n = KontextAktionen(neu, KontextMax), i;
	/* Absteigen steht in der Leiste, solange er reitet. */
	if (KontextReitet != !!(SReitet & Spieler.Status)) {
		KontextReitet = !!(SReitet & Spieler.Status);
		LayoutReitenSetzen(KontextReitet);
		BildGeaendert();
	}
	if (n == KontextZahl && memcmp(neu, Kontext, n * sizeof neu[0]) == 0)
		return;
	for (i = 0; i < n; i++) felder[i] = neu[i].feld;
	memcpy(Kontext, neu, sizeof neu);
	KontextZahl = n;
	LayoutKontextSetzen(n, felder);
	BildGeaendert();
}

int MenueFeldFuerTaste(char taste)
{
	/* < > B E und Esc seit 2026-10-26, damit jeder Knopf eine Taste
	   hat; die des Originals bleiben daneben. */
	switch (taste) {
	case '(' : case '<' : return 0;   /* Leiter hoch */
	case ')' : case '>' : return 1;   /* Leiter runter */
	case '/' : case 'B' : return 2;   /* Besteigen */
	case 'R' : return 3;   /* Rucksack */
	case 'K' : return 4;   /* Karte */
	case 'E' : return 5;   /* Rasten (Erholen) */
	case 27  : return 6;   /* Systemmenue */
	default  : return -1;
	}
}

/* Die Uebersicht der Tasten (?), als Dialog: ein Fenster wie jedes
   Gespraech, das blaettert und mit Weiter schliesst. Eine Nummer, die
   kein Spiel benutzt; registriert wird sie erst hier, weil ActivateGame
   die erzeugten Dialoge vergisst. */
#define TastenHilfeDialog 1090
static void TastenHilfe(void)
{
	static const char *const de =
		"*|Tasten\n"
		"*|\n"
		"*|Pfeile, Ziffern ........ gehen, zwei Pfeile zugleich schr\xc3\xa4""g\n"
		"*|5, Leertaste ........... einen Zug warten\n"
		"*|Return ................. was geht hier?\n"
		"*|A ...................... ansprechen\n"
		"*|L ...................... ansehen (Lupe)\n"
		"*|U ...................... untersuchen\n"
		"*|F ...................... schie\xc3\x9f""en\n"
		"*|H, Umschalt+H .......... rechte, linke Hand\n"
		"*|T ...................... T\xc3\xbc""r schlie\xc3\x9f""en\n"
		"*|S ...................... Falle suchen\n"
		"*|G ...................... gehe zu\n"
		"*|R ...................... Rucksack\n"
		"*|K ...................... Karte\n"
		"*|E ...................... rasten\n"
		"*|< > .................... Leiter hinauf, hinunter\n"
		"*|B ...................... auf-, absteigen\n"
		"*|+ - .................... zoomen\n"
		"*|Strg+S, Strg+O ......... schnell speichern, laden\n"
		"*|Esc .................... Systemmen\xc3\xbc""\n"
		"*|Beim Zielen ............ 1-9, Tab, Pfeile, Return; Esc zur\xc3\xbc""ck\n"
		"#END\n";
	static const char *const en =
		"*|Keys\n"
		"*|\n"
		"*|Arrows, digits ......... walk, two arrows at once diagonally\n"
		"*|5, space ............... wait a turn\n"
		"*|Return ................. what can I do here?\n"
		"*|A ...................... talk\n"
		"*|L ...................... look (magnifier)\n"
		"*|U ...................... examine\n"
		"*|F ...................... shoot\n"
		"*|H, Shift+H ............. right, left hand\n"
		"*|T ...................... close door\n"
		"*|S ...................... search for traps\n"
		"*|G ...................... go to\n"
		"*|R ...................... backpack\n"
		"*|K ...................... map\n"
		"*|E ...................... rest\n"
		"*|< > .................... ladder up, down\n"
		"*|B ...................... mount, dismount\n"
		"*|+ - .................... zoom\n"
		"*|Ctrl+S, Ctrl+O ......... quick save, load\n"
		"*|Esc .................... system menu\n"
		"*|Aiming ................. 1-9, Tab, arrows, Return; Esc back\n"
		"#END\n";
	RegisterGeneratedDialog(TastenHilfeDialog, TexteEnglisch ? en : de);
	DoDialog(TastenHilfeDialog);
	RestoreScreen();
}

void SpielTaste(char Taste, BITSET *ref_mt, unsigned *ref_mx,
                unsigned *ref_my, int *ref_KeinZug)
{
#define mt (*ref_mt)
#define mx (*ref_mx)
#define my (*ref_my)
#define KeinZug (*ref_KeinZug)
	unsigned i, x, y;
	switch (CAP(Taste)) {
	/* Die Ziffern meinen die Nachbarn des Spielers, als Sichtkachel
	   -- wo er auf einem Schirm steht, ist eine Frage des Schirms. */
	case '1' : mt = MausLinks | MausSicht; mx = MaxSichtweite - 1; my = MaxSichtweite + 1; break;
	case '2' : mt = MausLinks | MausSicht; mx = MaxSichtweite    ; my = MaxSichtweite + 1; break;
	case '3' : mt = MausLinks | MausSicht; mx = MaxSichtweite + 1; my = MaxSichtweite + 1; break;
	case '4' : mt = MausLinks | MausSicht; mx = MaxSichtweite - 1; my = MaxSichtweite; break;
	case '5' : mt = MausLinks | MausSicht; mx = MaxSichtweite    ; my = MaxSichtweite; break;
	case '6' : mt = MausLinks | MausSicht; mx = MaxSichtweite + 1; my = MaxSichtweite; break;
	case '7' : mt = MausLinks | MausSicht; mx = MaxSichtweite - 1; my = MaxSichtweite - 1; break;
	case '8' : mt = MausLinks | MausSicht; mx = MaxSichtweite    ; my = MaxSichtweite - 1; break;
	case '9' : mt = MausLinks | MausSicht; mx = MaxSichtweite + 1; my = MaxSichtweite - 1; break;
	/* Das Menue ueber seine Geometrie, nicht ueber eine zweite
	   Zahlenreihe daneben (Review, Verdacht 8). */
	case ' ' : mt = MausLinks | MausSicht; mx = MaxSichtweite; my = MaxSichtweite; break;
	case '(' : case ')' : case '/' : case 'K' : case 'R' :
	case '<' : case '>' : case 'B' : case 'E' : case 27 :
		mt = MausLinks;
		MenueFeldKachel((unsigned)MenueFeldFuerTaste(CAP(Taste)),
				&mx, &my);
		break;
	case '0' : mt = MausLinks; mx = PanelSpalte; my = HandRechtsZeile; break;
	case '.' : mt = MausLinks; mx = PanelSpalte; my = HandLinksZeile; break;
	/* Die Tastatur kann, was die Maus kann (Lew Palm, 2026-10-26). */
	case 'H' : mt = MausLinks; mx = PanelSpalte;
		   my = TasteUmschalt ? HandLinksZeile : HandRechtsZeile; break;
	case '\r' : /* wie ein Tippen auf ihn: was geht hier? */
		mx = my = MaxSichtweite;
		mt = HeldMenue(&mx, &my);
		if (mt == 0) KeinZug = TRUE;
		break;
	case 'T' :
		mt = TuerSchliessenTaste(&mx, &my);
		if (mt == 0) KeinZug = TRUE;
		break;
	case 'S' :
		mt = FalleSuchenFragen(&mx, &my);
		if (mt == 0) KeinZug = TRUE;
		break;
	case 'A' : {
		unsigned zahl;
		mt = AnsprechenTaste(&mx, &my, &zahl);
		if (mt == 0 && zahl > 1 && ZielWaehlen(ZielAnsprechen, 'A', &mx, &my))
			mt = MausRechts | MausSicht | MausSprechen;   /* wen? */
		if (mt == 0) KeinZug = TRUE;
		break;
	}
	case 'L' :
		if (ZielWaehlen(ZielAnsehen, 'L', &mx, &my))
			mt = MausRechts | MausSicht | MausAnsehen;
		else
			KeinZug = TRUE;
		break;
	case 'G' : { /* Gehe zu: wie ein Klick auf ein fernes Feld */
		int weg;
		if (!ZielWaehlen(ZielGehen, 'G', &mx, &my)) { KeinZug = TRUE; break; }
		weg = WegStarten(mx, my);
		if (weg < 0) { KeinZug = TRUE; break; }
		if (weg > 0 && !WegWeiter(&mx, &my))
			WegAbbrechen();
		mt = MausLinks | MausSicht;
		break;
	}
	case 'U' :
		for (i = 0; i < KontextZahl; i++)
			if (Kontext[i].feld == KontextUntersuchen) break;
		if (i < KontextZahl)
			mt = KontextWaehlen(&Kontext[i], &mx, &my);
		else {
			OutputText(TexteEnglisch ? "There is nothing to examine here."
			                         : "Hier ist nichts zu untersuchen.");
			KeinZug = TRUE;
		}
		break;
	case 'F' : {
		int teil;
		GegenstandTyp *g = SchussHand(&teil);
		if (!g) {
			OutputText(TexteEnglisch ? "You hold nothing to shoot with."
			                         : "Du hast nichts zum Schie\xc3\x9f""en in der Hand.");
			KeinZug = TRUE;
			break;
		}
		WahlSetzen(WahlZiel, teil);
		Benutze(g);
		WahlSetzen(WahlKeine, -1);
		BildGeaendert();
		break;
	}
	case '?' : TastenHilfe(); KeinZug = TRUE; break;

	case 'C' : /* Zum Testen: Nahrung und Trefferpunkte voll. Immer
		      verfuegbar, nicht nur im DebugMode -- der verlangt
		      die Benutzernummer als Heldennamen (Lew Palm,
		      2026-10-07). Wirkt nur hier im Spiel; im Dialog
		      ist c ein Buchstabe. */
		Spieler.Nahrung = MaxNahrung;
		Spieler.TP = Spieler.TPMax;
		BildGeaendert();
		KeinZug = TRUE;
		break;
	case 0x15: QuickSave(); break; /* F5 quicksave */
	case 0x19: QuickLoad(); break; /* F9 quickload */
	case 0x14 : { /* Strg+T, zum Testen: ein Feld anklicken und dorthin
		        versetzt werden, wie c immer verfuegbar und ohne
		        Zug. Im DebugMode fragt ein zweites t nach
		        Koordinaten und Level, wie bisher. */
			unsigned kx, ky; BITSET kb; char kc;
			BeginOutput();
			Print("Wohin? Ein Feld anklicken.");
			EndOutput();
			WaitInput(&kx, &ky, &kb, &kc, -1);
			if (kb & MausLinks) {
				unsigned vx, vy;
				if (!KlickSichtkachel(kx, ky, &vx, &vy)
				 || !SichtTeleport(vx, vy)) {
					BeginOutput();
					Print("Dorthin geht es nicht.");
					EndOutput();
				}
				KeinZug = TRUE;
			} else if (DebugMode && kc == 0x14)
				MakeTeleport();
			else
				KeinZug = TRUE;
		}
		break;
	case '+' : case '=' : /* Zoomen ohne Rad (Lew Palm, 2026-10-26);
		      = ist Plus ohne Umschalt. Ausserhalb des Spiels mit
		      Strg, siehe Keyboard() in System.c. */
		ZoomUm(ZoomTastenSchritt);
		KeinZug = TRUE;
		break;
	case '-' :
		ZoomUm(1.0f / ZoomTastenSchritt);
		KeinZug = TRUE;
		break;
	case 'O' : /* Neue Darstellung oder Kirchners Original, wie F1
		      -- fuer eine Tastatur ohne F-Tasten. */
		GrafikUmschalten();
		KeinZug = TRUE;
		break;
	case 'M' : if (DebugMode) {
			BeginOutput();
			Print("M="); PrintCard(AnzahlMonster, 1);
			Print(" G="); PrintCard(AnzahlGegen, 1);
			Print(" P="); PrintCard(AnzahlParameter, 1);
			Print(" Z="); PrintLongCard(Spieler.Moves, 1);
			Print(" x="); PrintCard(Spieler.x, 1);
			Print(" y="); PrintCard(Spieler.y, 1);
			Print(" l="); PrintCard(Spieler.LevelNumber, 1);
			Print(" s="); PrintCard(Spieler.Status, 1);
			Print(" p="); PrintCard(Spieler.Permanent, 1);
			Print(" t="); PrintCard(Spieler.Typ, 1);
			EndOutput();
		}
		break;
	case 0x06 : if (DebugMode) {   /* Strg+Alt+F; F ist der Fernkampf */
			BeginOutput();
			for (i = 1; i <= MaxFlags; i++) {
				Print("S"); PrintCard(i,1); Print("=");
				PrintCard(Spieler.Flags[i], 1); Print(", ");
			}
			EndOutput();
		}
		break;
	case 'V' : if (DebugMode) {
			if (Vision(44, 0, &x, &y)) {
				Spieler.x = x; Spieler.y = y;
				MakeSichtBereich(FALSE);
			}
			RestoreScreen();
		}
		break;
	}
#undef mt
#undef mx
#undef my
#undef KeinZug
}

unsigned DoGame(void)
{
    unsigned mx, my, c;
    unsigned SpielerAktion = 0;
    BITSET mt, FeldSpezial;
    int beschleunigt, b;
    char ch;
    /* Eine Taste, die keinen Zug kostet (die Testtaste c): nach ihr wird
       gleich wieder auf Eingabe gewartet, ohne dass Monster ziehen oder
       Nahrung verbraucht wird. */
    int KeinZug = FALSE;
    unsigned long rastBild = 0;   /* wann beim Rasten zuletzt gezeichnet */

	Rueckgabe = 0;
	beschleunigt = FALSE;
	WegAbbrechen();   /* kein halber Gang aus einem vorigen Spiel */
	do {

		if (AtLevelEdge()) {
			if (LvlEdgeDialogNr != 0) {
				DoDialog(LvlEdgeDialogNr);
			} else if (LvlEdgeTeleport) {
				ParameterTyp p;
				memset(&p, 0, sizeof p);
				p.Art = FTeleport;
				p.ZielX = LvlEdgeTeleportX;
				p.ZielY = LvlEdgeTeleportY;
				p.ZielLevel = LvlEdgeTeleportLevel;
				Teleport(&p);
				MakeSichtBereich(TRUE);
				BildGeaendert();
			}
		}

		if (NewSprites) {
			NewSprites = FALSE;
			RestoreScreen();
		}
		MakeSichtBereich(FALSE);

		FeldSpezial = Felder[Level[Spieler.x][Spieler.y].Feld].Spezial;
		if (FeldLava & FeldSpezial
		  && ((SReitet|SFeuer) & Spieler.Status) == 0)
		{
			c = 10 + Zufall(10); TrefferPunkte(c, FALSE);
			BeginOutput();
			Print(Felder[Level[Spieler.x][Spieler.y].Feld].Name);
			Print("! "); PrintCard(c, 1); Print("#321#");
			EndOutput();
		}
		if (FeldWasser & FeldSpezial
		 && ((SReitet|SSchwimmt) & Spieler.Status) == 0)
		{
			c = 4 + Zufall(4); TrefferPunkte(c, FALSE);
			BeginOutput();
			Print(Felder[Level[Spieler.x][Spieler.y].Feld].Name);
			Print("! "); PrintCard(c, 1); Print("#321#");
			EndOutput();
		}
		HungerFeldZehren(FeldSpezial);

		/* Auto-dialog: executed on every player move */
		if (LvlAutoDialogNr != 0)
			DoDialog(LvlAutoDialogNr);

		FeldBetreten();

		Spieler.Moves++; /* Zugzähler */

		ZugNahrung();

		if (SAusruhen & Spieler.Status) { /* ruhe sanft... */
			if (Spieler.TP >= Spieler.TPMax) { /* aufgewacht */
				Spieler.Status &= ~SAusruhen; OutputText("#337#");
			} else if (Zufall(40) <= Spieler.Ko) {
				Spieler.TP++;
				BildGeaendert();
			}
		}
		if (Spieler.Status & ~Spieler.Permanent) /* Sonderstatus */
			if (Zufall(100) <= 2) {
				if (SLicht & Spieler.Status) {
					Spieler.Status &= ~SLicht;
					Spieler.Sichtweite = SetLightRange();
					MakeSichtBereich(TRUE);
				}
				Spieler.Status = Spieler.Status & Spieler.Permanent; /* Sonderstati löschen */
			}

		if (Spieler.rechteHand.KennNummer == GLicht) /* Lichtspender ? */
			MinusLicht(&Spieler.rechteHand);
		if (Spieler.linkeHand.KennNummer == GLicht)
			MinusLicht(&Spieler.linkeHand);

		RingZehren();

		/* Monster sind auch mal dran ... */

		if (SReitet & Spieler.Status && SpielerAktion == 1) /* Bewegung */
			b = MonsterSchnell & Spieler.ReitTier.Spezial;
		else
			b = SFlink & Spieler.Status;
		if (b) {
			beschleunigt = !beschleunigt;
			if (beschleunigt) /* ... oder auch nicht */
				KeineMonsterBewegung();
			else
				MonsterBewegung();
		} else
			MonsterBewegung();

		if (Spieler.LevelNumber == 0)
			Rueckgabe = 3; /* gelöst ! */
		else if (STot & Spieler.Status)
			Rueckgabe = 1; /* Schon wieder tot ? */
		else if (SAusruhen & ~Spieler.Status
			&& SVersteinert & ~Spieler.Status)
		{
			do {
				KeinZug = FALSE;
				/* Zwischen zwei Zuegen: der Sichtbereich folgt dem
				   Fenster (L6), auch nach F1. */
				SichtFensterAnpassen();
				KontextAnbieten();
				AufsitzZielVergessen();
				if (WegLaeuft()) {
					/* Ein Gang (Weg.c): kurz warten, damit das
					   Gleiten zu sehen ist. Eine Taste dabei
					   beendet ihn und gilt, wie sie kam; ein
					   Klick haelt ihn nur an. */
					int w = WegEingabe(&mx, &my, &mt, &ch);
					if (w == 1) {
						mt = MausLinks | MausSicht;
						break;
					}
					if (w != -1) {
						KeinZug = TRUE;   /* zu Ende: warten */
						continue;
					}
				} else
					WaitInput(&mx, &my, &mt, &ch, -1);
				if (mt == 0) {
					WerkzeugWeg();
					SpielTaste(ch, &mt, &mx, &my, &KeinZug); /* Tasten-Befehl ? */
				} else if (MausWeltKlick(&mx, &my)) {
					mt |= MausSicht;  /* nach Bedeutung (L6) */
					/* Ein ferner Klick auf eine redende friedliche
					   Figur spricht sie an, wie ein Rechtsklick
					   (Lew Palm, 2026-10-23); sonst hinlaufen, wenn
					   es einen Weg gibt -- und ohne Weg wie im
					   Original ein Schritt in seine Richtung. */
					if (LupeAktiv()) {
						mt = LupeNimmt(mt);   /* ansehen */
						WerkzeugZeigen();
					}
					else if (MundAktiv()) {
						mt = MundNimmt(mt);   /* ansprechen */
						WerkzeugZeigen();
					}
					else if (MausLinks & mt && mx == MaxSichtweite
					 && my == MaxSichtweite) {
						/* Ein Tippen auf ihn selbst: was hier geht
						   (Lew Palm, 2026-10-24). Die Taste 5 wartet
						   weiter ohne Frage. */
						mt = HeldMenue(&mx, &my);
						if (mt == 0) {
							KeinZug = TRUE;
							continue;
						}
					}
					else if (MausLinks & mt
					 && FigurAnsprechenStattHinlaufen(mx, my))
						mt = MausRechts | MausSicht;  /* ansprechen */
					else if (MausLinks & mt) {
						/* Kein Weg ohne Gefahr: er geht nicht,
						   die Meldung sagt warum (Weg.c). */
						int weg = WegStarten(mx, my);
						if (weg < 0) {
							KeinZug = TRUE;
							continue;
						}
						if (weg > 0 && !WegWeiter(&mx, &my))
							WegAbbrechen();
					}
				} else {
					/* Ein Knopf des Kontextmenues: das Feld der
					   Symbolreihe, das er meint, und beim
					   Aufsteigen sein Tier. */
					int k = MausAnzeigeTeil(0);
					mx = mx / 16; my = my / 16;
					if (MausLinks & mt && k == AnzLupe) {
						LupeWaehlen();
						KeinZug = TRUE;
						continue;
					}
					if (MausLinks & mt && k == AnzMund) {
						MundWaehlen();
						KeinZug = TRUE;
						continue;
					}
					WerkzeugWeg();
					if (MausLinks & mt && LayoutIstKontext(k)
					 && (unsigned)(k - AnzKontext) < KontextZahl)
						mt = KontextWaehlen(&Kontext[k - AnzKontext], &mx, &my);
				}
			} while (KeinZug && Rueckgabe == 0);

			if (Rueckgabe == 0) {
				SpielerAktion = SpielerBewegung(mx, my, mt);
				if (SpielerAktion == 2)
					Rueckgabe = 2; /* Quit */
				else if (SpielerAktion == 3)
					MakeSichtBereich(TRUE); /* Tür geöffnet oder geschlossen */
			}
		} else if (RastBildFaellig(&rastBild, SceneUhr()))
			WaitTime(0); /* Neuzeichnen */
	} while (Rueckgabe == 0);

	KontextZahl = 0;
	LayoutKontextSetzen(0, NULL);
	LupeSetzen(0);
	MundSetzen(0);
	LayoutLupeSetzen(0);
	LayoutMundSetzen(0);
	LayoutReitenSetzen(0);
	KontextReitet = -1;
	AufsitzZielVergessen();
	return Rueckgabe;

}

/* x ist das der Schleife in FindeSteigungen, nicht nx: so stand es da,
   als NeueSteigung noch in ihr verschachtelt war. Die Bedingung wird nie
   wahr -- ny ist dort hoechstens -1 --, und bleibt, wie sie war. */
static void NeueSteigung(int x, int nx, int ny)
{
	unsigned i;
	if (x == 0 && ny == 0) return;
	for (i = 1; i <= AnzahlSteigungen; i++) {
		if ((dx[i] * ny == dy[i] * nx)) {
			if (ABS(nx) > ABS(dx[i])
			 || ABS(ny) > ABS(dy[i]))
			{
				dx[i] = nx; dy[i] = ny;
			}
			return; /* Steigung schon vorhanden */
		}
	}
	AnzahlSteigungen++;
	dx[AnzahlSteigungen] = nx;
	dy[AnzahlSteigungen] = ny;
}

static void FindeSteigungen(void)
{
	int x, y;

	{
		unsigned cap = (MaxSichtweite + 1) * MaxSichtweite + 2;
		int *nx = realloc(dx, cap * sizeof *nx);
		int *ny = realloc(dy, cap * sizeof *ny);
		if (!nx || !ny) {
			free(nx); free(ny);
			dx = NULL; dy = NULL;
			Error("Kein Speicher fuer die Sichtstrahlen", 0);
			return;
		}
		dx = nx; dy = ny;
	}
	AnzahlSteigungen = 0;
	for (x = 0; x <= (int)MaxSichtweite; x++)
		for (y = 0; y <= (int)MaxSichtweite - 1; y++)
			NeueSteigung(x, x - (int)MaxSichtweite,
				     y - (int)MaxSichtweite);
	SteigungenFuerRadius = MaxSichtweite;
	/* The view has to be recomputed: what it holds was seen through a
	   different radius. */
	oldx = 999; oldy = 999; Weite = 999;
}

void InitGame(void)
{
	oldx = 999; oldy = 999; Weite = 999;
	FindeSteigungen();
}

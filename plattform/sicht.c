/* Die Sicht je Zug unter SPARSAM (patches/20-sicht-datei.patch): MakeSichtBereich (Game.c) ruft nacheinander
   SichtKopieren (Level → Sichtbereich), SichtStrahlen (welche Felder der Held sieht, LevelBekannt) und über
   PrintSichtBereich SichtAllesSetzen (das Bild jeder Sichtkachel nach OldScreen). Herausgelöst aus Game.c und
   Global.c (patches 17 und 19), damit es eine Aufgabe für sich sein kann; die Rechnung ist unverändert.

   Schneller (Aufgabe sicht, 16.12.2026): Was zwei Aufrufe je Zug teilen, bleibt stehen, solange
   Heldenposition, Radius, Level und Strahltabelle gleich bleiben. SichtAchsenNeu rechnet die Achsen neu,
   wenn sich eines davon ändert. SichtKopieren fährt die Durchsichtigkeit und das Spielerstand-Bit jedes
   Sichtfeldes in einer kleinen Tabelle mit (SichtStatus); die Strahlen brauchen für die Schritte, die ein
   Feld nur wiederholen, weder den Sichtbereich noch die Feldertabelle anzufassen. SichtStrahlen legt die
   Strahltabelle einmal je Radius flach um (StrahlIdx: Feldindex x * Kante + y). Das Ergebnis ist für jeden
   Aufruf dasselbe wie vorher. */
#include <stdio.h>
#include <stdlib.h>
#include "compat.h"
#include <stdint.h>
#include "Graphics.h"
#include "Global.h"
#include "System.h"

#ifdef SPARSAM

/* --- Was zwei Aufrufe je Zug teilen --------------------------------------
   Die Achsen (SichtAx/SichtAy) hängen nur von Spieler.x/y, MaxSichtweite,
   Levelgröße und LvlCyclic ab -- SichtLevelUmrechnung liest nichts anderes.
   Die Status-Tabelle (SichtStatus) hängt vom Radius ab und wird beim
   Kopieren mitgeführt; die flachen Strahlindizes (StrahlIdx) von der
   Strahltabelle und dem Radius. */

#define SichtAchsenMax (2 * LayoutSichtMax + 1)   /* höchstens 2 * Radius + 1 */
static unsigned SichtAx[SichtAchsenMax], SichtAy[SichtAchsenMax];
static unsigned SichtAyOff[SichtAchsenMax];  /* SichtAy je Zeile in Byte, für den Zeigerlauf in SichtKopieren */
static unsigned char SichtAnfang[MaxSprites];    /* je Feld der Startstatus (2/3), je Aufruf neubuilt */
static unsigned SichtApX, SichtApY, SichtAr, SichtAb, SichtAh;
static int SichtAz, SichtAG;          /* LvlCyclic, Tabelle gültig */

/* Je Sichtfeld, flach (x * Kante + y), als Byte -- die 529 Byte bleiben
   ganz im Datencache. Die Werte: 4 ein Strahl hat das Feld erreicht und
   es ist durchsichtig (der heiße Fall: einfach weiter), 1 erreicht und
   undurchsichtig (nächster Strahl), 2 noch nicht erreicht und
   durchsichtig, 3 noch nicht erreicht und undurchsichtig. Bit 0 heißt
   undurchsichtig, Bit 1 noch nicht erreicht, Bit 2 der heiße Fall --
   der heißt über btst getestet, das setzt die Flags; gcc 4.6 bastelt
   aus einer nackten Wahrheitsprüfung sonst eine Bedingung aus altem
   Flagzustand (erste Iteration: z). */
static unsigned char *SichtStatus;
static unsigned SichtStatusM;         /* Kante der Tabelle, für die sie gefüllt ist */

static const unsigned char (*StrahlFeldGem)[2];
static const unsigned *StrahlEndeGem;
static unsigned StrahlGemM, StrahlGemAnzahl;
/* Alle drei Tabellen als short, nicht unsigned short: die Werte sind
   klein und positiv, und move.w extended vorzeichenbehaftet -- das spart
   in der Schleife das Zero-Extend-Paar (clr + move.b) je Zugriff. */
static short *StrahlIdx;      /* Strahlschritt für Strahlschritt: x * m + y */
static short *StrahlCt;       /* Schrittnummer im Strahl (1-basiert), für den Test ct <= Weite */
static short *StrahlSprung;   /* Sprungziel, wenn ein Strahl an undurchsichtigem Feld abbricht: der nächste Strahlanfang */

/* Kacheln, deren Bild sich geändert hat, gesammelt als (x << 8) | y: der
   Lauf rechnet erst alle Nummern aus, die Aufrufe von SichtUmgedrehtWeg
   und BildGeaendert kommen danach -- zwischen zwei geänderten Kacheln
   hängt nichts voneinander ab, und der Heißlauf bleibt ohne Aufrufe. */
static unsigned short *Umgezeichnet;
static unsigned UmgezeichnetM;         /* Kapazität in Einträgen */

/* Die Achsen neu, wenn sich etwas gebeugt hat, das sie ändert. Die
   Rechnung steht hier selbst und ruft SichtLevelUmrechnung nicht: für
   zyklische Level macht sie zwei Modulo je Koordinate -- eine software-
   gestützte Division -- und im Kreis um den Heldenrechnet sie 46 Stück
   je Zug. xh mod bw ist hier eine additionsschleife, die höchstens einmal
   läuft, solange das Level breiter als der Sichtbereich ist, und sonst
   selten oft. Gleiches Ergebnis, keine Division. */
static void SichtAchsenNeu(void)
{
	unsigned px = Spieler.x, py = Spieler.y, r = MaxSichtweite,
	         b = LevelBreite, h = LevelHoehe, m = MaxSichtmal2 + 1, k;
	int z = LvlCyclic;
	if (!SichtAG || SichtApX != px || SichtApY != py || SichtAr != r
	    || SichtAb != b || SichtAh != h || SichtAz != z) {
		int bw = (int)b + 1, bh = (int)h + 1;
		for (k = 0; k < m; k++) {
			int xh = (int)px + (int)k - (int)r;
			int yh = (int)py + (int)k - (int)r;
			if (z) {
				while (xh < 0) xh += bw;
				while (xh >= bw) xh -= bw;
				while (yh < 0) yh += bh;
				while (yh >= bh) yh -= bh;
			} else {
				if (xh < 0) xh = 0;
				else if (xh > (int)b) xh = (int)b;
				if (yh < 0) yh = 0;
				else if (yh > (int)h) yh = (int)h;
			}
			SichtAx[k] = (unsigned)xh;
			SichtAy[k] = (unsigned)yh;
			SichtAyOff[k] = SichtAy[k] * (unsigned)sizeof(LevelTyp);
		}
		SichtApX = px; SichtApY = py; SichtAr = r; SichtAb = b; SichtAh = h;
		SichtAz = z; SichtAG = 1;
	}
}

/* Die Level-Koordinaten jeder Sichtspalte und -zeile (lx, ly, je
   MaxSichtmal2 + 1): SichtLevelUmrechnung rechnet x und y getrennt. */
void SichtAchsen(unsigned *lx, unsigned *ly)
{
	unsigned m = MaxSichtmal2 + 1, k;
	SichtAchsenNeu();
	for (k = 0; k < m; k++) {
		lx[k] = SichtAx[k];
		ly[k] = SichtAy[k];
	}
}

/* Der Sichtbereich als Kopie des Levels um den Helden (CopySichtBereich). Die Level-Koordinaten je Spalte und
   Zeile einmal statt für jede Kachel (Patch 17). Dabei auch der Startstatus, den die Strahlen je Feld vorfinden:
   die Durchsichtigkeit kommt aus der Feldertabelle (auf dem TT aus dem Datencache fallend), ihr Startwert (2/3)
   steht fertig in SichtAnfang. Ein LevelSpieler-Test entfällt: das Bit setzt das Spiel nur in diese Kopie, nie
   ins Level selbst. */
void SichtKopieren(void)
{
	unsigned m = MaxSichtmal2 + 1, x, y, pos = 0;
	SichtAchsenNeu();
	if (!SichtStatus || SichtStatusM < m) {
		free(SichtStatus);
		SichtStatus = malloc((size_t)m * m);
		if (!SichtStatus) {
			Error("Kein Speicher für die Sichtstatustabelle", 0);
			return;   /* Error geht nicht zurück; nur der Analyser halber */
		}
		SichtStatusM = m;
	}
	/* Die Durchsichtigkeitsabfrage je Feld kompakt: Felder[] ist 11,5 KB
	   breit (je Eintrag 72 Byte), und der Sprung pro Kachel darin kostet
	   hier sechs Arithmetikinstruktionen. Die 160 Byte werden je Aufruf
	   neu gebaut; Felder[] aendert sich nur beim Level-Laden, das liegt
	   immer vor diesem Aufruf. */
	/* Zu viert entpackt: der Schritt durch Felder[] ist 70 Byte breit und
	   passt nicht in addq -- je Vierer genügt ein lea, die drei weiteren
	   Einträge hängen an festen Abständen dahinter. */
	{
		const FeldTyp *fp = Felder;
		unsigned char *dp = SichtAnfang;
		for (x = 0; x + 3 < MaxSprites; x += 4, fp += 4, dp += 4) {
			dp[0] = (fp[0].Spezial & FeldDurchsichtig) ? 2 : 3;
			dp[1] = (fp[1].Spezial & FeldDurchsichtig) ? 2 : 3;
			dp[2] = (fp[2].Spezial & FeldDurchsichtig) ? 2 : 3;
			dp[3] = (fp[3].Spezial & FeldDurchsichtig) ? 2 : 3;
		}
		for (; x < MaxSprites; x++)
			SichtAnfang[x] = (Felder[x].Spezial & FeldDurchsichtig) ? 2 : 3;
	}
	for (x = 0; x < m; x++) {
		LevelTyp *z = SichtBereich[x];
		unsigned char *zeile = (unsigned char *)Level[SichtAx[x]];
		unsigned char *s = SichtStatus + pos;
		for (y = 0; y < m; y++, pos++) {
			LevelTyp *q = (LevelTyp *)(zeile + SichtAyOff[y]);
			unsigned f = q->Feld;
			BITSET sp = q->Spezial;
			z[y].Feld = f;
			z[y].Spezial = sp;
			/* Kein LevelSpieler-Test hier: das Bit setzt das Spiel
			   nur in die Kopie (Strahlen), nie ins Level selbst --
			   Level[].Spezial wird beim Laden genullt und traegt
			   hoechstens Karte, Parameter, Monster, Gegenstand oder
			   Sichtbar. Also faellt der Startstatus allein aus der
			   Durchsichtigkeit und steht schon in SichtAnfang. */
			s[y] = SichtAnfang[f];
		}
	}
}

/* Alle Strahlen wie die MakeLine-Schleife in MakeSichtBereich, ohne Lichtfeld (StrahlenGehen, Patch 19).
   feld: Spalte und Zeile im Sichtbereich, Strahl für Strahl; ende[r]: hinter dem letzten Feld von Strahl r;
   strahlen: Zahl der Strahlen; weite: Sichtweite des Helden. Der erste Strahl, der ein Feld erreicht, entscheidet
   über dessen LevelBekannt (LevelSpieler merkt es).
   Die Strahltabelle hängt nur vom Radius ab und wird je Radius einmal flach umgelegt (StrahlIdx). Ein Feld,
   das ein früherer Strahl schon erreicht hat (Status 0 oder 1), bleibt unangetastet -- genau wie im
   Original, das sein LevelSpieler-Bit wiederfindet. SichtBereich liegt als ein Block da (SichtAlloc),
   daher zeigt basis auf Feld (0,0). */
void SichtStrahlen(const unsigned char (*feld)[2], const unsigned *ende, unsigned strahlen, unsigned weite)
{
	unsigned r, k = 0, n, m = MaxSichtmal2 + 1, i;
	LevelTyp *basis;
	int licht = (SLicht & ~Spieler.Status) != 0, w = (int)weite;
	n = strahlen ? ende[strahlen - 1] : 0;
	if (feld != StrahlFeldGem || ende != StrahlEndeGem
	    || strahlen != StrahlGemAnzahl || m != StrahlGemM) {
		unsigned start = 0;
		free(StrahlIdx); free(StrahlCt); free(StrahlSprung);
		StrahlIdx = malloc((n ? n : 1) * sizeof *StrahlIdx);
		StrahlCt = malloc((n ? n : 1) * sizeof *StrahlCt);
		StrahlSprung = malloc((n ? n : 1) * sizeof *StrahlSprung);
		if (!StrahlIdx || !StrahlCt || !StrahlSprung) {
			Error("Kein Speicher für die Strahltabellen", 0);
			return;   /* Error geht nicht zurück; nur der Analyser halber */
		}
		for (r = 0; r < strahlen; r++) {
			unsigned e2 = ende[r];
			for (i = start; i < e2; i++) {
				StrahlIdx[i] = (short)(feld[i][0] * m + feld[i][1]);
				StrahlCt[i] = (short)(i - start + 1);
				StrahlSprung[i] = (short)e2;
			}
			start = e2;
		}
		StrahlFeldGem = feld; StrahlEndeGem = ende;
		StrahlGemAnzahl = strahlen; StrahlGemM = m;
	}
	basis = SichtBereich[0];
	/* Ein flacher Lauf über alle Strahlschritte: die Strahlenreihenfolge
	   bleibt, ein Abbruch an undurchsichtigem Feld springt per StrahlSprung
	   auf den nächsten Strahlanfang -- wie das innere break im alten
	   Strahlen-über-Strahlen-Lauf. Der Zeiger pi läuft die Tabelle mit
	   Post-Inkrement ab; k bleibt seine Position und dient nur noch dem
	   ct-Lookup und dem Sprung, der Schrittzähler je Strahl entfällt. */
	{
		const short *pi = StrahlIdx, *pend = StrahlIdx + n;
		while (pi < pend) {
			unsigned p = *pi++;
			unsigned char s = SichtStatus[p];
			/* Bit 2: erreicht und durchsichtig -- der heiße Fall
			   (mehr als drei Viertel der Schritte), eine btst-Prüfung. */
			if (s & 4) {
				k++;
				continue;
			}
			if (s & 2) {
				LevelTyp *f = basis + p;
				f->Spezial |= LevelSpieler;
				if (StrahlCt[k] <= w
				 || (LevelSichtbar & f->Spezial && licht))
					f->Spezial |= LevelBekannt;
				SichtStatus[p] = (s & 1) ? 1 : 4;
			}
			if (s & 1) {
				k = StrahlSprung[k];
				pi = StrahlIdx + k;
				continue;
			}
			k++;
		}
	}
}

/* Die von SichtAllesSetzen gerechnete Nummer gegen SceneCels pruefen --
   nur auf dem PC, wo der Kachelrenderer SceneCels wirklich hat. */
#ifndef __MINT__
static void SichtNummerPruefen(unsigned x, unsigned y, unsigned nr)
{
	unsigned c[MaxSceneCels], n;
	unsigned char z;
	n = SceneCels(x, y, c, MaxSceneCels, &z);
	if (((z == SichtSichtbar && n) ? c[n - 1] : 513) != nr) {
		fprintf(stderr, "SichtAllesSetzen: %u,%u gibt %u statt %u\n", x, y, nr,
		        (z == SichtSichtbar && n) ? c[n - 1] : 513);
		abort();
	}
}
#endif

/* SetNewSprite für den ganzen Sichtbereich, wie PrintSichtBereich es
   Kachel für Kachel tat, aber ohne SceneCels: Der Atari zeichnet nur
   die Mono-Ebene, und die kennt zwei Zustände -- sichtbar mit dem
   obersten Bild, sonst die Unbekannt-Kachel 513. Wiederholung und Rand
   (SichtWiederholung, SceneTileInWorld) hängen je nur von der Spalte
   oder nur von der Zeile ab und werden einmal je Achse gerechnet. Die
   Kachel des Spielers geht wie bisher durch SetNewSprite. Auf dem PC
   wird jede Kachel gegen SceneCels nachgeprüft.
   xok/yok sind dieselben Bits wie das frühere f = fx[x] | (fy[y] << 2)
   und der Test (f & 0xF) == 0xA, je Achse einmal gerechnet; die Achsen
   kommen aus SichtAchsenNeu, das SichtKopieren im selben Zug gerechnet hat. */
void SichtAllesSetzen(void)
{
	unsigned m = MaxSichtmal2 + 1, r = MaxSichtweite, x, y, k, yokAlle = 1;
	unsigned char xok[m], yok[m];        /* Spalte/Zeile: Feld ohne Wiederholung im Level */
	int w = (int)LevelBreite + 1, h = (int)LevelHoehe + 1;
	int ox = LvlCyclic && NahtOffenX, oy = LvlCyclic && NahtOffenY;

	SichtAchsenNeu();
	if (!Umgezeichnet || UmgezeichnetM < m * m) {
		free(Umgezeichnet);
		Umgezeichnet = malloc((size_t)m * m * sizeof *Umgezeichnet);
		if (!Umgezeichnet) {
			Error("Kein Speicher für die gezeichneten Kacheln", 0);
			return;   /* Error geht nicht zurück; nur der Analyser halber */
		}
		UmgezeichnetM = m * m;
	}
	for (k = 0; k < m; k++) {
		int d = (int)k - (int)r;
		int wx = (int)Spieler.x + d, wy = (int)Spieler.y + d;
		unsigned fx = (ox && (d < -((w - 1) / 2) || d > w / 2))
		          | (ox || (wx >= 0 && wx <= (int)LevelBreite)) << 1;
		unsigned fy = (oy && (d < -((h - 1) / 2) || d > h / 2))
		          | (oy || (wy >= 0 && wy <= (int)LevelHoehe)) << 1;
		xok[k] = (fx & 3) == 2;   /* Bit 1: im Level, Bit 0: Wiederholung */
		yok[k] = (fy & 3) == 2;
		if (!yok[k]) yokAlle = 0;
	}
	k = 0;                        /* Zaehler fuer die gemerkten Kacheln */
	for (x = 0; x < m; x++) {
		LevelTyp *spalte = SichtBereich[x];
		unsigned *alt = OldScreen[x];
		unsigned xo = xok[x];
		unsigned okx = xo && yokAlle;   /* Spalte und alle Zeilen im Level */
		unsigned xl = SichtAx[x], xwelt = xo && xl < CapBreite;
		for (y = 0; y < m; y++) {
			if (x == r && y == r) {
				SetNewSprite(x, y);
				continue;
			}
			/* nicht Wiederholung, im Level. okx steht fast immer
			   (zyklische Level laufen immer um, und in der
			   Levelmitte liegt jede Zeile im Level): dann bleibt
			   je Kachel nur ein Test auf okx, und der Lastzugriff
			   auf yok[] entfaellt. Die Nummern stehen in zwei
			   Zweigen: der heiße (unbekannt) vergleicht 513
			   direkt gegen OldScreen, ohne es in ein Register zu
			   laden. */
			if ((okx || (xo && yok[y])) && (LevelBekannt & spalte[y].Spezial)) {
				unsigned yl = SichtAy[y], mo;
				unsigned nr;
				BITSET s = spalte[y].Spezial;
				nr = spalte[y].Feld;
				if (LevelGegenstand & s) {
					nr = GegenSpriteNummer(&Gegenstand[FindGegenstand(xl, yl)]);
				}
				if ((LevelMonster & s) && (mo = FindMonster(xl, yl))) {
					if (MonsterUnsichtbar & ~Monster[mo].Spezial) {
						nr = 256 + Monster[mo].Typ;
					}
				}
				if (xwelt && yl < CapHoehe) {
					/* Der Kopien-Eintrag traegt das Kartenbit vom
					   Level-Stand vor dem Strahlen; das Strahlen
					   setzt nur andere Bits (Spieler, Bekannt),
					   also sagt Bit 5 hier dasselbe wie Level.
					   Hat das Level das Bit schon, entfaellt
					   das Schreiben. */
					if (!(spalte[y].Spezial & LevelKarte)) {
						Level[xl][yl].Spezial |= LevelKarte;
					}
				}
#ifndef __MINT__
				SichtNummerPruefen(x, y, nr);
#endif
				if (nr != alt[y]) {
					Umgezeichnet[k++] = (unsigned short)((x << 8) | y);
					alt[y] = nr;
				}
			} else {
#ifndef __MINT__
				SichtNummerPruefen(x, y, 513);
#endif
				if (alt[y] != 513) {
					Umgezeichnet[k++] = (unsigned short)((x << 8) | y);
					alt[y] = 513;
				}
			}
		}
	}
	/* Erst wenn alle Nummern stehen: die aufgeschobenen Aufrufe von
	   UmgedrehtLoeschen je geaenderter Kachel. BildGeaendert einmal
	   am Schluss: es setzt nur die Schmutzig-Marker, und die sagen
	   dasselbe Bild, ob zwanzigmal oder einmal. */
	if (k) {
		unsigned short *uz = Umgezeichnet;
		for (x = 0; x < k; x++) {
			unsigned v = uz[x];
			SichtUmgedrehtWeg(v >> 8, v & 255);
		}
		BildGeaendert();
	}
}
#endif

/* Vergleichsfassung der Aufgabe sicht (16.12.2026): unveränderte Kopie von plattform/sicht.c. */
/* Die Sicht je Zug unter SPARSAM (patches/20-sicht-datei.patch): MakeSichtBereich (Game.c) ruft nacheinander
   SichtKopieren (Level → Sichtbereich), SichtStrahlen (welche Felder der Held sieht, LevelBekannt) und über
   PrintSichtBereich SichtAllesSetzen (das Bild jeder Sichtkachel nach OldScreen). Herausgelöst aus Game.c und
   Global.c (patches 17 und 19), damit es eine Aufgabe für sich sein kann; die Rechnung ist unverändert. */
#include <stdio.h>
#include <stdlib.h>
#include "compat.h"
#include <stdint.h>
#include "Graphics.h"
#include "Global.h"

#ifdef SPARSAM
/* Die Level-Koordinaten jeder Sichtspalte und -zeile (lx, ly, je
   MaxSichtmal2 + 1): SichtLevelUmrechnung rechnet x und y getrennt. */
void SichtAchsen(unsigned *lx, unsigned *ly)
{
	unsigned k;
	for (k = 0; k <= MaxSichtmal2; k++)
		SichtLevelUmrechnung(k, k, &lx[k], &ly[k]);
}

/* Der Sichtbereich als Kopie des Levels um den Helden (CopySichtBereich). Die Level-Koordinaten je Spalte und
   Zeile einmal statt für jede Kachel (Patch 17). */
void SichtKopieren(void)
{
	unsigned m = MaxSichtmal2 + 1, lx[m], ly[m], x, y;
	SichtAchsen(lx, ly);
	for (x = 0; x < m; x++) {
		LevelTyp *z = SichtBereich[x], *q;
		for (y = 0; y < m; y++) {
			q = &Level[lx[x]][ly[y]];
			z[y] = *q;
		}
	}
}

/* Alle Strahlen wie die MakeLine-Schleife in MakeSichtBereich, ohne Lichtfeld (StrahlenGehen, Patch 19).
   feld: Spalte und Zeile im Sichtbereich, Strahl für Strahl; ende[r]: hinter dem letzten Feld von Strahl r;
   strahlen: Zahl der Strahlen; weite: Sichtweite des Helden. Der erste Strahl, der ein Feld erreicht, entscheidet
   über dessen LevelBekannt (LevelSpieler merkt es). */
void SichtStrahlen(const unsigned char (*feld)[2], const unsigned *ende, unsigned strahlen, unsigned weite)
{
	unsigned r, k = 0, e;
	int licht = (SLicht & ~Spieler.Status) != 0, w = (int)weite;
	for (r = 0; r < strahlen; r++, k = e) {
		int ct = 1;
		e = ende[r];
		for (; k < e; k++, ct++) {
			LevelTyp *f = &SichtBereich[feld[k][0]][feld[k][1]];
			if (LevelSpieler & ~f->Spezial) {
				f->Spezial |= LevelSpieler;
				if (ct <= w
				 || (LevelSichtbar & f->Spezial && licht))
					f->Spezial |= LevelBekannt;
			}
			if (FeldDurchsichtig & ~Felder[f->Feld].Spezial)
				break;
		}
	}
}

/* SetNewSprite fuer den ganzen Sichtbereich, wie PrintSichtBereich es
   Kachel fuer Kachel tat, aber ohne SceneCels: Der Atari zeichnet nur
   die Mono-Ebene, und die kennt zwei Zustaende -- sichtbar mit dem
   obersten Bild, sonst die Unbekannt-Kachel 513. Wiederholung und Rand
   (SichtWiederholung, SceneTileInWorld) haengen je nur von der Spalte
   oder nur von der Zeile ab und werden einmal je Achse gerechnet. Die
   Kachel des Spielers geht wie bisher durch SetNewSprite. Auf dem PC
   wird jede Kachel gegen SceneCels nachgeprueft. */
void SichtAllesSetzen(void)
{
	unsigned m = MaxSichtmal2 + 1, r = MaxSichtweite, x, y, k;
	unsigned lx[m], ly[m];
	unsigned char fx[m], fy[m];          /* Bit 0: Wiederholung, Bit 1: im Level */
	int w = (int)LevelBreite + 1, h = (int)LevelHoehe + 1;
	int ox = LvlCyclic && NahtOffenX, oy = LvlCyclic && NahtOffenY;

	SichtAchsen(lx, ly);
	for (k = 0; k < m; k++) {
		int d = (int)k - (int)r;
		int wx = (int)Spieler.x + d, wy = (int)Spieler.y + d;
		fx[k] = (ox && (d < -((w - 1) / 2) || d > w / 2))
		      | (ox || (wx >= 0 && wx <= (int)LevelBreite)) << 1;
		fy[k] = (oy && (d < -((h - 1) / 2) || d > h / 2))
		      | (oy || (wy >= 0 && wy <= (int)LevelHoehe)) << 1;
	}
	for (x = 0; x < m; x++) {
		LevelTyp *spalte = SichtBereich[x];
		unsigned *alt = OldScreen[x];
		for (y = 0; y < m; y++) {
			unsigned nr = 513, f = fx[x] | (fy[y] << 2);
			if (x == r && y == r) {
				SetNewSprite(x, y);
				continue;
			}
			/* nicht Wiederholung (Bits 0, 2), im Level (Bits 1, 3) */
			if ((f & 0xF) == 0xA && (LevelBekannt & spalte[y].Spezial)) {
				unsigned xl = lx[x], yl = ly[y], mo;
				BITSET s = spalte[y].Spezial;
				nr = spalte[y].Feld;
				if (LevelGegenstand & s)
					nr = GegenSpriteNummer(&Gegenstand[FindGegenstand(xl, yl)]);
				if ((LevelMonster & s) && (mo = FindMonster(xl, yl))
				 && MonsterUnsichtbar & ~Monster[mo].Spezial)
					nr = 256 + Monster[mo].Typ;
				if (InWorld(xl, yl))
					Level[xl][yl].Spezial |= LevelKarte;
			}
#ifndef __MINT__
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
			if (nr != alt[y]) {
				SichtUmgedrehtWeg(x, y);
				alt[y] = nr;
				BildGeaendert();
			}
		}
	}
}
#endif

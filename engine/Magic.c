/* Magic module */
#include "compat.h"
#include <arpa/inet.h> /* byte order htons() ntohs() */
#include "Magic.h"

#include "Global.h"
#include "Graphics.h"
#include "Karte.h"
#include "Monster.h"
#include "System.h"

/* --- The map legend -------------------------------------------------
 *
 * Vision() paints the map by stamping one 4x4 patch per tile, picked out
 * of a single sprite by the tile's property bits: patch f sits at rows
 * (f/4)*4 and in the nibble f%4 of each of them, which is exactly what
 * SetSpritePart reads. The games ship that sprite themselves --
 * SystemSprite[34] for the magic view, [35] for the map.
 *
 * HASCS IV draws its own legend for every game (decided by Lew Palm,
 * 2026-10-06). The games' own do not serve equally: some never drew one
 * and the map came up as an empty frame ("in Guram funktioniert die
 * Auto-Map nicht"), and some drew one in which a wall and a floor carry
 * the same amount of ink -- seven of sixteen points each in Agent des
 * Herzogs, three each in most of HASCS I. One map for all 27 games is
 * what HASCS IV is for. The level map itself is Karte.c now; this legend
 * is what the magic view and the editor still stamp.
 */

static void LegendPatch(SpriteType *s, unsigned f, const unsigned char rows[4])
{
	unsigned r, row0 = f / 4 * 4, shift = 12 - (f % 4) * 4;
	for (r = 0; r < 4; r++)
		(*s)[row0 + r] = htons((uint16_t)(ntohs((*s)[row0 + r])
			| ((uint16_t)(rows[r] & 0xF) << shift)));
}

void MapLegendSprite(unsigned art, SpriteType *out)
{
	/* One 4x4 patch per kind of ground, coarse on purpose: at this size
	   a map is read as texture, not as shape. */
	static const unsigned char Wand[4]    = {0xF, 0xF, 0xF, 0xF};
	static const unsigned char Sicht[4]   = {0xF, 0x9, 0x9, 0xF};
	static const unsigned char Boden[4]   = {0x0, 0x4, 0x0, 0x0};
	static const unsigned char Wasser[4]  = {0x5, 0x0, 0xA, 0x0};
	static const unsigned char Lava[4]    = {0xA, 0x5, 0xA, 0x5};
	unsigned f;

	(void)art;       /* the same legend for both views */
	memset(*out, 0, sizeof(SpriteType));

	for (f = 0; f < 16; f++) {
		const unsigned char *p;
		if (f & FeldLava)              p = Lava;
		else if (f & FeldWasser)       p = Wasser;
		else if (f & FeldBegehbar)     p = Boden;
		else if (f & FeldDurchsichtig) p = Sicht;
		else                           p = Wand;
		LegendPatch(out, f, p);
	}
}


/* Was Vision und das Malen eines Feldes teilen: wo das Quadrat steht, wie
   weit es verschoben ist, und die Legende, aus der gestempelt wird. */
typedef struct {
	int XOff, YOff;
	unsigned Anzahl, Art, RahmenX, RahmenY;
	SpriteType Sprite;
} VisionLage;

static void ZeigeFeld(VisionLage *L, unsigned x, unsigned y)
{
	int zeigen;
	int x1, y1;
	unsigned xk, yk, Farbe, xl, yl;

	zeigen = TRUE;
	x1 = L->XOff + (int)(x + Spieler.x) - (int)(L->Anzahl / 2);
	y1 = L->YOff + (int)(y + Spieler.y) - (int)(L->Anzahl / 2);
	if (!LvlCyclic) /* nicht zyklisch */
		zeigen = x1 >= 0 && x1 <= (int)LevelBreite
			&& y1 >= 0 && y1 <= (int)LevelHoehe;
	NormalKoords(x1, y1, &xl, &yl);
	if ((1<<0) & L->Art) /* Karte */
		zeigen = zeigen && LevelKarte & Level[xl][yl].Spezial;
	xk = L->RahmenX * 4 + 4 + x;
	yk = L->RahmenY * 4 + 4 + y;
	if (zeigen) {
		Farbe = Felder[Level[xl][yl].Feld].Spezial % 16;
		SetSpritePart(xk, yk, Farbe, &L->Sprite);
	} else
		SetSpritePart(xk, yk, 0, &SystemSprite[0]);
}

int Vision(unsigned Weite, unsigned Art, unsigned *ref_lx, unsigned *ref_ly)
{
#define lx (*ref_lx)
#define ly (*ref_ly)
#define MaxWeite 44

	unsigned xl, yl, RahmenBreite, m, mx, my, x, y;
	VisionLage L;
	BITSET mb;
	char ch;

	L.Art = Art;

	if (Weite > MaxWeite) Weite = MaxWeite;
	m = LevelBreite;
	if (m < LevelHoehe) m = LevelHoehe;
	if (!LvlCyclic) {
		if (Weite > m) Weite = m;
	} else
		if (Weite > m / 2) Weite = m / 2;

	RahmenBreite = Weite / 2 + 2;
	L.Anzahl = (RahmenBreite - 1) * 4;

	/* Was die magische Sicht zeigt, ist danach bekannt (Lew Palm,
	   2026-10-13) -- dieselben Felder, die ZeigeFeld malt. Die Karte
	   (Art 1) zeigt nur Bekanntes und macht nichts bekannt. */
	if (!((1<<0) & Art))
		for (x = 0; x < L.Anzahl; x++)
			for (y = 0; y < L.Anzahl; y++) {
				int x1 = (int)(x + Spieler.x) - (int)(L.Anzahl / 2);
				int y1 = (int)(y + Spieler.y) - (int)(L.Anzahl / 2);
				if (!LvlCyclic && (x1 < 0 || x1 > (int)LevelBreite
				                || y1 < 0 || y1 > (int)LevelHoehe))
					continue;
				NormalKoords(x1, y1, &xl, &yl);
				Level[xl][yl].Spezial |= LevelKarte;
			}

	/* Der Zauber (Art 2, ohne Verschieben) zeigt unter der neuen Grafik
	   HASCS IVs Karte, beschraenkt auf sein Quadrat; unter F1 und fuer
	   die Debugtaste, die einen Klick als Ziel will, Kirchners Legende. */
	if (NeueGrafik && ((1<<1) & Art)) {
		KarteQuadratZeigen((int)Spieler.x - (int)(L.Anzahl / 2),
		                   (int)Spieler.y - (int)(L.Anzahl / 2), L.Anzahl);
		return FALSE;
	}

	/*Sprite = SystemSprite[Art % 2 + 34];*/
	MapLegendSprite(Art, &L.Sprite);

	L.RahmenY = 11 - Weite / 4;
	L.RahmenX = 18 - Weite / 4;
	ReserveScreen(L.RahmenX, L.RahmenY,
		L.RahmenX + RahmenBreite, L.RahmenY + RahmenBreite);
	L.XOff = 0; L.YOff = 0;
	for (x = 0; x <= L.Anzahl-1; x++)
		for (y = 0; y <= L.Anzahl-1; y++)
			ZeigeFeld(&L, x, y);
	if ((1<<1) & Art) /* keine Verschiebung */
		WaitInput(&mx, &my, &mb, &ch, -1);
	else {
		do {
			WaitInput(&mx, &my, &mb, &ch, -1);
			if (mb) {
				x = mx / 16; y = my / 16;
				if (x == L.RahmenX && y >= L.RahmenY
				 && y <= L.RahmenY + RahmenBreite)
					ch = '4';
				else if (x == L.RahmenX + RahmenBreite && y >= L.RahmenY
					&& y <= L.RahmenY + RahmenBreite)
					ch = '6';
				else if (y == L.RahmenY && x >= L.RahmenX 
					&& x <= L.RahmenX + RahmenBreite)
					ch = '8';
				else if (y == L.RahmenY + RahmenBreite && x >= L.RahmenX
					&& x <= L.RahmenX + RahmenBreite)
					ch = '2';
			}
			if (ch == '6' || ch == '9' || ch == '3') {
				Copy(3, (L.RahmenX+1)*16+4, (L.RahmenY+1)*16,
					(RahmenBreite-1)*16-4, (RahmenBreite-1)*16,
					(L.RahmenX+1)*16, (L.RahmenY+1)*16);
				L.XOff++;
				for (x = 0; x <= L.Anzahl-1; x++)
					ZeigeFeld(&L, L.Anzahl-1, x);
			}
			if (ch == '1' || ch == '4' || ch == '7') {
				Copy(3, (L.RahmenX+1)*16, (L.RahmenY+1)*16,
					(RahmenBreite-1)*16-4, (RahmenBreite-1)*16,
					(L.RahmenX+1)*16+4, (L.RahmenY+1)*16);
				L.XOff--;
				for (x = 0; x <= L.Anzahl-1; x++)
					ZeigeFeld(&L, 0, x);
			}
			if (ch == '7' || ch == '8' || ch == '9') {
				Copy(3, (L.RahmenX+1)*16, (L.RahmenY+1)*16,
					(RahmenBreite-1)*16, (RahmenBreite-1)*16-4,
					(L.RahmenX+1)*16, (L.RahmenY+1)*16+4);
				L.YOff--;
				for (x = 0; x <= L.Anzahl-1; x++)
					ZeigeFeld(&L, x, 0);
			}
			if (ch == '1' || ch == '2' || ch == '3') {
				Copy(3, (L.RahmenX+1)*16, (L.RahmenY+1)*16+4,
					(RahmenBreite-1)*16, (RahmenBreite-1)*16-4,
					(L.RahmenX+1)*16, (L.RahmenY+1)*16);
				L.YOff++;
				for (x = 0; x <= L.Anzahl-1; x++)
					ZeigeFeld(&L, x, L.Anzahl-1);
			}
			NewXMin = L.RahmenX; NewYMin = L.RahmenY;
			NewXMax = L.RahmenX + RahmenBreite; NewYMax = L.RahmenY + RahmenBreite;
		} while (ch >= '1' && ch <= '9');
	}
	if (mb)
		if (mx >= (L.RahmenX+1)*16 && mx < (L.RahmenX+RahmenBreite-1) * 16
		 && my >= (L.RahmenY+1)*16 && my < (L.RahmenY+RahmenBreite-1) * 16)
		{
			mx = (mx - (L.RahmenX+1)*16) / 4;
			my = (my - (L.RahmenY+1)*16) / 4;
			NormalKoords((int)(Spieler.x+mx) - (int)(L.Anzahl / 2) + L.XOff,
				(int)(Spieler.y+my) - (int)(L.Anzahl / 2) + L.YOff, &lx, &ly);
			return TRUE;
		}
	return FALSE;
#undef lx
#undef ly
}

void Todeshauch(unsigned Weite, unsigned Wirkung)
{
	unsigned i, x, y, xl, yl; /*int b;*/
	for (x = MaxSichtweite-Weite; x <= MaxSichtweite+Weite; x++)
		for (y = MaxSichtweite-Weite; y <= MaxSichtweite+Weite; y++)
			InvertSicht(x, y);
	WaitTime(0);
	for (x = MaxSichtweite-Weite; x <= MaxSichtweite+Weite; x++)
		for (y = MaxSichtweite-Weite; y <= MaxSichtweite+Weite; y++) {
			SichtLevelUmrechnung(x, y, &xl, &yl);
			if (LevelMonster & Level[xl][yl].Spezial) {
				i = FindMonster(xl, yl);
				if (MonsterImmun & ~Monster[i].Spezial)
					/*b =*/ HitMonsterArt(&Monster[i], W6(Wirkung), ZahlMagie);
			}
		}
	/* Zurueckgedreht -- und der Farbebene zurueckgegeben. InvertFeld
	   nimmt die Kachel heraus und legt sie nicht von selbst zurueck;
	   ohne SetOldSprite bleibt der ganze Umkreis als heller,
	   unbeleuchteter Fleck stehen. */
	for (x = MaxSichtweite-Weite; x <= MaxSichtweite+Weite; x++)
		for (y = MaxSichtweite-Weite; y <= MaxSichtweite+Weite; y++) {
			InvertSicht(x, y);
			SetOldSprite(x, y);
		}
}

void Erweckung(unsigned NeuerStatus)
{
	unsigned i, nummer, min, Entfernung;
	nummer = 0; i = 1; min = UINT_MAX;
	while (i <= AnzahlMonster) {
		if (Monster[i].Status == 0) {
			Entfernung = ABS((int)Spieler.x - (int)Monster[i].x)
				+ ABS((int)Spieler.y - (int)Monster[i].y);
			if (Entfernung < min) {
				min = Entfernung;
				nummer = i;
			}
		}
		i++;
	}
	if (nummer != 0)
		Monster[nummer].Status = NeuerStatus;
}


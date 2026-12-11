/* Graphics module */
#include "compat.h"
#include <stdlib.h>
#include <arpa/inet.h> /* byte order htons() ntohs()*/
#include <stdio.h>
#include <assert.h>
#include <png.h>
#include "Charset.h"
#include "Font.h"
#include "Graphics.h"
#include "Global.h"

#include "System.h"

/* Definitions of the globals Graphics.h declares.
 * Every header declares these extern; this is where they live. */
SpriteArrayType FelderSprite, MonsterSprite, SystemSprite, GegenSprite;
void (*SetSprite)(unsigned, unsigned, SpriteType*);
void (*SetChar)(unsigned, unsigned, unsigned);  /* ein Codepoint */
void (*SetSpritePart)(unsigned, unsigned, unsigned, SpriteType*);
int HasColorSprites;
unsigned ColorSpriteScale;
unsigned ColorSpriteLoadCount;
unsigned ColorSpriteGeneration;
/* Die neue Darstellung oder das Original (F1, im Spiel auch o): ohne sie
   gibt es keine Ersatzbilder und keine TrueType-Schrift, nur Kirchners
   schwarz-weisse Pixel. Umgeschaltet wird mit SchriftQuelleWechseln. */
int NeueGrafik = 1;


#define Black ((1<<0)|(1<<1)|(1<<2)|(1<<3)|(1<<4)|(1<<5)|(1<<6)|(1<<7) \
	|(1<<8)|(1<<9)|(1<<10)|(1<<11)|(1<<12)|(1<<13)|(1<<14)|(1<<15))

static uint16_t Bildschirm[16000]; /* virtueller Bildschirm */
static uint16_t mask[4] = {
	(1<<15)|(1<<14)|(1<<13)|(1<<12),
	(1<<11)|(1<<10)|(1<< 9)|(1<< 8),
	(1<< 7)|(1<< 6)|(1<< 5)|(1<< 4),
	(1<< 3)|(1<< 2)|(1<< 1)|(1<< 0)
};

/* --- TileMap: tracks which sprite is at each tile position ----------- */
/* bank: 0=felder, 1=monster, 2=system, 3=gegen, -1=mono/text */
/* Welcher Codepoint in welcher Textzelle steht -- achtzig Spalten zu acht
   Pixeln, fuenfundzwanzig Zeilen zu sechzehn. Das Mono-Bild traegt nur
   Pixel, und die hochzuskalieren gibt Kloetzchen; wer den Text in der
   Zielaufloesung neu setzen will, muss wissen, *was* dort steht. Diese
   Ebene sagt es. 0 heisst: in dieser Zelle steht kein Zeichen. */
static unsigned TextMap[TextRasterBreite][TextRasterHoehe];
static unsigned char UmgedrehtMap[TextRasterBreite][TextRasterHoehe];

static TileInfo TileMap[RasterBreite][RasterHoehe];

/* Die zwei Leinwaende (Graphics.h): der alte Schirm, und die des offenen
 * Fensters.
 *
 * Jede Operation unten ist *einmal* in Koordinaten des alten Schirms
 * geschrieben und wird auf jede Leinwand angewandt, die sie trifft; was
 * neben einer Leinwand liegt, faellt auf ihr einfach weg (LwWort,
 * LwZelle, LwKachel). So kann die Fensterleinwand nicht anders gerechnet
 * werden als der Schirm -- und BuchfuehrungPruefen haelt nach, dass sie
 * es auch nicht wird. */
static LeinwandTyp Schirm = {
	RasterBreite, RasterHoehe, 0, 0, Bildschirm,
	&TextMap[0][0], &UmgedrehtMap[0][0], &TileMap[0][0]
};
static LeinwandTyp FensterLw;
static int FensterLwOffen;
int AltschirmBeschreiben = 0;

const LeinwandTyp *SchirmLeinwand(void) { return &Schirm; }
const LeinwandTyp *FensterLeinwand(void)
{
	return FensterLwOffen ? &FensterLw : NULL;
}

/* Das Wort, das die Punkte wx*16 .. wx*16+15 der Zeile py traegt -- in
   Koordinaten des alten Schirms; NULL, wo L dort nicht liegt. */
static uint16_t *LwWort(const LeinwandTyp *L, int wx, int py)
{
	int lx = wx - (int)L->ox, ly = py - (int)(L->oy * KachelKante);
	if (lx < 0 || ly < 0 || lx >= (int)L->b || ly >= (int)(L->h * KachelKante))
		return NULL;
	return &L->pix[(unsigned)ly * L->b + (unsigned)lx];
}

/* Dasselbe fuer ein Byte, acht Punkte ab bx*8. Die Worte liegen
   Big-Endian, das erste Byte ist die linke Haelfte. */
static unsigned char *LwByte(const LeinwandTyp *L, int bx, int py)
{
	uint16_t *w = LwWort(L, bx / 2, py);
	return w ? (unsigned char *)w + (bx % 2) : NULL;
}

/* Die Zelle (zx,zy) des alten Schirms auf L: ihr Index, -1 daneben. */
static int LwZelle(const LeinwandTyp *L, int zx, int zy)
{
	int lx = zx - (int)(L->ox * ZeichenJeKachelX);
	int ly = zy - (int)(L->oy * ZeichenJeKachelY);
	if (lx < 0 || ly < 0 || lx >= (int)LeinwandZellenX(L)
	 || ly >= (int)LeinwandZellenY(L))
		return -1;
	return lx * (int)LeinwandZellenY(L) + ly;
}

/* Woher eine Kopie auf L ihre Quelle liest: von L selbst, wo die Quelle
   darauf liegt, sonst vom Schirm -- der traegt alles. */
static const LeinwandTyp *QuelleFuer(const LeinwandTyp *L, int zx, int zy)
{
	return LwZelle(L, zx, zy) >= 0 ? L : &Schirm;
}

static TileInfo *LwKachel(const LeinwandTyp *L, int tx, int ty)
{
	int lx = tx - (int)L->ox, ly = ty - (int)L->oy;
	if (lx < 0 || ly < 0 || lx >= (int)L->b || ly >= (int)L->h) return NULL;
	return &L->kachel[(unsigned)lx * L->h + (unsigned)ly];
}

int LeinwandPunkt(const LeinwandTyp *l, unsigned px, unsigned py)
{
	if (!l || px >= l->b * KachelKante || py >= l->h * KachelKante) return 0;
	return (ntohs(l->pix[py * l->b + px / 16]) >> (15 - px % 16)) & 1;
}

/* Die Leinwaende, auf die eine Operation wirkt: die des Fensters, solange
   eins offen ist, und der Schirm immer -- in dieser Reihenfolge, weil
   die Fensterleinwand, wo eine Quelle neben ihr liegt, vom Schirm liest,
   und der muss dann noch der alte sein. */
#define JEDE_LEINWAND(L) \
	for (LeinwandTyp *L = FensterLwOffen ? &FensterLw \
	                    : AltschirmBeschreiben ? &Schirm : NULL; L; \
	     L = L == &FensterLw && AltschirmBeschreiben ? &Schirm : NULL)

/* Was neben jeder Leinwand landet: geschrieben, aber von keinem Fenster
   getragen und nicht in den alten Schirm, weil das Spiel ihn nicht
   beschreibt. Im Spiel soll das nicht vorkommen -- was gezeichnet wird,
   gehoert in ein Fenster; alles andere kommt aus seinem Modell. */
unsigned long InsLeereGeschrieben;

static void Ziel(int x1, int y1, int x2, int y2)
{
	if (AltschirmBeschreiben) return;
	if (FensterLwOffen
	 && x2 >= (int)FensterLw.ox && x1 < (int)(FensterLw.ox + FensterLw.b)
	 && y2 >= (int)FensterLw.oy && y1 < (int)(FensterLw.oy + FensterLw.h))
		return;
	InsLeereGeschrieben++;
}

void FensterLeinwandSchliessen(void)
{
	free(FensterLw.pix);
	free(FensterLw.text);
	free(FensterLw.umgedreht);
	free(FensterLw.kachel);
	memset(&FensterLw, 0, sizeof FensterLw);
	FensterLwOffen = 0;
}

unsigned long FensterGeoeffnet;

void FensterLeinwandOeffnen(unsigned x1, unsigned y1, unsigned x2, unsigned y2)
{
	unsigned i, n;
	FensterLeinwandSchliessen();
	FensterGeoeffnet++;
	if (x2 >= RasterBreite) x2 = RasterBreite - 1;
	if (y2 >= RasterHoehe) y2 = RasterHoehe - 1;
	if (x1 > x2 || y1 > y2) return;
	FensterLw.b = x2 - x1 + 1;
	FensterLw.h = y2 - y1 + 1;
	FensterLw.ox = x1;
	FensterLw.oy = y1;
	n = LeinwandZellenX(&FensterLw) * LeinwandZellenY(&FensterLw);
	FensterLw.pix = calloc((size_t)FensterLw.b * FensterLw.h * KachelKante,
	                       sizeof *FensterLw.pix);
	FensterLw.text = calloc(n, sizeof *FensterLw.text);
	FensterLw.umgedreht = calloc(n, 1);
	FensterLw.kachel = malloc((size_t)FensterLw.b * FensterLw.h
	                          * sizeof *FensterLw.kachel);
	if (!FensterLw.pix || !FensterLw.text || !FensterLw.umgedreht
	 || !FensterLw.kachel) {
		FensterLeinwandSchliessen();
		Error("Kein Speicher fuer die Leinwand eines Fensters", 1);
		return;
	}
	for (i = 0; i < FensterLw.b * FensterLw.h; i++)
		FensterLw.kachel[i] = (TileInfo){-1, 0};
	FensterLw.marke = 0;
	FensterLwOffen = 1;
}

void FensterMarkieren(unsigned x1, unsigned y, unsigned x2)
{
	if (!FensterLwOffen || x1 > x2 || x1 < FensterLw.ox || y < FensterLw.oy
	 || x2 >= FensterLw.ox + FensterLw.b || y >= FensterLw.oy + FensterLw.h)
		return;
	FensterLw.marke = 1;
	FensterLw.markeX1 = x1 - FensterLw.ox;
	FensterLw.markeX2 = x2 - FensterLw.ox;
	FensterLw.markeY = y - FensterLw.oy;
	BildGeaendert();
}

void FensterMarkeWeg(void)
{
	if (FensterLw.marke) BildGeaendert();
	FensterLw.marke = 0;
}

static TileInfo KachelVon(const SpriteType *sprite)
{
	if (sprite >= (SpriteType*)FelderSprite &&
	    sprite < (SpriteType*)FelderSprite + MaxSprites)
		return (TileInfo){0, (int)(sprite - (SpriteType*)FelderSprite)};
	if (sprite >= (SpriteType*)MonsterSprite &&
	    sprite < (SpriteType*)MonsterSprite + MaxSprites)
		return (TileInfo){1, (int)(sprite - (SpriteType*)MonsterSprite)};
	if (sprite >= (SpriteType*)SystemSprite &&
	    sprite < (SpriteType*)SystemSprite + MaxSprites)
		return (TileInfo){2, (int)(sprite - (SpriteType*)SystemSprite)};
	if (sprite >= (SpriteType*)GegenSprite &&
	    sprite < (SpriteType*)GegenSprite + MaxSprites)
		return (TileInfo){3, (int)(sprite - (SpriteType*)GegenSprite)};
	return (TileInfo){-1, 0};
}

/* Eine Kachel deckt ZeichenJeKachelX mal ZeichenJeKachelY Textzellen zu
   -- was dort stand, steht nicht mehr da, auch nicht umgedreht. */
static void RecordTile(LeinwandTyp *L, unsigned x, unsigned y, SpriteType *sprite)
{
	TileInfo *k = LwKachel(L, (int)x, (int)y);
	unsigned cx, cy;
	if (!k) return;
	*k = KachelVon(sprite);
	for (cy = 0; cy < ZeichenJeKachelY; cy++)
		for (cx = 0; cx < ZeichenJeKachelX; cx++) {
			int i = LwZelle(L, (int)(x * ZeichenJeKachelX + cx),
			                (int)(y * ZeichenJeKachelY + cy));
			if (i >= 0) { L->text[i] = 0; L->umgedreht[i] = 0; }
		}
}

static void InvalidateTile(LeinwandTyp *L, unsigned x, unsigned y)
{
	TileInfo *k = LwKachel(L, (int)x, (int)y);
	if (k) *k = (TileInfo){-1, 0};
}

static void Schmutzig(unsigned x1, unsigned y1, unsigned x2, unsigned y2)
{
	if (NewXMin > x1) NewXMin = x1;
	if (NewYMin > y1) NewYMin = y1;
	if (NewXMax < x2) NewXMax = x2;
	if (NewYMax < y2) NewYMax = y2;
	assert(NewXMin < 640/16 && NewXMax < 640/16
		&& NewYMin < RasterHoehe && NewYMax < RasterHoehe
		&& NewXMin <= NewXMax && NewYMin <= NewYMax);
}

/* Das Bild hat sich geaendert, auch wenn nichts in eine Leinwand
   geschrieben wurde: die Warteschleife zeigt ein neues erst, wenn etwas
   schmutzig ist (WaitInput). Die Welt und die Anzeige kommen aus ihren
   Modellen (PLAN-UI L5); wer sie aendert, sagt es hier. */
void BildGeaendert(void)
{
	NewXMin = 0; NewYMin = 0;
	NewXMax = RasterBreite - 1; NewYMax = RasterHoehe - 1;
}

/* Setzt ein 16 x 16 Sprite auf Monochrombildschirm */
static void SetMonoSprite(unsigned x,unsigned y, SpriteType *ref_Sprite)
{
	unsigned j;
	assert(x<RasterBreite && y < RasterHoehe);
	Ziel((int)x, (int)y, (int)x, (int)y);
	JEDE_LEINWAND(L) {
		if (!LwKachel(L, (int)x, (int)y)) continue;
		for (j = 0; j <= 15; j++)
			*LwWort(L, (int)x, (int)(y * 16 + j)) = htons((*ref_Sprite)[j]);
		RecordTile(L, x, y, ref_Sprite);
	}
	Schmutzig(x, y, x, y);
}


/* Das Bitmuster eines Zeichens: acht Pixel breit, sechzehn hoch, eine
 * Zeile je Byte.
 *
 * Die Quelle ist hier gebuendelt, damit sie austauschbar ist. Heute liegt
 * sie in GegenSprite -- dem eingebauten Satz, den das Spiel beim Laden
 * ueberschreiben darf -- und wird mit einem Byte der Atari-Codepage
 * indiziert, zwei Zeichen je Sprite. Deshalb steht die Rueckrechnung vom
 * Codepoint genau hier und nicht in der Textausgabe: sie gehoert zur
 * Beschaffung des Bildes, nicht zum Schreiben eines Zeichens, und mit
 * einer Quelle, die Codepoints kennt, faellt sie weg. */
/* Die Textebene, fuer den Bildaufbau in hoher Aufloesung. */
/* Die Regel hinter TextRasterBreite/TextRasterHoehe, pruefbar gemacht.
 *
 * Die Aussage ist nicht "teile durch acht", sondern: eine Zeichenzelle
 * muss das Bild genau teilen. Eine angebrochene Zelle am Rand waere eine
 * Zelle, in der die Textebene ein Zeichen behauptet, das im Bild nur zur
 * Haelfte steht -- und TextHiResUeberlagern setzte es in der
 * Zielaufloesung ueber den Bildrand hinaus neu. */
int TextRasterFuerLayout(unsigned bildbreite, unsigned bildhoehe,
                         unsigned zeichenbreite, unsigned zeichenhoehe,
                         unsigned *spalten, unsigned *zeilen)
{
	if (zeichenbreite == 0 || zeichenhoehe == 0) return 0;
	if (bildbreite % zeichenbreite) return 0;
	if (bildhoehe % zeichenhoehe) return 0;
	if (spalten) *spalten = bildbreite / zeichenbreite;
	if (zeilen)  *zeilen  = bildhoehe / zeichenhoehe;
	return 1;
}

unsigned ZeichenJeKachel(unsigned kachelkante, unsigned zeichenkante)
{
	if (zeichenkante == 0 || kachelkante % zeichenkante) return 0;
	return kachelkante / zeichenkante;
}

const unsigned *GetTextMap(void)
{
	return &TextMap[0][0];
}

const unsigned char *GlyphFor(unsigned cp)
{
	static unsigned char zeile[16];
	unsigned char ch;
	unsigned h;
	const unsigned char *aus_schrift = NeueGrafik ? FontGlyph(cp) : NULL;

	/* Eine geladene Schrift kennt jeden Codepoint und geht vor. Ohne sie
	   -- oder fuer ein Zeichen, das sie nicht hat -- bleibt der alte Weg
	   ueber die Sprite-Bank, und die Engine sieht aus wie vorher. */
	if (aus_schrift) return aus_schrift;

	ch = AtariByteFor(cp);
	if (ch == 0) ch = '?';   /* die Codepage kennt es nicht */
	for (h = 0; h < 16; h++)
		zeile[h] = (unsigned char)(ch % 2
			? (GegenSprite[ch / 2][h] & 0x00ff)
			: (GegenSprite[ch / 2][h] >> 8));
	return zeile;
}

static void SetMonoChar(unsigned x,unsigned y, unsigned cp)
{
	unsigned h;
	const unsigned char *g = GlyphFor(cp);
	assert(x<TextRasterBreite && y < TextRasterHoehe);
	Ziel((int)(x / ZeichenJeKachelX), (int)(y / ZeichenJeKachelY),
	     (int)(x / ZeichenJeKachelX), (int)(y / ZeichenJeKachelY));
	JEDE_LEINWAND(L) {
		int i = LwZelle(L, (int)x, (int)y);
		if (i < 0) continue;
		L->text[i] = cp;
		L->umgedreht[i] = 0;
		for (h = 0; h <= 15; h++)
			*LwByte(L, (int)x, (int)(y * ZeichenHoehe + h)) = g[h];
		InvalidateTile(L, x / ZeichenJeKachelX, y / ZeichenJeKachelY);
	}
	Schmutzig(x / ZeichenJeKachelX, y / ZeichenJeKachelY,
	          x / ZeichenJeKachelX, y / ZeichenJeKachelY);
}

/* Zwischen neuer Darstellung und Original wechseln, und was schon an
 * Schrift auf dem Schirm steht, in der anderen Schrift neu setzen.
 *
 * Ein Menue wird nicht neu gezeichnet, nur weil die Darstellung wechselt
 * -- also setzt der Wechsel jede Zelle neu, die die Textebene kennt.
 * Aber nur, wenn ihre Pixel noch genau das alte Zeichen sind oder, bei
 * einer umgedrehten Zelle, dessen Umkehrung: was inzwischen darueber
 * gemalt wurde, gehoert nicht der Schrift und bleibt, wie es ist. */
static void SchriftWechselnAuf(LeinwandTyp *L, int neu,
                               unsigned char (*alt)[16])
{
	unsigned zx, zy, h, nx = LeinwandZellenX(L), ny = LeinwandZellenY(L);
	(void)neu;
	for (zx = 0; zx < nx; zx++)
		for (zy = 0; zy < ny; zy++) {
			unsigned i = zx * ny + zy;
			int gx = (int)(L->ox * ZeichenJeKachelX + zx);
			int gy = (int)(L->oy * ZeichenJeKachelY + zy);
			unsigned char kehr = L->umgedreht[i] ? 0xFF : 0x00;
			const unsigned char *g;
			if (!L->text[i]) continue;
			for (h = 0; h < 16; h++)
				if (*LwByte(L, gx, gy * ZeichenHoehe + (int)h)
				    != (unsigned char)(alt[i][h] ^ kehr)) break;
			if (h < 16) continue;
			g = GlyphFor(L->text[i]);
			for (h = 0; h < 16; h++)
				*LwByte(L, gx, gy * ZeichenHoehe + (int)h) =
					(unsigned char)(g[h] ^ kehr);
		}
}

void SchriftQuelleWechseln(int neu)
{
	unsigned char (*alt[2])[16] = {NULL, NULL};
	int k;

	if (!neu == !NeueGrafik) return;
	k = 0;
	JEDE_LEINWAND(L) {
		unsigned i, n = LeinwandZellenX(L) * LeinwandZellenY(L);
		alt[k] = malloc((size_t)n * 16);
		if (alt[k])
			for (i = 0; i < n; i++)
				if (L->text[i]) memcpy(alt[k][i], GlyphFor(L->text[i]), 16);
		k++;
	}
	NeueGrafik = neu ? 1 : 0;
	ColorSpriteGeneration++;
	k = 0;
	JEDE_LEINWAND(L) {
		if (alt[k]) SchriftWechselnAuf(L, neu, alt[k]);
		free(alt[k]);
		k++;
	}
	/* Das ganze Bild ist neu: die Ersatzbilder fallen weg oder kommen
	   zurueck, und das auf jeder Kachel -- also ist alles schmutzig.
	 *
	 * Nur schmutzig, *nicht* InvalidateTile. Das hiess hier frueher
	 * beides, aber InvalidateTile sagt etwas anderes: "auf dieser
	 * Kachel steht nicht mehr ihr Bild" (InvertFeld). Solche Kacheln
	 * malt ComposeFrame aus der Mono-Ebene ueber die Kachelebene
	 * (Pitfall 60), und die Farbebene weiss nicht mehr, welches Bild
	 * dort steht. Nach dem Zurueckschalten stand so die ganze Welt
	 * schwarz-weiss da und wurde erst beim Laufen Kachel fuer Kachel
	 * farbig (Lew Palm, 2026-10-07). */
	NewXMin = 0; NewYMin = 0; NewXMax = 640/16 - 1; NewYMax = RasterHoehe - 1;
}

static void SetMonoSpritePart(unsigned x,unsigned y,unsigned f, SpriteType *ref_Sprite)
{
#define Sprite (*ref_Sprite)
	register unsigned i,j;
	register uint16_t m;
	unsigned z[4];
	assert(x<640/4 && y < 400/4);
	j = f / 4 * 4;
	for (i = 0; i <= 3; i++) {
		switch (f % 4) {
		case 0 : z[i] = Sprite[j + i] / 4096 % 16; break;
		case 1 : z[i] = Sprite[j + i] / 256 % 16; break;
		case 2 : z[i] = Sprite[j + i] / 16 % 16; break;
		case 3 : z[i] = Sprite[j + i] % 16; break;
		}
		switch (x % 4) {
		case 0 : z[i] = z[i] * 4096; break;
		case 1 : z[i] = z[i] * 256; break;
		case 2 : z[i] = z[i] * 16; break;
		}
	}
	m = mask[x % 4];
	Ziel((int)(x / 4), (int)(y / 4), (int)(x / 4), (int)(y / 4));
	JEDE_LEINWAND(L) {
		if (!LwKachel(L, (int)(x / 4), (int)(y / 4))) continue;
		for (i = 0; i <= 3; i++) {
			uint16_t *w = LwWort(L, (int)(x / 4), (int)(y * 4 + i));
			*w = htons((ntohs(*w) & ~m) | z[i]);
		}
		/* Ein Viertel einer Kachel ist trotzdem eine andere Kachel. */
		InvalidateTile(L, x / 4, y / 4);
	}
#undef Sprite
}



void EditSprite(SpriteType *ref_Sprite, unsigned x,unsigned y,unsigned c)
{
#define Sprite (*ref_Sprite)
	/* setzt Punkt x,y im Sprite auf Farbe c */
	if (c == 0)
		Sprite[y] &= ~(1<<(15 - x));
	else
		Sprite[y] |= 1<<(15 - x);
#undef Sprite
}


unsigned GetSprite(SpriteType Sprite, unsigned x, unsigned y)
{
	/* ermittelt Farbe des Punktes x, y im Sprite */
	unsigned c;
	if ((1<<(15 - x)) & Sprite[y])
		c = 1;
	else
		c = 0;
	return c;
}


void InvertFeld(unsigned x, unsigned y)
{
	unsigned j, cx, cy;

	assert(x<RasterBreite && y < RasterHoehe);
	Ziel((int)x, (int)y, (int)x, (int)y);
	JEDE_LEINWAND(L) {
		if (!LwKachel(L, (int)x, (int)y)) continue;
		/* The pixels are about to stop being the sprite the tile map
		   says they are, and the colour layer paints from that map.
		   Without this it painted the glyph back the right way up on
		   top of the inverted bar -- black letters on a black field,
		   which is exactly what the sound switch in the system menu
		   looked like to a player while a monochrome framebuffer dump
		   showed it perfectly white on black. */
		InvalidateTile(L, x, y);
		/* Die Zeichen darauf stehen jetzt umgedreht -- und das ist
		   eine Aussage, keine Vermutung aus den Pixeln. */
		for (cy = 0; cy < ZeichenJeKachelY; cy++)
			for (cx = 0; cx < ZeichenJeKachelX; cx++) {
				int i = LwZelle(L, (int)(x * ZeichenJeKachelX + cx),
				                (int)(y * ZeichenJeKachelY + cy));
				if (i >= 0) L->umgedreht[i] ^= 1;
			}
		for (j = 0; j <= 15; j++) {
			uint16_t *w = LwWort(L, (int)x, (int)(y * 16 + j));
			*w = ~*w;
		}
	}
	Schmutzig(x, y, x, y);
}

/* Die Kacheln, die ein Pixelrechteck beruehrt, zeigen auf L nicht mehr
 * ihr Bild.
 *
 * Was Copy() an eine Stelle schreibt, ist dort nicht mehr das Bild, das
 * die Kachelbuchfuehrung nennt -- Pixelmasse, wie Copy() sie fuehrt.
 * ScrollUp tat das schon immer, Copy() nicht: ein HASCS-I/II-Dialog
 * schiebt sein Fenster damit Zeile um Zeile hoch, und fuer die
 * geschobenen Zeilen stand weiter das leere Systembild darin, mit dem
 * ReserveScreen das Fenster geleert hatte. Solange das Fenster aus dem
 * alten Schirm kam, sah das niemand; neu gesetzt (L3) war es leer --
 * gemeldet aus Das Taschentuch. */
static void KachelnUngueltigPixel(LeinwandTyp *L, int x, int y, int w, int h)
{
	int tx, ty, tx2, ty2;
	if (w <= 0 || h <= 0) return;
	tx = x / KachelKante; ty = y / KachelKante;
	tx2 = (x + w - 1) / KachelKante; ty2 = (y + h - 1) / KachelKante;
	if (tx < 0) tx = 0;
	if (ty < 0) ty = 0;
	for (; ty <= ty2 && ty < RasterHoehe; ty++) {
		int k;
		for (k = tx; k <= tx2 && k < RasterBreite; k++)
			InvalidateTile(L, (unsigned)k, (unsigned)ty);
	}
}

/* Eine Linie zieht durch die Kacheln, auf denen sie liegt: dort steht
   danach nicht mehr das Bild, das die Kachelkarte nennt. Ohne das zeigte
   ein neu gesetztes Fenster einen Knopf ohne Rand (siehe
   KachelnUngueltigPixel). */
static void HorzLine(unsigned x, unsigned y, unsigned w)
{
	assert(x<BildBreite && y < BildHoehe && x+w<=BildBreite);
	Ziel((int)(x / 16), (int)(y / 16), (int)((x + w - 1) / 16), (int)(y / 16));
	JEDE_LEINWAND(L) {
		unsigned px;
		KachelnUngueltigPixel(L, (int)x, (int)y, (int)w, 1);
		for (px = x; px < x + w; px++) {
			uint16_t *wo = LwWort(L, (int)(px / 16), (int)y);
			if (wo) *wo = htons(ntohs(*wo) | (1 << (15 - px % 16)));
		}
	}
}

static void VertLine(unsigned x, unsigned y, unsigned h)
{
	unsigned m;
	assert(x<BildBreite && y < BildHoehe && y+h<=BildHoehe);
	m = 1<<(15 - x % 16);
	Ziel((int)(x / 16), (int)(y / 16), (int)(x / 16), (int)((y + h - 1) / 16));
	JEDE_LEINWAND(L) {
		unsigned py;
		KachelnUngueltigPixel(L, (int)x, (int)y, 1, (int)h);
		for (py = y; py < y + h; py++) {
			uint16_t *wo = LwWort(L, (int)(x / 16), (int)py);
			if (wo) *wo = htons(ntohs(*wo) | m);
		}
	}
}

void OutlineBar(unsigned x1, unsigned y1, unsigned x2, unsigned y2)
{
	assert(x1<RasterBreite && y1 < RasterHoehe
	    && x2<RasterBreite && y2 <RasterHoehe);
	HorzLine(x1 * 16, y1 * 16, (x2 - x1 + 1) * 16);
	HorzLine(x1 * 16, y2 * 16 + 15, (x2 - x1 + 1) * 16);
	VertLine(x1 * 16, y1 * 16, (y2 - y1 + 1) * 16);
	VertLine(x2 * 16 + 15, y1 * 16, (y2 - y1 + 1) * 16);
	Schmutzig(x1, y1, x2, y2);
}

void DOutlineBar(unsigned x1, unsigned y1, unsigned x2, unsigned y2)
{
	assert(x1<RasterBreite && y1 < RasterHoehe
	    && x2<RasterBreite && y2 <RasterHoehe);
	HorzLine(x1 * 16, y1 * 16, (x2 - x1 + 1) * 16);
	HorzLine(x1 * 16, y2 * 16 + 15, (x2 - x1 + 1) * 16);
	VertLine(x1 * 16, y1 * 16, (y2 - y1 + 1) * 16);
	VertLine(x2 * 16 + 15, y1 * 16, (y2 - y1 + 1) * 16);
	HorzLine(x1 * 16, y1 * 16 - 1, (x2 - x1 + 1) * 16);
	HorzLine(x1 * 16, y2 * 16 + 16, (x2 - x1 + 1) * 16);
	VertLine(x1 * 16 - 1, y1 * 16, (y2 - y1 + 1) * 16);
	VertLine(x2 * 16 + 16, y1 * 16, (y2 - y1 + 1) * 16);
	Schmutzig(x1 - 1, y1 - 1, x2 + 1, y2 + 1);
}

unsigned SetSpriteMode(unsigned mode)
{
	return 0; /* Modus ersetzen */
}


/* Die Textebene folgt dem Bild.
 *
 * Sie sagt, welcher Codepoint in welcher Zelle steht, und der Bildaufbau
 * setzt daraus den Text in der Zielaufloesung neu. Jede Veraenderung am
 * Bildspeicher, die nicht durch SetChar laeuft -- scrollen, fuellen,
 * kopieren --, muss sie deshalb mitnehmen. Sonst steht der Text zweimal
 * da: einmal als hochskalierte Kloetzchen an der neuen Stelle, einmal
 * sauber gesetzt an der alten. Genau so sahen die Zeilen im
 * Textfenster aus, das nach jeder Ausgabe hochscrollt. */
static void TextMapLoeschen(LeinwandTyp *L, unsigned zx, unsigned zy,
                            unsigned zw, unsigned zh)
{
	unsigned x, y;
	for (y = zy; y < zy + zh && y < TextRasterHoehe; y++)
		for (x = zx; x < zx + zw && x < TextRasterBreite; x++) {
			int i = LwZelle(L, (int)x, (int)y);
			if (i >= 0) { L->text[i] = 0; L->umgedreht[i] = 0; }
		}
}

void ScrollUp(unsigned x, unsigned y, unsigned w, unsigned h)
{
	assert(x<RasterBreite && y < RasterHoehe
	    && x+w<=RasterBreite && y+h <=RasterHoehe);
	Ziel((int)x, (int)y, (int)(x + w - 1), (int)(y + h - 1));
	JEDE_LEINWAND(L) {
		unsigned k, j, i;
		/* h - 1 Zeilen hochschieben, die unterste loeschen */
		for (k = 0; k < h; k++)
			for (j = 0; j <= 15; j++)
				for (i = 0; i < w; i++) {
					int py = (int)((y + k) * 16 + j);
					uint16_t *z = LwWort(L, (int)(x + i), py);
					uint16_t *q = NULL;
					if (!z) continue;
					if (k + 1 < h) {
						q = LwWort(L, (int)(x + i), py + 16);
						if (!q) q = LwWort(&Schirm, (int)(x + i), py + 16);
					}
					*z = q ? *q : 0;
				}
		/* Die Textebene genauso hochschieben. x und w zaehlen Kacheln
		   zu sechzehn Pixeln, die Ebene Zellen zu acht -- daher das
		   Doppelte. */
		{
			unsigned zx = ZeichenJeKachelX * x, zw = ZeichenJeKachelX * w;
			unsigned cx, cy;
			for (cy = y; cy + 1 < y + h && cy + 1 < TextRasterHoehe; cy++)
				for (cx = zx; cx < zx + zw && cx < TextRasterBreite; cx++) {
					int a = LwZelle(L, (int)cx, (int)cy);
					const LeinwandTyp *Q = QuelleFuer(L, (int)cx, (int)cy + 1);
					int b = LwZelle(Q, (int)cx, (int)cy + 1);
					if (a < 0) continue;
					L->text[a] = b >= 0 ? Q->text[b] : 0;
					L->umgedreht[a] = b >= 0 ? Q->umgedreht[b] : 0;
				}
			if (y + h - 1 < TextRasterHoehe)
				TextMapLoeschen(L, zx, y + h - 1, zw, 1);
		}
		for (unsigned tx = x; tx < x + w; tx++)
			for (unsigned ty = y; ty < y + h; ty++)
				InvalidateTile(L, tx, ty);
	}
	Schmutzig(x, y, x + w - 1, y + h - 1);
}

/* Was ein Bild uebermalt, steht in der Ebene nicht mehr -- Pixelmasse,
   wie Copy() sie fuehrt. */
static void TextEbeneLoeschenPixel(LeinwandTyp *L, int x, int y, int w, int h)
{
	int zx = x / 8, zy = y / 16;
	int zx2 = (x + w + 7) / 8, zy2 = (y + h + 15) / 16;
	if (w <= 0 || h <= 0) return;
	if (zx < 0) zx = 0;
	if (zy < 0) zy = 0;
	if (zx2 > zx && zy2 > zy)
		TextMapLoeschen(L, (unsigned)zx, (unsigned)zy,
		                (unsigned)(zx2 - zx), (unsigned)(zy2 - zy));
}

/* Die Textebene einer Kopie des Bildspeichers nachfuehren.
 *
 * Copy() rechnet in Pixeln; die Ebene kennt Zellen zu acht mal sechzehn.
 * Deckt sich die Kopie mit dem Zellenraster, wandern die Zellen mit --
 * so schieben die HASCS-I/II-Dialoge ihr Fenster um genau eine Textzeile
 * hoch. Deckt sie sich nicht, steht an der Zielstelle kein ganzes Zeichen
 * mehr, und die Ebene darf dort nichts mehr behaupten. */
static void TextEbeneKopieren(LeinwandTyp *L, int sx, int sy, int w, int h,
                              int dx, int dy)
{
	int zw, zh, i, j;
	static unsigned tmp[TextRasterBreite][TextRasterHoehe];
	static unsigned char tmpu[TextRasterBreite][TextRasterHoehe];

	if (w <= 0 || h <= 0) return;

	if ((sx % ZeichenBreite) || (dx % ZeichenBreite) || (w % ZeichenBreite)
	 || (sy % ZeichenHoehe) || (dy % ZeichenHoehe) || (h % ZeichenHoehe)) {
		TextEbeneLoeschenPixel(L, dx, dy, w, h);
		return;
	}
	zw = w / ZeichenBreite; zh = h / ZeichenHoehe;
	if (zw > TextRasterBreite) zw = TextRasterBreite;   /* tmp ist so gross wie die Ebene */
	if (zh > TextRasterHoehe) zh = TextRasterHoehe;
	/* Erst lesen, dann schreiben -- Quelle und Ziel duerfen sich decken. */
	for (j = 0; j < zh; j++)
		for (i = 0; i < zw; i++) {
			int qx = sx / (int)ZeichenBreite + i, qy = sy / (int)ZeichenHoehe + j;
			const LeinwandTyp *Q = QuelleFuer(L, qx, qy);
			int k = LwZelle(Q, qx, qy);
			tmp[i][j] = k >= 0 ? Q->text[k] : 0;
			tmpu[i][j] = k >= 0 ? Q->umgedreht[k] : 0;
		}
	for (j = 0; j < zh; j++)
		for (i = 0; i < zw; i++) {
			int k = LwZelle(L, dx / (int)ZeichenBreite + i,
			                dy / (int)ZeichenHoehe + j);
			if (k >= 0) { L->text[k] = tmp[i][j]; L->umgedreht[k] = tmpu[i][j]; }
		}
}

/* Copy(), auf jeder Leinwand. Die Fensterleinwand zuerst: liegt ihre
   Quelle neben ihr, liest sie den Schirm, und der muss dann noch der
   alte sein. Zeile fuer Zeile in einen Zwischenspeicher, weil Quelle und
   Ziel sich decken duerfen. */
void LeinwandKopieren(const unsigned char *quelle, int qpitch,
                      int sx, int sy, int width, int height, int dx, int dy)
{
	int sb = sx / 8, db = dx / 8;
	int sw = (width + sx % 8 + 7) / 8, dw = (width + dx % 8 + 7) / 8;
	int w = sw < dw ? sw : dw;
	unsigned char *zeile;
	LeinwandTyp *ziele[2];
	int n = 0, k, row, c;

	if (width <= 0 || height <= 0 || w <= 0) return;
	Ziel(dx / KachelKante, dy / KachelKante, (dx + width - 1) / KachelKante,
	     (dy + height - 1) / KachelKante);
	zeile = malloc((size_t)w * (size_t)height);
	if (!zeile) return;
	if (FensterLwOffen) ziele[n++] = &FensterLw;
	ziele[n++] = &Schirm;
	for (k = 0; k < n; k++) {
		LeinwandTyp *L = ziele[k];
		for (row = 0; row < height; row++)
			for (c = 0; c < w; c++) {
				unsigned char *q;
				if (quelle) {
					zeile[row * w + c] =
						quelle[(sy + row) * qpitch + sb + c];
					continue;
				}
				q = LwByte(QuelleFuer(L, sb + c, (sy + row) / ZeichenHoehe),
				           sb + c, sy + row);
				zeile[row * w + c] = q ? *q : 0;
			}
		for (row = 0; row < height; row++)
			for (c = 0; c < w; c++) {
				unsigned char *z = LwByte(L, db + c, dy + row);
				if (z) *z = zeile[row * w + c];
			}
		/* Die Textebene bewegt sich mit: was Copy() verschiebt,
		   verschiebt auch den Text, der dort gesetzt wurde. Ein Bild
		   uebermalt ihn -- dort bleibt in der Ebene nichts stehen. */
		if (quelle)
			TextEbeneLoeschenPixel(L, dx, dy, width, height);
		else
			TextEbeneKopieren(L, sx, sy, width, height, dx, dy);
		KachelnUngueltigPixel(L, dx, dy, width, height);
	}
	free(zeile);
}

void Fill(unsigned x, unsigned y, unsigned w, unsigned h, unsigned pattern)
{
	assert(x<RasterBreite && y < RasterHoehe
	    && x+w<=RasterBreite && y+h <=RasterHoehe);
	Ziel((int)x, (int)y, (int)(x + w - 1), (int)(y + h - 1));
	JEDE_LEINWAND(L) {
		unsigned i, j;
		for (j = y * 16; j < (y + h) * 16; j++)
			for (i = x; i < x + w; i++) {
				uint16_t *z = LwWort(L, (int)i, (int)j);
				if (z) *z = htons(pattern);
			}
		/* Uebermalt heisst uebermalt: in der Textebene steht dort
		   nichts mehr. */
		TextMapLoeschen(L, ZeichenJeKachelX * x, ZeichenJeKachelY * y,
		                ZeichenJeKachelX * w, ZeichenJeKachelY * h);
		for (unsigned tx = x; tx < x + w; tx++)
			for (unsigned ty = y; ty < y + h; ty++)
				InvalidateTile(L, tx, ty);
	}
}



/*
 * Built-in 4x8 fallback font for ASCII 32-127, packed as nibble pairs.
 * Each character is 4 bytes (8 rows, 2 nibbles/byte). High nibble = 4
 * pixels of the row (MSB = leftmost). Doubled horizontally (4→8 pixels)
 * and placed at sprite rows 3-10 to produce an 8x16 glyph.
 */
static const uint8_t builtin_font[96][4] = {
	{0x00,0x00,0x00,0x00}, /* 32 ' ' */
	{0x44,0x44,0x40,0x40}, /* 33 '!' */
	{0xAA,0x00,0x00,0x00}, /* 34 '"' */
	{0xAF,0xAA,0xFA,0x00}, /* 35 '#' */
	{0x47,0x86,0x1E,0x40}, /* 36 '$' */
	{0x91,0x24,0x89,0x00}, /* 37 '%' */
	{0x4A,0x46,0x99,0x60}, /* 38 '&' */
	{0x44,0x00,0x00,0x00}, /* 39 ''' */
	{0x24,0x44,0x44,0x20}, /* 40 '(' */
	{0x42,0x22,0x22,0x40}, /* 41 ')' */
	{0x0A,0x4F,0x4A,0x00}, /* 42 '*' */
	{0x04,0x4E,0x44,0x00}, /* 43 '+' */
	{0x00,0x00,0x04,0x48}, /* 44 ',' */
	{0x00,0x0E,0x00,0x00}, /* 45 '-' */
	{0x00,0x00,0x00,0x40}, /* 46 '.' */
	{0x11,0x22,0x44,0x88}, /* 47 '/' */
	{0x69,0x9B,0xD9,0x60}, /* 48 '0' */
	{0x4C,0x44,0x44,0xE0}, /* 49 '1' */
	{0x69,0x12,0x48,0xF0}, /* 50 '2' */
	{0x69,0x12,0x19,0x60}, /* 51 '3' */
	{0x26,0xAF,0x22,0x20}, /* 52 '4' */
	{0xF8,0xE1,0x19,0x60}, /* 53 '5' */
	{0x69,0x8E,0x99,0x60}, /* 54 '6' */
	{0xF1,0x22,0x44,0x40}, /* 55 '7' */
	{0x69,0x96,0x99,0x60}, /* 56 '8' */
	{0x69,0x97,0x12,0x40}, /* 57 '9' */
	{0x00,0x40,0x04,0x00}, /* 58 ':' */
	{0x00,0x40,0x04,0x48}, /* 59 ';' */
	{0x12,0x48,0x42,0x10}, /* 60 '<' */
	{0x00,0x0E,0x0E,0x00}, /* 61 '=' */
	{0x84,0x21,0x24,0x80}, /* 62 '>' */
	{0x69,0x12,0x40,0x40}, /* 63 '?' */
	{0x69,0xBB,0x89,0x60}, /* 64 '@' */
	{0x69,0x9F,0x99,0x90}, /* 65 'A' */
	{0xE9,0x9E,0x99,0xE0}, /* 66 'B' */
	{0x69,0x88,0x89,0x60}, /* 67 'C' */
	{0xE9,0x99,0x99,0xE0}, /* 68 'D' */
	{0xF8,0x8E,0x88,0xF0}, /* 69 'E' */
	{0xF8,0x8E,0x88,0x80}, /* 70 'F' */
	{0x69,0x8B,0x99,0x60}, /* 71 'G' */
	{0x99,0x9F,0x99,0x90}, /* 72 'H' */
	{0xE4,0x44,0x44,0xE0}, /* 73 'I' */
	{0x11,0x11,0x19,0x60}, /* 74 'J' */
	{0x9A,0xC8,0xCA,0x90}, /* 75 'K' */
	{0x88,0x88,0x88,0xF0}, /* 76 'L' */
	{0x9F,0xF9,0x99,0x90}, /* 77 'M' */
	{0x9D,0xB9,0x99,0x90}, /* 78 'N' */
	{0x69,0x99,0x99,0x60}, /* 79 'O' */
	{0xE9,0x9E,0x88,0x80}, /* 80 'P' */
	{0x69,0x99,0xA6,0x10}, /* 81 'Q' */
	{0xE9,0x9E,0xA9,0x90}, /* 82 'R' */
	{0x69,0x86,0x19,0x60}, /* 83 'S' */
	{0xF4,0x44,0x44,0x40}, /* 84 'T' */
	{0x99,0x99,0x99,0x60}, /* 85 'U' */
	{0x99,0x99,0x96,0x40}, /* 86 'V' */
	{0x99,0x99,0xFF,0x60}, /* 87 'W' */
	{0x99,0x66,0x69,0x90}, /* 88 'X' */
	{0x99,0x96,0x44,0x40}, /* 89 'Y' */
	{0xF1,0x24,0x88,0xF0}, /* 90 'Z' */
	{0x64,0x44,0x44,0x60}, /* 91 '[' */
	{0x88,0x44,0x22,0x10}, /* 92 '\' */
	{0x62,0x22,0x22,0x60}, /* 93 ']' */
	{0x4A,0x00,0x00,0x00}, /* 94 '^' */
	{0x00,0x00,0x00,0x0F}, /* 95 '_' */
	{0x42,0x00,0x00,0x00}, /* 96 '`' */
	{0x00,0x61,0x79,0x70}, /* 97 'a' */
	{0x88,0xE9,0x99,0xE0}, /* 98 'b' */
	{0x00,0x69,0x89,0x60}, /* 99 'c' */
	{0x11,0x79,0x99,0x70}, /* 100 'd' */
	{0x00,0x69,0xF8,0x60}, /* 101 'e' */
	{0x24,0xE4,0x44,0x40}, /* 102 'f' */
	{0x00,0x79,0x71,0x60}, /* 103 'g' */
	{0x88,0xE9,0x99,0x90}, /* 104 'h' */
	{0x40,0xC4,0x44,0xE0}, /* 105 'i' */
	{0x20,0x22,0x2A,0x40}, /* 106 'j' */
	{0x88,0x9A,0xCA,0x90}, /* 107 'k' */
	{0xC4,0x44,0x44,0xE0}, /* 108 'l' */
	{0x00,0x9F,0x99,0x90}, /* 109 'm' */
	{0x00,0xE9,0x99,0x90}, /* 110 'n' */
	{0x00,0x69,0x99,0x60}, /* 111 'o' */
	{0x00,0xE9,0xE8,0x80}, /* 112 'p' */
	{0x00,0x79,0x71,0x10}, /* 113 'q' */
	{0x00,0xBC,0x88,0x80}, /* 114 'r' */
	{0x00,0x68,0x61,0x60}, /* 115 's' */
	{0x44,0xE4,0x44,0x20}, /* 116 't' */
	{0x00,0x99,0x99,0x70}, /* 117 'u' */
	{0x00,0x99,0x96,0x40}, /* 118 'v' */
	{0x00,0x99,0x9F,0x60}, /* 119 'w' */
	{0x00,0x96,0x69,0x00}, /* 120 'x' */
	{0x00,0x99,0x71,0x60}, /* 121 'y' */
	{0x00,0xF2,0x48,0xF0}, /* 122 'z' */
	{0x24,0x48,0x44,0x20}, /* 123 '{' */
	{0x44,0x44,0x44,0x44}, /* 124 '|' */
	{0x42,0x21,0x22,0x40}, /* 125 '}' */
	{0x05,0xA0,0x00,0x00}, /* 126 '~' */
	{0x00,0x00,0x00,0x00}, /* 127 DEL */
};

/* Lookup: double each bit of a nibble to produce a byte.
 * E.g. 0x9 (1001) → 0xC3 (11000011). */
static const uint8_t dbl[16] = {
	0x00,0x03,0x0C,0x0F, 0x30,0x33,0x3C,0x3F,
	0xC0,0xC3,0xCC,0xCF, 0xF0,0xF3,0xFC,0xFF,
};

static void InitBuiltinFont(void)
{
	unsigned ch, row;

	for (ch = 32; ch < 128; ch++) {
		const uint8_t *packed = builtin_font[ch - 32];
		for (row = 0; row < 8; row++) {
			uint8_t nibble = (row & 1)
				? packed[row / 2] & 0x0F
				: packed[row / 2] >> 4;
			uint8_t expanded = dbl[nibble];
			unsigned srow = row + 3; /* 3 blank rows at top */
			if (ch % 2 == 0)
				GegenSprite[ch / 2][srow] |=
					(uint16_t)expanded << 8;
			else
				GegenSprite[ch / 2][srow] |=
					(uint16_t)expanded;
		}
	}
}

/* Wie gross die Schrift gesetzt wird. Gemessen fuellt Liberation Mono --
   mitgeliefert beschnitten als HASCS4 Mono, siehe schrift/README.md -- bei
   vierzehn Punkt die Zelle genau aus -- Hoehe sechzehn, Breite acht --,
   DejaVu Sans Mono braucht dreizehn und laesst dabei Hoehe liegen. Eine
   fremde Schrift bekommt dreizehn: zu klein bleibt lesbar, zu gross wird
   abgeschnitten. */
static int FontPunkte(const char *pfad)
{
	return strstr(pfad, "Liberation") || strstr(pfad, "HASCS4Mono") ? 14 : 13;
}

/* Die Schrift der Engine bestimmen und laden.

   Die TrueType-Schrift, wenn eine zu finden ist. Sie geht vor dem
   eingebauten Satz und vor dem des Spiels -- beide reichen nur so
   weit, wie ihre Daten reichen, und bei einundzwanzig der
   siebenundzwanzig Instanzen endet das vor dem ersten Umlaut.
   Schlaegt das Laden fehl, bleibt alles beim Alten; HASCS_FONT
   nennt einen anderen Weg, HASCS_FONT="" schaltet ab.

   Eigene Funktion, weil InitGraphics nicht die einzige Stelle ist, die
   sie braucht: wer die Schrift freigibt, muss sie wieder herstellen
   koennen, ohne den halben Grafikzustand mit zurueckzusetzen. */
void SchriftLaden(void)
{
	/* Die mitgelieferte zuerst: im Browser gibt es kein System. */
	static const char *kandidaten[] = {
		"schrift/HASCS4Mono-Regular.ttf",
		"/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
		"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
	};
	const char *eigen = getenv("HASCS_FONT");
	unsigned k;
	FontFree();
	if (eigen) {
		if (*eigen) FontLoad(eigen, FontPunkte(eigen));
	} else
		for (k = 0; k < sizeof kandidaten / sizeof *kandidaten && !FontAktiv(); k++)
			FontLoad(kandidaten[k], FontPunkte(kandidaten[k]));
}

void InitGraphics(void)
{
	SetSprite     = SetMonoSprite;
	SetChar       = SetMonoChar;
	SetSpritePart = SetMonoSpritePart;
	SetBuffer(640, 400, &Bildschirm);
	InitBuiltinFont();
	SchriftLaden();

	/* Initialize TileMap to "no color sprite" */
	for (int x = 0; x < 40; x++)
		for (int y = 0; y < 25; y++)
			TileMap[x][y] = (TileInfo){-1, 0};
	ColorSpriteScale = 1;
}

uint16_t GetBildschirmWord(unsigned index)
{
	assert(index < 16000);
	return Bildschirm[index];
}

void *GetTileMap(void)
{
	return TileMap;
}


/* --- PNG sprite loading ------------------------------------------------ */

/* --- Color sprite hash map ------------------------------------------ */

#include <zlib.h>
#include <dirent.h>

static ColorSpriteEntry ColorSpriteMap[MAX_COLOR_SPRITES];
static int ColorSpriteCount = 0;
/* Directory the map in memory was built from; "" when nothing is loaded. */
static char LoadedSpriteDir[512] = "";

/* Gemerkt nach dem Inhalt: der Kachelrenderer fragt je Bild fuer jede
   Kachel nach dem Hash ihres Bildes (UntergrundVon), und crc32 je Frage
   kostete am Handy merklich (2026-10-17). Der Platz kommt aus den Worten
   selbst, verglichen wird der ganze Inhalt -- also genau, auch wenn ein
   Bild an derselben Stelle neu geladen wird. */
unsigned long SpriteHashGerechnet;

uint32_t SpriteContentHash(SpriteType sprite)
{
	static struct { uint16_t inhalt[16]; uint32_t hash; int da; } merk[2048];
	uint8_t buf[32];
	uint32_t i = 2166136261u;
	for (int j = 0; j < 16; j++) i = (i ^ sprite[j]) * 16777619u;
	i = (i ^ (i >> 15)) & 2047u;
	if (merk[i].da && memcmp(merk[i].inhalt, sprite, sizeof merk[i].inhalt) == 0)
		return merk[i].hash;
	for (int j = 0; j < 16; j++) {
		buf[j * 2]     = sprite[j] >> 8;
		buf[j * 2 + 1] = sprite[j] & 0xFF;
	}
	SpriteHashGerechnet++;
	memcpy(merk[i].inhalt, sprite, sizeof merk[i].inhalt);
	merk[i].hash = crc32(0, buf, 32);
	merk[i].da = 1;
	return merk[i].hash;
}

static int cmp_color_entry(const void *a, const void *b)
{
	uint32_t ha = ((const ColorSpriteEntry *)a)->hash;
	uint32_t hb = ((const ColorSpriteEntry *)b)->hash;
	return (ha > hb) - (ha < hb);
}

static ColorSpriteEntry *find_color_sprite(uint32_t hash)
{
	ColorSpriteEntry key = { .hash = hash };
	return bsearch(&key, ColorSpriteMap, ColorSpriteCount,
	               sizeof(ColorSpriteEntry), cmp_color_entry);
}

/* Internal: last PNG pixel data from LoadSpritePNG (retained for color) */
static uint8_t *LastLoadedPixels;
static unsigned LastLoadedW, LastLoadedH;

/* Ein PNG als 8-Bit-RGBA, Zeile fuer Zeile; NULL, wenn es nicht geht.
   Der Aufrufer gibt die Punkte mit free() frei. */
uint8_t *PngLesen(const char *path, unsigned *ref_w, unsigned *ref_h)
{
	FILE *f = fopen(path, "rb");
	png_structp png;
	png_infop info;
	uint8_t *volatile pixels = NULL;
	unsigned w, h;
	if (!f) return NULL;
	png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	if (!png) { fclose(f); return NULL; }
	info = png_create_info_struct(png);
	if (!info) {
		png_destroy_read_struct(&png, NULL, NULL);
		fclose(f);
		return NULL;
	}
	if (setjmp(png_jmpbuf(png))) {
		png_destroy_read_struct(&png, &info, NULL);
		fclose(f);
		free(pixels);
		return NULL;
	}
	png_init_io(png, f);
	png_read_info(png, info);
	w = png_get_image_width(png, info);
	h = png_get_image_height(png, info);
	{
		png_byte color_type = png_get_color_type(png, info);
		png_byte bit_depth = png_get_bit_depth(png, info);
		/* Normalize to 8-bit RGBA */
		if (bit_depth == 16)
			png_set_strip_16(png);
		if (color_type == PNG_COLOR_TYPE_PALETTE)
			png_set_palette_to_rgb(png);
		if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8)
			png_set_expand_gray_1_2_4_to_8(png);
		if (png_get_valid(png, info, PNG_INFO_tRNS))
			png_set_tRNS_to_alpha(png);
		if (color_type == PNG_COLOR_TYPE_RGB ||
		    color_type == PNG_COLOR_TYPE_GRAY ||
		    color_type == PNG_COLOR_TYPE_PALETTE)
			png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
		if (color_type == PNG_COLOR_TYPE_GRAY ||
		    color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
			png_set_gray_to_rgb(png);
	}
	png_read_update_info(png, info);
	pixels = malloc((size_t)w * h * 4);
	if (!pixels) {
		png_destroy_read_struct(&png, &info, NULL);
		fclose(f);
		return NULL;
	}
	for (unsigned y = 0; y < h; y++)
		png_read_row(png, pixels + (size_t)y * w * 4, NULL);
	png_read_end(png, NULL);
	png_destroy_read_struct(&png, &info, NULL);
	fclose(f);
	*ref_w = w;
	*ref_h = h;
	return pixels;
}

int LoadSpritePNG(const char *path, SpriteType *sprite)
{
	unsigned w, h;
	uint8_t *pixels = PngLesen(path, &w, &h);
	if (!pixels)
		return 0; /* file not found = no replacement */

	/* Accept 16x16, or any multiple of 16 (e.g. 48x48 Scale3x) */
	if (w != h || w < 16 || w % 16 != 0) {
		fprintf(stderr, "LoadSpritePNG: %s: size %ux%u not a square "
		        "multiple of 16\n", path, w, h);
		free(pixels);
		return 0;
	}

	unsigned scale = w / 16;

	if (scale == 1) {
		/* Direct 1:1 mapping */
		for (int y = 0; y < 16; y++) {
			uint16_t word = 0;
			for (int x = 0; x < 16; x++) {
				uint8_t *p = pixels + (y * w + x) * 4;
				int ink = (p[3] > 128) &&
				          ((p[0] + p[1] + p[2]) / 3 <= 128);
				if (ink)
					word |= (1 << (15 - x));
			}
			(*sprite)[y] = word;
		}
	} else {
		/* Downsample: ink density per block with alpha weighting.
		 * For Scale3x+AA input, semi-transparent edge pixels
		 * contribute proportionally to the ink density. */
		unsigned block = scale * scale;
		for (int oy = 0; oy < 16; oy++) {
			uint16_t word = 0;
			for (int ox = 0; ox < 16; ox++) {
				unsigned ink_weight = 0;
				for (unsigned by = 0; by < scale; by++) {
					for (unsigned bx = 0; bx < scale; bx++) {
						unsigned px = ox * scale + bx;
						unsigned py = oy * scale + by;
						uint8_t *p = pixels +
						             (py * w + px) * 4;
						unsigned a = p[3];
						unsigned bright = (p[0]+p[1]+p[2])/3;
						/* Weight: high alpha + dark = ink */
						if (bright <= 128)
							ink_weight += a;
					}
				}
				/* Threshold: majority of weighted ink */
				if (ink_weight > block * 128)
					word |= (1 << (15 - ox));
			}
			(*sprite)[oy] = word;
		}
	}

	/* Store pixels for color compositing; caller frees via FreeColorSprites */
	LastLoadedPixels = pixels;
	LastLoadedW = w;
	LastLoadedH = h;
	return 1; /* success */
}

ColorSpriteEntry *GetColorSprite(int bank, int index)
{
	if (index < 0 || index >= MaxSprites || !HasColorSprites || !NeueGrafik)
		return NULL;
	SpriteType *sprite = NULL;
	switch (bank) {
	case 0: sprite = &FelderSprite[index]; break;
	case 1: sprite = &MonsterSprite[index]; break;
	case 2: sprite = &SystemSprite[index]; break;
	case 3: sprite = &GegenSprite[index]; break;
	default: return NULL;
	}
	uint32_t hash = SpriteContentHash(*sprite);
	if (bank == 0) {
		ColorSpriteEntry *fe = FeldErsatz((unsigned)index);
		if (fe) return fe;
	}
	return find_color_sprite(hash);
}

ColorSpriteEntry *ErsatzbildAufAltemSchirm(int bank, int index)
{
	/* 2 und 3 die Knoepfe der Charaktermaske, 4 das Raster des
	   Sprite-Editors, 25-32 der Fensterrahmen (Global.c). Ihr Bild steht
	   in manchen Spielen auch als Gegenstand -- Plus, Minus und das
	   Rahmenstueck 27 im glaesernen Schwert, das Glas b0f210f8 in neun
	   Spielen -- und ist dafuer gezeichnet (2026-10-19). */
	if (bank == 2 && ((index >= 2 && index <= 4) || (index >= 25 && index <= 32)))
		return NULL;
	return GetColorSprite(bank, index);
}

typedef struct { uint32_t objekt, boden; unsigned reihe; int fliesst, wand, waechst, staubt; } UntergrundEintrag;
static UntergrundEintrag *Untergrund;
static unsigned UntergrundZahl;

static int cmp_untergrund(const void *a, const void *b)
{
	const UntergrundEintrag *ea = a, *eb = b;
	if (ea->objekt != eb->objekt) return ea->objekt < eb->objekt ? -1 : 1;
	return ea->reihe < eb->reihe ? -1 : ea->reihe > eb->reihe;
}

/* Haengt die Eintraege einer untergrund.tsv an. Sortiert wird erst, wenn
   alle Dateien gelesen sind (UntergrundOrdnen): ein Objekt, das zwei Dateien
   nennen, behaelt den Eintrag der zuerst gelesenen -- der Spielebene. */
static unsigned UntergrundPlatz;

static void UntergrundLaden(const char *spritedir)
{
	char pfad[600], zeile[128];
	FILE *f;
	unsigned platz = UntergrundPlatz;
	snprintf(pfad, sizeof pfad, "%s/untergrund.tsv", spritedir);
	f = fopen(pfad, "r");
	if (!f) return;
	while (fgets(zeile, sizeof zeile, f)) {
		unsigned o, b = 0;
		char zweit[16] = "", dritt[16] = "";
		if (zeile[0] == '#') continue;
		if (sscanf(zeile, "%8x %15s %15s", &o, zweit, dritt) < 1) continue;
		if (zweit[0] && zweit[0] != '-') sscanf(zweit, "%8x", &b);
		if (UntergrundZahl == platz) {
			UntergrundEintrag *neu;
			platz = platz ? platz * 2 : 64;
			neu = realloc(Untergrund, platz * sizeof *neu);
			if (!neu) break;
			Untergrund = neu;
		}
		Untergrund[UntergrundZahl].objekt = o;
		Untergrund[UntergrundZahl].boden = b;
		Untergrund[UntergrundZahl].reihe = UntergrundZahl;
		Untergrund[UntergrundZahl].fliesst = 0;
		/* Eine dritte Spalte `wand`: ein Fenster, eine Tuer, eine
		   Fackel in der Wand -- es steht nicht auf dem Boden, sondern in
		   der Wand seiner Nachbarn (SceneRender.c). */
		Untergrund[UntergrundZahl].wand = strcmp(dritt, "wand") == 0;
		/* `waechst`: eine Pflanze. Nur sie steht auf ihrem eigenen
		   gewachsenen Boden, auch wo ringsum keiner ist (Guram); ein
		   Zaun, ein Grab, ein Teleporter mit Wiese als Rueckfall nimmt
		   die Mehrheit seiner Nachbarn (Bildpruefung 2026-10-19). */
		Untergrund[UntergrundZahl].waechst = strcmp(dritt, "waechst") == 0;
		UntergrundZahl++;
	}
	UntergrundPlatz = platz;
	fclose(f);
}

static void UntergrundOrdnen(void)
{
	unsigned i, n = 0;
	if (UntergrundZahl < 2) return;
	qsort(Untergrund, UntergrundZahl, sizeof *Untergrund, cmp_untergrund);
	for (i = 0; i < UntergrundZahl; i++)
		if (n == 0 || Untergrund[n - 1].objekt != Untergrund[i].objekt)
			Untergrund[n++] = Untergrund[i];
	UntergrundZahl = n;
}

/* Die Gelaendeklasse eines Bildes, fuer die Ufer (SceneRender.c):
   <spritedir>/gelaende.tsv, je Zeile Hash und Klasse. Gelesen wie
   untergrund.tsv -- Spielebene zuerst, und was sie nennt, gilt. */
static UntergrundEintrag *Gelaende;
static unsigned GelaendeZahl, GelaendePlatz;

static void GelaendeLaden(const char *spritedir)
{
	char pfad[600], zeile[128];
	FILE *f;
	snprintf(pfad, sizeof pfad, "%s/gelaende.tsv", spritedir);
	f = fopen(pfad, "r");
	if (!f) return;
	while (fgets(zeile, sizeof zeile, f)) {
		unsigned o;
		char klasse[32] = "", wie[32] = "";
		int k;
		if (zeile[0] == '#') continue;
		if (sscanf(zeile, "%8x %31s %31s", &o, klasse, wie) < 2) continue;
		/* Eine dritte Spalte sagt, ob das Bild fliesst: nur reines
		   Wasser, kein Fels und kein Ufer darin, sonst wandert mit.
		   Oder ob ein Schritt darauf staubt: ein Weg aus Erde oder Sand
		   -- Weg ist die Klasse fuer die Ufer, und dazu gehoeren auch
		   Steinfliesen und der Weltraum (Lew Palm, 2026-10-20). */
		if (wie[0] && strcmp(wie, "fliesst") != 0 && strcmp(wie, "staubt") != 0) {
			fprintf(stderr, "FEHLER: %s: unbekannte Angabe '%s'\n", pfad, wie);
			wie[0] = '\0';
		}
		if (strcmp(klasse, "wasser") == 0) k = GelaendeWasser;
		else if (strcmp(klasse, "land") == 0) k = GelaendeLand;
		else if (strcmp(klasse, "wiese") == 0) k = GelaendeWiese;
		else if (strcmp(klasse, "weg") == 0) k = GelaendeWeg;
		else if (strcmp(klasse, "sand") == 0) k = GelaendeSand;
		else if (strcmp(klasse, "erde") == 0) k = GelaendeErde;
		else if (strcmp(klasse, "wald") == 0) k = GelaendeWald;
		else if (strcmp(klasse, "fels") == 0) k = GelaendeFels;
		else if (strcmp(klasse, "fest") == 0) k = GelaendeFest;
		else {
			fprintf(stderr, "FEHLER: %s: unbekannte Gelaendeklasse '%s'\n",
			        pfad, klasse);
			continue;
		}
		if (GelaendeZahl == GelaendePlatz) {
			UntergrundEintrag *neu;
			unsigned platz = GelaendePlatz ? GelaendePlatz * 2 : 64;
			neu = realloc(Gelaende, platz * sizeof *neu);
			if (!neu) break;
			Gelaende = neu;
			GelaendePlatz = platz;
		}
		Gelaende[GelaendeZahl].objekt = o;
		Gelaende[GelaendeZahl].boden = (uint32_t)k;
		Gelaende[GelaendeZahl].reihe = GelaendeZahl;
		Gelaende[GelaendeZahl].fliesst = strcmp(wie, "fliesst") == 0;
		Gelaende[GelaendeZahl].staubt = strcmp(wie, "staubt") == 0;
		GelaendeZahl++;
	}
	fclose(f);
}

static void GelaendeOrdnen(void)
{
	unsigned i, n = 0;
	if (GelaendeZahl < 2) return;
	qsort(Gelaende, GelaendeZahl, sizeof *Gelaende, cmp_untergrund);
	for (i = 0; i < GelaendeZahl; i++)
		if (n == 0 || Gelaende[n - 1].objekt != Gelaende[i].objekt)
			Gelaende[n++] = Gelaende[i];
	GelaendeZahl = n;
}

int SpriteGelaende(uint32_t hash)
{
	unsigned lo = 0, hi = GelaendeZahl;
	while (lo < hi) {
		unsigned mid = (lo + hi) / 2;
		if (Gelaende[mid].objekt < hash) lo = mid + 1;
		else hi = mid;
	}
	if (lo < GelaendeZahl && Gelaende[lo].objekt == hash)
		return (int)Gelaende[lo].boden;
	return -1;
}

/* Welche Bilder sichtbar brennen (<spritedir>/feuer.tsv, je Zeile ein
   Hash): ueber einer Lichtquelle auf einem solchen steigt Glut auf.
   HASCS III setzt Licht auch auf blossen Boden -- eine Deckenlampe, die
   man nicht sieht (Lew Palm, 2026-10-20); dort sprueht nichts. Spielebene
   und gemeinsame Liste zusammen. */
static uint32_t *Feuer;
static unsigned FeuerZahl, FeuerPlatz;

static void FeuerLaden(const char *spritedir)
{
	char pfad[600], zeile[128];
	FILE *f;
	snprintf(pfad, sizeof pfad, "%s/feuer.tsv", spritedir);
	f = fopen(pfad, "r");
	if (!f) return;
	while (fgets(zeile, sizeof zeile, f)) {
		unsigned o;
		if (zeile[0] == '#' || zeile[0] == '\n') continue;
		if (sscanf(zeile, "%8x", &o) != 1) {
			fprintf(stderr, "FEHLER: %s: keine Bildnummer: %s", pfad, zeile);
			continue;
		}
		if (FeuerZahl == FeuerPlatz) {
			uint32_t *neu;
			unsigned platz = FeuerPlatz ? FeuerPlatz * 2 : 32;
			neu = realloc(Feuer, platz * sizeof *neu);
			if (!neu) break;
			Feuer = neu;
			FeuerPlatz = platz;
		}
		Feuer[FeuerZahl++] = o;
	}
	fclose(f);
}

static int cmp_hash(const void *a, const void *b)
{
	uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
	return x < y ? -1 : x > y;
}

int SpriteBrennt(uint32_t hash)
{
	return FeuerZahl
	    && bsearch(&hash, Feuer, FeuerZahl, sizeof *Feuer, cmp_hash) != NULL;
}

int SpriteStaubt(uint32_t hash)
{
	unsigned lo = 0, hi = GelaendeZahl;
	while (lo < hi) {
		unsigned mid = (lo + hi) / 2;
		if (Gelaende[mid].objekt < hash) lo = mid + 1;
		else hi = mid;
	}
	return lo < GelaendeZahl && Gelaende[lo].objekt == hash
	       && Gelaende[lo].staubt;
}

int SpriteFliesst(uint32_t hash)
{
	unsigned lo = 0, hi = GelaendeZahl;
	while (lo < hi) {
		unsigned mid = (lo + hi) / 2;
		if (Gelaende[mid].objekt < hash) lo = mid + 1;
		else hi = mid;
	}
	return lo < GelaendeZahl && Gelaende[lo].objekt == hash
	       && Gelaende[lo].fliesst;
}

int SpriteWaechst(uint32_t hash)
{
	unsigned lo = 0, hi = UntergrundZahl;
	while (lo < hi) {
		unsigned mid = (lo + hi) / 2;
		if (Untergrund[mid].objekt < hash) lo = mid + 1;
		else hi = mid;
	}
	return lo < UntergrundZahl && Untergrund[lo].objekt == hash
	       && Untergrund[lo].waechst;
}

int SpriteWandobjekt(uint32_t hash)
{
	unsigned lo = 0, hi = UntergrundZahl;
	while (lo < hi) {
		unsigned mid = (lo + hi) / 2;
		if (Untergrund[mid].objekt < hash) lo = mid + 1;
		else hi = mid;
	}
	return lo < UntergrundZahl && Untergrund[lo].objekt == hash
	       && Untergrund[lo].wand;
}

/* Gerechnete Flaechen (SceneRender.c, Flaechen.c): <spritedir>/flaechen.tsv,
   je Zeile Hash, Art (pflaster oder wald) und, wahlweise, der Boden, der
   unter einer gerundeten Ecke liegt, wenn kein weicher Nachbar einer ist.
   Gelesen wie gelaende.tsv -- Spielebene zuerst. */
typedef struct { uint32_t bild, unterlage; int art; unsigned reihe; } FlaecheEintrag;
static FlaecheEintrag *FlaechenListe;
static unsigned FlaechenListenZahl, FlaechenListenPlatz;

static void FlaechenLaden(const char *spritedir)
{
	char pfad[600], zeile[160];
	FILE *f;
	snprintf(pfad, sizeof pfad, "%s/flaechen.tsv", spritedir);
	f = fopen(pfad, "r");
	if (!f) return;
	while (fgets(zeile, sizeof zeile, f)) {
		unsigned o, u = 0;
		char art[32] = "", unter[32] = "";
		int a;
		if (zeile[0] == '#') continue;
		if (sscanf(zeile, "%8x %31s %31s", &o, art, unter) < 2) continue;
		if (strcmp(art, "pflaster") == 0) a = 1;
		else if (strcmp(art, "wald") == 0) a = 2;
		else {
			fprintf(stderr, "FEHLER: %s: unbekannte Flaeche '%s'\n", pfad, art);
			continue;
		}
		if (unter[0] && sscanf(unter, "%8x", &u) != 1) {
			fprintf(stderr, "FEHLER: %s: unlesbare Unterlage '%s'\n", pfad, unter);
			u = 0;
		}
		if (FlaechenListenZahl == FlaechenListenPlatz) {
			unsigned platz = FlaechenListenPlatz ? FlaechenListenPlatz * 2 : 16;
			FlaecheEintrag *neu = realloc(FlaechenListe, platz * sizeof *neu);
			if (!neu) break;
			FlaechenListe = neu;
			FlaechenListenPlatz = platz;
		}
		FlaechenListe[FlaechenListenZahl].bild = o;
		FlaechenListe[FlaechenListenZahl].art = a;
		FlaechenListe[FlaechenListenZahl].unterlage = u;
		FlaechenListe[FlaechenListenZahl].reihe = FlaechenListenZahl;
		FlaechenListenZahl++;
	}
	fclose(f);
}

static int cmp_flaeche(const void *a, const void *b)
{
	const FlaecheEintrag *x = a, *y = b;
	if (x->bild != y->bild) return x->bild < y->bild ? -1 : 1;
	return x->reihe < y->reihe ? -1 : x->reihe > y->reihe;
}

static void FlaechenOrdnen(void)
{
	unsigned i, n = 0;
	if (FlaechenListenZahl < 2) return;
	qsort(FlaechenListe, FlaechenListenZahl, sizeof *FlaechenListe, cmp_flaeche);
	for (i = 0; i < FlaechenListenZahl; i++)
		if (n == 0 || FlaechenListe[n - 1].bild != FlaechenListe[i].bild)
			FlaechenListe[n++] = FlaechenListe[i];
	FlaechenListenZahl = n;
}

int SpriteFlaeche(uint32_t hash, uint32_t *unterlage)
{
	unsigned lo = 0, hi = FlaechenListenZahl;
	if (unterlage) *unterlage = 0;
	if (!NeueGrafik) return 0;
	while (lo < hi) {
		unsigned mid = (lo + hi) / 2;
		if (FlaechenListe[mid].bild < hash) lo = mid + 1;
		else hi = mid;
	}
	if (lo < FlaechenListenZahl && FlaechenListe[lo].bild == hash) {
		if (unterlage) *unterlage = FlaechenListe[lo].unterlage;
		return FlaechenListe[lo].art;
	}
	return 0;
}

const ColorSpriteEntry *ColorSpriteNachHash(uint32_t hash)
{
	return find_color_sprite(hash);
}

int SpriteUntergrund(uint32_t hash, uint32_t *rueckfall)
{
	unsigned lo = 0, hi = UntergrundZahl;
	while (lo < hi) {
		unsigned mid = (lo + hi) / 2;
		if (Untergrund[mid].objekt < hash) lo = mid + 1;
		else hi = mid;
	}
	if (lo < UntergrundZahl && Untergrund[lo].objekt == hash) {
		if (rueckfall) *rueckfall = Untergrund[lo].boden;
		return 1;
	}
	return 0;
}

static void VariantenFreigeben(void);

/* Ersatzbilder je Feld (Lew Palm, 2026-10-13). Ein Ersatzbild haengt am
   Bild, und manche Spiele geben zwei Feldern dasselbe: in Ueber Nedimor
   sind der Weltraum ohne Sterne und der schwarze Boden der Station ein
   schwarzes Quadrat. Eine Spielebene nennt deshalb in felder.tsv je Satz
   (der Name, den ein Level fuer seine Bilder nennt, oder * fuer jeden)
   und Feld eine eigene Bilddatei. Alles andere -- Gelaendeklasse, Ufer,
   Untergrund, Varianten -- haengt weiter am Bild. */
typedef struct { char satz[24]; unsigned feld; ColorSpriteEntry bild; } FeldBildEintrag;
static FeldBildEintrag *FeldBilder;
static unsigned FeldBilderZahl;

static void FeldBilderFrei(void)
{
	unsigned i;
	for (i = 0; i < FeldBilderZahl; i++) free(FeldBilder[i].bild.rgba);
	free(FeldBilder);
	FeldBilder = NULL;
	FeldBilderZahl = 0;
}

static void FeldBilderLaden(const char *verz)
{
	char pfad[DateiPfadLaenge], zeile[400];
	FILE *f;
	if (snprintf(pfad, sizeof pfad, "%s/felder.tsv", verz) >= (int)sizeof pfad) {
		fprintf(stderr, "FEHLER: Pfad zu lang: %s/felder.tsv\n", verz);
		return;
	}
	f = fopen(pfad, "r");
	if (!f) return;
	while (fgets(zeile, sizeof zeile, f)) {
		char satz[24], datei[256];
		unsigned feld;
		SpriteType dummy;
		FeldBildEintrag *neu;
		if (zeile[0] == '#') continue;
		if (sscanf(zeile, "%23s %u %255s", satz, &feld, datei) != 3) continue;
		if (feld >= MaxSprites) continue;
		if (snprintf(pfad, sizeof pfad, "%s/%s", verz, datei) >= (int)sizeof pfad) {
			fprintf(stderr, "FEHLER: Pfad zu lang: %s/%s\n", verz, datei);
			continue;
		}
		LastLoadedPixels = NULL;
		if (!LoadSpritePNG(pfad, &dummy) || !LastLoadedPixels || LastLoadedW <= 16) {
			free(LastLoadedPixels);
			LastLoadedPixels = NULL;
			fprintf(stderr, "FEHLER: felder.tsv nennt %s, das nicht zu lesen ist\n", pfad);
			continue;
		}
		neu = realloc(FeldBilder, (FeldBilderZahl + 1) * sizeof *FeldBilder);
		if (!neu) { free(LastLoadedPixels); LastLoadedPixels = NULL; break; }
		FeldBilder = neu;
		snprintf(FeldBilder[FeldBilderZahl].satz, sizeof FeldBilder[0].satz, "%s", satz);
		FeldBilder[FeldBilderZahl].feld = feld;
		memset(&FeldBilder[FeldBilderZahl].bild, 0, sizeof FeldBilder[0].bild);
		FeldBilder[FeldBilderZahl].bild.rgba = LastLoadedPixels;
		FeldBilder[FeldBilderZahl].bild.w = LastLoadedW;
		FeldBilder[FeldBilderZahl].bild.h = LastLoadedH;
		FeldBilderZahl++;
		HasColorSprites++;
		LastLoadedPixels = NULL;
	}
	fclose(f);
}

ColorSpriteEntry *FeldErsatz(unsigned feld)
{
	unsigned i;
	if (!FeldBilderZahl || !NeueGrafik) return NULL;
	for (i = 0; i < FeldBilderZahl; i++)
		if (FeldBilder[i].feld == feld
		 && (strcmp(FeldBilder[i].satz, "*") == 0
		     || strcasecmp(FeldBilder[i].satz, LevelSprites) == 0))
			return &FeldBilder[i].bild;
	return NULL;
}

/* Ersatzbilder je Monster, nach seinem Namen (Lew Palm, 2026-10-15).
   Kirchner hatte keinen Alphakanal; ein Monster, das man nicht sehen
   sollte, bekam ein Bild wie sein Boden -- der Poltergeist genau das des
   Bodens, ein Ersatzbild am Bild machte also auch den Boden
   durchsichtig. monster.tsv (gemeinsam oder in der Spielebene, die
   zuerst gilt): Name, Bilddatei, und "getarnt" fuer eines, das keinen
   Schatten wirft -- der verriete es. Name mit Tabulator getrennt, er
   darf Leerzeichen haben ("Wiesen Daemon"). */
typedef struct { char name[32]; int getarnt; ColorSpriteEntry bild; } MonsterBildEintrag;
static MonsterBildEintrag *MonsterBilder;
static unsigned MonsterBilderZahl;

static void MonsterBilderFrei(void)
{
	unsigned i;
	for (i = 0; i < MonsterBilderZahl; i++) free(MonsterBilder[i].bild.rgba);
	free(MonsterBilder);
	MonsterBilder = NULL;
	MonsterBilderZahl = 0;
}

static void MonsterBilderLaden(const char *verz)
{
	char pfad[DateiPfadLaenge], zeile[400];
	FILE *f;
	if (snprintf(pfad, sizeof pfad, "%s/monster.tsv", verz) >= (int)sizeof pfad) {
		fprintf(stderr, "FEHLER: Pfad zu lang: %s/monster.tsv\n", verz);
		return;
	}
	f = fopen(pfad, "r");
	if (!f) return;
	while (fgets(zeile, sizeof zeile, f)) {
		char *name = zeile, *datei, *art, *ende;
		SpriteType dummy;
		MonsterBildEintrag *neu;
		if (zeile[0] == '#' || zeile[0] == '\n') continue;
		ende = zeile + strcspn(zeile, "\r\n");
		*ende = '\0';
		datei = strchr(name, '\t');
		if (!datei) continue;
		*datei++ = '\0';
		art = strchr(datei, '\t');
		if (art) *art++ = '\0';
		if (snprintf(pfad, sizeof pfad, "%s/%s", verz, datei) >= (int)sizeof pfad) {
			fprintf(stderr, "FEHLER: Pfad zu lang: %s/%s\n", verz, datei);
			continue;
		}
		LastLoadedPixels = NULL;
		if (!LoadSpritePNG(pfad, &dummy) || !LastLoadedPixels || LastLoadedW <= 16) {
			free(LastLoadedPixels);
			LastLoadedPixels = NULL;
			fprintf(stderr, "FEHLER: monster.tsv nennt %s, das nicht zu lesen ist\n", pfad);
			continue;
		}
		neu = realloc(MonsterBilder, (MonsterBilderZahl + 1) * sizeof *MonsterBilder);
		if (!neu) { free(LastLoadedPixels); LastLoadedPixels = NULL; break; }
		MonsterBilder = neu;
		snprintf(MonsterBilder[MonsterBilderZahl].name, sizeof MonsterBilder[0].name, "%.31s", name);
		MonsterBilder[MonsterBilderZahl].getarnt = art && strcmp(art, "getarnt") == 0;
		memset(&MonsterBilder[MonsterBilderZahl].bild, 0, sizeof MonsterBilder[0].bild);
		MonsterBilder[MonsterBilderZahl].bild.rgba = LastLoadedPixels;
		MonsterBilder[MonsterBilderZahl].bild.w = LastLoadedW;
		MonsterBilder[MonsterBilderZahl].bild.h = LastLoadedH;
		MonsterBilderZahl++;
		HasColorSprites++;
		LastLoadedPixels = NULL;
	}
	fclose(f);
}

const ColorSpriteEntry *MonsterErsatz(const char *name, int *getarnt)
{
	unsigned i;
	if (!MonsterBilderZahl || !NeueGrafik || !name) return NULL;
	for (i = 0; i < MonsterBilderZahl; i++)
		if (strcmp(MonsterBilder[i].name, name) == 0) {
			if (getarnt) *getarnt = MonsterBilder[i].getarnt;
			return &MonsterBilder[i].bild;
		}
	return NULL;
}

void FreeColorSprites(void)
{
	ColorSpriteGeneration++;
	FeldBilderFrei();
	MonsterBilderFrei();
	free(Untergrund);
	Untergrund = NULL;
	UntergrundZahl = 0;
	UntergrundPlatz = 0;
	free(Gelaende);
	Gelaende = NULL;
	GelaendeZahl = 0;
	GelaendePlatz = 0;
	free(Feuer);
	Feuer = NULL;
	FeuerZahl = 0;
	FeuerPlatz = 0;
	free(FlaechenListe);
	FlaechenListe = NULL;
	FlaechenListenZahl = 0;
	FlaechenListenPlatz = 0;
	VariantenFreigeben();
	for (int i = 0; i < ColorSpriteCount; i++) {
		free(ColorSpriteMap[i].rgba);
		ColorSpriteMap[i].rgba = NULL;
	}
	ColorSpriteCount = 0;
	HasColorSprites = 0;
	ColorSpriteScale = 1;
	LoadedSpriteDir[0] = '\0';
}

int GetColorSpriteCount(void)
{
	return ColorSpriteCount;
}

/* Liest die xxxxxxxx.png eines Verzeichnisses in die Tabelle. Ein Hash,
   den die ersten `vorrang` Eintraege schon haben (sortiert, aus der
   Spielebene), wird uebergangen. Liefert die Zahl der gelesenen Bilder. */
static int ErsatzbilderLesen(const char *verz, int vorrang)
{
	DIR *d = opendir(verz);
	struct dirent *ent;
	int loaded = 0;
	char path[DateiPfadLaenge];
	SpriteType dummy; /* for LoadSpritePNG downsampling (ignored) */

	if (!d) return 0;
	while ((ent = readdir(d)) != NULL) {
		if (ColorSpriteCount >= MAX_COLOR_SPRITES) break;

		/* Match xxxxxxxx.png (8 hex + .png = 12 chars) */
		int len = strlen(ent->d_name);
		if (len != 12 || strcmp(ent->d_name + 8, ".png") != 0)
			continue;

		uint32_t hash;
		if (sscanf(ent->d_name, "%08x.png", &hash) != 1)
			continue;
		if (vorrang > 0) {
			ColorSpriteEntry key = { .hash = hash };
			if (bsearch(&key, ColorSpriteMap, vorrang,
			            sizeof(ColorSpriteEntry), cmp_color_entry))
				continue;
		}

		if (snprintf(path, sizeof path, "%s/%s", verz, ent->d_name) >= (int)sizeof path) {
			fprintf(stderr, "FEHLER: Pfad zu lang: %s/%s\n", verz, ent->d_name);
			continue;
		}
		LastLoadedPixels = NULL;
		if (LoadSpritePNG(path, &dummy)) {
			if (LastLoadedPixels && LastLoadedW > 16) {
				ColorSpriteMap[ColorSpriteCount].hash = hash;
				ColorSpriteMap[ColorSpriteCount].rgba = LastLoadedPixels;
				ColorSpriteMap[ColorSpriteCount].w = LastLoadedW;
				ColorSpriteMap[ColorSpriteCount].h = LastLoadedH;
				if (LastLoadedW / 16 > ColorSpriteScale)
					ColorSpriteScale = LastLoadedW / 16;
				ColorSpriteCount++;
				HasColorSprites++;
				LastLoadedPixels = NULL;
				loaded++;
			} else {
				free(LastLoadedPixels);
				LastLoadedPixels = NULL;
			}
		}
	}
	closedir(d);
	if (ColorSpriteCount > 0)
		qsort(ColorSpriteMap, ColorSpriteCount,
		      sizeof(ColorSpriteEntry), cmp_color_entry);
	return loaded;
}

/* Bodenvarianten: <dir>/varianten/xxxxxxxx_N.png, N von 1 bis 9 -- eine
   Abwandlung des Bodens xxxxxxxx, aus der die Kachelebene je Feld nach
   seiner Position waehlt (SceneRender.c). Sortiert nach Hash und N.
   Ein Hash, den die ersten `vorrang` Eintraege der Tabelle haben (die
   Spielebene, sortiert), bekommt keine: die gemeinsamen Varianten wandeln
   das gemeinsame Bild ab, nicht das eigene des Spiels -- in Ueber Nedimor
   stand sonst auf jedem zweiten Maschinenkern Gaias Wandverzierung
   (2026-10-11). */
typedef struct { uint32_t hash; int n; ColorSpriteEntry bild; } VarianteEintrag;
static VarianteEintrag *Varianten;
static unsigned VariantenZahl, VariantenPlatz;

static int cmp_variante(const void *a, const void *b)
{
	const VarianteEintrag *x = a, *y = b;
	if (x->hash != y->hash) return (x->hash > y->hash) - (x->hash < y->hash);
	return x->n - y->n;
}

static void VariantenLesen(const char *verz, int vorrang)
{
	DIR *d = opendir(verz);
	struct dirent *ent;
	char path[DateiPfadLaenge];
	SpriteType dummy;
	if (!d) return;
	while ((ent = readdir(d)) != NULL) {
		uint32_t hash;
		int n;
		if (strlen(ent->d_name) != 14 || strcmp(ent->d_name + 10, ".png") != 0
		 || ent->d_name[8] != '_')
			continue;
		if (sscanf(ent->d_name, "%08x_%1d.png", &hash, &n) != 2 || n < 1)
			continue;
		if (vorrang > 0) {
			ColorSpriteEntry key = { .hash = hash };
			if (bsearch(&key, ColorSpriteMap, vorrang,
			            sizeof(ColorSpriteEntry), cmp_color_entry))
				continue;
		}
		if (snprintf(path, sizeof path, "%s/%s", verz, ent->d_name) >= (int)sizeof path) {
			fprintf(stderr, "FEHLER: Pfad zu lang: %s/%s\n", verz, ent->d_name);
			continue;
		}
		LastLoadedPixels = NULL;
		if (!LoadSpritePNG(path, &dummy)) continue;
		if (!LastLoadedPixels || LastLoadedW <= 16) {
			free(LastLoadedPixels); LastLoadedPixels = NULL; continue;
		}
		if (VariantenZahl == VariantenPlatz) {
			unsigned platz = VariantenPlatz ? VariantenPlatz * 2 : 256;
			VarianteEintrag *neu = realloc(Varianten, platz * sizeof *neu);
			if (!neu) { free(LastLoadedPixels); LastLoadedPixels = NULL; break; }
			Varianten = neu; VariantenPlatz = platz;
		}
		Varianten[VariantenZahl].hash = hash;
		Varianten[VariantenZahl].n = n;
		Varianten[VariantenZahl].bild.hash = hash;
		Varianten[VariantenZahl].bild.rgba = LastLoadedPixels;
		Varianten[VariantenZahl].bild.w = LastLoadedW;
		Varianten[VariantenZahl].bild.h = LastLoadedH;
		VariantenZahl++;
		LastLoadedPixels = NULL;
	}
	closedir(d);
	if (VariantenZahl > 1)
		qsort(Varianten, VariantenZahl, sizeof *Varianten, cmp_variante);
}

static void VariantenFreigeben(void)
{
	unsigned i;
	for (i = 0; i < VariantenZahl; i++) free(Varianten[i].bild.rgba);
	free(Varianten);
	Varianten = NULL;
	VariantenZahl = VariantenPlatz = 0;
}

int SpriteVariantenZahl(uint32_t hash)
{
	unsigned i;
	int n = 0;
	if (!NeueGrafik) return 0;
	for (i = 0; i < VariantenZahl; i++)
		if (Varianten[i].hash == hash) n++;
	return n;
}

const ColorSpriteEntry *SpriteVariante(uint32_t hash, int k)
{
	unsigned i;
	int n = 0;
	for (i = 0; i < VariantenZahl; i++)
		if (Varianten[i].hash == hash && n++ == k)
			return &Varianten[i].bild;
	return NULL;
}

void LoadSpriteReplacementsFuer(const char *spritedir, const char *spiel)
{
	char schluessel[sizeof LoadedSpriteDir], ebene[600];
	int loaded = 0;

	if (spiel && !spiel[0]) spiel = NULL;
	/* The map is keyed by sprite content hash, so for one directory and
	   one game it never changes -- re-reading the PNG directory on each
	   sprite load is pure cost. Serve a repeat load from memory. The game
	   is part of the key: its own layer differs from the next game's.
	   FreeColorSprites() clears the key, so an explicit free still forces
	   a genuine reload. */
	snprintf(schluessel, sizeof schluessel, "%s%s%s", spritedir,
	         spiel ? "|" : "", spiel ? spiel : "");
	if (ColorSpriteCount > 0 && strcmp(LoadedSpriteDir, schluessel) == 0)
		return;

	FreeColorSprites();
	snprintf(LoadedSpriteDir, sizeof LoadedSpriteDir, "%s", schluessel);
	ColorSpriteLoadCount++;
	ColorSpriteGeneration++;

	/* Die Spielebene zuerst; was sie hat, ueberspringt die gemeinsame. */
	if (spiel) {
		snprintf(ebene, sizeof ebene, "%s/spiele/%s", spritedir, spiel);
		loaded += ErsatzbilderLesen(ebene, 0);
		FeldBilderLaden(ebene);
		MonsterBilderLaden(ebene);
		UntergrundLaden(ebene);
		GelaendeLaden(ebene);
		FeuerLaden(ebene);
		FlaechenLaden(ebene);
	}
	/* Die Varianten vor der gemeinsamen Ebene: solange stehen am Anfang
	   der Tabelle genau die Bilder des Spiels. */
	snprintf(ebene, sizeof ebene, "%s/varianten", spritedir);
	VariantenLesen(ebene, ColorSpriteCount);
	loaded += ErsatzbilderLesen(spritedir, ColorSpriteCount);
	MonsterBilderLaden(spritedir);
	UntergrundLaden(spritedir);
	UntergrundOrdnen();
	GelaendeLaden(spritedir);
	GelaendeOrdnen();
	FeuerLaden(spritedir);
	if (FeuerZahl > 1) qsort(Feuer, FeuerZahl, sizeof *Feuer, cmp_hash);
	FlaechenLaden(spritedir);
	FlaechenOrdnen();

	if (loaded > 0)
		printf("Loaded %d color sprites (scale=%u) from %s\n",
		       loaded, ColorSpriteScale, schluessel);
}

void LoadSpriteReplacements(const char *spritedir)
{
	LoadSpriteReplacementsFuer(spritedir, NULL);
}

/* Stimmt die Buchfuehrung mit den Pixeln?
 *
 * Die Kachelkarte und die Textebene sind Aussagen ueber den Bildspeicher,
 * und seit L3 zeichnet das neu gesetzte Fenster nach ihnen statt nach den
 * Pixeln. Jede Stelle, die Pixel bewegt, ohne beide mitzufuehren, macht
 * aus einer Aussage eine Behauptung -- Copy() tat das, und ein Dialog in
 * Das Taschentuch stand leer da. Hier wird es gegen die Pixel geprueft:
 * nennt die Karte ein Bild, muessen genau seine Pixel dastehen; nennt die
 * Ebene ein Zeichen, muss es dastehen -- umgedreht, wo die Zelle es sagt
 * --, bis auf acht Pixel: so viel darf eine Rahmenlinie durch eine Zelle
 * ziehen.
 *
 * Und fuer die Leinwand des Fensters dazu: sie muss Punkt fuer Punkt und
 * Eintrag fuer Eintrag sein, was der alte Schirm an ihrer Stelle traegt.
 * Beide werden von denselben Operationen beschrieben; laeuft eine davon
 * an der Leinwand vorbei, zeigt das Fenster etwas anderes als bisher. */
static void Abweichung(unsigned *n, char *erste, size_t groesse,
                       const char *fmt, int a, int b, int c, int d, int e, int f)
{
	if (!*n && erste && groesse)
		snprintf(erste, groesse, fmt, a, b, c, d, e, f);
	(*n)++;
}

static unsigned LeinwandPruefen(const LeinwandTyp *L, const char *wer,
                                unsigned n0, char *erste, size_t groesse)
{
	unsigned x, y, n = n0, h;
	char fmt[160];
	for (x = 0; x < L->b; x++)
		for (y = 0; y < L->h; y++) {
			const SpriteType *s;
			TileInfo t = L->kachel[x * L->h + y];
			if (t.bank < 0) continue;
			snprintf(fmt, sizeof fmt, "%s: Kachel %%d,%%d nennt Bank %%d "
			         "Bild %%d, Pixelzeile %%d ist %%04x", wer);
			if (t.index < 0 || t.index >= MaxSprites) {
				Abweichung(&n, erste, groesse, fmt, (int)(L->ox + x),
				           (int)(L->oy + y), t.bank, t.index, 0, 0);
				continue;
			}
			switch (t.bank) {
			case 0: s = &FelderSprite[t.index]; break;
			case 1: s = &MonsterSprite[t.index]; break;
			case 2: s = &SystemSprite[t.index]; break;
			default: s = &GegenSprite[t.index]; break;
			}
			for (h = 0; h < 16; h++)
				if (ntohs(L->pix[(y * 16 + h) * L->b + x]) != (*s)[h]) break;
			if (h < 16)
				Abweichung(&n, erste, groesse, fmt, (int)(L->ox + x),
				           (int)(L->oy + y), t.bank, t.index, (int)h,
				           ntohs(L->pix[(y * 16 + h) * L->b + x]));
		}
	for (x = 0; x < LeinwandZellenX(L); x++)
		for (y = 0; y < LeinwandZellenY(L); y++) {
			unsigned i = x * LeinwandZellenY(L) + y;
			unsigned cp = L->text[i], anders = 0;
			unsigned char kehr = L->umgedreht[i] ? 0xFF : 0;
			const unsigned char *g;
			if (cp == 0) continue;
			g = GlyphFor(cp);
			for (h = 0; h < 16; h++) {
				uint16_t w = ntohs(L->pix[(y * 16 + h) * L->b + x / 2]);
				unsigned z = x % 2 ? (w & 0xFF) : (w >> 8);
				unsigned d = (z ^ g[h] ^ kehr) & 0xFF;
				while (d) { anders += d & 1; d >>= 1; }
			}
			if (anders > 8) {
				snprintf(fmt, sizeof fmt, "%s: Zelle %%d,%%d nennt U+%%04X%%s, "
				         "%%d Pixel anders", wer);
				if (!n && erste && groesse)
					snprintf(erste, groesse, fmt,
					         (int)(L->ox * ZeichenJeKachelX + x),
					         (int)(L->oy * ZeichenJeKachelY + y), cp,
					         kehr ? " umgedreht" : "", (int)anders);
				n++;
			}
		}
	return n - n0;
}

unsigned BuchfuehrungPruefen(char *erste, size_t groesse)
{
	unsigned n = 0, x, y;
	const LeinwandTyp *F = FensterLeinwand();
	if (erste && groesse) erste[0] = '\0';
	if (AltschirmBeschreiben)
		n += LeinwandPruefen(&Schirm, "Schirm", n, erste, groesse);
	if (!F) return n;
	n += LeinwandPruefen(F, "Fenster", n, erste, groesse);
	/* Ohne beschriebenen Schirm gibt es nichts zu vergleichen. */
	if (!AltschirmBeschreiben) return n;
	for (y = 0; y < F->h * KachelKante; y++)
		for (x = 0; x < F->b; x++) {
			unsigned gy = F->oy * KachelKante + y;
			uint16_t a = F->pix[y * F->b + x];
			uint16_t b = Bildschirm[gy * RasterBreite + F->ox + x];
			if (a != b)
				Abweichung(&n, erste, groesse, "Fensterleinwand: Wort %d "
				           "der Zeile %d ist %04x, der Schirm %04x%.0d%.0d",
				           (int)(F->ox + x), (int)gy, ntohs(a), ntohs(b), 0, 0);
		}
	for (x = 0; x < LeinwandZellenX(F); x++)
		for (y = 0; y < LeinwandZellenY(F); y++) {
			unsigned i = x * LeinwandZellenY(F) + y;
			unsigned gx = F->ox * ZeichenJeKachelX + x;
			unsigned gy = F->oy * ZeichenJeKachelY + y;
			if (F->text[i] != TextMap[gx][gy]
			 || F->umgedreht[i] != UmgedrehtMap[gx][gy])
				Abweichung(&n, erste, groesse, "Fensterleinwand: Zelle %d,%d "
				           "nennt U+%04X/%d, der Schirm U+%04X/%d",
				           (int)gx, (int)gy, (int)F->text[i],
				           F->umgedreht[i], (int)TextMap[gx][gy],
				           UmgedrehtMap[gx][gy]);
		}
	for (x = 0; x < F->b; x++)
		for (y = 0; y < F->h; y++) {
			TileInfo a = F->kachel[x * F->h + y];
			TileInfo b = TileMap[F->ox + x][F->oy + y];
			if (a.bank != b.bank || (a.bank >= 0 && a.index != b.index))
				Abweichung(&n, erste, groesse, "Fensterleinwand: Kachel %d,%d "
				           "nennt %d/%d, der Schirm %d/%d",
				           (int)(F->ox + x), (int)(F->oy + y), a.bank,
				           a.index, b.bank, b.index);
		}
	return n;
}

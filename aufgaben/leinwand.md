## Task: make two copy routines fast on a 68030

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). It draws windows into 1-bit canvases.
Two routines move canvas contents byte by byte through small function calls. On the TT one call takes 0.75 seconds; in some turns the game makes 17 of them.

Write fast versions of `LeinwandKopieren` and `ScrollUp` in `plattform/leinwand_schnell.inc`. At the moment that file only calls the slow originals.
The file is appended to the end of Graphics.c, so you can use everything that is static there (`Schirm`, `FensterLw`, `FensterLwOffen`, `Ziel`, `Schmutzig`, helper functions, types). The slow originals are named
`LeinwandKopierenAlt` and `ScrollUpAlt` in the build. You may add static helper functions. The complete file that gets compiled is `build/engine/Graphics.c` (generated, do not edit).

### What must hold
1. The result is exactly the same as that of the slow version, for both canvases: points (`pix`), text layer (`text`, `umgedreht`), tiles (`kachel`), dirty area and the counter in `Ziel`. This includes areas that lie partly
   outside a canvas, overlapping source and target, odd positions and widths, with and without an open window, `AltschirmBeschreiben` 0 and 1.
2. Speed on the TT compared with the slow version: window of 464x256 points moved up by 16 lines (this calls `LeinwandKopieren` with `quelle` NULL) at least 12 times as fast, picture strip 480x16 at least 5 times,
   `ScrollUp` of 28x23 tiles at least 10 times.
3. Plain C (gnu99, gcc 4.6 for the Atari), no assembler. The same code runs on the PC (64 bit, little endian) and on the Atari (32 bit, big endian). `pix` holds the words in big-endian byte order on both, so treat it as bytes or copy whole words.
   No reads or writes outside the arrays: the PC test runs with AddressSanitizer.

### What the check does (`make pruefe A=leinwand`, 20 to 90 seconds)
First 30000 random cases on the PC, new against old. It prints the first case that differs, with all parameters. Then the speed test in the Atari emulator. Then three whole games on PC and TT that must behave the same.

### Hints
- Where the time goes: the byte loops call `LwByte`, `LwWort` and `QuelleFuer` for every byte. Clip the rectangle once, then copy whole rows with memcpy or memmove.
- When points are fast, the text layer (`TextEbeneKopieren`, about 900 cells) and the tiles become the next cost. Note that `text`, `umgedreht` and `kachel` are stored column by column: index = column * height + row.
- `LeinwandKopieren` works on the open window first and on `Schirm` after that, and the window reads from `Schirm` where the source lies outside the window. This order matters.
- Division and multiplication are slow on the 68030, and so are function calls in inner loops.

### Types (Graphics.h)
```c
typedef struct {
	unsigned b, h;              /* Kacheln */
	unsigned ox, oy;            /* wo sie im alten Schirm liegt, Kacheln */
	uint16_t *pix;              /* Zeile um Zeile, b Worte, Big-Endian */
	unsigned *text;             /* Codepoint je Zelle, [zx * zh + zy] */
	unsigned char *umgedreht;   /* je Zelle, dieselbe Anordnung */
	TileInfo *kachel;           /* je Kachel, [tx * h + ty] */
	/* Eine markierte Zeile, Kacheln der Leinwand von markeX1 bis
	   markeX2 in markeY: was gewaehlt ist (der Rucksack). Ein Modell,
	   keine umgedrehten Zellen -- gesetzter Text haette darauf keinen
	   Grund. */
	int marke;
	unsigned markeX1, markeX2, markeY;
} LeinwandTyp;

```
KachelKante = 16, RasterBreite = 40, RasterHoehe = 25 (tiles of the old screen), ZeichenBreite = 8, ZeichenHoehe = 16, TextRasterBreite = 80, TextRasterHoehe = 25.

### The slow code (Graphics.c)
```c
static void Ziel(int x1, int y1, int x2, int y2)
{
	if (AltschirmBeschreiben) return;
	if (FensterLwOffen
	 && x2 >= (int)FensterLw.ox && x1 < (int)(FensterLw.ox + FensterLw.b)
	 && y2 >= (int)FensterLw.oy && y1 < (int)(FensterLw.oy + FensterLw.h))
		return;
	InsLeereGeschrieben++;
}

static uint16_t *LwWort(const LeinwandTyp *L, int wx, int py)
{
	int lx = wx - (int)L->ox, ly = py - (int)(L->oy * KachelKante);
	if (lx < 0 || ly < 0 || lx >= (int)L->b || ly >= (int)(L->h * KachelKante))
		return NULL;
	return &L->pix[(unsigned)ly * L->b + (unsigned)lx];
}

static unsigned char *LwByte(const LeinwandTyp *L, int bx, int py)
{
	uint16_t *w = LwWort(L, bx / 2, py);
	return w ? (unsigned char *)w + (bx % 2) : NULL;
}

static int LwZelle(const LeinwandTyp *L, int zx, int zy)
{
	int lx = zx - (int)(L->ox * ZeichenJeKachelX);
	int ly = zy - (int)(L->oy * ZeichenJeKachelY);
	if (lx < 0 || ly < 0 || lx >= (int)LeinwandZellenX(L)
	 || ly >= (int)LeinwandZellenY(L))
		return -1;
	return lx * (int)LeinwandZellenY(L) + ly;
}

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

```

Start now: read plattform/leinwand_schnell.inc, write a first fast version of LeinwandKopieren, run `make pruefe A=leinwand`, then go on with ScrollUp.

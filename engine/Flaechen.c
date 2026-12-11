/* Gerechnete Bodenflaechen. Siehe Flaechen.h.
 *
 * Der Port folgt flaechen.py Zeile fuer Zeile, mit denselben
 * Gleitkommaausdruecken in derselben Reihenfolge -- daran haengt, dass die
 * Referenz aus dem Prototyp (tests/fixtures/flaechen_referenz.bin) Pixel
 * fuer Pixel wiederkommt. Was numpy auf dem ganzen Feld rechnet, rechnet
 * er nur dort, wo es gelesen wird (in der Maske), und was scipy beisteuert
 * -- die exakte euklidische Distanztransformation, das Oeffnen mit einer
 * Scheibe, das Zusammenhangslabel, die naechsten Nachbarn im kd-Baum --
 * ist hier selbst geschrieben. */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "Flaechen.h"

#define K FlaecheKante

/* ------------------------------------------------------------ Mischung */

/* ArtAmOrt aus SceneRender.c, und mische() im Prototyp. */
static uint32_t Mische(uint32_t x, uint32_t y, uint32_t salz)
{
	uint32_t m = (x * 0x9E3779B1u) ^ (y * 0x85EBCA77u) ^ salz;
	m ^= m >> 15; m *= 0x2C1B3C6Du;
	m ^= m >> 12; m *= 0x297A2D39u;
	m ^= m >> 15;
	return m;
}

static double Zufall01(int64_t x, int64_t y, uint32_t salz)
{
	return (double)Mische((uint32_t)x, (uint32_t)y, salz) / 4294967296.0;
}

/* Pythons % auf Gleitkommazahlen: das Ergebnis hat das Vorzeichen des
   Teilers. */
static double PyMod(double a, double b)
{
	double r = fmod(a, b);
	if (r != 0.0 && ((r < 0.0) != (b < 0.0))) r += b;
	return r;
}

static int64_t FloorDiv(int64_t a, int64_t b)
{
	int64_t q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
	return q;
}

unsigned FlaechenIndex(char c)
{
	unsigned i;
	for (i = 1; i < FlaechenPalettenZahl; i++)
		if (FlaechenZeichen[i] == c) return i;
	return 0;
}

/* ------------------------------------------------------------ Rauschen */

/* Geglaettetes Wertrauschen in Weltkoordinaten, wie rauschen() im
   Prototyp. Was nur von der Spalte oder nur von der Zeile abhaengt, und
   die Gitterwerte, werden einmal je Bereich gerechnet: sonst kostete jedes
   Pixel vier Mischungen je Rauschen. */
typedef struct {
	int64_t imin, jmin;
	int ni, nj;
	int64_t *ic, *jr;        /* Gitterzelle je Spalte, je Zeile */
	double *tx, *ty;         /* geglaetteter Anteil */
	double *gitter;          /* zufall01(i, j) fuer imin.., jmin.. */
} Rauschen;

static void RauschenFrei(Rauschen *r)
{
	free(r->ic); free(r->jr); free(r->tx); free(r->ty); free(r->gitter);
	memset(r, 0, sizeof *r);
}

static int RauschenBauen(Rauschen *r, double zelle, uint32_t salz,
                         int64_t X0, int64_t Y0, int W, int H)
{
	int c, i, j;
	int64_t imax, jmax;
	memset(r, 0, sizeof *r);
	r->ic = (int64_t *)malloc((size_t)W * sizeof *r->ic);
	r->tx = (double *)malloc((size_t)W * sizeof *r->tx);
	r->jr = (int64_t *)malloc((size_t)H * sizeof *r->jr);
	r->ty = (double *)malloc((size_t)H * sizeof *r->ty);
	if (!r->ic || !r->tx || !r->jr || !r->ty) { RauschenFrei(r); return 0; }
	for (c = 0; c < W; c++) {
		double gx = (double)(X0 + c) / zelle;
		double f = floor(gx);
		double t = gx - f;
		r->ic[c] = (int64_t)f;
		r->tx[c] = t * t * (3 - 2 * t);
	}
	for (c = 0; c < H; c++) {
		double gy = (double)(Y0 + c) / zelle;
		double f = floor(gy);
		double t = gy - f;
		r->jr[c] = (int64_t)f;
		r->ty[c] = t * t * (3 - 2 * t);
	}
	r->imin = r->ic[0]; imax = r->ic[W - 1];
	r->jmin = r->jr[0]; jmax = r->jr[H - 1];
	r->ni = (int)(imax - r->imin + 2);
	r->nj = (int)(jmax - r->jmin + 2);
	r->gitter = (double *)malloc((size_t)r->ni * r->nj * sizeof *r->gitter);
	if (!r->gitter) { RauschenFrei(r); return 0; }
	for (j = 0; j < r->nj; j++)
		for (i = 0; i < r->ni; i++)
			r->gitter[(size_t)j * r->ni + i] =
				Zufall01(r->imin + i, r->jmin + j, salz);
	return 1;
}

static double RauschenBei(const Rauschen *r, int c, int z)
{
	int i = (int)(r->ic[c] - r->imin), j = (int)(r->jr[z] - r->jmin);
	const double *g = r->gitter + (size_t)j * r->ni + i;
	double tx = r->tx[c], ty = r->ty[z];
	double a = g[0], b = g[1], cc = g[r->ni], d = g[r->ni + 1];
	return (a * (1 - tx) + b * tx) * (1 - ty) + (cc * (1 - tx) + d * tx) * ty;
}

/* ------------------------------------------------------------ Distanzen */

#define Unendlich 0x3fffffff

/* Das Quadrat des euklidischen Abstands jedes Pixels zum naechsten Pixel
   mit vg == 0 -- exakt, in ganzen Zahlen (Felzenszwalb und Huttenlocher:
   erst je Spalte, dann je Zeile die untere Huelle der Parabeln). Gibt es
   keinen Hintergrund, rechnet scipy den Abstand zu (Zeile -1, Spalte 0);
   mit `wieScipy` tut das hier dasselbe, sonst bleibt es Unendlich. */
static int Edt(const unsigned char *vg, int W, int H, int32_t *sq, int wieScipy)
{
	int x, y, k, hat = 0;
	int32_t *d = (int32_t *)malloc((size_t)W * sizeof *d);
	int *v = (int *)malloc((size_t)W * sizeof *v);
	double *z = (double *)malloc((size_t)(W + 1) * sizeof *z);
	int64_t *g = (int64_t *)malloc((size_t)W * sizeof *g);
	if (!d || !v || !z || !g) { free(d); free(v); free(z); free(g); return 0; }

	/* Spalten: Abstand nach oben, dann nach unten. */
	for (x = 0; x < W; x++) d[x] = Unendlich;
	for (y = 0; y < H; y++) {
		const unsigned char *zeile = vg + (size_t)y * W;
		int32_t *s = sq + (size_t)y * W;
		for (x = 0; x < W; x++) {
			if (!zeile[x]) { d[x] = 0; hat = 1; }
			else if (d[x] < Unendlich) d[x]++;
			s[x] = d[x];
		}
	}
	if (!hat) {
		for (y = 0; y < H; y++)
			for (x = 0; x < W; x++)
				sq[(size_t)y * W + x] = wieScipy
					? (y + 1) * (y + 1) + x * x : Unendlich;
		free(d); free(v); free(z); free(g);
		return 1;
	}
	for (x = 0; x < W; x++) d[x] = Unendlich;
	for (y = H - 1; y >= 0; y--) {
		const unsigned char *zeile = vg + (size_t)y * W;
		int32_t *s = sq + (size_t)y * W;
		for (x = 0; x < W; x++) {
			if (!zeile[x]) d[x] = 0;
			else if (d[x] < Unendlich) d[x]++;
			if (d[x] < s[x]) s[x] = d[x];
		}
	}
	/* Zeilen: Minimum ueber q von (x-q)^2 + g(q). */
	for (y = 0; y < H; y++) {
		int32_t *s = sq + (size_t)y * W;
		int erst = -1;
		for (x = 0; x < W; x++) {
			g[x] = s[x] >= Unendlich ? -1 : (int64_t)s[x] * s[x];
			if (erst < 0 && g[x] >= 0) erst = x;
		}
		if (erst < 0) continue;   /* kommt nicht vor, siehe oben */
		k = 0; v[0] = erst; z[0] = -1e300; z[1] = 1e300;
		for (x = erst + 1; x < W; x++) {
			double sx;
			if (g[x] < 0) continue;
			/* Schnitt der Parabel von x mit der von v[k]; z[0] ist
			   minus unendlich, also endet die Schleife bei k = 0. */
			for (;;) {
				int q = v[k];
				sx = ((double)(g[x] + (int64_t)x * x) - (double)(g[q] + (int64_t)q * q))
				     / (2.0 * (double)(x - q));
				if (sx > z[k]) break;
				k--;
			}
			k++; v[k] = x; z[k] = sx; z[k + 1] = 1e300;
		}
		k = 0;
		for (x = 0; x < W; x++) {
			int64_t dx;
			while (z[k + 1] < (double)x) k++;
			dx = x - v[k];
			s[x] = (int32_t)(dx * dx + g[v[k]]);
		}
	}
	free(d); free(v); free(z); free(g);
	return 1;
}

/* Die Form einer Flaeche ist die, die das Ufer zeichnet (SchnitteBauen
   und UferZeichnen in SceneRender.c, form in flaechen.py): an einer
   Treppenstufe (1:1 oder 1:2) schneidet die Seite mit dem niederen Rang
   ihre vorspringende Ecke entlang der Linie durch ihre beiden
   einspringenden Ecken ab, und die andere bekommt das Dreieck; jede andere
   freie Ecke wird mit einer halben Kachel gerundet, wenn ihre beiden
   geraden Nachbarn dieselbe Klasse haben, und mit ihr gefuellt. Welche Ecke frei und welche eine
   Stufe ist, entscheiden die Klassen wie beim Ufer (UferGleich): jedes
   Feld hat die Klasse seines Bodens, ein festes Feld und alles jenseits
   des Bereichs zaehlen als gleich. Die Maske uebernimmt aber nur Schnitte
   zwischen Weichem und Flaeche -- gegen eine Mauer, einen Weg ohne Flaeche
   oder Wasser zeichnet weiter das Ufer.

   Ganzzahlig, damit Prototyp und Port dasselbe Pixel treffen: U und V
   sind der doppelte Abstand der Pixelmitte von der Ecke. */
#define StufeLaengeMax 2

/* Rang je Gelaende, wie UferRang. Die Nummern sind die von Graphics.h
   (FlaechenGelaende*), die Flaechen.c nicht einbindet. */
static int RangGelaende(int g)
{
	switch (g) {
	case FlaechenGelaendeWasser: return 7;
	case FlaechenGelaendeWeg:    return 6;
	case FlaechenGelaendeSand:   return 5;
	case FlaechenGelaendeErde:   return 4;
	case FlaechenGelaendeWiese:  return 3;
	case FlaechenGelaendeWald:   return 2;
	case FlaechenGelaendeFels:   return 1;
	}
	return 0;
}

static int WeichGelaende(int g)
{
	return g == FlaechenGelaendeWiese || g == FlaechenGelaendeSand
	    || g == FlaechenGelaendeErde || g == FlaechenGelaendeWald;
}

typedef struct {
	int w, h;            /* Felder */
	const int *code;     /* Gelaende je Feld, -1 fest */
} FormKlassen;

/* UferGleich: fest und jenseits des Bereichs gleich, Wasser und Land
   verschieden, Land ohne Namen gleich allem anderen Land. */
static int FormGleich(const FormKlassen *f, int x, int y, int k)
{
	int c;
	if (x < 0 || y < 0 || x >= f->w || y >= f->h) return 1;
	c = f->code[y * f->w + x];
	if (c < 0 || c == k) return 1;
	if ((c == FlaechenGelaendeWasser) != (k == FlaechenGelaendeWasser)) return 0;
	return c == FlaechenGelaendeLand || k == FlaechenGelaendeLand;
}

static int FormDrin(const FormKlassen *f, int x, int y)
{
	return x >= 0 && y >= 0 && x < f->w && y < f->h && f->code[y * f->w + x] >= 0;
}

/* Setzt im Rechteck [x0,x1) x [y0,y1) die Pixel, die `dreieck` (lh, lk)
   oder sonst der Viertelkreis abschneidet, auf `wert`. */
static void FormSetzen(unsigned char *lab, int W, int H, int x0, int x1, int y0, int y1,
                       int cx, int cy, int sx, int sy, int dreieck, int lh, int lk,
                       unsigned char wert)
{
	int px, py;
	const int R = K / 2;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > W) x1 = W;
	if (y1 > H) y1 = H;
	for (py = y0; py < y1; py++) {
		long V = (long)sy * (2L * K * cy - (2L * py + 1));
		for (px = x0; px < x1; px++) {
			long U = (long)sx * (2L * K * cx - (2L * px + 1));
			int weg = dreieck ? U * lk + V * lh < 2L * K * lh * lk
			                  : (2L * R - U) * (2L * R - U) + (2L * R - V) * (2L * R - V)
			                    > (2L * R) * (2L * R);
			if (weg) lab[(size_t)py * W + px] = wert;
		}
	}
}

static int Mini(int a, int b) { return a < b ? a : b; }

/* Nimmt die Maske an diesem Feld teil: eine Flaeche oder Weiches. */
static int FormTeil(const FlaechenAuftrag *a, const int *code, int fw, int x, int y)
{
	return a->felder[y * fw + x].art || WeichGelaende(code[y * fw + x]);
}
static int Maxi(int a, int b) { return a > b ? a : b; }

/* Pixelmaske der Flaeche `art`: erst die Felder, dann in der Reihenfolge,
   in der UferZeichnen zeichnet -- alle Stufen, dann die Rundungen, Felder
   spaltenweise --, und spaeter Geschriebenes gilt. */
static int Form(const FlaechenAuftrag *a, int art, unsigned char *lab)
{
	int fw = a->w + 2 * a->rand, fh = a->h + 2 * a->rand, W = fw * K, H = fh * K;
	int *code = (int *)malloc((size_t)fw * fh * sizeof *code);
	unsigned char *ende = (unsigned char *)calloc((size_t)(fw + 1) * (fh + 1), 1);
	FormKlassen fk;
	int x, y, phase, i;
	if (!code || !ende) { free(code); free(ende); return 0; }
	for (i = 0; i < fw * fh; i++) {
		const FlaechenFeld *f = &a->felder[i];
		code[i] = (int)f->klasse - 1;
		/* eine Flaeche, deren Bild gelaende.tsv nicht nennt, ist ihr Boden */
		if (f->art && code[i] <= FlaechenGelaendeLand)
			code[i] = f->art == FlaechePflaster ? FlaechenGelaendeWeg : FlaechenGelaendeWald;
	}
	fk.w = fw; fk.h = fh; fk.code = code;
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++)
			lab[(size_t)y * W + x] = a->felder[(y / K) * fw + x / K].art == art;
	for (phase = 0; phase < 2; phase++)
	for (x = 0; x < fw; x++)
		for (y = 0; y < fh; y++) {
			int k = code[y * fw + x], frei[4], z, sx, sy, n = 0;
			if (k < 0) continue;
			for (sx = -1; sx <= 1; sx += 2)
				for (sy = -1; sy <= 1; sy += 2)
					frei[n++] = !FormGleich(&fk, x + sx, y, k) && !FormGleich(&fk, x, y + sy, k)
					         && !FormGleich(&fk, x + sx, y + sy, k);
			z = frei[0] + frei[1] + frei[2] + frei[3];
			n = 0;
			for (sx = -1; sx <= 1; sx += 2)
				for (sy = -1; sy <= 1; sy += 2) {
					int cx = x + (sx > 0), cy = y + (sy > 0);
					int stufe = 0, lh = 1, lk = 1, nx = x + sx, ny = y;
					if (!frei[n++]) continue;
					if (z == 1) {
						int hh = 1, vv = 1;
						while (hh < StufeLaengeMax && FormGleich(&fk, x - hh * sx, y, k)
						    && !FormGleich(&fk, x - hh * sx, y + sy, k))
							hh++;
						while (vv < StufeLaengeMax && FormGleich(&fk, x, y - vv * sy, k)
						    && !FormGleich(&fk, x + sx, y - vv * sy, k))
							vv++;
						if ((hh == 1 || vv == 1)
						 && FormGleich(&fk, x - hh * sx, y, k)
						 && FormGleich(&fk, x - hh * sx, y + sy, k)
						 && FormGleich(&fk, x, y - vv * sy, k)
						 && FormGleich(&fk, x + sx, y - vv * sy, k)) {
							stufe = 1; lh = hh; lk = vv;
						}
					}
					if (stufe != (phase == 0)) continue;
					if (!FormDrin(&fk, nx, ny)) continue;
					/* An einer Stufe schneidet nur der niedere Rang. */
					if (stufe && RangGelaende(k) > RangGelaende(code[ny * fw + nx])) continue;
					if (stufe) {
						int ex = cx - lh * sx, ey = cy - lk * sy;
						if (ex >= 0 && ex <= fw) ende[cy * (fw + 1) + ex] = 1;
						if (ey >= 0 && ey <= fh) ende[ey * (fw + 1) + cx] = 1;
						if (FormTeil(a, code, fw, x, y) && FormTeil(a, code, fw, nx, ny))
							FormSetzen(lab, W, H, Mini(cx * K, ex * K), Maxi(cx * K, ex * K),
							           Mini(cy * K, ey * K), Maxi(cy * K, ey * K),
							           cx, cy, sx, sy, 1, lh, lk,
							           a->felder[ny * fw + nx].art == art);
					} else {
						int R = K / 2, vy = y + sy;
						if (ende[cy * (fw + 1) + cx]) continue;
						/* Gerundet wird nur, wo dieselbe Klasse um die Ecke
						   geht: beide geraden Nachbarn gleich. Wo drei Klassen
						   zusammenstossen, bliebe sonst eine Spitze der dritten
						   stehen (Eritra). */
						if (!FormDrin(&fk, x, vy) || code[vy * fw + x] != code[ny * fw + nx])
							continue;
						if (FormTeil(a, code, fw, x, y) && FormTeil(a, code, fw, nx, ny))
							FormSetzen(lab, W, H, Mini(cx * K, cx * K - R * sx),
							           Maxi(cx * K, cx * K - R * sx),
							           Mini(cy * K, cy * K - R * sy), Maxi(cy * K, cy * K - R * sy),
							           cx, cy, sx, sy, 0, 1, 1,
							           a->felder[ny * fw + nx].art == art);
					}
				}
		}
	free(code); free(ende);
	return 1;
}

/* Ein Feld der Flaeche ohne Nachbarn derselben Flaeche in den vier
   Richtungen ist ein Fleck (jenseits des Bereichs zaehlt nicht). */
static int Fleck(const FlaechenAuftrag *a, int x, int y, int art)
{
	int fw = a->w + 2 * a->rand, fh = a->h + 2 * a->rand;
	const FlaechenFeld *f = a->felder;
	if (f[y * fw + x].art != art) return 0;
	if (x > 0 && f[y * fw + x - 1].art == art) return 0;
	if (x + 1 < fw && f[y * fw + x + 1].art == art) return 0;
	if (y > 0 && f[(y - 1) * fw + x].art == art) return 0;
	if (y + 1 < fh && f[(y + 1) * fw + x].art == art) return 0;
	return 1;
}

/* ------------------------------------------------------------ Pflaster */

#define PflS    12.5
#define PflSy   .86
#define PflJit  .28
#define Fuge    0.85

/* Das Keimgitter des Mosaiks, einmal je Bereich: Lage und Kennung jedes
   Keims (i, j). */
typedef struct {
	int64_t imin, jmin;
	int ni, nj;
	double *sx, *sy;
	int64_t *kid;
} Keime;

static void KeimeFrei(Keime *k)
{
	free(k->sx); free(k->sy); free(k->kid);
	memset(k, 0, sizeof *k);
}

static int KeimeBauen(Keime *k, double xmin, double xmax, double ymin, double ymax,
                      uint32_t salz)
{
	double Sy = PflS * PflSy;
	int i, j;
	k->imin = (int64_t)floor(xmin / PflS) - 2;
	k->jmin = (int64_t)floor(ymin / Sy) - 1;
	k->ni = (int)((int64_t)floor(xmax / PflS) + 2 - k->imin + 1);
	k->nj = (int)((int64_t)floor(ymax / Sy) + 2 - k->jmin + 1);
	k->sx = (double *)malloc((size_t)k->ni * k->nj * sizeof *k->sx);
	k->sy = (double *)malloc((size_t)k->ni * k->nj * sizeof *k->sy);
	k->kid = (int64_t *)malloc((size_t)k->ni * k->nj * sizeof *k->kid);
	if (!k->sx || !k->sy || !k->kid) { KeimeFrei(k); return 0; }
	for (j = 0; j < k->nj; j++)
		for (i = 0; i < k->ni; i++) {
			int64_t ii = k->imin + i, jj = k->jmin + j;
			size_t p = (size_t)j * k->ni + i;
			k->sx[p] = ((double)ii + .5 + .5 * (double)(jj & 1)
			            + (Zufall01(ii, jj, salz) - .5) * 2 * PflJit) * PflS;
			k->sy[p] = ((double)jj + .5
			            + (Zufall01(ii, jj, salz + 1) - .5) * 2 * PflJit) * Sy;
			k->kid[p] = (ii + 100000) * 200000 + (jj + 100000);
		}
	return 1;
}

/* naechste_zwei: der naechste Keim und der Abstand zur Mittelsenkrechten
   zum zweitnaechsten. Verglichen wird erst ueber die Quadrate; nur wenn
   zwei Kandidaten so nah beieinander liegen, dass hypot anders runden
   koennte, wird genau wie im Prototyp verglichen. */
static void NaechsteZwei(const Keime *k, double X, double Y, int *wer, double *kante)
{
	double Sy = PflS * PflSy;
	int64_t i0 = (int64_t)floor(X / PflS), j0 = (int64_t)floor(Y / Sy);
	size_t idx[20];
	double q[20];
	int n = 0, a, b1 = -1, b2 = -1, knapp = 0;
	int di, dj;
	for (dj = -1; dj <= 2; dj++)
		for (di = -2; di <= 2; di++) {
			size_t p = (size_t)(j0 + dj - k->jmin) * k->ni + (size_t)(i0 + di - k->imin);
			double dx = X - k->sx[p], dy = Y - k->sy[p];
			idx[n] = p;
			q[n] = dx * dx + dy * dy;
			n++;
		}
	for (a = 0; a < n; a++) {
		if (b1 < 0 || q[a] < q[b1]) { b2 = b1; b1 = a; }
		else if (b2 < 0 || q[a] < q[b2]) b2 = a;
	}
	for (a = 0; a < n; a++) {
		if (a == b1 || a == b2) continue;
		if (fabs(q[a] - q[b2]) <= 1e-9 * q[b2] || fabs(q[a] - q[b1]) <= 1e-9 * q[b1]) knapp = 1;
	}
	if (fabs(q[b1] - q[b2]) <= 1e-9 * q[b2]) knapp = 1;
	if (knapp) {
		double d1 = 1e9, d2 = 1e9;
		b1 = b2 = -1;
		for (a = 0; a < n; a++) {
			double d = hypot(X - k->sx[idx[a]], Y - k->sy[idx[a]]);
			if (d < d1) { d2 = d1; b2 = b1; d1 = d; b1 = a; }
			else if (d < d2) { d2 = d; b2 = a; }
		}
	}
	{
		size_t p1 = idx[b1], p2 = idx[b2];
		double d1 = hypot(X - k->sx[p1], Y - k->sy[p1]);
		double d2 = hypot(X - k->sx[p2], Y - k->sy[p2]);
		double ab = hypot(k->sx[p2] - k->sx[p1], k->sy[p2] - k->sy[p1]);
		*wer = (int)p1;
		*kante = (d2 * d2 - d1 * d1) / (2 * (ab > 1e-6 ? ab : 1e-6));
	}
}

/* Die Saumkeime (randkeime): je L x L-Weltblock der Randpixel mit dem
   kleinsten Mischwert, in der Reihenfolge des Prototyps (Block nach x,
   dann y). */
typedef struct { double x, y; int px, py; } SaumKeim;

typedef struct { int64_t bx, by; uint32_t wert; int px, py; long ord; } RandPixel;

static int RandPixelVgl(const void *a, const void *b)
{
	const RandPixel *p = (const RandPixel *)a, *q = (const RandPixel *)b;
	if (p->bx != q->bx) return p->bx < q->bx ? -1 : 1;
	if (p->by != q->by) return p->by < q->by ? -1 : 1;
	if (p->wert != q->wert) return p->wert < q->wert ? -1 : 1;
	return p->ord < q->ord ? -1 : p->ord > q->ord;
}

static SaumKeim *RandKeime(const unsigned char *maske, const int32_t *sqS, int W, int H,
                           int64_t X0, int64_t Y0, int L, uint32_t salz, int *zahl)
{
	long n = 0, i, m = 0;
	int x, y;
	RandPixel *rp;
	SaumKeim *k;
	*zahl = 0;
	for (i = 0; i < (long)W * H; i++)
		if (maske[i]) {
			double a = sqrt((double)sqS[i]);
			if (a >= 1.5 && a < 2.6) n++;
		}
	rp = (RandPixel *)malloc((size_t)(n ? n : 1) * sizeof *rp);
	k = (SaumKeim *)malloc((size_t)(n ? n : 1) * sizeof *k);
	if (!rp || !k) { free(rp); free(k); return NULL; }
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			size_t p = (size_t)y * W + x;
			double a;
			if (!maske[p]) continue;
			a = sqrt((double)sqS[p]);
			if (!(a >= 1.5 && a < 2.6)) continue;
			rp[m].bx = FloorDiv(X0 + x, L);
			rp[m].by = FloorDiv(Y0 + y, L);
			rp[m].wert = Mische((uint32_t)(X0 + x), (uint32_t)(Y0 + y), salz);
			rp[m].px = x; rp[m].py = y; rp[m].ord = m;
			m++;
		}
	qsort(rp, (size_t)m, sizeof *rp, RandPixelVgl);
	n = 0;
	for (i = 0; i < m; i++) {
		double eps;
		if (i > 0 && rp[i].bx == rp[i - 1].bx && rp[i].by == rp[i - 1].by) continue;
		eps = (Zufall01(X0 + rp[i].px, Y0 + rp[i].py, salz + 1) - .5) * 1e-3;
		k[n].x = (double)rp[i].px + eps;
		k[n].y = (double)rp[i].py - eps;
		k[n].px = rp[i].px; k[n].py = rp[i].py;
		n++;
	}
	free(rp);
	*zahl = (int)n;
	return k;
}

/* zuordnen: jedes Pixel des Bandes zum naechsten Saumkeim, und der Abstand
   zur Grenze zum zweitnaechsten. Die Keime liegen in einem Raster von
   Zellen; gesucht wird ringweise, bis kein unbesuchter naeher sein kann. */
#define ZellKante 16

static int Zuordnen(const unsigned char *band, int W, int H, const SaumKeim *k, int nk,
                    int32_t *ids, double *kante)
{
	int zw = W / ZellKante + 1, zh = H / ZellKante + 1, i, x, y;
	int *kopf, *naechst;
	size_t p, n = (size_t)W * H;
	for (p = 0; p < n; p++) { ids[p] = -1; kante[p] = 0.0; }
	if (nk < 2) {
		for (p = 0; p < n; p++) kante[p] = 99.0;
		return 1;
	}
	kopf = (int *)malloc((size_t)zw * zh * sizeof *kopf);
	naechst = (int *)malloc((size_t)nk * sizeof *naechst);
	if (!kopf || !naechst) { free(kopf); free(naechst); return 0; }
	for (i = 0; i < zw * zh; i++) kopf[i] = -1;
	for (i = nk - 1; i >= 0; i--) {
		int cx = k[i].px / ZellKante, cy = k[i].py / ZellKante;
		naechst[i] = kopf[cy * zw + cx];
		kopf[cy * zw + cx] = i;
	}
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			int cx = x / ZellKante, cy = y / ZellKante, r, b1 = -1, b2 = -1;
			double q1 = 1e300, q2 = 1e300;
			p = (size_t)y * W + x;
			if (!band[p]) continue;
			for (r = 0; ; r++) {
				int ax, ay;
				for (ay = cy - r; ay <= cy + r; ay++)
					for (ax = cx - r; ax <= cx + r; ax++) {
						int j;
						if (ax < 0 || ay < 0 || ax >= zw || ay >= zh) continue;
						if (ax != cx - r && ax != cx + r && ay != cy - r && ay != cy + r)
							continue;
						for (j = kopf[ay * zw + ax]; j >= 0; j = naechst[j]) {
							double dx = (double)x - k[j].x, dy = (double)y - k[j].y;
							double q = dx * dx + dy * dy;
							if (q < q1 || (q == q1 && j < b1)) {
								q2 = q1; b2 = b1; q1 = q; b1 = j;
							} else if (q < q2 || (q == q2 && j < b2)) {
								q2 = q; b2 = j;
							}
						}
					}
				if (b2 >= 0 && sqrt(q2) <= (double)r * ZellKante) break;
				if (r > zw + zh) break;
			}
			{
				double d0 = sqrt(q1), d1 = sqrt(q2);
				double ab = hypot(k[b2].x - k[b1].x, k[b2].y - k[b1].y);
				ids[p] = b1;
				kante[p] = (d1 * d1 - d0 * d0) / (2 * (ab > 1e-6 ? ab : 1e-6));
			}
		}
	free(kopf); free(naechst);
	return 1;
}

static double Kiss(double e, double R)
{
	double t = e / R;
	if (t < 0) t = 0;
	if (t > 1) t = 1;
	t = 1 - t;
	return 1 - t * t;
}

/* Der Prototyp in beiden Fassungen. maske: das Pflaster (gerundet), sqA:
   Abstand zu seinem Rand, sqS: Abstand zum Weichen. Schreibt den
   Palettenindex in bild (0 ausserhalb). */
static int Pflaster(int fassung, const unsigned char *maske, const int32_t *sqA,
                    const int32_t *sqS, int W, int H, int64_t X0, int64_t Y0,
                    unsigned level, unsigned char *bild)
{
	const double saum = fassung == FlaechenP1 ? 5.0 : 4.0;
	const double breitR = 38;
	uint32_t salz = 0x50F1A57Eu ^ (uint32_t)(level * 0x01000193u);
	size_t n = (size_t)W * H, p;
	int x, y, ok = 0, nk = 0;
	Rauschen rx, ry, rau, sand, moos;
	Keime keime;
	SaumKeim *sk = NULL;
	int32_t *kid = NULL, *sid = NULL, *sq = NULL;
	double *kante = NULL, *e = NULL, *skante = NULL, *hoehe = NULL, *emax = NULL;
	unsigned char *band = NULL, *stein = NULL, *tmp = NULL, *offen = NULL, *breit = NULL;
	int *schlange = NULL;
	unsigned char rampen[6][4];
	static const char *const rz[6] = { "2345", "3455", "2344", "234F", "2334", "2344" };
	int hatMaske = 0;

	memset(&rx, 0, sizeof rx); memset(&ry, 0, sizeof ry); memset(&rau, 0, sizeof rau);
	memset(&sand, 0, sizeof sand); memset(&moos, 0, sizeof moos);
	memset(&keime, 0, sizeof keime);
	memset(bild, 0, n);
	for (p = 0; p < n; p++) if (maske[p]) { hatMaske = 1; break; }
	if (!hatMaske) return 1;
	for (x = 0; x < 6; x++)
		for (y = 0; y < 4; y++) rampen[x][y] = (unsigned char)FlaechenIndex(rz[x][y]);

	if (!RauschenBauen(&rx, 9, salz + 7, X0, Y0, W, H)
	 || !RauschenBauen(&ry, 9, salz + 8, X0, Y0, W, H)
	 || !RauschenBauen(&rau, 4, salz + 21, X0, Y0, W, H)
	 || !RauschenBauen(&sand, 14, salz + 51, X0, Y0, W, H)
	 || !RauschenBauen(&moos, 10, salz + 61, X0, Y0, W, H)
	 || !KeimeBauen(&keime, (double)X0 - 4, (double)(X0 + W) + 4,
	                (double)Y0 - 4, (double)(Y0 + H) + 4, salz))
		goto ende;
	kid = (int32_t *)malloc(n * sizeof *kid);
	sid = (int32_t *)malloc(n * sizeof *sid);
	sq = (int32_t *)malloc(n * sizeof *sq);
	kante = (double *)malloc(n * sizeof *kante);
	e = (double *)malloc(n * sizeof *e);
	skante = (double *)malloc(n * sizeof *skante);
	hoehe = (double *)malloc(n * sizeof *hoehe);
	emax = (double *)malloc((size_t)keime.ni * keime.nj * sizeof *emax);
	band = (unsigned char *)calloc(n, 1);
	stein = (unsigned char *)calloc(n, 1);
	tmp = (unsigned char *)calloc(n, 1);
	offen = (unsigned char *)calloc(n, 1);
	breit = (unsigned char *)calloc(n, 1);
	if (!kid || !sid || !sq || !kante || !e || !skante || !hoehe || !emax
	 || !band || !stein || !tmp || !offen || !breit)
		goto ende;

	/* Die Zelle jedes Steins, an leicht verbogenen Grenzen. */
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			double X = (double)(X0 + x), Y = (double)(Y0 + y);
			double wx, wy;
			int wer;
			p = (size_t)y * W + x;
			kid[p] = -1;
			if (!maske[p]) continue;
			wx = (RauschenBei(&rx, x, y) - .5) * 3.0;
			wy = (RauschenBei(&ry, x, y) - .5) * 3.0;
			NaechsteZwei(&keime, X + wx, Y + wy, &wer, &kante[p]);
			kid[p] = wer;
		}

	if (fassung == FlaechenP2) {
		/* Wo ist das Pflaster breit? */
		int kern = 0;
		for (p = 0; p < n; p++) {
			int k = maske[p] && sqA[p] >= 0 && sqrt((double)sqA[p]) >= breitR;
			tmp[p] = !k;
			if (k) kern = 1;
		}
		if (kern) {
			if (!Edt(tmp, W, H, sq, 1)) goto ende;
			for (p = 0; p < n; p++)
				breit[p] = maske[p] && sqrt((double)sq[p]) <= breitR + 18;
		}
		for (p = 0; p < n; p++)   /* moeglich */
			tmp[p] = maske[p] && sqrt((double)sqS[p]) < saum;
	} else {
		for (p = 0; p < n; p++)   /* das Band selbst */
			tmp[p] = maske[p] && sqrt((double)sqS[p]) < saum;
	}
	sk = RandKeime(maske, sqS, W, H, X0, Y0, 11, salz + 3, &nk);
	if (!sk) goto ende;
	if (!Zuordnen(tmp, W, H, sk, nk, sid, skante)) goto ende;
	if (fassung == FlaechenP2) {
		for (p = 0; p < n; p++) {
			int b = 0;
			if (nk >= 2 && tmp[p] && sid[p] >= 0) {
				const SaumKeim *s = &sk[sid[p]];
				b = breit[(size_t)s->py * W + s->px];
			}
			band[p] = (unsigned char)b;
		}
	} else
		memcpy(band, tmp, n);

	/* Abstand jedes Steinpixels zur naechsten Kante seines Steins. */
	if (fassung == FlaechenP2) {
		for (p = 0; p < n; p++) tmp[p] = maske[p] && !band[p];   /* drin */
		if (!Edt(tmp, W, H, sq, 1)) goto ende;
	}
	for (p = 0; p < (size_t)keime.ni * keime.nj; p++) emax[p] = -1e9;
	for (p = 0; p < n; p++) {
		double ee, aS;
		if (!maske[p] || band[p]) continue;
		aS = sqrt((double)sqS[p]);
		if (fassung == FlaechenP2) {
			double ai = sqrt((double)sq[p]);
			double zurueck = 0.5 + 2.2 * Zufall01(keime.kid[kid[p]], 5, salz + 33);
			double we = aS - zurueck, lo;
			ee = kante[p] - Fuge;
			if (ai - .9 < ee) ee = ai - .9;
			lo = ee < we ? ee : we;
			ee = lo - 1.0 * log1p(exp(-fabs(ee - we) / 1.0));
		} else {
			double aa = sqrt((double)sqA[p]);
			double m2 = aS - saum - .9;
			if (aa - .9 < m2) m2 = aa - .9;
			ee = kante[p] - Fuge;
			if (m2 < ee) ee = m2;
		}
		e[p] = ee;
		if (ee > emax[kid[p]]) emax[kid[p]] = ee;
	}
	for (p = 0; p < n; p++)
		stein[p] = maske[p] && !band[p] && e[p] > 0
		        && emax[kid[p]] >= (fassung == FlaechenP2 ? 2.0 : 1.6);

	if (fassung == FlaechenP2) {
		/* Was am weichen Rand kein Stein ist, ist Wiese: die Zusammen-
		   hangsstuecke der Kandidaten, die bis an den Rand reichen. */
		long kopf = 0, ende_ = 0;
		schlange = (int *)malloc(n * sizeof *schlange);
		if (!schlange) goto ende;
		for (p = 0; p < n; p++) {
			double aS = sqrt((double)sqS[p]);
			tmp[p] = maske[p] && !band[p] && !stein[p] && aS < 8.0;   /* kandidat */
			if (tmp[p] && aS < 1.5) { offen[p] = 1; schlange[ende_++] = (int)p; }
		}
		while (kopf < ende_) {
			int q = schlange[kopf++], qx = q % W, qy = q / W, s;
			static const int nb[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
			for (s = 0; s < 4; s++) {
				int ax = qx + nb[s][0], ay = qy + nb[s][1];
				size_t r;
				if (ax < 0 || ay < 0 || ax >= W || ay >= H) continue;
				r = (size_t)ay * W + ax;
				if (tmp[r] && !offen[r]) { offen[r] = 1; schlange[ende_++] = (int)r; }
			}
		}
	}
	/* um: ein Pixel um jeden Stein (binary_dilation mit dem Kreuz). */
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			p = (size_t)y * W + x;
			tmp[p] = stein[p]
			      || (x > 0 && stein[p - 1]) || (x + 1 < W && stein[p + 1])
			      || (y > 0 && stein[p - W]) || (y + 1 < H && stein[p + W]);
		}
	if (fassung == FlaechenP2)
		for (p = 0; p < n; p++) if (tmp[p]) offen[p] = 0;

	/* Das Hoehenfeld. */
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			double X = (double)(X0 + x), Y = (double)(Y0 + y);
			p = (size_t)y * W + x;
			hoehe[p] = -.6;
			if (stein[p]) {
				const double R = 3.0;
				int64_t kk = keime.kid[kid[p]];
				double r4 = RauschenBei(&rau, x, y) - .5;
				double nx = (Zufall01(kk, 0, salz + 31) - .5) * .05;
				double ny = (Zufall01(kk, 0, salz + 32) - .5) * .05;
				double wx = (RauschenBei(&rx, x, y) - .5) * 3.0;
				double wy = (RauschenBei(&ry, x, y) - .5) * 3.0;
				hoehe[p] = (Kiss(e[p], R) + r4 * .25) * R / 2.2
				         + nx * (X + wx - keime.sx[kid[p]])
				         + ny * (Y + wy - keime.sy[kid[p]]);
			} else if (band[p]) {
				double aS = sqrt((double)sqS[p]);
				double se = skante[p] - .7;
				double r4;
				if (aS - .6 < se) se = aS - .6;
				if (fassung == FlaechenP2) {
					if (saum - .4 - aS < se) se = saum - .4 - aS;
				} else {
					if (saum - .6 - aS < se) se = saum - .6 - aS;
				}
				if (se > 0) {
					r4 = RauschenBei(&rau, x, y) - .5;
					if (fassung == FlaechenP2)
						hoehe[p] = (Kiss(se, 1.3) + r4 * .2) * 1.3 / 2.2;
					else
						hoehe[p] = (Kiss(se, 2.0) + r4 * .2) * 2.0 / 2.2;
					band[p] = 2;   /* s_inn */
				}
			}
		}

	/* Toene. */
	{
		unsigned char c1 = (unsigned char)FlaechenIndex('1');
		unsigned char c2 = (unsigned char)FlaechenIndex('2');
		unsigned char ch = (unsigned char)FlaechenIndex('h');
		unsigned char cs = (unsigned char)FlaechenIndex('s');
		for (y = 0; y < H; y++)
			for (x = 0; x < W; x++) {
				int fest, lo, wahl = 0;
				unsigned char b;
				p = (size_t)y * W + x;
				if (!maske[p] || (fassung == FlaechenP2 && offen[p])) continue;
				fest = stein[p] || band[p] == 2;
				lo = (y > 0 && (stein[p - W] || band[p - W] == 2))
				  || (x > 0 && (stein[p - 1] || band[p - 1] == 2))
				  || (x > 0 && y > 0 && (stein[p - W - 1] || band[p - W - 1] == 2));
				if (fest) {
					double gx = 0, gy = 0, lum;
					int stufe;
					if (x > 0 && x < W - 1) gx = hoehe[p + 1] - hoehe[p - 1];
					if (y > 0 && y < H - 1) gy = hoehe[p + W] - hoehe[p - W];
					lum = (gx + gy) / 2;
					stufe = lum > 1.05 ? 3 : lum > .30 ? 2 : lum < -.30 ? 0 : 1;
					if (band[p] == 2) wahl = 5;
					else {
						double a = Zufall01(keime.kid[kid[p]], 1, salz + 41);
						wahl = a < .42 ? 0 : a < .70 ? 1 : a < .88 ? 2 : a < .95 ? 3 : 4;
					}
					b = rampen[wahl][stufe];
					if (stein[p] && e[p] > 3.2) {
						int64_t kk = keime.kid[kid[p]];
						if (Zufall01(kk, 2, salz + 71) < .30) {
							double X = (double)(X0 + x), Y = (double)(Y0 + y);
							double mx = Zufall01(kk, 3, salz + 72);
							int lage = fabs(PyMod((X + Y * .3) * .7 + mx * 9, 9) - 4.5) < .55
							        && fabs(e[p] - 4.0) < 1.2;
							if (lage) b = rampen[wahl][0];
						}
					}
				} else {
					int dunkel = lo;
					if (fassung == FlaechenP2 && !dunkel)
						dunkel = tmp[p] && sqrt((double)sqS[p]) < 8.0 && !band[p];
					b = dunkel ? c1 : (RauschenBei(&sand, x, y) > .74 ? ch : c2);
					if (!lo && RauschenBei(&moos, x, y) > .72) b = cs;
				}
				bild[p] = b;
			}
	}
	ok = 1;
ende:
	RauschenFrei(&rx); RauschenFrei(&ry); RauschenFrei(&rau);
	RauschenFrei(&sand); RauschenFrei(&moos); KeimeFrei(&keime);
	free(sk); free(kid); free(sid); free(sq); free(kante); free(e); free(skante);
	free(hoehe); free(emax); free(band); free(stein); free(tmp); free(offen);
	free(breit); free(schlange);
	return ok;
}

/* ------------------------------------------------------------ Wald */

static void Waldboden(const unsigned char *maske, const int32_t *sqA, int W, int H,
                      int64_t X0, int64_t Y0, unsigned level, unsigned char *bild,
                      const Rauschen *laub, const Rauschen *laub2, const Rauschen *halm)
{
	uint32_t salz = 0x3A1D0000u ^ (uint32_t)(level * 0x01000193u);
	unsigned char ca = (unsigned char)FlaechenIndex('a');
	unsigned char cs = (unsigned char)FlaechenIndex('s');
	unsigned char cw = (unsigned char)FlaechenIndex('w');
	unsigned char cd = (unsigned char)FlaechenIndex('d');
	int x, y;
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			size_t p = (size_t)y * W + x;
			int64_t X = X0 + x, Y = Y0 + y;
			unsigned char b = cs;
			double l, pkt;
			int ein;
			if (!maske[p]) continue;
			l = RauschenBei(laub, x, y) + .35 * RauschenBei(laub2, x, y);
			if (l < .55) b = ca;
			pkt = Zufall01(FloorDiv(X, 3), FloorDiv(Y, 3), salz + 3);
			ein = (X - 3 * FloorDiv(X, 3)) == 1 && (Y - 3 * FloorDiv(Y, 3)) == 1;
			if (pkt < .03 && ein) b = cw;
			if (pkt > .97 && ein) b = cd;
			if (sqrt((double)sqA[p]) < 4 && RauschenBei(halm, x, y) > .55) b = cd;
			bild[p] = b;
		}
}

/* Die gedeckten Pixel eines Stempels relativ zum Fusspunkt, wie st.dx/dy. */
typedef struct { int n; int *dx, *dy; unsigned char *farbe; } StempelPixel;

static int StempelPixelBauen(const FlaechenStempel *st, StempelPixel *sp)
{
	int x, y, n = 0;
	for (y = 0; y < st->zeilenZahl; y++)
		for (x = 0; st->zeilen[y][x]; x++)
			if (st->zeilen[y][x] != '.') n++;
	sp->dx = (int *)malloc((size_t)(n ? n : 1) * sizeof(int));
	sp->dy = (int *)malloc((size_t)(n ? n : 1) * sizeof(int));
	sp->farbe = (unsigned char *)malloc((size_t)(n ? n : 1));
	if (!sp->dx || !sp->dy || !sp->farbe) return 0;
	sp->n = 0;
	for (y = 0; y < st->zeilenZahl; y++)
		for (x = 0; st->zeilen[y][x]; x++)
			if (st->zeilen[y][x] != '.') {
				sp->dx[sp->n] = x - st->fx;
				sp->dy[sp->n] = y - st->fy;
				sp->farbe[sp->n] = (unsigned char)FlaechenIndex(st->zeilen[y][x]);
				sp->n++;
			}
	return 1;
}

typedef struct { uint32_t rang; long ord; int px, py, nr; } Kandidat;

static int KandidatVgl(const void *a, const void *b)
{
	const Kandidat *p = (const Kandidat *)a, *q = (const Kandidat *)b;
	if (p->rang != q->rang) return p->rang > q->rang ? -1 : 1;
	return p->ord < q->ord ? -1 : p->ord > q->ord;
}

/* Ein raeumliches Raster ueber die Kandidaten, fuer die Umkreissuche. */
typedef struct { int zw, zh, kante; int64_t x0, y0; int *kopf, *naechst; } KRaster;

static int KRasterBauen(KRaster *r, const Kandidat *c, int n, int kante)
{
	int i;
	int64_t x1, y1;
	r->kante = kante;
	r->x0 = r->y0 = 0; x1 = y1 = 0;
	for (i = 0; i < n; i++) {
		if (i == 0 || c[i].px < r->x0) r->x0 = c[i].px;
		if (i == 0 || c[i].py < r->y0) r->y0 = c[i].py;
		if (i == 0 || c[i].px > x1) x1 = c[i].px;
		if (i == 0 || c[i].py > y1) y1 = c[i].py;
	}
	r->zw = (int)((x1 - r->x0) / kante) + 1;
	r->zh = (int)((y1 - r->y0) / kante) + 1;
	r->kopf = (int *)malloc((size_t)r->zw * r->zh * sizeof(int));
	r->naechst = (int *)malloc((size_t)(n ? n : 1) * sizeof(int));
	if (!r->kopf || !r->naechst) return 0;
	for (i = 0; i < r->zw * r->zh; i++) r->kopf[i] = -1;
	for (i = n - 1; i >= 0; i--) {
		int z = (int)((c[i].py - r->y0) / kante) * r->zw + (int)((c[i].px - r->x0) / kante);
		r->naechst[i] = r->kopf[z];
		r->kopf[z] = i;
	}
	return 1;
}

/* Gibt es im Umkreis rs von k einen Kandidaten q, fuer den gilt(q)? */
static int ImUmkreis(const KRaster *r, const Kandidat *c, int k, double rs,
                     const unsigned char *menge, int nurFrueher)
{
	int cx = (int)((c[k].px - r->x0) / r->kante), cy = (int)((c[k].py - r->y0) / r->kante);
	int ax, ay, w = (int)(rs / r->kante) + 1;
	double r2 = rs * rs;
	for (ay = cy - w; ay <= cy + w; ay++)
		for (ax = cx - w; ax <= cx + w; ax++) {
			int q;
			if (ax < 0 || ay < 0 || ax >= r->zw || ay >= r->zh) continue;
			for (q = r->kopf[ay * r->zw + ax]; q >= 0; q = r->naechst[q]) {
				double dx, dy;
				if (q == k) continue;
				if (nurFrueher && q >= k) continue;
				if (menge && !menge[q]) continue;
				dx = (double)(c[q].px - c[k].px); dy = (double)(c[q].py - c[k].py);
				if (dx * dx + dy * dy <= r2) return 1;
			}
		}
	return 0;
}

/* streue(): Poisson-Scheiben-Streuung, ortsfest. Haengt Elemente an *el
   an. */
static int Streue(int64_t X0, int64_t Y0, int W, int H, const int32_t *sqA,
                  const FlaechenStempel *liste, int listeZahl, const StempelPixel *sp,
                  int listeNr, double zelle, uint32_t salz, const unsigned char *belegt,
                  double rand, double dichte, FlaechenElement **el, int *elZahl, int *elPlatz)
{
	int64_t j, i, j0 = (int64_t)floor((double)Y0 / zelle) - 1,
	        j1 = (int64_t)ceil((double)(Y0 + H) / zelle) + 1,
	        i0 = (int64_t)floor((double)X0 / zelle) - 1,
	        i1 = (int64_t)ceil((double)(X0 + W) / zelle) + 1;
	Kandidat *c;
	int n = 0, platz = 256, k, ok = 0;
	unsigned char *r1 = NULL, *frei = NULL;
	KRaster ras;
	double rmax = 0;
	memset(&ras, 0, sizeof ras);
	c = (Kandidat *)malloc((size_t)platz * sizeof *c);
	if (!c) return 0;
	for (j = j0; j < j1; j++)
		for (i = i0; i < i1; i++) {
			int px, py, nr, m;
			const StempelPixel *s;
			int64_t lx, ly;
			if (Zufall01(i, j, salz + 9) > dichte) continue;
			px = (int)(((double)i + Zufall01(i, j, salz)) * zelle);
			py = (int)(((double)j + Zufall01(i, j, salz + 1)) * zelle);
			nr = (int)(Mische((uint32_t)i, (uint32_t)j, salz + 2) % (uint32_t)listeZahl);
			s = &sp[nr];
			lx = px - X0; ly = py - Y0;
			{
				int raus = 0, zu = 0;
				long bel = 0;
				for (m = 0; m < s->n; m++) {
					int64_t xs = lx + s->dx[m], ys = ly + s->dy[m];
					if (xs < 0 || ys < 0 || xs >= W || ys >= H) { raus = 1; break; }
				}
				if (raus) continue;
				for (m = 0; m < s->n && !zu; m++) {
					size_t p = (size_t)(ly + s->dy[m]) * W + (size_t)(lx + s->dx[m]);
					if (sqrt((double)sqA[p]) < rand) zu = 1;
					if (belegt && belegt[p]) bel++;
				}
				if (zu) continue;
				if (belegt && (double)bel / (double)s->n > .25) continue;
			}
			if (n == platz) {
				Kandidat *neu = (Kandidat *)realloc(c, (size_t)platz * 2 * sizeof *c);
				if (!neu) { free(c); return 0; }
				c = neu; platz *= 2;
			}
			c[n].rang = Mische((uint32_t)i, (uint32_t)j, salz + 3);
			c[n].ord = n; c[n].px = px; c[n].py = py; c[n].nr = nr;
			n++;
		}
	if (n == 0) { free(c); return 1; }
	qsort(c, (size_t)n, sizeof *c, KandidatVgl);
	for (k = 0; k < listeZahl; k++)
		if (liste[k].abstand > rmax) rmax = liste[k].abstand;
	r1 = (unsigned char *)calloc((size_t)n, 1);
	frei = (unsigned char *)calloc((size_t)n, 1);
	if (!r1 || !frei || !KRasterBauen(&ras, c, n, (int)rmax + 1)) goto ende;
	/* Runde 1: bleibt, wer in seinem Umkreis den hoechsten Rang hat. */
	for (k = 0; k < n; k++)
		r1[k] = !ImUmkreis(&ras, c, k, liste[c[k].nr].abstand, NULL, 1);
	/* Runde 2: wer von keinem Behaltenen verdraengt ist, unter diesen. */
	for (k = 0; k < n; k++)
		frei[k] = !r1[k] && !ImUmkreis(&ras, c, k, liste[c[k].nr].abstand, r1, 0);
	for (k = 0; k < 2 * n; k++) {
		int q = k < n ? k : k - n;
		int bleibt = k < n ? r1[q]
		           : frei[q] && !ImUmkreis(&ras, c, q, liste[c[q].nr].abstand, frei, 1);
		if (!bleibt) continue;
		if (*elZahl == *elPlatz) {
			int np = *elPlatz ? *elPlatz * 2 : 256;
			FlaechenElement *neu = (FlaechenElement *)realloc(*el, (size_t)np * sizeof **el);
			if (!neu) goto ende;
			*el = neu; *elPlatz = np;
		}
		(*el)[*elZahl].px = c[q].px; (*el)[*elZahl].py = c[q].py;
		(*el)[*elZahl].liste = listeNr; (*el)[*elZahl].nr = c[q].nr;
		(*elZahl)++;
	}
	ok = 1;
ende:
	free(c); free(r1); free(frei); free(ras.kopf); free(ras.naechst);
	return ok;
}

static int ElementVgl(const void *a, const void *b)
{
	/* nach (py, px), bei Gleichstand in der Reihenfolge der Liste */
	const FlaechenElement *const *p = (const FlaechenElement *const *)a;
	const FlaechenElement *const *q = (const FlaechenElement *const *)b;
	if ((*p)->py != (*q)->py) return (*p)->py < (*q)->py ? -1 : 1;
	if ((*p)->px != (*q)->px) return (*p)->px < (*q)->px ? -1 : 1;
	return *p < *q ? -1 : *p > *q;
}

/* ------------------------------------------------------------ Abdunkeln */

void FlaechenAbdunkeln(unsigned char *rgb)
{
	static const char *const reihen[] = { "K12345F", "qwert", "asdfg", "zxcvb", "hjkl",
	                                      "yuio", "pnm", "QWER", "TYU", "IOP" };
	unsigned r, i;
	for (r = 0; r < sizeof reihen / sizeof reihen[0]; r++)
		for (i = 0; reihen[r][i]; i++) {
			const unsigned char *c = FlaechenPalette[FlaechenIndex(reihen[r][i])];
			if (c[0] == rgb[0] && c[1] == rgb[1] && c[2] == rgb[2]) {
				const unsigned char *d = FlaechenPalette[FlaechenIndex(
					i ? reihen[r][i - 1] : 'K')];
				rgb[0] = d[0]; rgb[1] = d[1]; rgb[2] = d[2];
				return;
			}
		}
	for (i = 0; i < 3; i++) rgb[i] = (unsigned char)(int)(rgb[i] * .62);
}

/* ------------------------------------------------------------ Ganzes */

void FlaechenBildFrei(FlaechenBild *b)
{
	free(b->boden); free(b->schatten); free(b->stempel); free(b->elemente);
	memset(b, 0, sizeof *b);
}

/* Pixelmaske aus den Feldmerkmalen. */
static void FeldMaske(const FlaechenAuftrag *a, int W, int H, unsigned char *m,
                      int (*gilt)(const FlaechenFeld *))
{
	int fw = a->w + 2 * a->rand, x, y;
	for (y = 0; y < H; y++) {
		const FlaechenFeld *zeile = a->felder + (size_t)(y / K) * fw;
		for (x = 0; x < W; x++)
			m[(size_t)y * W + x] = (unsigned char)gilt(&zeile[x / K]);
	}
}

static int IstPflaster(const FlaechenFeld *f) { return f->art == FlaechePflaster; }
static int IstWald(const FlaechenFeld *f) { return f->art == FlaecheWald; }
static int IstSetzen(const FlaechenFeld *f) { return f->setzen != 0; }
static int NichtWeich(const FlaechenFeld *f) { return !f->weich; }
static int NichtWeich1(const FlaechenFeld *f) { return !f->weich1; }

int FlaechenRechnen(const FlaechenAuftrag *a, FlaechenBild *b)
{
	int W = (a->w + 2 * a->rand) * K, H = (a->h + 2 * a->rand) * K;
	int64_t X0 = (int64_t)(a->x0 - a->rand) * K, Y0 = (int64_t)(a->y0 - a->rand) * K;
	size_t n = (size_t)W * H, p;
	int ok = 0, x, y, k, elPlatz = 0, hatP = 0, hatW = 0;
	unsigned char *pm = NULL, *nw = NULL, *tmp = NULL, *wm = NULL, *pb = NULL, *wb = NULL;
	unsigned char *sch = NULL, *idx = NULL, *belegt = NULL;
	int32_t *sqA = NULL, *sqS = NULL;
	StempelPixel baum[16], unter[16];
	Rauschen rand_, laub, laub2, halm;

	memset(b, 0, sizeof *b);
	memset(baum, 0, sizeof baum); memset(unter, 0, sizeof unter);
	memset(&rand_, 0, sizeof rand_); memset(&laub, 0, sizeof laub);
	memset(&laub2, 0, sizeof laub2); memset(&halm, 0, sizeof halm);
	if (FlaechenBaumZahl > 16 || FlaechenUnterholzZahl > 16) return 0;
	b->w = a->w * K; b->h = a->h * K;
	b->boden = (unsigned char *)calloc((size_t)b->w * b->h, 1);
	b->schatten = (unsigned char *)calloc((size_t)b->w * b->h, 1);
	b->stempel = (unsigned char *)calloc((size_t)b->w * b->h, 1);
	pm = (unsigned char *)malloc(n); nw = (unsigned char *)malloc(n);
	tmp = (unsigned char *)malloc(n); wm = (unsigned char *)malloc(n);
	pb = (unsigned char *)calloc(n, 1); wb = (unsigned char *)calloc(n, 1);
	sqA = (int32_t *)malloc(n * sizeof *sqA); sqS = (int32_t *)malloc(n * sizeof *sqS);
	if (!b->boden || !b->schatten || !b->stempel || !pm || !nw || !tmp || !wm
	 || !pb || !wb || !sqA || !sqS)
		goto ende;

	/* --- Pflaster */
	FeldMaske(a, W, H, pm, IstPflaster);
	for (p = 0; p < n; p++) if (pm[p]) { hatP = 1; break; }
	if (hatP) {
		FeldMaske(a, W, H, nw, a->pflaster == FlaechenP1 ? NichtWeich1 : NichtWeich);
		if (!Form(a, FlaechePflaster, pm)) goto ende;
		if (!Edt(pm, W, H, sqA, 1)) goto ende;
		for (p = 0; p < n; p++) tmp[p] = pm[p] | nw[p];
		if (!Edt(tmp, W, H, sqS, 1)) goto ende;
		/* Ein einzelnes Feld ist ein Fleck: kein weicher Rand, die Steine
		   liegen bis an die Form wie an einer Mauer -- keine Einfassung
		   (P1) und keine Wiese zwischen den Randsteinen (P2). */
		for (y = 0; y < H; y++)
			for (x = 0; x < W; x++)
				if (Fleck(a, x / K, y / K, FlaechePflaster))
					sqS[(size_t)y * W + x] = 99 * 99;
		if (!Pflaster(a->pflaster, pm, sqA, sqS, W, H, X0, Y0, a->level, pb)) goto ende;
	}

	/* --- Wald */
	FeldMaske(a, W, H, wm, IstWald);
	for (p = 0; p < n; p++) if (wm[p]) { hatW = 1; break; }
	if (hatW) {
		uint32_t salz = 0x7A1D5EEDu ^ (uint32_t)(a->level * 0x01000193u);
		uint32_t bsalz = 0x3A1D0000u ^ (uint32_t)(a->level * 0x01000193u);
		if (!Form(a, FlaecheWald, wm)) goto ende;
		if (!Edt(wm, W, H, sqA, 1)) goto ende;
		if (!RauschenBauen(&rand_, 7, 0xB0DEu ^ a->level, X0, Y0, W, H)) goto ende;
		for (y = 0; y < H; y++)
			for (x = 0; x < W; x++) {
				p = (size_t)y * W + x;
				if (wm[p] && !(sqrt((double)sqA[p]) > RauschenBei(&rand_, x, y) * 4.5))
					wm[p] = 0;
			}
		if (!Edt(wm, W, H, sqA, 1)) goto ende;   /* wa */
		if (!RauschenBauen(&laub, 13, bsalz, X0, Y0, W, H)
		 || !RauschenBauen(&laub2, 5, bsalz + 1, X0, Y0, W, H)
		 || !RauschenBauen(&halm, 2.2, bsalz + 4, X0, Y0, W, H))
			goto ende;
		Waldboden(wm, sqA, W, H, X0, Y0, a->level, wb, &laub, &laub2, &halm);
		FeldMaske(a, W, H, tmp, IstSetzen);
		for (p = 0; p < n; p++) tmp[p] = tmp[p] && wm[p];
		if (!Edt(tmp, W, H, sqS, 1)) goto ende;  /* wsa */
		for (k = 0; k < (int)FlaechenBaumZahl; k++)
			if (!StempelPixelBauen(&FlaechenBaeume[k], &baum[k])) goto ende;
		for (k = 0; k < (int)FlaechenUnterholzZahl; k++)
			if (!StempelPixelBauen(&FlaechenUnterholz[k], &unter[k])) goto ende;
		if (!Streue(X0, Y0, W, H, sqS, FlaechenBaeume, (int)FlaechenBaumZahl, baum, 0,
		            12, salz, NULL, 2.0, .85, &b->elemente, &b->elementZahl, &elPlatz))
			goto ende;
		belegt = (unsigned char *)calloc(n, 1);
		if (!belegt) goto ende;
		for (k = 0; k < b->elementZahl; k++) {
			const StempelPixel *s = &baum[b->elemente[k].nr];
			int m;
			for (m = 0; m < s->n; m++)
				belegt[(size_t)(b->elemente[k].py - Y0 + s->dy[m]) * W
				       + (size_t)(b->elemente[k].px - X0 + s->dx[m])] = 1;
		}
		if (!Streue(X0, Y0, W, H, sqS, FlaechenUnterholz, (int)FlaechenUnterholzZahl, unter, 1,
		            7, salz + 100, belegt, 1.0, .8, &b->elemente, &b->elementZahl, &elPlatz))
			goto ende;
		/* Kein Stempel darf ueber die Waldmaske hinausragen. */
		for (k = 0; k < b->elementZahl; k++) {
			const FlaechenElement *el = &b->elemente[k];
			const StempelPixel *s = el->liste ? &unter[el->nr] : &baum[el->nr];
			int m;
			for (m = 0; m < s->n; m++)
				if (!wm[(size_t)(el->py - Y0 + s->dy[m]) * W + (size_t)(el->px - X0 + s->dx[m])])
					b->angeschnitten++;
		}
	}

	/* --- Schatten und Stempel, dann der Ausschnitt ohne Rand */
	if (b->elementZahl) {
		const FlaechenElement **ord;
		sch = (unsigned char *)calloc(n, 1);
		idx = (unsigned char *)calloc(n, 1);
		ord = (const FlaechenElement **)malloc((size_t)b->elementZahl * sizeof *ord);
		if (!sch || !idx || !ord) { free(ord); goto ende; }
		for (k = 0; k < b->elementZahl; k++) {
			const FlaechenElement *el = &b->elemente[k];
			const FlaechenStempel *st = el->liste ? &FlaechenUnterholz[el->nr]
			                                      : &FlaechenBaeume[el->nr];
			double rx = st->schattenX, ry = st->schattenY;
			double cx = (double)(el->px - X0 + 3) + rx * .25;
			double cy = (double)(el->py - Y0 + 2) - ry * .3;
			double fx0 = cx - rx - 1, fx1 = cx + rx + 2, fy0 = cy - ry - 1, fy1 = cy + ry + 2;
			int x0 = (int)(fx0 > 0 ? fx0 : 0), x1 = (int)(fx1 < W ? fx1 : W);
			int y0 = (int)(fy0 > 0 ? fy0 : 0), y1 = (int)(fy1 < H ? fy1 : H);
			ord[k] = el;
			if (x0 >= x1 || y0 >= y1) continue;
			for (y = y0; y < y1; y++)
				for (x = x0; x < x1; x++) {
					double u = ((double)x + .5 - cx) / rx, v = ((double)y + .5 - cy) / ry;
					if (u * u + v * v <= 1) sch[(size_t)y * W + x] = 1;
				}
		}
		qsort(ord, (size_t)b->elementZahl, sizeof *ord, ElementVgl);
		for (k = 0; k < b->elementZahl; k++) {
			const FlaechenElement *el = ord[k];
			const StempelPixel *s = el->liste ? &unter[el->nr] : &baum[el->nr];
			int m;
			for (m = 0; m < s->n; m++) {
				int64_t xx = el->px - X0 + s->dx[m], yy = el->py - Y0 + s->dy[m];
				if (xx >= 0 && yy >= 0 && xx < W && yy < H)
					idx[(size_t)yy * W + xx] = s->farbe[m];
			}
		}
		free(ord);
	}
	for (y = 0; y < b->h; y++)
		for (x = 0; x < b->w; x++) {
			size_t q = (size_t)(y + a->rand * K) * W + (size_t)(x + a->rand * K);
			size_t z = (size_t)y * b->w + x;
			b->boden[z] = pb[q] ? pb[q] : wb[q];
			if (pb[q]) b->hatPflaster = 1;
			if (wb[q]) b->hatWald = 1;
			if (sch) b->schatten[z] = sch[q];
			if (idx) b->stempel[z] = idx[q];
		}
	ok = 1;
ende:
	for (k = 0; k < 16; k++) {
		free(baum[k].dx); free(baum[k].dy); free(baum[k].farbe);
		free(unter[k].dx); free(unter[k].dy); free(unter[k].farbe);
	}
	RauschenFrei(&rand_); RauschenFrei(&laub); RauschenFrei(&laub2); RauschenFrei(&halm);
	free(pm); free(nw); free(tmp); free(wm); free(pb); free(wb); free(sch); free(idx);
	free(belegt); free(sqA); free(sqS);
	if (!ok) FlaechenBildFrei(b);
	return ok;
}

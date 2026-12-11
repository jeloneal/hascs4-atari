/* Font — eine TrueType-Schrift als Quelle der Zeichen */
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "compat.h"
#include "Font.h"

unsigned FontGlyphsGerendert;

static TTF_Font *Schrift;
static int TTFBereit;

/* Der Zwischenspeicher deckt Latin-1 und Latin Extended-A ab. Darin liegt
   alles, was die Spiele schreiben -- gemessen sind es sieben Umlaute -- und
   alles, was die Codepage des Atari ST an Buchstaben kennt. Ein Codepoint
   darueber wird gerendert, aber nicht behalten; das betrifft die paar
   mathematischen Zeichen und kostet nichts, weil sie kaum vorkommen. */
#define CacheBis 0x180

static unsigned char Cache[CacheBis][16];
static unsigned char CacheDa[CacheBis];   /* 0 unbekannt, 1 da, 2 fehlt */

/* Ein Glyph in die Zelle rendern: acht Pixel breit, sechzehn hoch, ein Bit
   je Pixel. Die Schrift liefert Graustufen oder Farbe; ab der Haelfte gilt
   ein Pixel als gesetzt. Ein Schwellwert und kein Weichzeichnen, weil der
   Bildspeicher dahinter ein Bit je Pixel fuehrt und jede Zwischenstufe
   ohnehin verloren ginge. */
static int RendereGlyph(unsigned cp, unsigned char *aus)
{
	SDL_Surface *s, *konv = NULL;
	TTF_ImageType art;
	int x, y;

	memset(aus, 0, 16);
	if (!Schrift) return FALSE;
	if (!TTF_FontHasGlyph(Schrift, (Uint32)cp)) return FALSE;

	s = TTF_GetGlyphImage(Schrift, (Uint32)cp, &art);
	if (!s) return FALSE;

	/* Einheitlich nach Graustufen-Alpha, damit nur ein Fall zu lesen ist. */
	konv = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
	SDL_DestroySurface(s);
	if (!konv) return FALSE;

	/* An der Grundlinie ausrichten, nicht an der oberen Kante.
	   TTF_GetGlyphImage liefert nur das Kaestchen um das Zeichen; wer es
	   ab Zeile null einsetzt, stellt ein 'n' genauso hoch wie ein 'k'.
	   Auf dem Schirm sah das aus wie "Ko(n)stitut" mit tiefergelegtem n
	   -- alle Tests gruen, und trotzdem falsch. Der Abstand der
	   Grundlinie von der Oberkante ist der Ascent der Schrift; maxy
	   sagt, wie weit dieses Zeichen darueber hinausragt. */
	{
		int minx, maxx, miny, maxy, adv;
		int oben = 0, links = 0;
		if (TTF_GetGlyphMetrics(Schrift, (Uint32)cp,
		                        &minx, &maxx, &miny, &maxy, &adv)) {
			oben = TTF_GetFontAscent(Schrift) - maxy;
			links = minx > 0 ? minx : 0;
		}
		for (y = 0; y < konv->h; y++) {
			int zy = y + oben;
			const Uint8 *zeile;
			if (zy < 0 || zy >= 16) continue;
			zeile = (const Uint8 *)konv->pixels + y * konv->pitch;
			for (x = 0; x < konv->w; x++) {
				int zx = x + links;
				if (zx < 0 || zx >= 8) continue;
				if (zeile[x * 4 + 3] >= 128)
					aus[zy] |= (unsigned char)(0x80u >> zx);
			}
		}
	}
	SDL_DestroySurface(konv);
	FontGlyphsGerendert++;
	return TRUE;
}

/* Die Schrift noch einmal, in der Groesse der Zielaufloesung. Sie wird
   bei Bedarf geoeffnet und bleibt stehen -- eine Schrift zu oeffnen
   kostet, und der Bildaufbau fragt je Zelle.

   Eine Schrift je Skala, erst bei Bedarf geoeffnet. Es war eine einzige,
   die bei jedem Wechsel der Skala neu geoeffnet wurde -- und seit die
   Anzeige ihre Zeichen in ihrer eigenen Groesse setzt (L2), fragen zwei
   Schichten im selben Bild nach zwei Skalen. */
static TTF_Font *SchriftSkala[9];
static char SchriftPfad[512];
static int SchriftPunkte;

static unsigned char HiResPuffer[8 * 8 * 16 * 8];   /* bis Skala 8 */

const unsigned char *FontGlyphHiRes(unsigned cp, unsigned skala,
                                    unsigned *breite, unsigned *hoehe)
{
	SDL_Surface *s, *konv;
	TTF_Font *SchriftGross;
	TTF_ImageType art;
	unsigned zb, zh, x, y;
	int minx, maxx, miny, maxy, adv, oben = 0, links = 0;

	if (!Schrift || skala == 0 || skala > 8) return NULL;
	zb = 8 * skala; zh = 16 * skala;
	if (breite) *breite = zb;
	if (hoehe)  *hoehe  = zh;

	if (!SchriftSkala[skala])
		SchriftSkala[skala] = TTF_OpenFont(SchriftPfad,
		                                   (float)(SchriftPunkte * (int)skala));
	SchriftGross = SchriftSkala[skala];
	if (!SchriftGross) return NULL;
	if (!TTF_FontHasGlyph(SchriftGross, (Uint32)cp)) return NULL;

	s = TTF_GetGlyphImage(SchriftGross, (Uint32)cp, &art);
	if (!s) return NULL;
	konv = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
	SDL_DestroySurface(s);
	if (!konv) return NULL;

	memset(HiResPuffer, 0, (size_t)zb * zh);
	if (TTF_GetGlyphMetrics(SchriftGross, (Uint32)cp,
	                        &minx, &maxx, &miny, &maxy, &adv)) {
		oben = TTF_GetFontAscent(SchriftGross) - maxy;
		links = minx > 0 ? minx : 0;
	}
	for (y = 0; y < (unsigned)konv->h; y++) {
		int zy = (int)y + oben;
		const Uint8 *zeile;
		if (zy < 0 || zy >= (int)zh) continue;
		zeile = (const Uint8 *)konv->pixels + y * konv->pitch;
		for (x = 0; x < (unsigned)konv->w; x++) {
			int zx = (int)x + links;
			if (zx < 0 || zx >= (int)zb) continue;
			HiResPuffer[(unsigned)zy * zb + (unsigned)zx]
				= zeile[x * 4 + 3];
		}
	}
	SDL_DestroySurface(konv);
	FontGlyphsGerendert++;
	return HiResPuffer;
}

int FontLoad(const char *pfad, int punkte)
{
	FontFree();
	if (!TTFBereit) {
		if (!TTF_Init()) return FALSE;
		TTFBereit = TRUE;
	}
	Schrift = TTF_OpenFont(pfad, (float)punkte);
	if (!Schrift) return FALSE;
	snprintf(SchriftPfad, sizeof SchriftPfad, "%s", pfad);
	SchriftPunkte = punkte;
	memset(CacheDa, 0, sizeof CacheDa);
	return TRUE;
}

const char *FontPfad(void)
{
	return FontAktiv() ? SchriftPfad : "";
}

void FontFree(void)
{
	if (Schrift) { TTF_CloseFont(Schrift); Schrift = NULL; }
	{
		unsigned k;
		for (k = 0; k < sizeof SchriftSkala / sizeof SchriftSkala[0]; k++)
			if (SchriftSkala[k]) {
				TTF_CloseFont(SchriftSkala[k]);
				SchriftSkala[k] = NULL;
			}
	}
	memset(CacheDa, 0, sizeof CacheDa);
}

int FontAktiv(void)
{
	return Schrift != NULL;
}

const unsigned char *FontGlyph(unsigned cp)
{
	static unsigned char ohneCache[16];

	if (!Schrift) return NULL;
	if (cp >= CacheBis)
		return RendereGlyph(cp, ohneCache) ? ohneCache : NULL;

	if (CacheDa[cp] == 0)
		CacheDa[cp] = RendereGlyph(cp, Cache[cp]) ? 1 : 2;
	return CacheDa[cp] == 1 ? Cache[cp] : NULL;
}

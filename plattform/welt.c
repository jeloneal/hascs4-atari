/* Das Spielfeld: 23x23 Kacheln aus OldScreen (siehe anzeige.h und aufgaben/welt.md). */
#include "compat.h"
#include <stdint.h>
#include "Graphics.h"
#include "Global.h"
#include "anzeige.h"
#include "kachel.h"
#include "farbe_anzeige.h"

/* Was dieses File zuletzt auf einer Kachel gezeichnet hat: die Nummer und
   ob ueberhaupt (0: muss gezeichnet werden, 1: normal, 2: umgedreht). */
static unsigned gemerkt[23][23];
static unsigned char gezielt[23][23];

static const uint16_t *__attribute__((always_inline)) BildDerNummer(unsigned n)
{
	unsigned i;

	if (n < 256) return FelderSprite[n < MaxSprites ? n : 0];
	if (n < 512) { i = n - 256; return MonsterSprite[i < MaxSprites ? i : 0]; }
	if (n < 1024) { i = n - 512; return SystemSprite[i < MaxSprites ? i : 0]; }
	n -= ErinnertBild;                                /* Erinnertes: das Bild des Feldes, die Farbausgabe daempft es */
	return n < MaxSprites ? FelderSprite[n] : SystemSprite[0];
}

/* Erinnertes auf dem Schwarzweiß-Schirm: jeder zweite Punkt schwarz, wie in den 16 Farben */
static void __attribute__((noinline)) Rastern(unsigned char *p, unsigned zl) { KachelRastern(p, zl); }
/* Wie die Farbausgabe die Kachel zeigt (farbe_anzeige.h) */
#define Stufe(n) ((n) >= ErinnertBild ? StufeErinnert : (n) == 513 ? StufeUnbekannt : StufeNormal)

void WeltZeichnen(const AnzeigeZiel *z, int alles, const KachelRechteck *frei)
{
	unsigned x, y, schritt, zl = z->zeile, span = SichtLichtSpan;
	unsigned char *p;
	const unsigned char *uf = SichtUmgedrehtFeld();
	int farbe = FarbeAktiv();

	if (alles) memset(gezielt, 0, sizeof gezielt);   /* jede Kachel ist wieder faellig */

	schritt = zl * 16;
	for (x = 0; x < 23; x++) {
		unsigned *spalte = OldScreen[x];
		unsigned *gem = gemerkt[x];
		unsigned char *gez = gezielt[x];
		int drin = frei != NULL && x + 1 >= frei->x1 && x + 1 <= frei->x2;
		const unsigned char *us = uf && x < span ? uf + (size_t)x * span : NULL;
		unsigned un = us ? (span < 23 ? span : 23) : 0;

		p = z->basis + schritt + (x + 1) * 2;
		if (alles) {
			/* Marken fuer die Farbe (anzeige.h): die ganze Spalte, ausserhalb der Schleife */
			for (y = 0; y < 23; y++) KachelFaellig(y + 1, x + 1);
			/* Alles ist faellig: kein Vergleich, nur zeichnen. */
			for (y = 0; y < 23; y++, p += schritt) {
				unsigned n = spalte[y];
				int inv = y < un && us[y] != 0;

				if (drin && y + 1 >= frei->y1 && y + 1 <= frei->y2)
					continue;
				KachelZeichnen(p, zl, BildDerNummer(n), inv);
				gem[y] = n;
				gez[y] = (unsigned char)(inv + 1);
				if (farbe) FarbeStufeSetzen(y + 1, x + 1, inv ? StufeNormal : Stufe(n), 1);
				else if (n >= ErinnertBild && !inv) Rastern(p, zl);
			}
		} else {
			unsigned long m = 0;     /* gezeichnete Kacheln dieser Spalte als Bits, Marken erst nach der Schleife (dort kosten sie nichts) */
			for (y = 0; y < 23; y++, p += schritt) {
				unsigned n = spalte[y];
				int inv = y < un && us[y] != 0;

				if (n == gem[y] && gez[y] == (unsigned)(inv + 1))
					continue;                         /* unveraendert: nicht anfassen */
				if (drin && y + 1 >= frei->y1 && y + 1 <= frei->y2)
					continue;                         /* Fenster deckt zu: bleibt faellig */

				KachelZeichnen(p, zl, BildDerNummer(n), inv);
				if (n >= ErinnertBild && !inv && !farbe) Rastern(p, zl);
				gem[y] = n;
				gez[y] = (unsigned char)(inv + 1);
				m |= 1UL << y;
			}
			if (m) for (y = 0; y < 23; y++) if (m >> y & 1) {
				KachelFaellig(y + 1, x + 1);
				if (farbe) FarbeStufeSetzen(y + 1, x + 1, gez[y] == 2 ? StufeNormal : Stufe(gem[y]), 0);
			}
		}
	}
}

void WeltVergessen(const KachelRechteck *r)
{
	unsigned x, y, sx1, sx2, sy1, sy2;

	if (!r) return;
	sx1 = r->x1 < 1 ? 1 : r->x1;
	sy1 = r->y1 < 1 ? 1 : r->y1;
	sx2 = r->x2 > 23 ? 23 : r->x2;
	sy2 = r->y2 > 23 ? 23 : r->y2;
	for (x = sx1; x <= sx2; x++)
		for (y = sy1; y <= sy2; y++)
			{ gezielt[x - 1][y - 1] = 0; FarbeStufeSetzen(y, x, StufeNormal, 1); }      /* darunter stand ein Fenster: auf jeden Fall neu */
}
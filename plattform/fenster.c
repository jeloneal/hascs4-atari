/* Das offene Fenster: Menüs, Masken, Gespräche (siehe anzeige.h und aufgaben/fenster.md). */
#include "compat.h"
#include <stdint.h>
#include "Graphics.h"
#include "anzeige.h"
#include "kachel.h"

/* Was FensterMalen auf jeder Schirmkachel stehen gelassen hat: die 16 Punktzeilen
   der Kachel, je ein Wort, in der Folge der Leinwand (Punktzeile um Punktzeile)
   und in der Bytefolge des Bildspeichers gelesen. GemaltDa[y][x]: die Kachel ist
   verdeckt und der Eintrag stimmt; FensterBereich nimmt die Gültigkeit weg, was
   kein Fenster mehr verdeckt. */
static uint16_t Gemalt[25][16][40];
static unsigned char GemaltDa[25][40];
static int FensterDa;                 /* das letzte Bild hatte ein Fenster */
static KachelRechteck FensterWar;     /* seine Kacheln */

int FensterBereich(KachelRechteck *r)
{
	const LeinwandTyp *l = FensterLeinwand();

	if (FensterDa) {
		unsigned x, y;
		int verdeckt = l && FensterWar.x1 >= l->ox && FensterWar.y1 >= l->oy
			&& FensterWar.x2 <= l->ox + l->b - 1 && FensterWar.y2 <= l->oy + l->h - 1;
		if (!verdeckt) {
			/* Das alte Fenster steht noch an seinem Platz, wird aber ganz oder
			   teilweise verdeckt: die Kacheln darunter müssen von den anderen
			   Teilen neu gezeichnet werden. Das ganze alte Rechteck reicht;
			   es darf auch Kacheln enthalten, die das neue Fenster verdeckt. */
			for (y = FensterWar.y1; y <= FensterWar.y2; y++)
				for (x = FensterWar.x1; x <= FensterWar.x2; x++)
					if (!l || x < l->ox || x > l->ox + l->b - 1 || y < l->oy || y > l->oy + l->h - 1)
						GemaltDa[y][x] = 0;
			WeltVergessen(&FensterWar);
			RahmenVergessen(&FensterWar);
			WerteVergessen(&FensterWar);
			MeldungenVergessen(&FensterWar);
		}
	}
	FensterDa = l != NULL;
	if (l) {
		r->x1 = l->ox;
		r->y1 = l->oy;
		r->x2 = l->ox + l->b - 1;
		r->y2 = l->oy + l->h - 1;
		FensterWar = *r;
		return 1;
	}
	return 0;
}

void FensterMalen(const AnzeigeZiel *z, int alles)
{
	const LeinwandTyp *l = FensterLeinwand();
	unsigned b, cy, cx, j, k, zl = z->zeile;

	if (!l) return;
	b = l->b;
	for (cy = 0; cy < l->h; cy++) {
		unsigned y = l->oy + cy;
		const uint16_t *src = l->pix + cy * 16 * b;   /* Punktzeile 0 von Kachel 0 */
		unsigned char *zeile = z->basis + (unsigned long)y * 16 * zl + l->ox * 2;
		uint16_t *gem = &Gemalt[y][0][l->ox];         /* Punktzeile 0 der linken Kachel */
		unsigned char *da = &GemaltDa[y][l->ox];
		int mark = l->marke && cy == l->markeY;
		int schnell;

		if (alles) {                                   /* ganze Zeile malen */
			for (j = 0; j < 16; j++) {
				const uint16_t *w = src + j * b;
				uint16_t *g = gem + j * 40;
				unsigned char *q = zeile + j * zl;
				if (mark) {
					for (k = 0; k < b; k++, w++) {
						uint16_t v = k >= l->markeX1 && k <= l->markeX2 ? (uint16_t)~*w : *w;
						*g++ = v;
						*(unsigned short *)q = v;
						q += 2;
					}
				} else {
					for (k = 0; k < b; k++, w++) {
						uint16_t v = *w;
						*g++ = v;
						*(unsigned short *)q = v;
						q += 2;
					}
				}
			}
			for (k = 0; k < b; k++) { da[k] = 1; KachelFaellig(y, l->ox + k); }
			continue;
		}

		/* Schnellweg: die ganze Zeile ist verdeckt und jeder Punktzug passt.
		   Markierte Kacheln stehen umgedreht im Bildspeicher, die übrigen
		   gerade -- in drei Stücken vergleichen. */
		schnell = 1;
		for (k = 0; k < b && schnell; k++) schnell = da[k] != 0;
		if (schnell) {
			unsigned m1 = mark ? l->markeX1 : b;       /* erste umgedrehte Kachel */
			unsigned m2 = mark ? l->markeX2 + 1 : b;   /* ab hier wieder gerade */
			for (j = 0; j < 16 && schnell; j++) {
				const uint16_t *w = src + j * b;
				const uint16_t *g = gem + j * 40;
				for (k = 0; k < m1; k++)
					if (g[k] != w[k]) { schnell = 0; break; }
				for (; k < m2; k++)
					if (g[k] != (uint16_t)~w[k]) { schnell = 0; break; }
				for (; k < b; k++)
					if (g[k] != w[k]) { schnell = 0; break; }
			}
		}
		if (schnell) continue;

		/* Kachel für Kachel: zeichnen, was sich geändert hat oder neu verdeckt ist. */
		for (cx = 0; cx < b; cx++) {
			const uint16_t *p = src + cx;
			uint16_t *g = gem + cx;
			unsigned char *q = zeile + cx * 2;
			int inv = mark && cx >= l->markeX1 && cx <= l->markeX2;
			int zeichnen = !da[cx];
			if (!zeichnen) {
				const uint16_t *w = p;
				uint16_t *t = g;
				if (inv) {
					for (j = 0; j < 16; j++, w += b, t += 40)
						if (*t != (uint16_t)~*w) break;
				} else {
					for (j = 0; j < 16; j++, w += b, t += 40)
						if (*t != *w) break;
				}
				zeichnen = j != 16;
			}
			if (zeichnen) {
				if (inv) {
					for (j = 0; j < 16; j++, p += b, g += 40, q += zl) {
						uint16_t v = (uint16_t)~*p;
						*g = v;
						*(unsigned short *)q = v;
					}
				} else {
					for (j = 0; j < 16; j++, p += b, g += 40, q += zl) {
						uint16_t v = *p;
						*g = v;
						*(unsigned short *)q = v;
					}
				}
				da[cx] = 1;
				KachelFaellig(y, l->ox + cx);
			}
		}
	}
}
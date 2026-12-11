/* Kacheln auf den Farbschirm (siehe farbe.h und aufgaben/farbkachel.md). */
#include <string.h>
#include <arpa/inet.h>
#include "compat.h"
#include "farbe.h"

/* Ein Bild aus 16x16 Farbnummern in verschränkte Ebenen umrechnen: Wort j * ebenen + e trägt
   Bit (15 - x), wenn Bit e von farben[j * 16 + x] gesetzt ist. planar ist in der Bytefolge des Rechners. */
void PlanarAusFarben(const unsigned char farben[256], int ebenen, uint16_t *planar)
{
	unsigned j, e, x;
	const unsigned char *f = farben;
	uint16_t *q = planar;

	for (j = 0; j < 16; j++, f += 16)
		for (e = 0; e < (unsigned)ebenen; e++) {
			unsigned char bit = (unsigned char)(1u << e);
			unsigned short m = 0x8000, w = 0;

			for (x = 0; x < 16; x++, m >>= 1)
				if (f[x] & bit)
					w |= m;
			*q++ = w;
		}
}

/* Ein in Ebenen vorliegendes Kachelbild auf den Farbschirm malen: je Zeile ebene Worte, hohes Byte vorn. */
void PlanarZeichnen(unsigned char *p, unsigned zeile, int ebenen, const uint16_t *planar)
{
	unsigned j, e;

	for (j = 0; j < 16; j++, p += zeile, planar += ebenen)
		for (e = 0; e < (unsigned)ebenen; e++)
			*(unsigned short *)(p + 2 * e) = htons(planar[e]);
}

/* Eine Schwarzweiß-Kachel zweifarbig malen: gesetzte Punkte in Farbe tinte, die anderen in Farbe papier.
   Welcher der vier Wortwerte (0, bits, inverted bits, all set) zu welcher Ebene gehört, wird einmal pro Aufruf entschieden. */
void ZweifarbigZeichnen(unsigned char *p, unsigned zeile, int ebenen, const unsigned char bits[32], unsigned tinte, unsigned papier)
{
	unsigned j, e;

	for (e = 0; e < (unsigned)ebenen; e++, p += 2) {
		const unsigned char *b = bits;
		unsigned char *q = p;
		unsigned t = (tinte >> e) & 1, pa = (papier >> e) & 1;

		if (t && pa)
			for (j = 0; j < 16; j++, q += zeile)
				*(unsigned short *)q = 0xFFFFu;
		else if (t)
			for (j = 0; j < 16; j++, q += zeile, b += 2) {
				q[0] = b[0];
				q[1] = b[1];
			}
		else if (pa)
			for (j = 0; j < 16; j++, q += zeile, b += 2) {
				q[0] = (unsigned char)~b[0];
				q[1] = (unsigned char)~b[1];
			}
		else
			for (j = 0; j < 16; j++, q += zeile)
				*(unsigned short *)q = 0;
	}
}

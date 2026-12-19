/* Eine Kachel von 16x16 Punkten in den Bildspeicher malen; gemeinsam für alle Teile der Anzeige. Die Schleife stammt aus der Aufgabe welt.
   always_inline, weil gcc 4.6 sonst bei mehreren Aufrufstellen echte Unterprogramme daraus macht.
   p: erstes Byte der Kachel (gerade Adresse), zl: Bytes je Punktzeile, b: 16 Worte in der Bytefolge des Rechners, inv: umgedreht */
#ifndef KACHEL_H
#define KACHEL_H
#include <stdint.h>
#include <arpa/inet.h>

/* Eine Kachel: 16 Punktzeilen, die linke Haelfte jeder Zeile zuerst --
   im Bildspeicher steht das hohe Byte vorn, auf beiden Rechnern. */
static inline void __attribute__((always_inline)) KachelZeichnen(unsigned char *p, unsigned zl, const uint16_t *b, int inv)
{
	unsigned j;

	if (inv)
		for (j = 0; j < 16; j += 4, p += 4 * zl) {
			*(unsigned short *)p = htons((unsigned short)~b[j]);
			*(unsigned short *)(p + zl) = htons((unsigned short)~b[j + 1]);
			*(unsigned short *)(p + 2 * zl) = htons((unsigned short)~b[j + 2]);
			*(unsigned short *)(p + 3 * zl) = htons((unsigned short)~b[j + 3]);
		}
	else
		for (j = 0; j < 16; j += 4, p += 4 * zl) {
			*(unsigned short *)p = htons(b[j]);
			*(unsigned short *)(p + zl) = htons(b[j + 1]);
			*(unsigned short *)(p + 2 * zl) = htons(b[j + 2]);
			*(unsigned short *)(p + 3 * zl) = htons(b[j + 3]);
		}
}

/* Jeden zweiten Punkt einer gezeichneten Kachel schwarz: matt auf dem Schwarzweiß-Schirm */
static inline void KachelRastern(unsigned char *p, unsigned zl)
{
	unsigned j;
	for (j = 0; j < 8; j++, p += 2 * zl) { *(uint16_t *)p |= 0xAAAA; *(uint16_t *)(p + zl) |= 0x5555; }
}

/* Eine Textzelle von 8x16 Punkten. p: ihr erstes Byte (jede Adresse), g: 16 Bytes, zum Beispiel von GlyphFor() (Graphics.h). GlyphFor gibt immer denselben
   Puffer zurück: erst malen, dann das nächste Zeichen holen. Eine Textzelle ist eine halbe Kachel breit. */
static inline void __attribute__((always_inline)) ZelleZeichnen(unsigned char *p, unsigned zl, const unsigned char *g)
{
	unsigned j;
	for (j = 0; j < 16; j += 4, p += 4 * zl) {
		p[0] = g[j]; p[zl] = g[j + 1]; p[2 * zl] = g[j + 2]; p[3 * zl] = g[j + 3];
	}
}
#endif

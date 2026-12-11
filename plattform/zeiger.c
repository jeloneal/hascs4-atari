/* Der Mauszeiger (siehe eingabe.h und aufgaben/zeiger.md). */
#include <string.h>
#include "compat.h"
#include "eingabe.h"

/* Wo steht der Zeiger und was stand unter den Bytes, die er zeichnet? Solange er steht,
   schreibt sonst niemand in diese Bytes; alles andere auf dem Schirm darf sich aendern. */
static struct {
	int steht;                  /* 1: der Zeiger wird gezeigt */
	int x, y;                   /* die Spitze */
	int b0, nb;                 /* erstes Byte je Punktzeile, Anzahl Bytes (1 bis 3) */
	unsigned char alt[16 * 3];  /* die Bytes, wie sie vorher dastanden */
} Zeiger = { 0, 0, 0, 0, 0, { 0 } };

void ZeigerWeg(const AnzeigeZiel *z)
{
	int j, k;
	unsigned char *zeile, *alt;
	if (!Zeiger.steht) return;
	zeile = z->basis + (unsigned)Zeiger.y * z->zeile;
	alt = Zeiger.alt;
	for (j = 0; j < 16 && Zeiger.y + j < 400; j++, zeile += z->zeile)
		for (k = 0; k < Zeiger.nb; k++) zeile[Zeiger.b0 + k] = *alt++;
	Zeiger.steht = 0;
}

void ZeigerZeigen(const AnzeigeZiel *z, int x, int y)
{
	int j, k, nr;
	unsigned sh, wmaske, wbild, m, b;
	unsigned char *zeile, *alt, a;
	if (Zeiger.steht) ZeigerWeg(z);
	Zeiger.steht = 1;
	Zeiger.x = x; Zeiger.y = y;
	Zeiger.b0 = x >> 3;
	Zeiger.nb = ((x + 15) >> 3 < 80 ? (x + 15) >> 3 : 79) - (x >> 3) + 1;   /* nie über Byte 79 hinaus */
	nr = 400 - y < 16 ? 400 - y : 16;
	sh = 8 - (unsigned)(x & 7);
	zeile = z->basis + (unsigned)y * z->zeile;
	alt = Zeiger.alt;
	for (j = 0; j < nr; j++, zeile += z->zeile) {
		wmaske = (unsigned)ZeigerMaske[j] << sh;   /* das Wort der Zeile in ein 24-Bit-Fenster legen */
		wbild = (unsigned)ZeigerBild[j] << sh;
		for (k = 0; k < Zeiger.nb; k++) {
			a = zeile[Zeiger.b0 + k];
			m = (unsigned char)(wmaske >> 16);
			b = (unsigned char)(wbild >> 16);
			*alt++ = a;
			zeile[Zeiger.b0 + k] = (unsigned char)((a & ~m) | (b & m));
			wmaske <<= 8; wbild <<= 8;
		}
	}
}

void ZeigerVergessen(void) { Zeiger.steht = 0; }
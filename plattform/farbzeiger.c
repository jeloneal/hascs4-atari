/* Der Mauszeiger auf dem Farbschirm (siehe farbe.h und aufgaben/farbzeiger.md). */
#include <string.h>
#include <arpa/inet.h>
#include "compat.h"
#include "eingabe.h"
#include "farbe.h"

/* Wo steht der Zeiger und was stand unter den Bytes, die er zeichnet? Solange er steht,
   schreibt sonst niemand in die Punktgruppen, die er deckt (x/16 bis (x+15)/16 der
   Zeilen y bis y+15); alles andere auf dem Schirm darf sich aendern. Darum werden nur
   diese Gruppen gespeichert: deckt der Zeiger eine Gruppe pro Zeile (x ein Vielfaches
   von 16 oder am rechten Rand), ware eine zweite gespeicherte Gruppe beim
   Zurueckschreiben veraltet. */
static struct {
	int steht;                  /* 1: der Zeiger wird gezeigt */
	int x, y;                   /* die Spitze */
	int g0, ng;                 /* erste Punktgruppe, Anzahl Gruppen (1 oder 2) */
	unsigned char alt[16 * 32]; /* die Bytes, wie sie vorher dastanden */
} Zeiger = { 0, 0, 0, 0, 0, { 0 } };

void FarbZeigerWeg(const FarbZiel *z)
{
	int j, k, nb;
	unsigned char *zeile;
	unsigned short *alt, *q;

	if (!Zeiger.steht) return;
	nb = Zeiger.ng * z->ebenen;    /* Worte je Punktzeile */
	zeile = z->basis + (unsigned)Zeiger.y * z->zeile + (unsigned)Zeiger.g0 * (unsigned)(2 * z->ebenen);
	alt = (unsigned short *)Zeiger.alt;
	for (j = 0; j < 16 && Zeiger.y + j < 400; j++, zeile += z->zeile) {
		q = (unsigned short *)zeile;
		for (k = 0; k < nb; k++) q[k] = *alt++;
	}
	Zeiger.steht = 0;
}

void FarbZeigerZeigen(const FarbZiel *z, int x, int y)
{
	int j, e, nr, s, gb, nb, g1;
	unsigned mw, iw, m1, i1, m2, i2, w;
	unsigned char *zeile, *alt;
	unsigned short *q, *a;

	if (Zeiger.steht) FarbZeigerWeg(z);
	Zeiger.steht = 1;
	Zeiger.x = x; Zeiger.y = y;
	Zeiger.g0 = x >> 4;
	g1 = (x + 15) >> 4;
	if (g1 > 39) g1 = 39;                       /* letzte Gruppe endet bei Punkt 639 */
	Zeiger.ng = g1 - Zeiger.g0 + 1;
	gb = 2 * z->ebenen;                         /* Bytes je Gruppe */
	nb = Zeiger.ng * z->ebenen;                 /* Worte je Punktzeile */
	nr = 400 - y < 16 ? 400 - y : 16;
	s = x & 15;
	zeile = z->basis + (unsigned)y * z->zeile + (unsigned)Zeiger.g0 * (unsigned)gb;
	alt = Zeiger.alt;
	for (j = 0; j < nr; j++, zeile += z->zeile, alt += nb * 2) {   /* bewahren, was da steht */
		q = (unsigned short *)zeile;
		a = (unsigned short *)alt;
		for (e = 0; e < nb; e++) *a++ = q[e];
	}
	zeile = z->basis + (unsigned)y * z->zeile + (unsigned)Zeiger.g0 * (unsigned)gb;
	for (j = 0; j < nr; j++, zeile += z->zeile) {
		mw = ZeigerMaske[j]; iw = ZeigerBild[j];
		m1 = mw >> s; i1 = iw >> s;             /* linke Gruppe */
		q = (unsigned short *)zeile;
		w = ntohs(q[0]);
		q[0] = htons((unsigned short)((w & ~m1) | (i1 & m1)));       /* Ebene 0: Bild */
		for (e = 1; e < z->ebenen; e++) {
			w = ntohs(q[e]);
			q[e] = htons((unsigned short)(w & ~m1));                 /* andere Ebenen: 0 */
		}
		if (Zeiger.ng == 2) {
			m2 = (mw << (16 - s)) & 0xFFFF; i2 = (iw << (16 - s)) & 0xFFFF;   /* rechte Gruppe */
			q += z->ebenen;
			w = ntohs(q[0]);
			q[0] = htons((unsigned short)((w & ~m2) | (i2 & m2)));
			for (e = 1; e < z->ebenen; e++) {
				w = ntohs(q[e]);
				q[e] = htons((unsigned short)(w & ~m2));
			}
		}
	}
}

void FarbZeigerVergessen(void) { Zeiger.steht = 0; }

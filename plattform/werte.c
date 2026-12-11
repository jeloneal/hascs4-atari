/* Eigenschaften, Punkte und Ausrüstung des Helden (siehe anzeige.h und aufgaben/werte.md). */
#include "compat.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "Charset.h"
#include "Graphics.h"
#include "Output.h"
#include "Global.h"
#include "Anzeige.h"
#include "anzeige.h"
#include "kachel.h"

/* Zellenspalten 50 bis 77 (28 Zellen), Zeilen 1 bis 11 (11 Zeilen);
   hoert zu den Kacheln 25 bis 38. */
#define Spalten 28
#define Zeilen 11

/* Was dieses File in einer Textzelle zuletzt gemalt hat: der Codepoint des
   Zeichens, 0: die Zelle muss gezeichnet werden. */
static unsigned zelleGem[Zeilen][Spalten];

/* Was in einer Kachel dieses Files zuletzt gemalt wurde: der Zeiger auf die
   16 Worte des Bildes, NULL: die Kachel muss gezeichnet werden. Gilt nur
   fuer die Kacheln, die als Kachel gemalt werden: Zeilen 4 und 7, links das
   Symbol, in den Ausruestungszeilen das Bild des Gegenstands. */
static const uint16_t *bildGem[Zeilen][Spalten];

/* Was in einer Textzelle stehen soll: der Codepoint, 0: leer. */
static unsigned zelleSoll[Zeilen][Spalten];

static unsigned faellig = 1;                 /* mindestens eine Zelle ist faellig */
static unsigned einmal = 1;                 /* der erste Aufruf malt alles */

/* Die Zahlen und die vier Gegenstaende, die beim letzten Zeichnen galten;
   damit ist der Normalfall (nichts geaendert) in wenigen Vergleichen
   abgehakt, ohne Texte nachzuschlagen. */
static unsigned long zahlGes[12];           /* St Ge Ko In Zt Ch EP Grad Nahrung TP TPMax Gold */
static GegenstandTyp dingGes[4];
static int titelGes, charismaGes;

/* Die Symbole links in den vier Ausruestungszeilen. */
static const int SymbolNr[4] = { 43, 44, 41, 42 };

/* Schreibe `t` (UTF-8) ab Spalte `ab` in soll[], hoechstens bis Spalte 27. */
static void TextSchreiben(unsigned *soll, unsigned ab, const char *t)
{
	unsigned k = ab;
	size_t l;

	while (*t && k < Spalten) {
		unsigned cp = Utf8Codepoint(t, &l);
		soll[k++] = cp;
		t += l;
	}
}

/* Ein Paar aus Beschriftung (#10#) und Zahl in soll[]: die Beschriftung ab
   Spalte `lb`, auf `lbw` Zeichen gekuerzt, danach die Zahl ab Spalte `ws`,
   rechtsbuendig in `wsw` Stellen. Laengeres ueberschreibt, was davor steht. */
static void PaarSchreiben(unsigned *soll, int nr, unsigned lb, unsigned lbw,
                          unsigned long wert, unsigned ws, unsigned wsw)
{
	char a[20], t[256], k[256];

	sprintf(a, "#%d#", nr);
	TextNachschlagen(a, t, sizeof t);
	LabelKuerzen(t, lbw, k, sizeof k);
	TextSchreiben(soll, lb, k);
	LongCardToString(wert, wsw, k, sizeof k);
	TextSchreiben(soll, ws, k);
}

void WerteZeichnen(const AnzeigeZiel *z, int alles, const KachelRechteck *frei)
{
	unsigned zy, k, noch = 0, zl = z->zeile;
	int titel = AnzeigeTitel != 0, alleZeilen;
	GegenstandTyp *ding[4];
	unsigned long zahl[12];
	unsigned neu[Zeilen];

	ding[0] = &Spieler.rechteHand;
	ding[1] = &Spieler.linkeHand;
	ding[2] = &Spieler.Ruestung;
	ding[3] = &Spieler.Ring;
	zahl[0] = Spieler.St; zahl[1] = Spieler.Ge; zahl[2] = Spieler.Ko;
	zahl[3] = Spieler.In; zahl[4] = Spieler.Zt; zahl[5] = Spieler.Ch;
	zahl[6] = Spieler.EP; zahl[7] = Spieler.Grad; zahl[8] = Spieler.Nahrung;
	zahl[9] = Spieler.TP; zahl[10] = Spieler.TPMax; zahl[11] = Spieler.Gold;

	/* Der Normalfall: nichts geaendert und nichts faellig. Die Texte und
	   die Regeln aendern sich nur mit `alles`; die Zahlen, die vier
	   Gegenstaende, AnzeigeTitel und HasCharisma sind hier verglichen. */
	if (!alles && !faellig && !einmal && titel == titelGes
	 && (int)Rules.HasCharisma == charismaGes
	 && !memcmp(zahl, zahlGes, sizeof zahl)
	 && !memcmp(ding[0], &dingGes[0], sizeof(GegenstandTyp))
	 && !memcmp(ding[1], &dingGes[1], sizeof(GegenstandTyp))
	 && !memcmp(ding[2], &dingGes[2], sizeof(GegenstandTyp))
	 && !memcmp(ding[3], &dingGes[3], sizeof(GegenstandTyp)))
		return;

	/* Welche Zeilen neu aufgebaut werden muessen: die mit geaenderten
	   Zahlen oder Gegenstaenden, bei `alles` und beim ersten Aufruf alle. */
	alleZeilen = alles || einmal;
	neu[0] = alleZeilen || zahl[0] != zahlGes[0] || zahl[1] != zahlGes[1];
	neu[1] = alleZeilen || zahl[2] != zahlGes[2] || zahl[3] != zahlGes[3];
	neu[2] = alleZeilen || zahl[4] != zahlGes[4] || zahl[5] != zahlGes[5]
	      || (int)Rules.HasCharisma != charismaGes;
	neu[3] = 0;                                        /* Zeile 4: nur Kacheln */
	neu[4] = alleZeilen || zahl[6] != zahlGes[6] || zahl[7] != zahlGes[7]
	      || zahl[8] != zahlGes[8];
	neu[5] = alleZeilen || zahl[9] != zahlGes[9] || zahl[10] != zahlGes[10]
	      || zahl[11] != zahlGes[11];
	neu[6] = 0;                                        /* Zeile 7: nur Kacheln */
	for (k = 0; k < 4; k++)
		neu[7 + k] = alleZeilen || memcmp(ding[k], &dingGes[k], sizeof(GegenstandTyp));

	memcpy(zahlGes, zahl, sizeof zahl);
	memcpy(dingGes, ding[0], sizeof(GegenstandTyp));
	memcpy((char *)dingGes + sizeof(GegenstandTyp), ding[1], sizeof(GegenstandTyp));
	memcpy((char *)dingGes + 2 * sizeof(GegenstandTyp), ding[2], sizeof(GegenstandTyp));
	memcpy((char *)dingGes + 3 * sizeof(GegenstandTyp), ding[3], sizeof(GegenstandTyp));
	titelGes = titel;
	charismaGes = (int)Rules.HasCharisma;

	if (alleZeilen) {
		memset(zelleGem, 0, sizeof zelleGem);
		memset(bildGem, 0, sizeof bildGem);
		einmal = 0;
	}

	/* Die geaenderten Zeilen neu aufbauen; die Beschriftungen (#10# und
	   die Zahltexte) kommen nur mit `alles` anders heraus. */
	for (zy = 0; zy < Zeilen; zy++) {
		if (!neu[zy] || zy == 3 || zy == 6) continue;
		if (zy <= 2) {
			unsigned kk;
			for (kk = 0; kk < Spalten; kk++) zelleSoll[zy][kk] = 0;
			PaarSchreiben(zelleSoll[zy], 10 + (int)(2 * zy), 0, 10, zahl[2 * zy], 11, 2);
			if (zy < 2 || charismaGes)
				PaarSchreiben(zelleSoll[zy], 11 + (int)(2 * zy), 14, 10, zahl[2 * zy + 1], 25, 2);
		} else if (zy == 4) {
			unsigned kk;
			for (kk = 0; kk < Spalten; kk++) zelleSoll[zy][kk] = 0;
			PaarSchreiben(zelleSoll[zy], 400, 0, 2, zahl[6], 3, 6);
			PaarSchreiben(zelleSoll[zy], 401, 9, 5, zahl[7], 14, 2);
			PaarSchreiben(zelleSoll[zy], 404, 17, 7, zahl[8], 25, 3);
		} else if (zy == 5) {
			unsigned kk;
			for (kk = 0; kk < Spalten; kk++) zelleSoll[zy][kk] = 0;
			PaarSchreiben(zelleSoll[zy], 402, 0, 2, zahl[9], 3, 4);
			PaarSchreiben(zelleSoll[zy], 403, 7, 4, zahl[10], 11, 3);
			PaarSchreiben(zelleSoll[zy], 405, 15, 7, zahl[11], 23, 5);
		} else {
			unsigned kk;
			char t[256];
			for (kk = 0; kk < Spalten; kk++) zelleSoll[zy][kk] = 0;
			if (ding[zy - 7]->KennNummer) {
				GegenstandText(ding[zy - 7], t, sizeof t);
				TextSchreiben(zelleSoll[zy], 7, t);
			}
		}
	}

	/* Zeichnen: nur was sich geaendert hat und was kein Fenster deckt. */
	for (zy = 0; zy < Zeilen; zy++) {
		unsigned ty = 1 + zy;
		GegenstandTyp *g = zy >= 7 ? ding[zy - 7] : NULL;

		for (k = 0; k < Spalten; k++) {
			unsigned tx = 25 + k / 2, cp;
			const uint16_t *bild = NULL;

			if (!titel) {
				if (zy == 3 || zy == 6) bild = SystemSprite[45];
				else if (zy >= 7) {
					if (k <= 1) bild = SystemSprite[SymbolNr[zy - 7]];
					else if (k >= 4 && k <= 5 && g->KennNummer) bild = (const uint16_t *)GetItemSprite(g);
				}
			}
			if (bild) {
				if (bildGem[zy][k] == bild) continue;
				if (frei != NULL && tx >= frei->x1 && tx <= frei->x2
				 && ty >= frei->y1 && ty <= frei->y2) {
					noch = 1;                    /* Fenster deckt zu: bleibt faellig */
					continue;
				}
				KachelZeichnen(z->basis + (size_t)ty * 16 * zl + 2 * tx, zl, bild, 0);
				KachelFaellig(ty, tx);
				bildGem[zy][k] = bild;
				zelleGem[zy][k] = 0;
			} else {
				cp = titel ? ' ' : zelleSoll[zy][k];
				if (!cp) cp = ' ';
				if (cp == zelleGem[zy][k]) continue;
				if (frei != NULL && tx >= frei->x1 && tx <= frei->x2
				 && ty >= frei->y1 && ty <= frei->y2) {
					noch = 1;
					continue;
				}
				ZelleZeichnen(z->basis + (size_t)ty * 16 * zl + 50 + k, zl, GlyphFor(cp));
				KachelFaellig(ty, (50 + k) >> 1);
				zelleGem[zy][k] = cp;
				bildGem[zy][k] = NULL;
			}
		}
	}

	faellig = noch;
}

void WerteVergessen(const KachelRechteck *r)
{
	unsigned x, y, sx1, sx2, sy1, sy2;

	if (!r) return;
	sx1 = r->x1 < 25 ? 25 : r->x1;
	sy1 = r->y1 < 1 ? 1 : r->y1;
	sx2 = r->x2 > 38 ? 38 : r->x2;
	sy2 = r->y2 > 11 ? 11 : r->y2;
	for (y = sy1; y <= sy2; y++)
		for (x = sx1; x <= sx2; x++) {
			unsigned k = 2 * (x - 25);       /* eine Kachel deckt zwei Zellen */
			if (zelleGem[y - 1][k]) { zelleGem[y - 1][k] = 0; faellig = 1; }
			if (zelleGem[y - 1][k + 1]) { zelleGem[y - 1][k + 1] = 0; faellig = 1; }
			if (bildGem[y - 1][k]) { bildGem[y - 1][k] = NULL; faellig = 1; }
			if (bildGem[y - 1][k + 1]) { bildGem[y - 1][k + 1] = NULL; faellig = 1; }
		}
}
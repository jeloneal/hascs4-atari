/* Das Textfenster mit den Meldungen (siehe anzeige.h und aufgaben/meldungen.md). */
#include "compat.h"
#include <stdint.h>
#include "Charset.h"
#include "Graphics.h"
#include "Output.h"
#include "Global.h"
#include "Anzeige.h"
#include "anzeige.h"
#include "kachel.h"

/* Acht Zeilen mit 28 Zellen, Spalten 50 bis 77, Zeilen 16 bis 23. */
#define Spalten 28
#define Zeilen 8

/* Was dieses File in einer Zelle zuletzt gemalt hat: der Codepoint des
   Zeichens, 0: die Zelle muss gezeichnet werden. */
static unsigned gemerkt[Zeilen][Spalten];
static unsigned faellig = 1;                 /* mindestens eine Zelle ist faellig */

/* Die Zeilentexte und die Mitte-Flagg, die beim letzten Zeichnen galten;
   damit ist der Normalfall (nichts geaendert) in wenigen Vergleichen
   abgehakt. */
static char zeilen[Zeilen][256];
static unsigned mitteGes[Zeilen];

/* Die Zeichen, die in eine Zeile sollen, schon uebersetzt und abgeschnitten. */
static unsigned soll[Zeilen][Spalten];

void MeldungenZeichnen(const AnzeigeZiel *z, int alles, const KachelRechteck *frei)
{
	unsigned i, k, noch = 0, zl = z->zeile;
	char buf[256];

	/* Der Normalfall: nichts geaendert und nichts faellig. */
	if (!alles && !faellig) {
		unsigned gleich = 1;
		for (i = 0; i < Zeilen && gleich; i++) {
			MeldungsZeile(i, buf, sizeof buf);
			gleich = !strcmp(buf, zeilen[i])
				&& (unsigned)(MeldungsZeileMittig(i) != 0) == mitteGes[i];
		}
		if (gleich)
			return;
	}

	if (alles) memset(gemerkt, 0, sizeof gemerkt);   /* jede Zelle ist wieder faellig */

	for (i = 0; i < Zeilen; i++) {
		MeldungsZeile(i, buf, sizeof buf);
		mitteGes[i] = (unsigned)(MeldungsZeileMittig(i) != 0);
		strcpy(zeilen[i], buf);

		/* Die letzten 28 Zeichen, mittig oder links buendig, in soll[]. */
		{
			const char *t = zeilen[i];
			unsigned n = (unsigned)Utf8Length(t), start = 0;
			size_t l;

			while (n > Spalten) { Utf8Codepoint(t, &l); t += l; n--; }
			if (mitteGes[i]) start = (Spalten - n) / 2;
			for (k = 0; k < Spalten; k++) soll[i][k] = ' ';
			for (k = 0; k < n; k++) {
				unsigned cp = Utf8Codepoint(t, &l);
				soll[i][start + k] = cp;
				t += l;
			}
		}
	}

	for (i = 0; i < Zeilen; i++) {
		unsigned ty = 16 + i;
		for (k = 0; k < Spalten; k++) {
			unsigned cp = soll[i][k], tx = 25 + k / 2;

			if (cp == gemerkt[i][k]) continue;      /* unveraendert: nicht anfassen */
			if (frei != NULL && tx >= frei->x1 && tx <= frei->x2
			 && ty >= frei->y1 && ty <= frei->y2) {
				noch = 1;                        /* Fenster deckt zu: bleibt faellig */
				continue;
			}
			ZelleZeichnen(z->basis + (size_t)ty * 16 * zl + 50 + k, zl, GlyphFor(cp));
			KachelFaellig(ty, (50 + k) >> 1);
			gemerkt[i][k] = cp;
		}
	}

	faellig = noch;
}

void MeldungenVergessen(const KachelRechteck *r)
{
	unsigned x, y, sx1, sx2, sy1, sy2;

	if (!r) return;
	sx1 = r->x1 < 25 ? 25 : r->x1;
	sy1 = r->y1 < 16 ? 16 : r->y1;
	sx2 = r->x2 > 38 ? 38 : r->x2;
	sy2 = r->y2 > 23 ? 23 : r->y2;
	for (y = sy1; y <= sy2; y++)
		for (x = sx1; x <= sx2; x++) {
			unsigned k = 2 * (x - 25);       /* eine Kachel deckt zwei Zellen */
			if (gemerkt[y - 16][k]) { gemerkt[y - 16][k] = 0; faellig = 1; }
			if (gemerkt[y - 16][k + 1]) { gemerkt[y - 16][k + 1] = 0; faellig = 1; }
		}
}
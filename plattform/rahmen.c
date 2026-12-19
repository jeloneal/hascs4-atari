/* Rahmen, Levelname, Name des Helden und die Symbolleiste (siehe anzeige.h und aufgaben/rahmen.md). */
#include "compat.h"
#include <stdint.h>
#include "Charset.h"
#include "Graphics.h"
#include "Global.h"
#include "Anzeige.h"
#include "anzeige.h"
#include "kachel.h"
#include "farbe_anzeige.h"

/* Was dieses File zuletzt auf einer Kachel gemalt hat: SystemSprite[n] -> n+1,
   GegenSprite[n] -> 65537+n, 0: die Kachel muss gezeichnet werden. */
static unsigned gemerkt[25][40];
static unsigned faellig = 1;                 /* mindestens eine Kachel muss gezeichnet werden */

/* Die Namen und AnzeigeTitel, die beim letzten Zeichnen galten; damit ist der
   Normalfall (nichts geaendert) in wenigen Vergleichen abgehakt. */
static String20Typ levelGes, heldGes;
static int titelGes;

/* Levelname und Heldenname, uebersetzt in Sprite-Nummern, plus die Spalte des
   ersten Buchstabens. */
static unsigned nameLv[23], startLv, anzahlLv;
static unsigned nameHeld[14], startHeld, anzahlHeld;

#define RahmensBild 9                        /* SystemSprite[9]: der Rahmen */
#define SystemSoll(n) ((n) + 1)
#define GegenSoll(n) (0x10000u + (n) + 1)

/* Welche der sieben Knöpfe gerade etwas bewirken, Bit i für Knopf i: Leiter hoch und runter auf einer Leiter (wie KontextAktionen, Global.c), Reiten im Sattel oder
   neben einem Reittier, das der Held sieht, Rucksack, Karte und System immer, Ausruhen nur verletzt. Im Titel keiner. */
static unsigned KnopfMaske(void)
{
	unsigned m = 1u << 3 | 1u << 4 | 1u << 6; int dx, dy;
	if (AnzeigeTitel || !Level || !SichtBereich || !ValidCoord(Spieler.x, Spieler.y)) return 0;
	if (Spieler.TP < Spieler.TPMax) m |= 1u << 5;
	if (SReitet & Spieler.Status) return m | 1u << 2;
	if (LevelParameter & Level[Spieler.x][Spieler.y].Spezial) {
		unsigned art = Parameter[FindParameter(Spieler.x, Spieler.y)].Art;
		if (art == FLeiterBeide || art == FLeiterHoch) m |= 1u << 0;
		if (art == FLeiterBeide || art == FLeiterRunter) m |= 1u << 1;
	}
	for (dx = -1; dx <= 1; dx++) for (dy = -1; dy <= 1; dy++) {
		unsigned x, y, i;
		if (!(LevelMonster & SichtBereich[(int)MaxSichtweite + dx][(int)MaxSichtweite + dy].Spezial)) continue;
		SichtLevelUmrechnung((unsigned)((int)MaxSichtweite + dx), (unsigned)((int)MaxSichtweite + dy), &x, &y);
		if (MonsterGesehen(x, y) && (i = FindMonster(x, y)) != 0 && (MonsterReitbar & Monster[i].Spezial)) m |= 1u << 2;
	}
	return m;
}
unsigned (*KnopfFrage)(void) = KnopfMaske;      /* die Prüfung setzt ihre eigene ein */
static unsigned knoepfeGes;
#define KnopfAn 0x100000u                    /* im Soll: der Knopf ist hell */

/* Die Sprite-Nummer eines Zeichens im Grosschrift-Satz (TextMode 1). */
static unsigned BuchstabenNummer(unsigned cp)
{
	if (cp < 0x80) cp = (unsigned)CAP((char)cp);
	if (cp >= 'A' && cp <= 'Z') return 80 + cp - 'A';
	if (cp == ' ') return 0;
	if (cp == 0x00C4 || cp == 0x00E4) return 106;   /* Ae ae */
	if (cp == 0x00D6 || cp == 0x00F6) return 107;   /* Oe oe */
	if (cp == 0x00DC || cp == 0x00FC) return 108;   /* Ue ue */
	if (cp == '_') return 1;
	return 0;
}

/* Den Namen auf die Spalten ab `links`, hoechstens `max` Buchstaben, mittig
   unter `mitte`; laengere Namen werden hinten abgeschnitten. */
static void NameUebersetzen(const char *s, unsigned *nr, unsigned *start, unsigned *anzahl,
                            unsigned max, unsigned mitte, unsigned links)
{
	const char *p = s;
	unsigned n = (unsigned)Utf8Length(s), a, i;
	size_t l;

	if (n > max) n = max;
	a = mitte - n / 2;
	if (a < links) a = links;
	*start = a;
	*anzahl = n;
	for (i = 0; i < n; i++) {
		unsigned cp = Utf8Codepoint(p, &l);
		nr[i] = BuchstabenNummer(cp);
		p += l;
	}
}

/* Eine Kachel malen, wenn hier etwas anderes zuletzt gemalt wurde und das
   freie Rechteck sie nicht deckt. Liefert 1, wenn sie faellig bleiben muss. */
static unsigned __attribute__((always_inline)) ZeichnenWennFaellig(const AnzeigeZiel *z, unsigned y, unsigned x,
                                                                   unsigned soll, const uint16_t *bild,
                                                                   const KachelRechteck *frei)
{
	if (gemerkt[y][x] == soll) return 0;
	if (frei != NULL && x >= frei->x1 && x <= frei->x2 && y >= frei->y1 && y <= frei->y2) return 1;
	KachelZeichnen(z->basis + y * 16 * z->zeile + x * 2, z->zeile, bild, 0);
	KachelFaellig(y, x);
	gemerkt[y][x] = soll;
	return 0;
}

void RahmenZeichnen(const AnzeigeZiel *z, int alles, const KachelRechteck *frei)
{
	unsigned x, y, noch = 0, knoepfe = KnopfFrage();

	/* Der Normalfall: nichts geaendert. Die Bilder selbst aendern sich nur,
	   wenn `alles` gesetzt ist; die Namen und AnzeigeTitel sind oben
	   verglichen, faellig sind nur die Kacheln, die frames oder
	   Vergessen zurueckgelassen haben. */
	if (!alles && !faellig && titelGes == AnzeigeTitel && knoepfe == knoepfeGes
	 && !strcmp(levelGes, LevelName) && !strcmp(heldGes, Spieler.Name))
		return;

	strcpy(levelGes, LevelName);
	strcpy(heldGes, Spieler.Name);
	titelGes = AnzeigeTitel; knoepfeGes = knoepfe;
	if (alles) memset(gemerkt, 0, sizeof gemerkt);   /* jede Kachel ist wieder faellig */

	NameUebersetzen(LevelName, nameLv, &startLv, &anzahlLv, 23, 12, 1);
	NameUebersetzen(Spieler.Name, nameHeld, &startHeld, &anzahlHeld, 14, 32, 25);

	/* Zeile 0: Rand, Levelname, Heldenname. */
	for (x = 0; x < 40; x++) {
		unsigned soll, nr;
		const uint16_t *bild;

		if (x >= startLv && x < startLv + anzahlLv) {
			nr = nameLv[x - startLv];
			soll = SystemSoll(nr);
			bild = SystemSprite[nr];
		} else if (!AnzeigeTitel && anzahlHeld && x >= startHeld && x < startHeld + anzahlHeld) {
			nr = nameHeld[x - startHeld];
			soll = SystemSoll(nr);
			bild = SystemSprite[nr];
		} else {
			soll = SystemSoll(RahmensBild);
			bild = SystemSprite[RahmensBild];
		}
		noch |= ZeichnenWennFaellig(z, 0, x, soll, bild, frei);
	}

	/* Zeile 24: nur Rand. */
	for (x = 0; x < 40; x++)
		noch |= ZeichnenWennFaellig(z, 24, x, SystemSoll(RahmensBild), SystemSprite[RahmensBild], frei);

	/* Die senkrechten Linien; in Zeile 12 bis 15 laeuft die Symbolleiste weiter. */
	for (y = 1; y < 24; y++) {
		if (y >= 12 && y <= 15)
			for (x = 25; x <= 38; x++) {
				unsigned i;

				if (y == 13 || y == 14) {
					i = 128 + (x - 25) / 2 * 4 + (x - 25) % 2 + (y - 13) * 2;
					{
						unsigned an = knoepfe >> (x - 25) / 2 & 1, soll = GegenSoll(i) | (an ? KnopfAn : 0);
						if (gemerkt[y][x] == soll) continue;
						noch |= ZeichnenWennFaellig(z, y, x, soll, GegenSprite[i], frei);
						if (gemerkt[y][x] != soll) continue;      /* unter einem Fenster */
						if (FarbeAktiv()) FarbeStufeSetzen(y, x, an ? StufeHell : StufeNormal, 1);
						else if (!an) KachelRastern(z->basis + y * 16 * z->zeile + x * 2, z->zeile);
					}
				} else {
					noch |= ZeichnenWennFaellig(z, y, x, SystemSoll(RahmensBild), SystemSprite[RahmensBild], frei);
				}
			}
		noch |= ZeichnenWennFaellig(z, y, 0, SystemSoll(RahmensBild), SystemSprite[RahmensBild], frei);
		noch |= ZeichnenWennFaellig(z, y, 24, SystemSoll(RahmensBild), SystemSprite[RahmensBild], frei);
		noch |= ZeichnenWennFaellig(z, y, 39, SystemSoll(RahmensBild), SystemSprite[RahmensBild], frei);
	}

	faellig = noch;
}

void RahmenVergessen(const KachelRechteck *r)
{
	unsigned x, y;

	if (!r) return;
	for (y = r->y1; y <= r->y2 && y < 25; y++)
		for (x = r->x1; x <= r->x2 && x < 40; x++)
			if (gemerkt[y][x]) {
				gemerkt[y][x] = 0;
				faellig = 1;
			}
}

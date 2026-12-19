/* Setzt das Bild aus seinen Teilen zusammen. Noch ohne echten Bildschirm: gezeichnet wird in einen Puffer, der Prüfstand kann ihn als Bild ablegen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include <stdint.h>
#include "Graphics.h"
#include "Global.h"
#include "anzeige.h"
#include "bildschirm.h"
#include "Anzeige.h"
#include "eingabe.h"
#include "farbe.h"
#include "farbe_anzeige.h"
#include "kachel.h"
#include "Charset.h"

static uint16_t Puffer[16000];
static AnzeigeZiel Ziel = { (unsigned char *)Puffer, 80 };
static int Alles = 1;
static int OhneGut, OhneOffen;            /* Bild ohne Spielfeld: steht es, war ein Fenster offen und wo */
static KachelRechteck OhneF;
static unsigned long TitelGezeigt;        /* TitelbildStand des Bildes, das auf dem Schirm steht, 0: keins */
static char LetztesLevel[sizeof LevelName];

const AnzeigeZiel *AnzeigeBild(void) { return &Ziel; }
void AnzeigeAlles(void) { Alles = 1; OhneGut = 0; TitelGezeigt = 0; }
static int SchwarzWeiss;      /* ein echter Schwarzweiß-Schirm steht; auf dem PC mit HASCS_ERINNERT, sonst bleibt dort das Bild des Prüfstands wie es war */
int AnzeigeAufSchirm(void) { int r; Alles = 1; OhneGut = 0; TitelGezeigt = 0; r = BildschirmAn(&Ziel); SchwarzWeiss = r && !FarbeAktiv(); return r; }

static void Teile(void);
static const unsigned char *Palette;      /* die des Spiels, im Farbmodus */
const unsigned char *AnzeigePalette(void) { return Palette; }
void AnzeigeSpielordner(const char *ordner)
{
	Palette = FarbeLaden(ordner);
	if (Palette) BildschirmPalette(Palette);
	{ FILE *f = fopen("DUNKEL.INF", "r"); ErinnerungAn = f == NULL; if (f) fclose(f); }
	
#ifndef __MINT__
	if (getenv("HASCS_ERINNERT")) SchwarzWeiss = !FarbeAktiv();
#endif
	ErinnerungZeigen = ErinnerungFarbe() && ErinnerungAn;
}
/* Bekanntes gedämpft zeigen (patches/25): an, solange es im Programmordner keine DUNKEL.INF gibt; der Schalter im Systemmenü legt sie an oder löscht sie, so bleibt die Wahl. */
int ErinnerungAn = 1, ErinnerungZeigen;
int ErinnerungFarbe(void) { return Palette != NULL || SchwarzWeiss; }      /* ob es das Erinnerte und seinen Schalter gibt: in Farbe und auf dem Schwarzweiß-Schirm */
void ErinnerungSetzen(int an)
{
	if (an == ErinnerungAn) return;
	ErinnerungAn = an; ErinnerungZeigen = an && ErinnerungFarbe();
	if (an) remove("DUNKEL.INF"); else { FILE *f = fopen("DUNKEL.INF", "w"); if (f) { fputs("Bekanntes nicht zeigen\n", f); fclose(f); } }
	SichtAllesSetzen();
}
/* Zwei Zeilen mittig auf leerem Schirm, sofort: für die Wartezeit beim Suchen und Laden der Spiele, solange noch kein Fenster steht. Danach wird alles neu gezeichnet. */
static void Zeile(unsigned zy, const char *t)
{
	unsigned n = (unsigned)Utf8Length(t), zx = n < 80 ? (80 - n) / 2 : 0;
	while (*t && zx < 80) { size_t l; unsigned cp = Utf8Codepoint(t, &l); ZelleZeichnen(Ziel.basis + zy * 16 * Ziel.zeile + zx++, Ziel.zeile, GlyphFor(cp)); t += l; }
}
void AnzeigeLademeldung(const char *zeile1, const char *zeile2)
{
	unsigned y;
	for (y = 0; y < 400; y++) memset(Ziel.basis + y * Ziel.zeile, 0, 80);
	AnzeigeAllesFaellig();
	if (zeile1) Zeile(11, zeile1);
	if (zeile2) Zeile(13, zeile2);
	FarbeZeichnen(&Ziel, 1, 0);
	Alles = 1; OhneGut = 0; TitelGezeigt = 0;
}
static int AuswahlNeu = 1;      /* die Marken stehen nicht: beim nächsten Zeiger setzen */
void AnzeigeZeigen(void)
{
	Teile();
	FarbeZeichnen(&Ziel, 0, WorldIsVisible() && !(TitelbildVorspannAktiv && TitelbildDa));
}
static void ZeigerAllein(void) { if (FarbeAktiv()) FarbZeigerWeg(FarbeZiel()); else ZeigerWeg(&Ziel); }
void AnzeigeZeigerZeigen(int x, int y)
{
	if (AuswahlNeu || AuswahlAnders(x, y)) { ZeigerAllein(); AuswahlZeigen(x, y); AuswahlNeu = 0; }
	if (FarbeAktiv()) FarbZeigerZeigen(FarbeZiel(), x, y); else ZeigerZeigen(&Ziel, x, y);
}
void AnzeigeZeigerWeg(void) { ZeigerAllein(); AuswahlWeg(); AuswahlNeu = 1; }
#ifndef __MINT__
/* HASCS_FARBE=4 oder 8: auch auf dem PC ein Farbschirm im Speicher, zum Ansehen (eingabe_skript.c legt ihn als PPM ab) */
static unsigned char *PcFarbe;
void AnzeigePcFarbe(int ebenen)
{
	FarbZiel fz;
	PcFarbe = calloc(400, 80 * (size_t)ebenen); fz.basis = PcFarbe; fz.zeile = 80 * (unsigned)ebenen; fz.ebenen = ebenen; FarbeSchirm(&fz);
}
#endif
static void Teile(void)
{
	KachelRechteck f; const KachelRechteck *frei;
	if (TitelbildVorspannAktiv && TitelbildDa) {
		/* Der Vorspann (Start.c): das Titelbild des Spiels, 640x400 in einer Ebene wie unser Schirm, Zeile für Zeile kopiert. Danach wird alles neu gezeichnet. */
		unsigned y;
		if (TitelGezeigt != TitelbildStand + 1) { for (y = 0; y < 400; y++) memcpy(Ziel.basis + y * Ziel.zeile, TitelbildPunkte + y * 80, 80); AnzeigeAllesFaellig(); }
		TitelGezeigt = TitelbildStand + 1; Alles = 1; OhneGut = 0;
		return;
	}
	TitelGezeigt = 0;
	if (!WorldIsVisible()) {
		/* Vor dem Spiel (Spielauswahl): nur das Fenster auf leerem Schirm. Ändert sich seine Lage, wird alles geleert und neu gezeichnet. */
		int offen = FensterBereich(&f), neu = !OhneGut || offen != OhneOffen || (offen && memcmp(&f, &OhneF, sizeof f));
		unsigned y;
		if (neu) { for (y = 0; y < 400; y++) memset(Ziel.basis + y * Ziel.zeile, 0, 80); AnzeigeAllesFaellig(); }
		FensterMalen(&Ziel, neu);
		OhneGut = 1; OhneOffen = offen; if (offen) OhneF = f;
		Alles = 1;
		return;
	}
	OhneGut = 0;
	if (strcmp(LetztesLevel, LevelName)) { snprintf(LetztesLevel, sizeof LetztesLevel, "%s", LevelName); Alles = 1; }      /* ein anderes Level kann andere Bilder haben */
	frei = FensterBereich(&f) ? &f : NULL;
	WeltZeichnen(&Ziel, Alles, frei);
	RahmenZeichnen(&Ziel, Alles, frei);
	WerteZeichnen(&Ziel, Alles, frei);
	MeldungenZeichnen(&Ziel, Alles, frei);
	FensterMalen(&Ziel, Alles);
	Alles = 0;
}

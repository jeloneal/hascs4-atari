/* Eingaben aus einer Datei, für den Vergleich von PC und Atari; auf dem Atari mit dem Skriptnamen "-" von Tastatur und Maus (eingabe_atari.c). Die Uhr läuft nur beim Warten, damit beide Seiten dasselbe erleben.
   Zeilen: "t X" Taste X, "c 13" Taste mit diesem Zeichencode, "k x y l|r" Klick auf Kachel x,y des alten Schirms, "#" Kommentar. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "compat.h"
#include "System.h"
#include "plattform.h"
#include "anzeige.h"
#include "farbe.h"
#include "farbe_anzeige.h"
#ifdef __MINT__
#include "eingabe_atari.h"
static int VonHand;                       /* Skript "-": Tastatur und Maus */
#endif

char WaitInputNachgereicht;
unsigned WaitInputCodepoint;
int TastePfeil, TasteUmschalt, TasteZiffernblock, ResetMouseButtons;
static FILE *Skript;
static unsigned long Uhr = 1000;
static unsigned Warten;
int EingabeProtokoll = 1;             /* TASTEN.TXT im Handbetrieb (hascs4.c schaltet es ab) */

#ifdef __MINT__
Uint64 SDL_GetTicks(void) { return VonHand ? (Uint64)AtariMs() : Uhr++; }
#else
Uint64 SDL_GetTicks(void) { return Uhr++; }
#endif
unsigned long GetTime() { return 1; }

void SkriptOeffnen(const char *datei)
{
#ifdef __MINT__
	if (!strcmp(datei, "-")) { VonHand = 1; return; }
#endif
	Skript = fopen(datei, "r");
	if (!Skript) { fprintf(stderr, "Skript %s fehlt\n", datei); exit(2); }
}

#ifndef __MINT__
/* HASCS_BILDER=<ordner>: das Bild vor jeder Eingabe als PBM */
static void BildAblegen(unsigned nr)
{
	const char *o = getenv("HASCS_BILDER"); char n[300]; FILE *f; unsigned y; const AnzeigeZiel *b = AnzeigeBild();
	if (!o) return;
	if (FarbeAktiv()) {      /* HASCS_FARBE: der Farbschirm als PPM */
		const FarbZiel *z = FarbeZiel(); const unsigned char *pal = AnzeigePalette(); unsigned x, e;
		snprintf(n, sizeof n, "%s/%04u.ppm", o, nr); f = fopen(n, "wb"); if (!f) return;
		fprintf(f, "P6\n640 400\n255\n");
		for (y = 0; y < 400; y++) for (x = 0; x < 640; x++) {
			const unsigned char *w = z->basis + y * z->zeile + x / 16 * 2 * z->ebenen; unsigned c = 0;
			for (e = 0; e < (unsigned)z->ebenen; e++) c |= (unsigned)(w[2 * e + (x % 16) / 8] >> (7 - x % 8) & 1) << e;
			if (pal) fwrite(pal + 3 * c, 1, 3, f); else { unsigned char g[3]; g[0] = g[1] = g[2] = c == 0 ? 255 : c == 1 ? 0 : 128; fwrite(g, 1, 3, f); }
		}
		fclose(f); return;
	}
	snprintf(n, sizeof n, "%s/%04u.pbm", o, nr); f = fopen(n, "wb"); if (!f) return;
	fprintf(f, "P4\n640 400\n"); for (y = 0; y < 400; y++) fwrite(b->basis + (size_t)y * b->zeile, 1, 80, f);
	fclose(f);
}
#endif

static void Naechste(unsigned *x, unsigned *y, BITSET *b, char *ch)
{
	char z[80], anlass[100];
	*x = *y = 0; *b = 0; *ch = 0;
	for (;;) {
		if (!Skript || !fgets(z, sizeof z, Skript)) { ZustandSchreiben("Ende des Skripts"); ProbeEnde(0); }
		z[strcspn(z, "\r\n")] = 0;
		if (z[0] && z[0] != '#') break;
	}
	sprintf(anlass, "%u vor: %s", ++Warten, z);
	AnzeigeZeigen();
#ifndef __MINT__
	BildAblegen(Warten);
#endif
	ZustandSchreiben(anlass);
	if (z[0] == 't') *ch = z[2];
	else if (z[0] == 'c') *ch = (char)atoi(z + 2);
	else if (z[0] == 'k') {
		char k = 'l';
		sscanf(z + 2, "%u %u %c", x, y, &k);
		*b = k == 'r' ? MausRechts : MausLinks;
	} else { fprintf(stderr, "Skript: %s?\n", z); exit(2); }
}

#ifdef __MINT__
/* Von Hand, wie WaitInput in System.c: eine Taste oder ein Druck (gehalten wiederholt er sich, zuerst nach 400, dann alle 200 ms);
   mit Frist (WarteZeit ms) zählen Ziffern nicht, Klicks nur mit klick. */
static void HandWarten(unsigned *x, unsigned *y, BITSET *b, char *ch, int WarteZeit, int klick)
{
	static unsigned long wieder; static int gehalten, hx, hy;
	unsigned long bis = WarteZeit >= 0 ? AtariMs() + (unsigned long)WarteZeit : 0;
	EingabeTyp e;
	for (;;) {
		long frist = WarteZeit >= 0 ? (long)(bis - AtariMs()) : -1;
		int wiederholen = gehalten && AtariKnopfGehalten() == gehalten && (WarteZeit < 0 || klick);
		if (WarteZeit >= 0 && (long)(bis - AtariMs()) <= 0) frist = 0;
		if (wiederholen) { long w = (long)(wieder - AtariMs()); if (w < 0) w = 0; if (frist < 0 || w < frist) frist = w; }
		if (!AtariEreignis(&e, frist)) {
			if (wiederholen && AtariMs() >= wieder && AtariKnopfGehalten() == gehalten) { *x = (unsigned)hx; *y = (unsigned)hy; *b = gehalten & 1 ? MausLinks : MausRechts; wieder = AtariMs() + 200; return; }
			if (WarteZeit >= 0 && AtariMs() >= bis) return;
			continue;
		}
		if (e.Art == EingabeTaste) {
			if (WarteZeit >= 0 && e.Taste >= '1' && e.Taste <= '9') continue;      /* Richtungstasten zählen während einer Frist nicht */
			*ch = (char)e.Taste; gehalten = 0; return;
		}
		if (e.Art == EingabeLos) { gehalten = 0; continue; }
		if (e.Art == EingabeDruck && (WarteZeit < 0 || klick)) {
			*x = (unsigned)e.x; *y = (unsigned)e.y; *b = e.Knopf == EingabeLinks ? MausLinks : MausRechts;
			gehalten = e.Knopf == EingabeLinks ? 1 : 2; hx = e.x; hy = e.y; wieder = AtariMs() + 400; return;
		}
	}
}
#endif
static void EinWarten(unsigned *x, unsigned *y, BITSET *b, char *ch, int WarteZeit, int klick)
{
	WaitInputCodepoint = 0;
	*x = *y = 0; *b = 0; *ch = 0;
	if (WaitInputNachgereicht) { *ch = WaitInputNachgereicht; WaitInputNachgereicht = 0; return; }
#ifdef __MINT__
	if (VonHand) {
		TastePfeil = TasteUmschalt = TasteZiffernblock = 0;
		if (WarteZeit < 0) { char anlass[40]; sprintf(anlass, "%u vor: Hand", ++Warten); ZustandSchreiben(anlass); }      /* wie im Skript: der Zustand vor jeder Eingabe */
		HandWarten(x, y, b, ch, WarteZeit, klick);
		if (EingabeProtokoll) { static FILE *f; if (!f) f = fopen("TASTEN.TXT", "w"); if (f) { fprintf(f, "%d %d ch=%d x=%u y=%u b=%u pfeil=%d\n", Warten, WarteZeit, *ch, *x, *y, (unsigned)*b, TastePfeil); fflush(f); } }      /* zum Nachsehen */
		return;
	}
#endif
	(void)klick;
	if (WarteZeit >= 0) { Uhr += WarteZeit; return; }      /* Frist: verstreicht sofort, ohne Eingabe */
	Naechste(x, y, b, ch);
}
void WaitInput(unsigned *x, unsigned *y, BITSET *b, char *ch, int WarteZeit) { EinWarten(x, y, b, ch, WarteZeit, 0); }
void WaitInputMitKlick(unsigned *x, unsigned *y, BITSET *b, char *ch, int w) { EinWarten(x, y, b, ch, w, 1); }
void WaitKey(void) { unsigned x, y; BITSET b; char ch; WaitInput(&x, &y, &b, &ch, -1); }
void WaitTime(unsigned t) { Uhr += t; }
void EingabeBis(EingabeTyp *e, unsigned long long bis)
{
	unsigned x, y; BITSET b; char ch;
	memset(e, 0, sizeof *e);
#ifdef __MINT__
	if (VonHand) { long f = -1; if (!bis) { char anlass[40]; sprintf(anlass, "%u vor: Hand", ++Warten); ZustandSchreiben(anlass); } if (bis) { unsigned long j = AtariMs(); f = bis > j ? (long)(bis - j) : 0; } AtariEreignis(e, f); return; }
#endif
	if (bis) { if (Uhr < bis) Uhr = (unsigned long)bis; e->Art = EingabeEnde; return; }
	Naechste(&x, &y, &b, &ch);
	if (b) { e->Art = EingabeDruck; e->x = (int)x * 16 + 8; e->y = (int)y * 16 + 8; e->Knopf = b == MausRechts ? EingabeRechts : EingabeLinks; }
	else { e->Art = EingabeTaste; e->Taste = (unsigned char)ch; }
}
void Eingabe(EingabeTyp *e) { EingabeBis(e, 0); }
int MausWeltKlick(unsigned *vx, unsigned *vy) { (void)vx; (void)vy; return 0; }
int MausImFenster(int bewegung) { (void)bewegung; return -1; }
int MausAnzeigeTeil(int bewegung) { (void)bewegung; return -1; }

/* Schreibt den Spielzustand als Text. PC und Atari müssen bei gleichem Skript Zeile für Zeile dasselbe liefern. Nur ganze Zahlen und Texte. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include "Graphics.h"
#include "System.h"
#include "Output.h"
#include "Global.h"
#include "plattform.h"
#include "ton.h"

static FILE *Aus;
#ifdef __MINT__
#include <mint/osbind.h>
static FILE *Takt;
static long Hz200(void) { return *(volatile long *)0x4baL; }
static void TaktSchreiben(const char *anlass, int nach)
{
	static long zuletzt; long t = Supexec(Hz200);
	if (!Takt) Takt = fopen("TAKT.TXT", "w");
	if (Takt && !nach) { fprintf(Takt, "%ld ms bis %s\n", (t - zuletzt) * 5, anlass); fflush(Takt); }
	if (nach) zuletzt = Supexec(Hz200);      /* das Schreiben selbst nicht mitmessen */
}
#else
static void TaktSchreiben(const char *anlass, int nach) { (void)anlass; (void)nach; }
#endif
void ZustandOeffnen(const char *datei) { Aus = fopen(datei, "w"); if (!Aus) { fprintf(stderr, "%s nicht schreibbar\n", datei); exit(2); } }

static unsigned long Summe(unsigned long h, unsigned long v)
{
	int i;
	for (i = 0; i < 4; i++) { h = ((h ^ (v & 255)) * 16777619UL) & 0xFFFFFFFFUL; v >>= 8; }
	return h;
}
static void Ding(const char *n, const GegenstandTyp *g)
{
	const char *p = g->Name; unsigned long h = 2166136261UL;
	while (*p) h = Summe(h, (unsigned char)*p++);
	fprintf(Aus, " %s=%08lx", n, h);
}

void ZustandSchreiben(const char *anlass)
{
	unsigned i, x, y; unsigned long h = 2166136261UL, s = 2166136261UL, m = 2166136261UL;
	const LeinwandTyp *f = FensterLeinwand();
	char t[256];
	static unsigned zustaende;
	if (!Aus) return;
	ProfilAn(0);
	TaktSchreiben(anlass, 0);
	fprintf(Aus, "== %s\n", anlass);
	fprintf(Aus, "Zufall %lu Fehler %u\n", ZufallStand(), ErrorAufrufe);
	fprintf(Aus, "Spieler '%s' %u,%u Level %u TP %u/%u Gold %u Nahrung %u Grad %u EP %lu/%lu Zuege %lu Status %x Permanent %x Typ %x\n", Spieler.Name, Spieler.x, Spieler.y, Spieler.LevelNumber,
	        Spieler.TP, Spieler.TPMax, Spieler.Gold, Spieler.Nahrung, Spieler.Grad, Spieler.EP, Spieler.EPnext, Spieler.Moves, Spieler.Status, Spieler.Permanent, Spieler.Typ);
	fprintf(Aus, "Werte St %u Ko %u Ge %u In %u Zt %u Ch %u Sicht %u Dinge %u", Spieler.St, Spieler.Ko, Spieler.Ge, Spieler.In, Spieler.Zt, Spieler.Ch, Spieler.Sichtweite, Spieler.AnzGegenstaende);
	Ding("rH", &Spieler.rechteHand); Ding("lH", &Spieler.linkeHand); Ding("Ru", &Spieler.Ruestung); Ding("Ri", &Spieler.Ring);
	for (i = 1; i <= Spieler.AnzGegenstaende && i <= MaxRuck; i++) Ding("R", &Spieler.Rucksack[i]);
	fprintf(Aus, "\n");
	if (Level) for (x = 0; x < LevelBreite && x < CapBreite; x++) for (y = 0; y < LevelHoehe && y < CapHoehe; y++) h = Summe(Summe(h, Level[x][y].Feld), Level[x][y].Spezial);
	if (SichtBereich) for (x = 0; x <= MaxSichtmal2; x++) for (y = 0; y <= MaxSichtmal2; y++) s = Summe(Summe(s, SichtBereich[x][y].Feld), SichtBereich[x][y].Spezial);
	if (OldScreen) for (x = 0; x <= MaxSichtmal2; x++) for (y = 0; y <= MaxSichtmal2; y++) s = Summe(s, OldScreen[x][y]);      /* das Bild jeder Sichtkachel (seit 16.12.2026, Aufgabe sicht) */
	for (i = 1; i <= AnzahlMonster; i++) m = Summe(Summe(Summe(Summe(Summe(m, Monster[i].x), Monster[i].y), Monster[i].Typ), Monster[i].Status), Monster[i].TP);
	fprintf(Aus, "Level '%s' %ux%u %08lx Sicht %u %08lx Monster %u %08lx Gegenstaende %u Parameter %u\n", LevelName, LevelBreite, LevelHoehe, h, MaxSichtweite, s, AnzahlMonster, m, AnzahlGegen, AnzahlParameter);
	for (i = 0; i < 8; i++) { MeldungsZeile(i, t, sizeof t); if (t[0]) fprintf(Aus, "Meldung %u '%s'\n", i, t); }
	if (f) {
		const unsigned char *p = (const unsigned char *)f->pix; unsigned long n = (unsigned long)f->b * f->h * 16 * 2, k;
		h = 2166136261UL;
		for (k = 0; k < n; k++) h = ((h ^ p[k]) * 16777619UL) & 0xFFFFFFFFUL;
		fprintf(Aus, "Fenster %u,%u %ux%u %08lx\n", f->ox, f->oy, f->b, f->h, h);
	}
	TonZustand(t, sizeof t); fprintf(Aus, "%s\n", t);
	fflush(Aus);
	TaktSchreiben(anlass, 1);
	if (++zustaende > ProfilAb) ProfilAn(1);             /* ab dem Spielbeginn, wie messen.py */
}

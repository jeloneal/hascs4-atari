/* Prüfstand: ein Spiel mit festem Zufall und einem Eingabeskript spielen und den Zustand mitschreiben.
   probe <Spielordner> <Spielname> <Skript> <Ausgabe>; auf dem Atari ohne Argumente aus PROBE.INF (vier Zeilen). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "compat.h"
#include "System.h"
#include "Graphics.h"
#include "Output.h"
#include "Global.h"
#include "Game.h"
#include "Disk.h"
#include "Start.h"
#include "GameScanner.h"
#include "GameMenu.h"
#include "Spielwahl.h"
#include "plattform.h"
#include "anzeige.h"
#include "bildschirm.h"
#include "ton.h"
#ifdef __MINT__
#include "eingabe_atari.h"
#endif
#ifdef __MINT__
#include <mint/osbind.h>
#endif

int __argc; char **__argv;
static GameCatalog *Kat;      /* auf dem Heap und nach dem Laden des Spiels freigegeben: die Engine übernimmt dabei alles, was sie braucht (ActivateGame) */
#define Katalog (*Kat)
static const char *Ausgabe;
#ifdef __MINT__
static long FreiStart;
#endif

#ifdef __MINT__
static long Hz200(void) { return *(volatile long *)0x4baL; }
#endif
/* Mit SICHTZEIT.INF am Ende des Skripts (Aufgabe sicht, 16.12.2026): der Held geht 480 Schritte im Kreis um sein Feld (MakeSichtBereich wie
   bei einem Zug), danach Prüfsumme von Sichtbereich, Bildnummern und Level in SICHTZEIT.TXT; auf dem Atari auch die Zeit je Schritt. */
static void SichtZeit(void)
{
	static const int d[8][2] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 0, 0 } };
	unsigned x0 = Spieler.x, y0 = Spieler.y, i, x, y; unsigned long s = 2166136261UL; FILE *f;
	long t = 0;
	if (!(f = fopen("SICHTZEIT.INF", "r")) || !Level || !SichtBereich) { if (f) fclose(f); return; }
	fclose(f);
#ifdef __MINT__
	t = Supexec(Hz200);
#endif
	for (i = 0; i < 480; i++) {
		int nx = (int)x0 + d[i & 7][0], ny = (int)y0 + d[i & 7][1];
		if (nx >= 0 && nx <= (int)LevelBreite) Spieler.x = (unsigned)nx;
		if (ny >= 0 && ny <= (int)LevelHoehe) Spieler.y = (unsigned)ny;
		MakeSichtBereich(FALSE);
	}
#ifdef __MINT__
	t = Supexec(Hz200) - t;
#endif
	for (x = 0; x <= MaxSichtmal2; x++) for (y = 0; y <= MaxSichtmal2; y++) s = ((((s ^ SichtBereich[x][y].Feld) * 16777619UL ^ SichtBereich[x][y].Spezial) * 16777619UL ^ OldScreen[x][y]) * 16777619UL) & 0xFFFFFFFFUL;
	for (x = 0; x < LevelBreite && x < CapBreite; x++) for (y = 0; y < LevelHoehe && y < CapHoehe; y++) s = ((s ^ Level[x][y].Spezial) * 16777619UL) & 0xFFFFFFFFUL;
	if ((f = fopen("SICHTZEIT.TXT", "w"))) { fprintf(f, "Pruefsumme %08lx\n", s); if (t) fprintf(f, "ZEIT schritt: %ld us\n", t * 5000 / 480); fclose(f); }
}

void ProbeEnde(int ergebnis)
{
	FILE *f;
	if (!ergebnis) SichtZeit();
	ProfilEnde();
#ifdef __MINT__
	AtariEingabeEnde();
#endif
	TonAus();
	if ((f = fopen("SCHIRM.INF", "r"))) {                       /* zum Ansehen: Bild stehen lassen */
		fclose(f);
#ifdef __MINT__
		Cconin();
#endif
	}
	BildschirmAus();
	f = fopen("ENDE.TXT", "w");
	if (f) {
		fprintf(f, "Ergebnis %d\n", ergebnis);
#ifdef __MINT__
		fprintf(f, "frei beim Start %ld, jetzt %ld\n", FreiStart, (long)Malloc(-1L));
#endif
		fclose(f);
	}
	exit(ergebnis);
}

int main(int argc, char **argv)
{
	static char zeile[4][128]; const char *a[4]; int i, spiel, sprache = 0;
	__argc = argc; __argv = argv;
#ifdef __MINT__
	FreiStart = (long)Malloc(-1L);
#endif
	if (argc >= 5) for (i = 0; i < 4; i++) a[i] = argv[i + 1];
	else {
		FILE *f = fopen("PROBE.INF", "r");
		if (!f) { fprintf(stderr, "probe <Spielordner> <Spielname> <Skript> <Ausgabe>\n"); return 2; }
		for (i = 0; i < 4; i++) { if (!fgets(zeile[i], sizeof zeile[i], f)) return 2; zeile[i][strcspn(zeile[i], "\r\n")] = 0; a[i] = zeile[i]; }
		fclose(f);
	}
	Ausgabe = a[3];
	ProfilStart();
	SkriptOeffnen(a[2]);
	ZustandOeffnen(Ausgabe);
	InitWorkstation("HASCS IV");
	if (!(Kat = calloc(1, sizeof *Kat))) { fprintf(stderr, "Kein Speicher fuer den Spielkatalog\n"); return 3; }
	InitOutput(); InitGlobal(); InitGame(); InitDisk();
	NeueGrafik = 0;
	if (ScanGames(&Katalog, a[0]) <= 0) { fprintf(stderr, "keine Spiele in %s\n", a[0]); ProbeEnde(3); }
	/* Ohne games.json ist der Ordnername der Titel; unter TOS liefert die MiNT-Bibliothek ihn klein geschrieben, auf dem PC steht er groß da. */
	for (i = 0; i < Katalog.count; i++) if (!strcasecmp(Katalog.games[i].title, Katalog.games[i].dir_name)) { char *t; for (t = Katalog.games[i].title; *t; t++) if (*t >= 'a' && *t <= 'z') *t -= 32; }
	SchriftBereitstellen(&Katalog);
#ifndef __MINT__
	if (getenv("HASCS_FARBE")) AnzeigePcFarbe(atoi(getenv("HASCS_FARBE")) == 8 ? 8 : 4);
#endif
	{ FILE *f = fopen("SCHIRM.INF", "r"); if (!f) f = fopen("BILD.INF", "r"); if (f) { fclose(f); AnzeigeAufSchirm(); } }      /* BILD.INF: Bild an, ohne am Ende auf eine Taste zu warten (zum Messen) */
	AnzeigeLademeldung("HASCS IV", "Spiele werden gesucht ...");      /* wie hascs4.c, damit die Bilder des Prüfstands dasselbe zeigen */
	if (!strcmp(a[1], "*")) {                                    /* Spielname "*": die Spielauswahl */
		spiel = SpielwahlZeigen(&Katalog, &sprache);
		if (spiel < 0) { ZustandSchreiben("keine Wahl"); ProbeEnde(0); }
	} else spiel = SpielFinden(&Katalog, a[1]);
	if (spiel < 0) { fprintf(stderr, "Spiel %s nicht gefunden\n", a[1]); ProbeEnde(3); }
	if (SpielAktivieren(&Katalog.games[spiel], sprache) == ACTIVATE_FAILED) { fprintf(stderr, "Spiel laedt nicht\n"); ProbeEnde(3); }
	AnzeigeSpielordner(Katalog.games[spiel].dir_path);
	free(Kat); Kat = NULL;      /* 115 KB zurück für das Spiel */
	SetzeZufall(4711);
	ZustandSchreiben("Spiel aktiviert");
#ifndef __MINT__
	{       /* HASCS_BAENKE=<datei>: die vier Bildbänke (Felder, Monster, System, Gegenstände) zu je MaxSprites Bildern, 32 Bytes Big-Endian, für werkzeuge/farbe.py */
		const char *b = getenv("HASCS_BAENKE"); FILE *f;
		if (b && (f = fopen(b, "wb"))) {
			SpriteArrayType *bank[4] = { &FelderSprite, &MonsterSprite, &SystemSprite, &GegenSprite }; int k, n, j;
			for (k = 0; k < 4; k++) for (n = 0; n < MaxSprites; n++) for (j = 0; j < 16; j++) { fputc((*bank[k])[n][j] >> 8, f); fputc((*bank[k])[n][j] & 0xFF, f); }
			fclose(f); ProbeEnde(0);
		}
	}
#endif
	if (ReadConfig()) StartGame();
	else fprintf(stderr, "ReadConfig meldet 0\n");
	ZustandSchreiben("Spiel beendet");
	ProbeEnde(0);
	return 0;
}

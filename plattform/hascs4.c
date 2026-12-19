/* HASCS IV für Atari TT und Falcon: das Programm zum Spielen. Startet mit der Spielauswahl (Ordner SPIELE), spielt von Hand mit Tastatur und Maus, beendet sich
   mit „Ende“ im Titelmenü oder Control-Q. Gleicher Aufbau wie der Prüfstand (probe.c), aber ohne Steuerdateien und Protokolle; eine Datei PROTOKOL.INF neben dem
   Programm schaltet sie für eine Fehlersuche ein (ZUSTAND.TXT, TASTEN.TXT, TAKT.TXT). */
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
#include <mint/basepage.h>
#include "bildschirm.h"
#include "ton.h"
#ifdef __MINT__
#include <mint/osbind.h>
#include "eingabe_atari.h"
static long Takt200(void) { return *(volatile long *)0x4baL; }

/* Jeder Pfad, den die MiNTLib ans GEMDOS gibt (open, stat, opendir ...), geht durch _unx2dos; der Linker leitet ihn
   hierher (--wrap). Die Engine haengt an Verzeichnisse, die schon ein '/' tragen, an vielen Stellen "/%s" an: aus
   SPIELE/grab//deutsch wird SPIELE\grab\\deutsch. Hataris GEMDOS-Laufwerk schluckt das, ein echtes TOS-Dateisystem
   findet nichts (gefunden 2026-12-12 beim Start von Diskette). Doppelte Trenner werden hier zu einem. */
int __real__unx2dos(const char *unx, char *dos, size_t len);
int __wrap__unx2dos(const char *unx, char *dos, size_t len)
{
	int r = __real__unx2dos(unx, dos, len);
	char *l = dos, *s = dos;
	if (r < 0) return r;
	for (; *l; l++) if (!(*l == '\\' && s > dos && s[-1] == '\\')) *s++ = *l;
	*s = '\0';
	return r;
}
#endif

int __argc; char **__argv;
static GameCatalog *Kat;      /* auf dem Heap und nach dem Laden des Spiels freigegeben: die Engine übernimmt dabei alles, was sie braucht (ActivateGame) */
#define Katalog (*Kat)

void ProbeEnde(int ergebnis)      /* so heißt das Ende in der Plattformschicht (ExitWorkstation, Control-Q) */
{
#ifdef __MINT__
	AtariEingabeEnde();
#endif
	TonAus();
	BildschirmAus();
	exit(ergebnis);
}

int main(int argc, char **argv)
{
	int i, spiel, sprache = 0; FILE *f; char t[160];
	__argc = argc; __argv = argv;
	if ((f = fopen("PROTOKOL.INF", "r"))) { fclose(f); ZustandOeffnen("ZUSTAND.TXT"); BildschirmProtokoll = 1; }
	else EingabeProtokoll = 0;
	SkriptOeffnen("-");
	InitWorkstation("HASCS IV");
	if (!(Kat = calloc(1, sizeof *Kat))) { fprintf(stderr, "Kein Speicher fuer den Spielkatalog\n"); return 3; }
	InitOutput(); InitGlobal(); InitGame(); InitDisk();
	NeueGrafik = 0;
	{       /* Farbwahl aus der Kommandozeile (Basepage, unabhängig davon, wie der Aufrufer argv übergibt): 16, 256 oder SW; die Starter geben 16 bzw. 256 */
		char k[8]; unsigned n = (unsigned char)_base->p_cmdlin[0], j, m = 0;
		for (j = 1; j <= n && j < 128 && m < sizeof k - 1; j++) if (_base->p_cmdlin[j] != ' ') k[m++] = _base->p_cmdlin[j];
		k[m] = 0;
		if (!strcmp(k, "16")) BildschirmWahl(16); else if (!strcmp(k, "256")) BildschirmWahl(256); else if (!strcasecmp(k, "SW")) BildschirmWahl(1);
	}
#ifdef __MINT__
	{       /* Beim Start gehaltene Taste: Control 16 Farben, Alternate schwarzweiß. Geht vor Kommandozeile und INF-Dateien. Anders als die Starter ohne Kindprozess,
		   denn mit NVDI bleibt deren Bild am Falcon grau (18.12.2026). Erst hier gelesen, kurz vor dem Umschalten: so bleibt nach dem Doppelklick Zeit zum Drücken. */
		long um = Kbshift(-1);
		if (um & 8) BildschirmWahl(1); else if (um & 4) BildschirmWahl(16);
	}
#endif
	if (!AnzeigeAufSchirm()) { fprintf(stderr, "HASCS IV braucht einen Atari TT oder Falcon\n"); return 1; }
	AnzeigeLademeldung("HASCS IV", "Spiele werden gesucht ...");
	if (ScanGames(&Katalog, "SPIELE") <= 0) { AnzeigeLademeldung("Keine Spiele im Ordner SPIELE gefunden.", "Eine Taste beendet."); Cconin(); ProbeEnde(3); }
	/* Ohne games.json ist der Ordnername der Titel; unter TOS liefert die MiNT-Bibliothek ihn klein geschrieben. */
	for (i = 0; i < Katalog.count; i++) if (!strcasecmp(Katalog.games[i].title, Katalog.games[i].dir_name)) { char *c; for (c = Katalog.games[i].title; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32; }
	SchriftBereitstellen(&Katalog);
	spiel = SpielwahlZeigen(&Katalog, &sprache);
	if (spiel < 0) ProbeEnde(0);
	snprintf(t, sizeof t, "%s wird geladen ...", Katalog.games[spiel].title);
	AnzeigeLademeldung("HASCS IV", t);
	if (SpielAktivieren(&Katalog.games[spiel], sprache) == ACTIVATE_FAILED) { AnzeigeLademeldung("Das Spiel l\xc3\xa4" "dt nicht.", "Eine Taste beendet."); Cconin(); ProbeEnde(3); }
	AnzeigeSpielordner(Katalog.games[spiel].dir_path);
	free(Kat); Kat = NULL;      /* 115 KB zurück für das Spiel */
	SetzeZufall((unsigned long)Supexec(Takt200) | 1);      /* jedes Spiel anders; der Prüfstand nimmt einen festen Wert */
	ZustandSchreiben("Spiel aktiviert");
	if (ReadConfig()) StartGame();
	ProbeEnde(0);
	return 0;
}

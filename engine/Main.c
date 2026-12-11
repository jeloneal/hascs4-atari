/* Main — entry point of the HASCS IV launcher */

/* strcasestr ist eine GNU-Erweiterung: glibc zeigt sie auch so, musl
   (Emscripten, die Web-Fassung) erst damit. */
#define _GNU_SOURCE
#include "compat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "System.h"
#include "Output.h"
#include "Global.h"
#include "Game.h"
#include "Disk.h"
#include "Start.h"
#include "GameScanner.h"
#include "GameMenu.h"
#include "Version.h"
#include "Puppet.h"
#include "Native.h"

int __argc; char **__argv;

static void usage(const char *prog)
{
	printf("Verwendung: %s [OPTIONEN]\n"
	       "\n"
	       "HASCS IV — Hack And Slay Construction Set\n"
	       "\n"
	       "Optionen:\n", prog);
	SpielwahlHilfe();
	printf("  -c, --convert DIR     Spiele ins native Format konvertieren.\n"
	       "                        Mit --game nur eines, sonst alle.\n"
	       "  -h, --help            Diese Hilfe anzeigen\n"
	       "\n"
	       "Ohne --game wird das Spielauswahlmenü angezeigt.\n"
	       "\n"
	       "Beispiele:\n"
	       "  %s --game Grab          Das Grab von Manuleos starten\n"
	       "  %s -g Taschentuch       Das Taschentuch starten\n"
	       "  %s --list               Alle Spiele anzeigen\n"
	       "  %s --convert out        Alle Spiele nach out/ konvertieren\n",
	       prog, prog, prog, prog);
}

int main(int argc, char *argv[])
{
	__argc = argc; __argv = argv;

	SpielwahlOptionen o;
	if (SpielwahlOptionenLesen(argc, argv, &o, SpielwahlKonvert)) {
		usage(argv[0]);
		return 1;
	}
	if (o.hilfe) {
		usage(argv[0]);
		return 0;
	}
	if (o.version) {
		printf("HASCS IV %s\n", HascsVersion());
		return 0;
	}
#ifdef __EMSCRIPTEN__
	/* Im Browser gibt es keine Kommandozeile: die Version steht in der
	   Konsole, damit ein Fehlerbericht sagt, welcher Deploy lief. */
	printf("HASCS IV %s\n", HascsVersion());
#endif
	/* Vor dem Katalog: ActivateGame leitet die Spielstaende um. */
	SpielstaendeHolen();
	WebSchritt("Spielstände geholt");

	/* --list and --help don't need SDL */
	GameCatalog catalog;
	int count = SpieleKatalog(&catalog, o.verzeichnis);
	WebSchritt("Spiele gefunden");

	if (o.liste) {
		if (count == 0) {
			fprintf(stderr, "Keine Spiele in %s/ gefunden.\n", o.verzeichnis);
			return 1;
		}
		SpieleAuflisten(&catalog);
		return 0;
	}

	InitWorkstation(" HASCS IV ");
	/* Ein Spiel will den ganzen Schirm (Lew Palm, 2026-10-26); -f gibt ein
	   Fenster. */
	if (StartImVollbild(o.fenster, o.puppet != NULL, getenv("HASCS_FENSTER")))
		VollbildSchalten(1);
	WebSchritt("Grafik und Ton bereit");
	if (o.puppet)
		PuppetInit(o.puppet);
	InitOutput();
	InitGlobal();
	InitGame();
	InitDisk();

	if (count == 0) {
		fprintf(stderr, "Keine Spiele in %s/ gefunden.\n", o.verzeichnis);
		ExitWorkstation(1);
		return 1;
	}

	if (o.konvert) {
		/* Spiele ins native Format schreiben und beenden.
		   Ein Bauschritt, keine Ersetzung: games/ bleibt, wie es ist. */
		int i, gemacht = 0, fehler = 0;
		for (i = 0; i < catalog.count; i++) {
			GameEntry *g = &catalog.games[i];
			char flach[256], ziel[DateiPfadLaenge];
			size_t k;
			if (o.spiel
			 && !strcasestr(g->title, o.spiel)
			 && !strcasestr(g->dir_name, o.spiel))
				continue;
			/* Ein Verzeichnisname ohne Schraegstrich: Agent des
			   Herzogs bringt zwei Spiele in Unterverzeichnissen. */
			for (k = 0; k + 1 < sizeof flach && g->dir_name[k]; k++)
				flach[k] = (g->dir_name[k] == '/') ? '_' : g->dir_name[k];
			flach[k] = 0;
			if (snprintf(ziel, sizeof ziel, "%s/%s", o.konvert, flach)
			    >= (int)sizeof ziel) {
				fprintf(stderr, "%s: Zielpfad zu lang\n", flach);
				fehler++;
				continue;
			}

			/* Vor jedem Spiel, wie SpielWaehlen es tut: HASCS I
			   und II zeigen die Systembank eines HASCS-III-Spiels,
			   und die native Musterdatei nimmt sie mit. Einmal
			   vorab geholt, truege ein HASCS-I-Spiel die Bank des
			   HASCS-II-Spiels, das vor ihm konvertiert wurde. */
			SchriftBereitstellen(&catalog);
			if (!SpielAktivieren(g, 0)) {
				fprintf(stderr, "%s: laedt nicht\n", flach);
				fehler++;
				continue;
			}
			if (AktivesSpielNativSchreiben(ziel)) {
				printf("%s\n", ziel);
				gemacht++;
			} else {
				fprintf(stderr, "%s: nicht konvertiert\n", flach);
				fehler++;
			}
		}
		fprintf(stderr, "%d konvertiert, %d fehlgeschlagen\n", gemacht, fehler);
		ExitWorkstation(fehler ? 1 : 0);
		return fehler ? 1 : 0;
	}

	/* Wer ein Spiel in seiner Titelmaske beendet, kommt zur Spielwahl
	   zurueck (Lew Palm, 2026-10-12), das Spiel von eben markiert; erst
	   Esc dort beendet HASCS IV. Auch nach einem Start mit --game: die
	   Spielwahl ist der Ort, von dem aus man spielt. */
	for (;;) {
		switch (SpielWaehlen(&catalog, o.spiel, NULL, NULL)) {
		case -1: ExitWorkstation(1); return 1;
		case 0:  ExitWorkstation(0); return 0;
		}
		if (ReadConfig())
			StartGame();
		o.spiel = NULL;
	}
}

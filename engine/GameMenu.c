/* GameMenu module — interactive game selection screen. */

/* strcasestr ist eine GNU-Erweiterung: glibc zeigt sie auch so, musl
   (Emscripten, die Web-Fassung) erst damit. */
#define _GNU_SOURCE
#include "compat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <getopt.h>
#include <sys/stat.h>
#include "GameMenu.h"
#include "Spielwahl.h"
#include "System.h"
#include "Disk.h"
#include "Puppet.h"
#include "Screen.h"
#include "Output.h"
#include "Global.h"
#include "Native.h"
#include "Start.h"   /* TexteBereitstellen */

/* Die Spielwahl ist ein eigener Schirm (Spielwahl.c, PLAN-UI L4). Hier
   stand ein Fenster aus Screen.c mit fuenfzehn Zeilen je Seite, das jeden
   Titel nach 22 Zeichen abschnitt. */
int ShowGameMenu(const GameCatalog *catalog, int *lang_out)
{
	return SpielwahlZeigen(catalog, lang_out);
}


/* ------------------------------------------------------------------ */
/* Spielwahl, gemeinsam fuer hascs4 und hascs4-editor                  */
/* ------------------------------------------------------------------ */

int SpielwahlOptionenLesen(int argc, char *argv[], SpielwahlOptionen *o,
                           int art)
{
	static struct option lang[] = {
		{"game",           required_argument, 0, 'g'},
		{"list",           no_argument,       0, 'l'},
		{"puppet",         required_argument, 0, 'p'},
		{"puppet-timeout", required_argument, 0, 't'},
		{"dir",            required_argument, 0, 'd'},
		{"convert",        required_argument, 0, 'c'},
		{"werkstatt",      required_argument, 0, 'w'},
		{"help",           no_argument,       0, 'h'},
		{"version",        no_argument,       0, 'V'},
		{"fenster",        no_argument,       0, 'f'},
		{0, 0, 0, 0}
	};
	int opt;

	memset(o, 0, sizeof *o);
	o->verzeichnis = "games";
	o->werkstatt = "werkstatt";
	while ((opt = getopt_long(argc, argv, "g:lp:t:d:c:w:hVf",
	                          lang, NULL)) != -1) {
		switch (opt) {
		case 'g': o->spiel = optarg; break;
		case 'l': o->liste = 1; break;
		case 'p': o->puppet = optarg; break;
		case 't': PuppetTimeout = atoi(optarg); break;
		case 'd': o->verzeichnis = optarg; break;
		case 'c':
			/* getopt_long kennt die lange Form auch dort, wo die
			   kurze nicht erlaubt ist. */
			if (!(art & SpielwahlKonvert)) return 1;
			o->konvert = optarg;
			break;
		case 'w':
			if (!(art & SpielwahlWerkstatt)) return 1;
			o->werkstatt = optarg;
			break;
		case 'h': o->hilfe = 1; break;
		case 'V': o->version = 1; break;
		case 'f': o->fenster = 1; break;
		default: return 1;
		}
	}
	return 0;
}

void SpielwahlHilfe(void)
{
	printf("  -g, --game NAME       Spiel direkt wählen (Teilstring des Titels)\n"
	       "  -l, --list            Verfügbare Spiele auflisten\n"
	       "  -d, --dir DIR         Spiele in DIR suchen (Standard: games)\n"
	       "  -p, --puppet DIR      Puppet-Modus: Frames und State in DIR ablegen\n"
	       "  -t, --puppet-timeout S  Timeout in Sekunden (Standard: 30, 0=kein)\n"
	       "  -f, --fenster         Im Fenster starten statt im Vollbild\n"
	       "  -V, --version         Version von HASCS IV ausgeben\n");
}

int SpieleKatalog(GameCatalog *catalog, const char *verzeichnis)
{
	int n = ScanGames(catalog, verzeichnis);
	/* Titel, Autor und Jahr darueberlegen, wenn der Katalog da ist.
	   Fehlt er, laeuft alles wie vorher -- er ist eine Zugabe, keine
	   Voraussetzung. */
	LoadGameCredits(catalog, "games.json");
	return n;
}

/* Create directory and all parent directories (like mkdir -p). */
static void mkdir_p(const char *path)
{
	/* Gekuerzt legte das ein Verzeichnis an, das niemand wollte. */
	char tmp[DateiPfadLaenge];
	if (snprintf(tmp, sizeof tmp, "%s", path) >= (int)sizeof tmp)
		return;

	for (char *p = tmp + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			mkdir(tmp, 0755);
			*p = '/';
		}
	}
	mkdir(tmp, 0755);
}

void SpieleAuflisten(const GameCatalog *catalog)
{
	printf("Verfügbare Spiele (%d):\n\n", catalog->count);
	for (int i = 0; i < catalog->count; i++) {
		const GameEntry *g = &catalog->games[i];
		/* In Zeichen ausrichten, nicht in Bytes: die Titel tragen
		   Umlaute und Halbgeviertstriche, und %-40s zaehlt Bytes. */
		{
			const char *titel = g->title;
			const unsigned char *t = (const unsigned char *)titel;
			int zeichen = 0, n;
			for (n = 0; t[n]; n++)
				if ((t[n] & 0xC0) != 0x80) zeichen++;
			printf("  %s%*s  %-9s", titel,
			       zeichen < 40 ? 40 - zeichen : 0, "",
			       VersionName(g->version));
		}
		if (g->author[0])
			printf("  %s", g->author);
		if (g->year[0])
			printf(", %s", g->year);
		if (g->num_languages > 1) {
			printf("  [");
			for (int l = 0; l < g->num_languages; l++) {
				if (l > 0) printf(", ");
				printf("%s", g->languages[l].display_name);
			}
			printf("]");
		}
		printf("\n");
	}
}


/* Activate a game entry and load its assets. */
int SpielAktivieren(GameEntry *g, int lang)
{
	int mode = ActivateGame(g, lang);

	if (mode == ACTIVATE_LOAD_MANUAL) {
		if (g->spr_file[0]) {
			FileError = FALSE;
			LoadOrSaveSprites(TRUE, g->spr_file);
			FileError = FALSE;
		}
		if (g->dat_file[0]) {
			FileError = FALSE;
			LoadOrSaveDat(TRUE, g->dat_file);
		}
	}

	if (g->languages[lang].cfg_file[0])
		AssignN(Command, CommandSize, g->languages[lang].cfg_file);

	mkdir_p(PlaPath);
	return mode;
}

int SpielWaehlen(GameCatalog *catalog, const char *query,
                 int *gewaehlt, int *sprache)
{
	int idx, lang = 0;

	if (query) {
		idx = SpielFinden(catalog, query);
		if (idx < 0)
			return -1;
		SchriftBereitstellen(catalog);
	} else {
		SchriftBereitstellen(catalog);
		idx = ShowGameMenu(catalog, &lang);
		if (idx < 0)
			return 0;
	}
	/* Ein Spiel, das sich nicht aktivieren laesst, wird nicht trotzdem
	   begonnen: bis zum 2026-10-09 lief es ohne Regeln weiter, ins
	   Titelbild mit leeren Knoepfen, und der Grund stand nur auf stderr.
	   Jetzt sagt ein Fenster, was fehlt und was zu tun ist
	   (ActivateFehler) -- fuer das Spiel wie fuer den Editor. */
	if (SpielAktivieren(&catalog->games[idx], lang) == ACTIVATE_FAILED) {
		if (!PuppetMode)
			MeldungsFenster("HASCS IV", ActivateFehler);
		return -1;
	}
	if (gewaehlt) *gewaehlt = idx;
	if (sprache) *sprache = lang;
	return 1;
}

int AktivesSpielNativSchreiben(const char *ziel)
{
	/* Dieselbe Kette wie StartGame, nicht nur die INI-Datei: die zwoelf
	   HASCS-I-Spiele haben keine, und ihr texts.json war bis zum
	   2026-10-09 leer. TexteBereitstellen meldet, was fehlt; was danach
	   in FileError steht, gehoert zu keiner Datei, die hier geschrieben
	   wird. */
	FileError = FALSE;
	TexteBereitstellen();
	FileError = FALSE;
	return SaveGameNative(ziel);
}

/* Der Verzeichnisname der Kopie: ohne Schraegstrich (Agent des Herzogs
   bringt zwei Spiele in Unterverzeichnissen), und fuer eine zweite Sprache
   mit deren Namen, damit die deutsche und die englische Kopie nicht
   dieselbe sind. Die erste heisst wie bei hascs4 --convert. */
static void KopieName(const GameEntry *g, int lang, char *out, size_t size)
{
	size_t k;
	for (k = 0; k + 1 < size && g->dir_name[k]; k++)
		out[k] = (g->dir_name[k] == '/') ? '_' : g->dir_name[k];
	out[k] = 0;
	if (lang > 0 && lang < g->num_languages && g->languages[lang].lang_code[0])
		snprintf(out + k, size - k, "_%s", g->languages[lang].lang_code);
}

static int KopieFehler(const char *was, const char *ziel)
{
	/* So gross wie ein Pfad und seine Meldung -- ein gekuerzter Pfad
	   nennt ein anderes Verzeichnis. */
	char s[DateiPfadLaenge + 256];
	snprintf(s, sizeof s, "%s: %.255s", ziel, was);
	fprintf(stderr, "%s\n", s);
	if (!PuppetMode)
		MeldungsFenster("HASCS IV", s);
	return 0;
}

int NativeArbeitskopie(GameCatalog *catalog, int gewaehlt, int sprache,
                       const char *werkstatt)
{
	GameEntry *g = &catalog->games[gewaehlt];
	static GameCatalog kopien;
	char name[256], ziel[1024];
	struct stat st;
	int i;

	/* Schon ein natives Spiel: das wird bearbeitet, wo es liegt. */
	if (g->version == HASCS_VERSION_UNKNOWN)
		return 1;

	KopieName(g, sprache, name, sizeof name);
	snprintf(ziel, sizeof ziel, "%s/%s", werkstatt, name);
	if (stat(ziel, &st) == 0) {
		/* Liegt etwas da, ist es die Arbeit von jemandem. Ist es kein
		   lesbares Spiel dieser Fassung, wird es nicht ersetzt. */
		if (!NativeGameInfo(ziel, NULL, 0, NULL, 0, NULL, 0))
			return KopieFehler("liegt schon da, ist aber kein natives "
			                   "Spiel dieser Fassung -- umbenennen oder "
			                   "entfernen, dann wird neu konvertiert",
			                   ziel);
	} else {
		if (!AktivesSpielNativSchreiben(ziel))
			return KopieFehler("das Spiel liess sich nicht ins Format "
			                   "von HASCS IV konvertieren", ziel);
		fprintf(stderr, "%s: ins Format von HASCS IV konvertiert\n", ziel);
	}

	memset(&kopien, 0, sizeof kopien);
	ScanGames(&kopien, werkstatt);
	for (i = 0; i < kopien.count; i++)
		if (strcmp(kopien.games[i].dir_name, name) == 0)
			break;
	if (i == kopien.count)
		return KopieFehler("die Kopie ist nicht zu finden", ziel);
	if (SpielAktivieren(&kopien.games[i], 0) == ACTIVATE_FAILED)
		return KopieFehler(ActivateFehler, ziel);
	return 1;
}

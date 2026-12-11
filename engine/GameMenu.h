#ifndef GAMEMENU_H
#define GAMEMENU_H

#include "GameScanner.h"

/* Show interactive game menu. Returns index of selected game, or -1 on exit.
 * Sets *lang_out to the selected language index (0 if single-language). */
int ShowGameMenu(const GameCatalog *catalog, int *lang_out);

/* Die Spielwahl, die hascs4 und hascs4-editor teilen. Bis 2026-10-10 stand
 * sie nur in Main.c, und der Editor rief ReadConfig(), ohne dass je ein
 * Spiel aktiviert worden waere: jeder Start endete mit "Level Lesefehler:
 * MAP.001". Ein Programm, das ein Spiel oeffnet, geht diesen Weg. */

typedef struct {
	const char *spiel;        /* -g: Teilstring von Titel oder Verzeichnis */
	const char *puppet;       /* -p: Puppet-Verzeichnis */
	const char *verzeichnis;  /* -d: wo die Spiele liegen (Vorgabe games) */
	const char *konvert;      /* -c: nur hascs4 */
	const char *werkstatt;    /* -w: nur der Editor (Vorgabe werkstatt) */
	int liste;                /* -l */
	int hilfe;                /* -h */
	int version;              /* -V, --version */
	int fenster;              /* -f, --fenster: nicht im Vollbild */
} SpielwahlOptionen;

/* Die Befehlszeile lesen. art sagt, welche Optionen nur ein Programm
 * kennt: SpielwahlKonvert (-c, hascs4) und SpielwahlWerkstatt (-w, der
 * Editor). -t setzt PuppetTimeout gleich. Liefert 0, oder 1 bei einer
 * unbekannten Option. */
#define SpielwahlKonvert   1
#define SpielwahlWerkstatt 2
int SpielwahlOptionenLesen(int argc, char *argv[], SpielwahlOptionen *o,
                           int art);

/* Die Zeilen der Hilfe, die beide Programme gemeinsam haben. */
void SpielwahlHilfe(void);

/* Spiele in verzeichnis suchen und die Angaben aus games.json
 * darueberlegen. Liefert die Zahl der Spiele. */
int SpieleKatalog(GameCatalog *catalog, const char *verzeichnis);

/* Der Katalog fuer --list. */
void SpieleAuflisten(const GameCatalog *catalog);


/* Ein Spiel aktivieren (ActivateGame), Sprites und DAT laden, wenn das
 * Spiel es nicht selbst tut, und das Spielstandverzeichnis anlegen. */
int SpielAktivieren(GameEntry *g, int lang);

/* Alles zusammen: query gesetzt -> dieses Spiel, sonst das Auswahlmenue;
 * dann Schrift und Aktivierung. 1, wenn ein Spiel aktiv ist, 0 wenn der
 * Spieler das Menue verlassen hat, -1 wenn query nichts eindeutig trifft
 * oder sich das Spiel nicht aktivieren laesst (dann mit Meldungsfenster).
 * gewaehlt und sprache bekommen, welches Spiel in welcher Sprache es ist
 * (beide duerfen NULL sein). */
int SpielWaehlen(GameCatalog *catalog, const char *query,
                 int *gewaehlt, int *sprache);

/* Das aktive Spiel ins native Format schreiben, mit den Texten, mit denen
 * es beginnt (TexteBereitstellen). Liefert 1 bei Erfolg. hascs4 --convert
 * und der Editor gehen beide diesen Weg. */
int AktivesSpielNativSchreiben(const char *ziel);

/* Der Editor arbeitet nur im Format von HASCS IV (Lew Palm, 2026-10-10).
 * Ein natives Spiel bearbeitet er, wo es liegt; ein altes oeffnet er als
 * native Kopie in werkstatt/<Verzeichnis> -- beim ersten Mal wird sie
 * geschrieben, danach ist sie die Arbeit des Autors und wird nie
 * ueberschrieben, auch nicht von einer neueren Fassung des Konverters.
 * Aktiviert die Kopie und liefert 1, oder 0 mit einer Meldung. */
int NativeArbeitskopie(GameCatalog *catalog, int gewaehlt, int sprache,
                       const char *werkstatt);

#endif /* GAMEMENU_H */

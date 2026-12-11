/* Exportieren und Importieren auf dem Atari: statt eine Datei anzubieten (dafür gibt es hier keinen Dialog) erklärt ein Fenster, wie man Spielstände von Hand
   zwischen Atari und PC kopiert. Geprüft (09.12.2026): ein auf dem PC gespeicherter Held lädt auf dem Atari zum selben Zustand und umgekehrt. patches/13 leitet hierher um. */
#include "compat.h"
#include "Global.h"
#include "Screen.h"
#include "Output.h"

static const char *const De[] = {
	"Ein Spielstand besteht aus Dateien im Ordner des Spiels:",
	"NAME.SAV und je besuchtem Level NAME.001, NAME.002 ...",
	"",
	"Atari zum PC: alle Dateien des Helden in den Ordner des",
	"Spiels bei HASCS IV kopieren. Unter Linux die Endung",
	"klein schreiben: NAME.sav (die Levelnummern bleiben).",
	"",
	"PC zum Atari: dieselben Dateien aus dem Spielordner",
	"hierher kopieren. Aus der Fassung im Browser: dort",
	"exportieren; die .hascs4save-Datei ist ein ZIP-Archiv,",
	"entpackt liegen die Dateien darin.",
	"",
	"TOS kennt nur Namen mit 8 Zeichen: einen l\xc3\xa4ngeren Helden",
	"vorher auf dem PC umbenennen, alle seine Dateien gleich.",
	NULL
};
static const char *const En[] = {
	"A saved game is a set of files in the folder of the game:",
	"NAME.SAV and one per level visited, NAME.001, NAME.002 ...",
	"",
	"Atari to PC: copy all files of the hero into the folder",
	"of the game in HASCS IV. On Linux write the extension in",
	"lower case: NAME.sav (the level numbers stay).",
	"",
	"PC to Atari: copy the same files from the game folder",
	"to this one. From the browser version: export there; the",
	".hascs4save file is a ZIP archive with these files.",
	"",
	"TOS only knows names of 8 characters: rename a longer",
	"hero on the PC first, all of his files alike.",
	NULL
};

void AustauschHinweis(void)
{
	const char *const *t = TexteEnglisch ? En : De;
	unsigned i;
	NewScreen(4, 2, 32, 21, TexteEnglisch ? " Moving saved games " : " Spielst\xc3\xa4nde tauschen ");
	for (i = 0; t[i]; i++) AddObject(1, 2 + i, 30, 1, (char *)t[i], 0);
	ScreenZurueck(AddObject(11, 18, 10, 1, "    OK", BigText|Outlined|Exit));
	DrawScreen();
	(void)HandleScreen();
}

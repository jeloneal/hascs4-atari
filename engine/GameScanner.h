#ifndef GAMESCANNER_H
#define GAMESCANNER_H

#include "compat.h"   /* PfadLaenge */

#define MAX_GAMES 50
#define MAX_LANGUAGES 4

typedef enum {
    HASCS_VERSION_UNKNOWN = 0,
    HASCS_VERSION_I,
    HASCS_VERSION_II,
    HASCS_VERSION_III
} HASCSVersion;

typedef struct {
    char lang_code[32];    /* "deutsch", "english", "" (flat/default) */
    char cfg_file[PfadLaenge]; /* Relative path to CFG file, or "" */
    char display_name[32]; /* "Deutsch", "English" */
} GameLanguage;

typedef struct {
    char dir_path[PfadLaenge]; /* e.g. "games/HASCS_III_Das_Grab_von_Manuleos/" */
    char dir_name[128];    /* e.g. "HASCS_III_Das_Grab_von_Manuleos" */
    char title[80];        /* UTF-8, aus games.json oder dem Verzeichnisnamen */
    HASCSVersion version;
    int num_languages;
    GameLanguage languages[MAX_LANGUAGES];
    char spr_file[64];     /* SPR filename (base name only) */
    char dat_file[64];     /* DAT filename (base name only) */
    char map_path[PfadLaenge];  /* Path to MAP directory (with trailing /) */
    char dia_path[PfadLaenge];  /* Path to DIA/dialog directory (with trailing /) */
    char prg_path[PfadLaenge];  /* Path to dir containing SPR/DAT (with trailing /) */
    char author[96];       /* Aus games.json, leer wenn unbekannt */
    char year[32];         /* Aus games.json, als Text: "1991/92", "um 1990" */
    /* Fuer die Spielauswahl (games.json, Lew Palm 2026-10-20): in welcher
       Gruppe ein Spiel steht und an welcher Stelle, ob es der Einstieg
       ist, Etiketten, ein Kurztext, Starthilfe und Tipps. Ein Spiel mit
       `unter` ist keine eigene Zeile, sondern ein Unterpunkt dieses
       anderen (das KREH-Orakel unter Agent des Herzogs). */
    char kuerzel[32];      /* <HASCS-IV-Seite>/KUERZEL und --game KUERZEL */
    /* Eigene Namen fuer die Klassen und ihre Startausruestung, mit den
       Werten des Originals (games.json "klassen"); leer: die des Spiels. */
    char klasse[5][96];
    char klasseAus[5][4][20 * 3 + 1];   /* so lang wie String20Typ */
    /* Berichtigte Texte (games.json "texte": Nummer -> Text), fuer ein
       Spiel in einer Sprache. */
    struct { unsigned nr; char text[60 * 3 + 1]; } texte[8];
    int texteZahl;
    int gruppe;            /* SpielGruppe..., 0 = nicht eingeteilt */
    int rang;              /* Reihenfolge in der Gruppe, kleiner zuerst */
    int einstieg;          /* 1: "Hier anfangen" */
    char etiketten[128];   /* "Fantasy · Intrige · lang" */
    char kurztext[640];
    char hinweise[1536];
    char tipps[1536];
    char notiz[128];
    char unter[128];       /* dir_name des Spiels, unter dem es steht */
    char unter_text[256];
} GameEntry;

/* Die Gruppen der Spielauswahl, in ihrer Reihenfolge. */
#define SpielGruppeGross   1   /* "Die großen Abenteuer" */
#define SpielGruppeWeitere 2   /* "Weitere Abenteuer" */
#define SpielGruppeFund    3   /* "Fundstücke" */

typedef struct {
    GameEntry games[MAX_GAMES];
    int count;
} GameCatalog;

/* Ein Spiel per Kuerzel (games.json) oder Teilstring (ohne Gross-/
 * Kleinschreibung) in Titel oder Verzeichnisname; Kuerzel zuerst, dann ein
 * genau gleicher Titel. -1, wenn keines oder
 * mehrere passen (auf stderr). */
int SpielFinden(const GameCatalog *catalog, const char *query);

/* Scan games_dir for available adventures. Returns number found. */
int ScanGames(GameCatalog *catalog, const char *games_dir);

/* Kirchners Schrift und Fensterbilder (die Systembank eines HASCS-III-
   Spiels) laden, die HASCS I und II sich leihen. 1, wenn sie da ist.
   Hat der Katalog ein HASCS-I/II-Spiel und kein HASCS-III-Spiel, das sie
   liefert, sagt es das (Error, Mode 1). Native Spiele bringen ihre
   Baenke selbst mit und brauchen keins. */
int SchriftBereitstellen(GameCatalog *catalog);

/* Case-insensitive file/directory lookup.
 * Searches dir for an entry matching name (case-insensitive).
 * Writes the actual on-disk name into result (must be >= 256 bytes).
 * Returns 1 if found, 0 if not. */
int FindFileCI(const char *dir, const char *name, char *result);

/* Derive a human-readable title from a game directory name.
 * Strips HASCS_/HASCS_II_/HASCS_III_ prefix and replaces _ with spaces. */
void TitleFromDirName(const char *dir_name, char *title, int title_size);

/* Return version name string for display. */
const char *VersionName(HASCSVersion v);

/* Activation mode returned by ActivateGame. */
#define ACTIVATE_FAILED      0
#define ACTIVATE_LOAD_LEVEL  1  /* Paths set, call LoadLevel(1) directly */
#define ACTIVATE_LOAD_MANUAL 2  /* Paths set, load SPR/DAT first, then LoadLevel(1) */

/* Active game version — set by ActivateGame(), used by Start.c for
 * version-dependent behavior (starting position, dialog prefix). */
extern HASCSVersion ActiveGameVersion;

/* Fill the Rules record for a generation. Called by ActivateGame; a test that
   wants "behave like HASCS II" calls this rather than setting the version. */
void RulesInit(HASCSVersion v);

/* Dialog filename prefix — auto-detected by ActivateGame().
 * Usually "DIALOG" but some games use "T_DIA", "tkom", etc. */
extern char DialogPrefix[20];
/* Welches Praefix die Dialogdateien in dia_path tragen (DIALOG, TKOM,
   T_DIA ...), nach DialogPrefix. Exportiert fuer seinen Test. */
void detect_dialog_prefix(const char *dia_path, HASCSVersion version);

/* Active game title — set by ActivateGame() from GameEntry.title. */
extern char ActiveGameTitle[80];

/* Ob das Spiel in seiner englischen Fassung laeuft -- fuer die wenigen
   Woerter, die HASCS IV selbst in die Texttabelle eines Spiels setzt
   (UnbekannteNamenSetzen). Nur Das Grab von Manuleos hat eine. */
extern int ActiveGameEnglisch;

/* Das Verzeichnis des aktiven Spiels: GameEntry.dir_name bis zum ersten
 * Schraegstrich. Es benennt die Ebene sprites/spiele/<dir>/ mit den
 * Ersatzbildern, die nur dieses Spiel zeigt. Zwei Instanzen eines
 * Verzeichnisses (AGENT, KREH) teilen sie. */
extern char ActiveGameDir[128];
/* Und das ganze GameEntry.dir_name ("…/AGENT"): woran ein exportierter
   Spielstand sein Spiel erkennt (Austausch.c). */
extern char ActiveGameVerzeichnis[128];

/* Prepare engine globals for a specific game and language.
 * Sets DiaPath, MapPath, PlaPath, PrgPath, SoundPath, IniFile,
 * ActiveGameVersion, DialogPrefix.
 * Returns activation mode (see above). */
int ActivateGame(const GameEntry *entry, int lang_idx);

/* Warum das letzte ActivateGame ACTIVATE_FAILED geliefert hat, in Worten
   fuer einen Spieler -- der Starter zeigt es, statt das Spiel trotzdem zu
   beginnen. Leer, wenn es gelang. */
extern char ActivateFehler[512];

/* Extract title from INI file's #100# token.
 * Updates entry->title if found. Returns 1 on success. */
int ExtractTitle(GameEntry *entry, int lang_idx);

/* Titel, Autor und Jahr aus einer Katalogdatei ueber den Katalog legen.
   Beruehrt keine Spieldatei. Gibt zurueck, wie viele Eintraege gepasst
   haben, oder -1, wenn die Datei fehlt oder nicht lesbar ist. */
int LoadGameCredits(GameCatalog *catalog, const char *path);

/* Wie viele Eintraege der zuletzt geladenen Katalogdatei auf kein
   Verzeichnis gepasst haben -- ein Eintrag ohne Spiel ist eine Leiche. */
int GameCreditsUnmatched(void);

#endif /* GAMESCANNER_H */

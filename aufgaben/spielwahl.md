## Task: the list of games before the start

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). Before a game starts, the player chooses it from a list. The PC version draws that list with SDL; on the Atari
you build it from the window routines of the engine, as the menus of the game do (Spieler.c, Screen.c). The display (`plattform/fenster.c`) brings the window to the screen; you do not draw points yourself.
File: `plattform/spielwahl.c`. At the moment the function there returns game 0 without asking.

```c
/* Spielwahl.h: der Index des gewaehlten Spiels oder -1, und bei einem Spiel in mehreren Sprachen in *lang_out die gewaehlte. */
int SpielwahlZeigen(const GameCatalog *catalog, int *lang_out);
```
From GameScanner.h (you only read the catalog; you need `title`, `gruppe`, `rang`, `einstieg`, `unter`, `num_languages` and `languages[i].display_name`):
```c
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
```

### The engine routines you need (all exist, look into engine/ for details)
- `void ReserveScreen(unsigned x1, unsigned y1, unsigned x2, unsigned y2)` (Global.h): opens a window with a frame, in **tiles** of 16x16 points (screen: 40x25 tiles), corners inclusive; the inside is empty. Calling it again replaces the window and clears it.
- `void PrintAt(unsigned x, unsigned y, char *s)` (Output.h): writes UTF-8 text at **text cell** x, y (8x16 points, 80x25 cells; tile tx covers cells 2*tx and 2*tx+1). It does not wrap. Do not put `#` into texts: `#123#` is replaced by text number 123.
- `void FensterMarkieren(unsigned x1, unsigned y, unsigned x2)` (Graphics.h): shows tiles x1 to x2 of tile row y inverted, the marked row. A new call moves the mark; the content of the window stays. `FensterMarkeWeg()` takes it away.
- `const LeinwandTyp *FensterLeinwand(void)` (Graphics.h): not NULL while a window is open.
- `void WaitInput(unsigned *x, unsigned *y, BITSET *b, char *ch, int w)` (System.h): with w = -1 it waits for the next key; the key is in `*ch` (13 Return, 27 Esc). Ignore x, y and b (mouse, later).
- `void ClearScreenNoGame(void)` (Global.h): closes the window. Call it before you return.
- `size_t Utf8Length(const char *s)` and `unsigned Utf8Codepoint(const char *s, size_t *len)` (Charset.h): titles are UTF-8, count characters, not bytes.

### What the list contains, in this order
Three groups, in this order: 1 "Die großen Abenteuer", 2 "Weitere Abenteuer", 3 "Fundstücke" (UTF-8: `"Die gro\xc3\x9f" "en Abenteuer"`, `"Fundst\xc3\xbc" "cke"`).
- A game with `unter[0] != 0` is not in the list at all. A game whose `gruppe` is not 1, 2 or 3 belongs to group 2.
- A group without games is left out completely. A group with games is one heading row with its name, then its games.
- Within a group: smaller `rang` first, where `rang` 0 or less counts as 65535 (after all others); same rang: `strcmp` of the titles, smaller first.
- If no game is in the list: return -1 at once, without waiting, `*lang_out` = 0.

### What the player sees and does
One window, in which every row of the list (headings and games) is one text row; each game row shows the beginning of its title, at least its first 40 characters (all of it if shorter). The marked game is shown with `FensterMarkieren` on its row,
and the mark must lie on the row of the game's text (the test reads the text under the mark). Headings are never marked.
If the list is longer than the window, it scrolls: the marked game must always be visible, and when it is the first game of its group, its heading must be visible in the row directly above it. Titles that do not fit are cut.

At the start the first game with `einstieg != 0` is marked, if there is none the first game of the list. Then for each key (count the games 0 to n-1 in list order, without headings; m is the marked one):
- '2': m + 1. '8': m - 1. '3': m + 10. '9': m - 10. '1': the last game. '7': the first game. Always clamped to 0 .. n-1 (no wrap).
- A letter a-z or A-Z: the next game after m whose title starts with this letter (first byte, upper or lower case the same), searching m+1, m+2, ... and wrapping around, m itself last. None: nothing happens.
- 13 (Return) or '5': if the game has `num_languages` 0 or 1: return its index in the catalog, `*lang_out` = 0. Otherwise the player chooses the language (below).
- 27 (Esc): return -1.
- Every other key: nothing happens.

Choosing the language: the window shows the languages of this game (`languages[i].display_name`), one per row, the marked one with `FensterMarkieren`, at the start language 0. '2' and '8' move the mark (clamped, no wrap);
Return or '5' returns the game index with `*lang_out` = the marked language; Esc goes back to the list of games, with the same game marked. Every other key: nothing happens.

Before you return: `ClearScreenNoGame()`, no window may be open.

### Speed on the TT (measured in the emulator, 12 games)
- until the first wait (list built, window drawn): at most 250 ms.
- a key '2' or '8' that only moves the mark: at most 20 ms. `ReserveScreen` and printing all rows costs about 150 ms; when the rows on the window stay the same, only call `FensterMarkieren` again.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer. `MAX_GAMES` is 12 on the Atari and 50 on the PC: size your arrays with it.
The engine already has global names such as `Text`, `Print`, `Fenster`, `Zeile` and `Spiele`; make your own helpers and variables `static` and give them other names.

### What the check does (`make pruefe A=spielwahl`, about 30 seconds)
20000 random catalogs and key sequences on the PC. The test brings its own WaitInput: each time you wait, it reads the text in the window and the marked row and compares with what must be marked;
on a mistake it prints the keys so far, the catalog in list order and the text of the whole window. Then the speed test in the emulator.

Start now: write a simple complete version, run `make pruefe A=spielwahl`, then fix what it shows.

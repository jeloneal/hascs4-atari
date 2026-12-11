#ifndef HASCS4_DISK_H
#define HASCS4_DISK_H

/*
   Version 22.7.92
           22.5.93
*/

#include "Global.h"        /* GegenstandTyp below; do not rely on the includer */
#include "GameScanner.h"   /* HASCSVersion for FmtInit() */

extern unsigned VersionsNummer,
	BenutzerNummer;
    
extern int NewSprites;
    
extern char DiaPath[PfadLaenge], MapPath[PfadLaenge], PlaPath[PfadLaenge],
	PrgPath[PfadLaenge], TextEditor[PfadLaenge], IniFile[PfadLaenge],
	InsPath[PfadLaenge];

/*
 * How a game's FILES are shaped.
 *
 * This is the third kind of fact the old ActiveGameVersion carried, next to
 * provenance (which the catalogue keeps) and rules (which Rules keeps). It is
 * loader-private on purpose: nothing the running game does may consult it.
 * Filled by FmtInit() when a game is activated, read only while loading or
 * saving. A loader that still asks which generation it is serving has a
 * conversion it has not made.
 */
typedef struct {
	/* --- sprite file --- */
	unsigned SpriteBankSize;    /* sprites per bank in the file: 80 or 160 */
	unsigned SpriteBankCount;   /* banks to read: 2 (HASCS I) or 4 */
	/* Eine Bank, die nicht ganz gelesen wird, aus der aber Bilder
	   gebraucht werden: HASCS I liest seine Systembank nicht (die
	   Oberflaeche ist die von HASCS III), traegt dort aber seine Helden,
	   SystemSprite[10+Typ] (HASCS_I.2_0/HASCS.MOD:144). 0 heisst keine. */
	unsigned HeldenBank;        /* Nummer der Bank in der Datei, ab 0 */
	unsigned HeldenVon, HeldenBis; /* diese Bilder daraus nach SystemSprite */

	/* --- the 42-byte item record --- */
	int ItemFlagsAsBooleans;    /* four BOOLEANs at 25..28, not two words */
	/* HASCS II legt drei Arten anders ab als HASCS III und HASCS IV:
	   `Zauberstab, ZStabAbw, ZStabWirkung`, `Phiole, PhioleAnwendungen,
	   PhioleWirkung`, `LichtWeite, LichtDauer` (HASCS_II.204/
	   HASCSGLO.DEF:219-242; HASCSIII/250295/HASCSGLO.D:194,210). Bis
	   2026-10-17 kopierte der Lader roh, und jede Fackel reichte so weit
	   wie ihre Brenndauer. */
	int ItemWorteHascsII;
	/* HASCS I draws an item from the terrain bank by kind; the later
	   generations draw from the system bank by sprite number. The record
	   itself says nothing about it, so the loader has to, and it has to
	   say it on the save path as well -- a level that had been saved once
	   came back with every ground item drawn from the wrong bank. */
	int ItemsUseTerrainBank;

	/* HASCS I and II share one catalogue of what an item does -- seven
	   named rings, seven potions, twelve scrolls, five wands -- and
	   HASCS III renumbered all of them. The loader translates the older
	   catalogue into HASCS IV's, which is HASCS III's, so nothing at
	   runtime asks which it was. See GegenstandAufloesen(). */
	int OldItemCatalogue;

	/* HASCS I's magic key and lock name no field: the scroll simply turns
	   18 into 15 and back (HASCS_I.2_0/HASCSSPI.MOD:501-529), where
	   HASCS II carries the field number in the scroll's own word. The
	   loader supplies the two constants so the effect reads the same. */
	int ScrollDoorFieldsFixed;

	/* HASCS II numbers the player's status bits its own way
	   (HASCSGLO.DEF:68-77) and HASCS III renumbered every one of them
	   (HASCSGLO.D:71-83). A dialog's action 24 carries a bit *number*,
	   so the loader translates it -- see V2StatusBit(). */
	int StatusBitsV2;

	/* --- the 18-byte parameter record --- */
	/* An FMonsterStatus parameter is what steers a walking monster round
	   a corner, and the two generations wrote it differently:

	     HASCS_II.204/HASCSGLO.DEF:273    alterStatus, neuerStatus
	     HASCSIII/1_130_TDI/HASCSGLO.DUP:242
	                                      alterTyp, alterStatus, neuerStatus

	   Reading the later form from an earlier file takes every word one
	   place too early, so the port compared a monster's Typ against what
	   was really the old status and set it to whatever word came next.
	   242 such parameters ship in eight HASCS II games; not one of them
	   worked.

	   The match wildcard differs with it -- HASCS II asks "or
	   alterStatus = 1000" (HASCSMON.MOD:108), HASCS III "or
	   alterStatus = 0" (HASCSMON.MOD:95) -- so the loader translates
	   that too, and the running game only ever sees the later form. */
	int MonsterStatusHasTyp;

	/* --- the level header --- */
	int      SpezialV3Layout;   /* HASCS III's header, from version 10 on */
	unsigned AutoDialogSlot;    /* LevelSpezial index of the per-move dialog */

	/* --- dialog files --- */
	int TokenizedDialogs;       /* HASCS III bytecode, not line records */
	int V1PlaintextFieldOrder;  /* [Aktion][X][Y][Nr][next], not [next][...] */

	/* --- ein natives Spiel --- */
	/* Die Dateien des Spiels sind HASCS IVs eigene: Text in UTF-8,
	   Dialoge als Zeilen in HASCS IVs Feldfolge, Bild-, Daten- und
	   Leveldateien im nativen Format (Native.h). Nur ActivateGame setzt
	   es, fuer ein Spiel, das ein game.json traegt -- und nur dann
	   schreiben Editor und Musterwerkzeug native Dateien. */
	int Nativ;
	/* HASCS I zaehlt die Anwendungen einer Rolle und einer Phiole in P4,
	   und 0 oder 1 heisst: einmal, dann weg (HASCS_I.2_0/HASCSSPI.MOD:
	   617-628). HASCS II und III zaehlen im dritten Wort, und dort heisst
	   0 unbegrenzt. Der Lader traegt P4 ein, mindestens 1. */
	int ZaehlerInP4;
} FmtTyp;

extern FmtTyp Fmt;

/* Fill Fmt for a generation. Called by RulesInit(), so a test that says
   "behave like HASCS II" needs only the one call. Every field is set on
   every path. */
void FmtInit(HASCSVersion v);

void LoadOrSaveDat(int Load, char *FileName);

/* The 42-byte item record, written and read. Exported for testing -- the
   two are each other's inverse and the shape they use differs by format. */
/* What an item does, in HASCS IV's terms. Called by every loader right
   after an item record is read, for every kind. Reads Fmt, writes only the
   resolved fields, and never touches the record's own words, so the
   editor's write path stays byte for byte what the game shipped. */
void GegenstandAufloesen(GegenstandTyp *g);
void AlteGegenstaendeAbgleichen(GegenstandTyp *g);
void AbleitungDreiHeilen(GegenstandTyp *g);
/* Was P3 einer Waffe oder Ruestung von HASCS I meint (DiskV1.c): kein
   Zaehler, sondern 1 magisch, 2 verflucht. */
void V1MagieAufloesen(GegenstandTyp *g, unsigned p3);

void MakeGegen(GegenstandTyp *g, char *Buffer);
void AuswertGegen(GegenstandTyp *g, char *Buffer);

void LoadOrSaveSprites(int Load, char *FileName);

/* The 18-byte parameter record, read and written. Exported for the same
   reason MakeGegen/AuswertGegen are: the two are each other's inverse and
   the shape they use differs by format. */
void MakeParameter(ParameterTyp *p, char *Buffer);
void AuswertParameter(ParameterTyp *p, char *Buffer);

/* Level 1 bis 999 gibt es, mehr nicht: CardSet = SET OF CARDINAL[1..999]
   (HASCS_II.204/HASCSGLO.DEF:208), und Spieler.OldLevels ist diese Menge.
   Fragt, ob n eine solche Nummer ist; wenn nicht, meldet es das (Mode 1,
   das Spiel geht weiter) unter `wer`. Jeder, der eine Levelnummer
   annimmt -- ein Teleport, ein Spielstand, Puppet --, fragt hier, bevor er
   irgendetwas aendert. */
#define MaxLevelNummer 999
int LevelNummerGueltig(unsigned n, const char *wer);
/* Dasselbe fuer eine Stelle: liegt (x,y) im *geladenen* Level? Wenn nicht,
   meldet es das (Mode 1) unter `wer`. Auch in einem zyklischen Level --
   ein Ziel ist eine Stelle, kein Schritt, und das Original rechnet es so
   wenig um, wie es prueft (Lew Palm, 2026-10-09). */
int LevelPositionGueltig(unsigned x, unsigned y, const char *wer);
/* Der Spieler nach (x,y) in Level l, wie ein Teleport es tut: das alte
   Level sichern, den Spieler schreiben, das neue laden. Liegt das Ziel
   nicht im Ziellevel -- und das weiss erst, wer es geladen hat --, geht
   alles zurueck: das alte Level wird aus der eben gesicherten Kopie
   wieder geladen und der Spieler steht, wo er stand. Liefert 0, wenn er
   nicht versetzt wurde. Level 0 ("geloest") ist Sache des Aufrufers. */
int SpielerVersetzen(unsigned l, unsigned x, unsigned y, const char *wer);
/* Nach dem Laden eines Spielstands und seines Levels: liegt die
   gespeicherte Stelle nicht im Level, kommt der Spieler auf seinen
   Startpunkt (StartX/StartY), liegt der nicht darin, auf den des Levels
   (LevelSpezial[0/1], wie PlayTheGame ihn nimmt), sonst in die Mitte --
   gemeldet auf stderr und im Textfenster (Lew Palm, 2026-10-09). Liefert
   0, wenn er versetzt werden musste. */
int GespeichertePositionPruefen(void);
void LoadLevel(unsigned n);

void SaveLevel(unsigned n);

void LoadOrSavePlayer(int Load);

void LoadOldPlayer();

void DeleteLevels();

void WriteLevel(char *FileName);

void ReadLevel(char *FileName);

void LoadIniTexts(void);

void LoadDefaultTexts(void);

/* Inscription system (HASCS I: HASCS.INS/ directory) */
#define MaxInschrift 100
/* The lines LoadInschrift last read, 1-based. Declared here rather than
   re-declared extern in each test that wants them. */
extern char Inschrift[MaxInschrift + 2][60 * Utf8ProZeichen + 1];
extern unsigned InschriftZeilenZahl;
unsigned LoadInschrift(unsigned n);
void DoInschrift(void);

/* The old binary level reader and writer. Exported so a test can write a
   level the way the engine used to and check that the new reader still
   takes it -- which is what a player mid-format-change needs. */
void LoadOrSaveLevel(int Load, String60Typ Name);

/* Bloecke mit Monstern, Gegenstaenden oder Parametern, deren Pruefsumme
   nicht stimmte und die LoadOrSaveLevel trotzdem uebernahm -- gemeldet und
   gezaehlt, wie LevelTileFixups. Jenseits des Flusses Level 4 liefert
   einen solchen aus (pitfall 27). */
extern unsigned long LevelPruefsummenFehler;

/* Where SaveLevel puts a player's copy of level n. */
void PlayerLevelPath(unsigned n, char *out, size_t size);

void InitDisk(void);

/* Compute boolean level flags from the raw LevelFlags words, whose meaning
 * Fmt.SpezialV3Layout decides. Must be called after every LoadLevel().
 * Sets LvlCyclic, LvlCanSave, etc. */
void ComputeLevelFlags(void);

/* V1 DAT format flag — set by LoadOrSaveDat, used by LoadLevel */
extern int V1DatLoaded;

/* Der Mustersatz, den LoadOrSaveSprites zuletzt las -- LoadLevelSprites
   laedt nicht neu, was schon da ist. Wer die Baenke von Hand
   zuruecksetzt, setzt auch ihn zurueck (SaveGameNative). */
extern String60Typ LastSprites;
/* Die Datentabelle, die zuletzt geladen wurde. Ein Satz ist ein Paar,
   X.SPR und X.DAT; LoadLevelSprites laesst ihn nur liegen, wenn beide
   geladen sind. */
extern String60Typ LastDat;

/* Traegt das aktuelle Level HASCS IIs zehn Woerter (1) oder HASCS IIIs
   vier hintereinander (0)? Eine Aussage ueber den Kopf *dieses* Levels:
   Das Grab von Manuleos liefert Koepfe der Version 9 in HASCS IIs Form.
   Jeder Leser setzt es, auch der native (Native.h), denn ComputeLevelFlags
   fragt es noch, wenn ein Dialog einen Kopfwert aendert. */
extern int LevelKopfAlt;

/* Die Vorgaben der Monster- und Gegenstandsklassen, aus denen der Editor
   setzt, wenn eine DAT keine traegt: Typ bzw. Sprite = Index, sonst 0. */
void KlassenVorgabe(void);

/* Die Vorlagen, aus denen der Editor ein neues Monster oder einen neuen
   Gegenstand setzt, aus dem ganzen Spiel: fuer jedes Muster das erste
   Monster bzw. den ersten Gegenstand dieses Musters, den irgendein Level
   traegt. Was keines traegt, bekommt Werte, mit denen es im Spiel da ist
   -- einen Status ueber 0 und Trefferpunkte, die haeufigsten bzw. das
   Mittel dessen, was das Spiel setzt --, statt der Nullen, die es zu
   einem unsichtbaren Monster ohne Leben machten (Editor-Befund 3,
   2026-10-10). Ein Gegenstand ohne Vorbild bleibt ohne Typ; den muss der
   Autor nennen, und der Editor fragt danach.
   Laedt dafuer jedes Level; das aktuelle muss der Aufrufer danach selbst
   wieder laden. Liefert, wie viele Vorlagen aus Leveln kamen. */
unsigned KlassenAusLeveln(void);

/* V1 weapon/armor type arrays — parsed from 9400-byte DAT file.
 * V1 items reference these by index (P1 field). 100 entries each. */
/* Wie breit ein Name im Datensatz einer Atari-Datei steht. Das ist eine
   Aussage ueber die Datei und nicht ueber den Puffer im Speicher: der
   traegt denselben Namen als UTF-8 und braucht dafuer mehr Platz. Wer
   hier sizeof(...->Name) schreibt, koppelt beides wieder aneinander. */
#define AtariNameBytes 21

typedef struct { char Name[21]; unsigned Schaden, Bonus, Spezial; } V1WaffenTyp;
typedef struct { char Name[21]; unsigned Schutz, Spezial; } V1RuestTyp;
extern V1WaffenTyp V1Waffen[100];
extern V1RuestTyp V1Ruestungen[100];

/* The raw V1 item record, as the original declares and stores it:
 *   GSTyp = RECORD x, y, KennNummer, P1, P2, P3, P4 : CARDINAL END
 *   (vendor/SOURCE/HASCS_I.2_0/HASCSGLO.DEF:14)
 * Kept beside Gegenstand[] for the duration of a V1 level, because P1..P4
 * mean different things per item kind and have no home in GegenstandTyp,
 * whose names carry the engine-wide meanings shared by all three versions.
 * P1 indexes V1Waffen/V1Ruestungen for kinds GWaffe and GRuestung. */
typedef struct {
	unsigned x, y, KennNummer, P1, P2, P3, P4;
} V1ItemRec;
extern V1ItemRec V1Items[201];  /* MaxGegen + 1; Global.h is not included here */

/* V1 (plain format) level loader — in DiskV1.c */
int V1LoadLevel(char *Name);

/* V1 XOR cipher — 15-byte cycling key (in Disk.c) */
void V1DecodeBuffer(unsigned code, unsigned long size, char *Buffer);
void V1CodeBuffer(unsigned code, unsigned long size, char *Buffer);
/* Eine V1-kodierte Datei s entschluesselt nach t -- fuer den Debugger,
   siehe LoadOrSaveDat. */
void V1DecodeFile(unsigned code, char *s, char *t);

/* Save file browser */
#include <time.h>

#define MAX_SAVE_FILES 50

typedef struct {
    char filename[64];     /* e.g. "HELD.PLA" */
    char playerName[22];   /* from decrypted payload bytes 0-21 */
    unsigned grad;         /* character level (Grad) */
    unsigned tp, tpMax;    /* current/max hit points */
    unsigned gold;
    unsigned levelNumber;  /* current dungeon level */
    unsigned typ;          /* class bitfield */
    time_t mtime;          /* file modification time */
    int valid;             /* 1 if successfully parsed */
} SaveFileInfo;

/* Scan PlaPath for .PLA files, fill saves[], return count. */
int ScanSaveFiles(SaveFileInfo *saves, int max_saves);

/* Show save file browser. Returns 1 if user selected, 0 if cancelled.
 * Writes selected player name (without path/extension) into selected_name. */
int ShowSaveBrowser(int for_save, char *selected_name, int name_size);

/* JSON save format. The head carries both, and both are checked on the way
   in -- see LoadPlayerJSON. */
#define SaveFormatMagic   "HASCS_SAVE"
#define SaveFormatVersion 1
/* JSON save format */
void SavePlayerJSON(char *path);
void LoadPlayerJSON(char *path);

/* ReadBlock LCG cipher — shared PRNG state (used by ReadBlock, WriteBlock,
 * and ReadBlockBuffer in V2Dialog.c). */
extern unsigned long ZufallsZahl;
unsigned PseudoZufall(unsigned n);

#endif

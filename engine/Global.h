#ifndef HASCS4_GLOBAL_H
#define HASCS4_GLOBAL_H

#include <limits.h>   /* CHAR_BIT */
#include "compat.h"    /* BITSET */
#include <stddef.h>   /* size_t below */
#include "Graphics.h"  /* SpriteType, MaxSprites */
/* Self-contained on purpose: these headers used to rely on whoever
   included them having included the right things first, in the right
   order, which is a trap for every new caller. */

/* Definitions-Modul der Datenstrukturen fÃ¼r HASCS II

   written by Alexander Kirchner

   Version 1.00 02.04.88 komplette Neuerstellung
           2.00 05.04.88 Parameter wie GegenstÃ¤nde
           3.00 09.05.88 Dialog eingefÃ¼hrt
           3.10 21.05.88 Text eingefÃ¼hrt
           3.11 22.05.88 neue Feldertypen Lava, Sumpf
           3.12 26.05.88 Dialoge und Texte zusammengefÃ¼hrt
           3.20 28.05.88 Gegenstand Licht
           3.30 24.07.88 Basiswertsteigerung durch Lernen
           3.40 24.03.89 Teleport bei Dialogen
           4.00 30.06.89 Variable Textausgaben
           5.00 23.01.90 Charisma, mÃ¤nnlich/weiblich, AutoDialog
           5.10 15.02.90 Reittier
           5.20 22.02.90 nicht angreifbare Monster
           5.30 13.03.90 neue Dialogaktionen
           5.40 14.05.90 Gegenstandsdialoge
           6.00 29.05.90 Druckerausgabe, LevelÃ¼berprÃ¼fung etc.
           6.01 10.06.90 Levelsprites, Monsterblocker
           6.02 25.06.90 Hungerfelder
           6.03 16.07.90 Parameterfelder und Monster auf 200 erhÃ¶ht
           6.04 28.08.90 Dialogaktionen Spieler TP, Spieler Nahrung
           6.05 14.09.90 Dialogaktion Zufall, neue Charakterklassen
           6.10 21.09.90 ZugzÃ¤hler, Dialogaktion Zugabfrage
           6.20 19.11.90 Dialogaktion Speichern
           6.25 20.01.91 Dialogaktion LevelDialog
           6.30 17.05.91 Dialogaktion GegenHand, LevelParameter
           6.40 24.07.91 Parameterfeld Licht
           6.41 25.07.91 Level sichtbar
           6.50 30.07.91 Spieler Sprite, Dialogaktionen
           7.00 14.09.91 Dialogaktionen, Lichtfeld, Spieler Stati
           7.10 23.09.91 Tageszeiten, Spieler Typ
           7.20 09.05.92 Automapping
           7.30 22.05.92 Bilder in Dialogen
           7.40 15.07.92 PrÃ¼fsummenabrage fÃ¼r Bilder, Konfigurationsdatei
           8.00 13.09.92 Programmaufruf in Dialogen
           8.10 28.02.93 Dialogaktion Test Beritten
           8.20 17.05.93 Dialogaktion Ziel Monster, Wait
           9.00 04.08.93 Sichtbereich 23 x 23 Felder
          10.00 10.08.93 Umstellung auf neue Dialoge
          10.10 30.12.93 Ringe in Spezialbits
          11.00 11.08.94 Gegenstands-/Monsterklassen
*/

#include "Graphics.h"


#define MaxGegen 200      /* maximale Anzahl GegenstÃ¤nde pro Level */
#define MaxMonster 200   /* maximale Anzahl Monster pro Level */
/* Hoechstzahl Parameterfelder pro Level. Das Original hatte 200, aber
   HASCS I legte Tueren nicht als Parameter an; der Lader von HASCS IV
   tut es, und zwei Level des Korpus brauchen dann 275 und 279
   (test_kein_hascs1_level_verliert_beim_laden_parameter). */
#define MaxPar 1000
/* Die Reichweite eines Teleports, der irgendwohin im Level versetzt
   (WirkArt 8 und 9): HASCS I und II meinen das, HASCS III einen Umkreis
   von WirkWert Feldern. Der groesste Wert eines alten Gegenstandsworts --
   ein Umkreis, der jedes Level ueberdeckt. */
#define TeleportUeberall 65535u
#define MaxRuck 20       /* maximale Anzahl GegenstÃ¤nde im Rucksack */
#define MaxBreite 199    /* hoechster Index der Vorgabe-Welt (200 Spalten) */
#define MaxHoehe 199     /* maximale LevelhÃ¶he */
#define MaxFlags 20      /* maximale Schalterzahl */
#define MaxNahrung 200   /* maximale Nahrung */

/* How far the player sees, in tiles, and the three numbers that follow from
 * it. **These are variables, not constants.** The originals each had their
 * own fixed value -- 8 in HASCS I and II, 11 in HASCS III -- and HASCS IV
 * draws every game with the largest of them; but the view is meant to grow
 * on a screen that can show more, so nothing may assume the number.
 *
 * Anything computed from them has to be computed, not written down:
 *   MaxSichtmal2 = 2 * MaxSichtweite      the span, one less than the width
 *   SichtMitteX  = min(MaxSichtweite, 11) + 1   where the player stands
 *   SichtMitteY  = min(MaxSichtweite, 11) + 1   on the *old* screen
 *
 * The old 40x25 screen holds 23 x 23 view tiles. Since L6 (PLAN-UI step
 * 7) the view may be larger -- the window draws it from the model -- and
 * the old screen carries its middle: view tile (vx, vy) stands on screen
 * tile (vx - SichtAltVersatz() + 1, ...). SichtAufSchirm/SchirmAufSicht
 * are the only conversion; a view tile outside that middle has no screen
 * tile at all.
 *
 * Change them only through SichtAlloc(), which keeps the four in step and
 * resizes the two view arrays with them.
 *
 * Not to be confused with Spieler.Sichtweite, which is how far the player's
 * own light reaches -- a value inside this one. */
extern unsigned MaxSichtweite;
extern unsigned MaxSichtmal2;
extern unsigned SichtMitteX, SichtMitteY;

/* A sight range as a game states it, in the view HASCS IV draws.
   A game saying its own maximum means "the player sees everything", and
   HASCS IV's everything is its current view radius -- which grows. Below
   that maximum the number is a statement about this level or this lamp and
   is kept exactly. */
unsigned SightFromGame(unsigned s);

/* Set the view radius. Returns 0 and changes nothing if the radius is 0 or
   larger than the window layout ever shows (LayoutSichtMax). Past the
   old screen's 11 the old screen carries the middle (see above). */
int SichtAlloc(unsigned radius);

/* Which view tile stands on old-screen tile 1, and the conversion both
   ways. 0 where the tile has no counterpart. */
unsigned SichtAltVersatz(void);
int SichtAufSchirm(unsigned vx, unsigned vy, unsigned *tx, unsigned *ty);
/* Eine Sichtkachel umdrehen, im Modell (SichtUmgedrehtAm). */
void InvertSicht(unsigned vx, unsigned vy);
int SichtUmgedrehtAm(unsigned vx, unsigned vy);
/* Auf der Sichtkachel steht ein neues Bild (OldScreen sagt welches):
   umgedreht ist sie danach nicht mehr, und das Bild hat sich geaendert. */
void SichtKachelNeu(unsigned vx, unsigned vy);
int SchirmAufSicht(unsigned tx, unsigned ty, unsigned *vx, unsigned *vy);

/* The view radius this window can show (L6): in the shorter direction the
   original's 23 tiles, in the other as many as fit. Under Kirchner's
   graphics the old screen is what is shown, so 11. */
unsigned SichtRadiusFuerFenster(void);

/* Die Sichtkachel, die ein Klick traf, den WaitInput an Punkt (px, py)
   des alten Schirms meldete: nach Bedeutung, wenn er auf der Welt lag
   (MausWeltKlick), sonst ueber die Kachel des alten Schirms. 0, wenn er
   keine Sichtkachel traf. */
int KlickSichtkachel(unsigned px, unsigned py, unsigned *vx, unsigned *vy);
/* Bring the view to that radius, between two moves: reallocate, look
   again, redraw. 1 if it changed. */
int SichtFensterAnpassen(void);
/* Ob beim Rasten wieder ein Bild faellig ist: hoechstens eines alle
   RastBildMs. `zuletzt` haelt die Zeit des letzten (Game.c). */
#define RastBildMs 100
int RastBildFaellig(unsigned long *zuletzt, unsigned long jetzt);
/* Der groesste Sichtradius, der in eine Flaeche dieser Masse passt --
   Masse als Parameter, damit die Regel pruefbar ist und nicht nur ihr
   heutiges Ergebnis. */
unsigned SichtRadiusFuerLayout(unsigned panelSpalte, unsigned rasterHoehe);
unsigned SichtMaxRadiusForScreen(void);

/* Spieler Stati **********************************************************/

#define SSchild (1<<0)
#define SSchwimmt (1<<1)
#define SFlink (1<<2)
#define SSchutz (1<<3)
#define SZaubern (1<<4)
#define SUnsichtbar (1<<5)
#define SFeuer (1<<6)
#define SVersteinert (1<<7)
#define SKraft (1<<8)
#define SBetrunken (1<<9)
#define SLicht (1<<10)
/* HASCS II setzt das, liest es aber nie (HASCSSPI.MOD:829) -- HASCS IV
   behaelt den Zustand, damit eine Phiole, die ihn verleiht, nicht spurlos
   bleibt. Bit 11 war das einzige freie unterhalb von 16, also das einzige,
   das auch ein alter Spielstand noch traegt. */
#define SMagisch (1<<11)
/* HASCS II kennt einen Zustand "normal" (HASCSGLO.DEF:69), setzt ihn aber
   nur und liest ihn nie. HASCS III hat ihn nicht. HASCS IV behaelt ihn,
   damit ein Dialog, der ihn setzt oder abfragt, nicht ins Leere greift --
   oberhalb der sechzehn Bits, die ein alter Spielstand traegt, weil kein
   Platz mehr darunter war und nichts von ihm abhaengt. */
#define SNormal (1<<16)

/* Kein Text. Die Magie-Phiole meldet im Original #657#, und das definiert
   kein einziges der 27 Spiele -- eine erfundene Nummer waere Fallgrube 28. */
#define WirkTextStumm 0xFFFFu

#define STot (1<<12)
#define SAusruhen (1<<13)
#define SReitet (1<<14)
#define SMann (1<<15)

/* Spieler Typen **********************************************************/

#define SKrieger (1<<0)
#define SAbenteurer (1<<1)
#define SMagier (1<<2)
#define SPriester (1<<3)
#define SAmazone (1<<4)

/* GegenstÃ¤nde ************************************************************/

#define GRing 1
#define GZauberstab 2
#define GPergament 3
#define GPhiole 4
#define GWaffe 5
#define GRuestung 6
#define GGold 7
#define GSchluessel 8
#define GNahrung 9
#define GLicht 10

/* Ringwirkungen ohne Statusbit (GegenstandTyp.RingSonder). Die anderen
   fuenf des alten Katalogs sind Statusbits und stehen in RingStatus. */
#define RingStille   (1<<0)  /* Monster werden nicht von selbst feindlich */
#define RingGiftfest (1<<1)  /* Gift richtet nichts aus */

#define GMagisch (1<<0)
#define GVerflucht (1<<1)
#define GErkannt (1<<2)
#define GChance (1<<3)

/* Felder mit Parametern **************************************************/

#define FLeiterBeide 1
#define FLeiterHoch 2
#define FLeiterRunter 3
#define FTuerOffen 4
#define FTuerZu 5
#define FTuerVerschlossen 6
#define FTeleport 7
#define FDialog 8
#define FFalle 9
#define FFeldAenderung 10
#define FMonsterStatus 11
#define FLicht 12
#define FSound 13
#define FBild 14
#define FInschrift 15  /* V1 inscription (LoadInschrift + DoInschrift) */

/* Feldereigenschaften in Felder[i].Spezial *******************************/

#define FeldBegehbar (1<<0)
#define FeldDurchsichtig (1<<1)
#define FeldWasser (1<<2)       /* 8-14 Schadenspunkte */
#define FeldLava (1<<3)         /* 11-20 Punkte Schaden beim Betreten */
#define FeldSumpf (1<<4)        /* 50 % Chance fÃ¼r Bewegung */
#define FeldAntiMonster (1<<5)  /* nicht begehbar fÃ¼r Monster */
#define FeldHunger (1<<6)       /* eine Nahrungseinheit pro Zug */
#define FeldSchirm (1<<7)       /* Feld ist fÃ¼r Fernkampf nicht zu durchdringen */

/* Leveleigenschaften in Level[x,y].Spezial *******************************/

#define LevelMonster (1<<0)     /* hier steht ein Monster */
#define LevelBekannt (1<<1)     /* sichtbar fÃ¼r den Spieler */
#define LevelGegenstand (1<<2)  /* hier liegt ein Gegenstand */
#define LevelParameter (1<<3)   /* hier ist ein Parameterfeld */
#define LevelSichtbar (1<<4)    /* dieses Feld ist beleuchtet */
#define LevelKarte (1<<5)       /* Dieses Feld ist in der Karte */
#define LevelSpieler (1<<6)     /* von diesen Feldern wird der Spieler gesehen */

#define LevelNoSave (1<<0)      /* Speichern nicht erlaubt */
#define LevelNoMap (1<<1)       /* keine automatische Karte */
#define LevelNotZyklisch (1<<2) /* Level nicht zyklisch */
#define LevelMonType (1<<3)     /* Monstertypen werden aggressiv */
#define LevelMonAll (1<<4)      /* alle Monster werden aggressiv */
#define LevelAutoDialog (1<<5)  /* Dialog bei RandÃ¼berschreitung */

/* Monstereigenschaften in Monster[i].Spezial *****************************/

#define MonsterMagisch (1<<0)      /* ist magisch */
#define MonsterSchnell (1<<1)      /* bewegt sich doppelt so schnell */
#define MonsterFern (1<<2)         /* kann Fernkampf */
#define MonsterTuer (1<<3)         /* kann TÃ¼ren Ã¶ffnen */
#define MonsterFlieg (1<<4)        /* geht auch Ã¼ber Wasser */
#define MonsterWasser (1<<5)       /* geht nur in Wasser */
#define MonsterGeist (1<<6)        /* geht durch alles durch */
#define MonsterFeuer (1<<7)        /* geht nur durch Feuer/Lava */
#define MonsterReitbar (1<<8)      /* kann geritten werden */
#define MonsterImmun (1<<9)        /* kann nicht angegriffen werden */
#define MonsterPariert (1<<10)     /* kann parieren */
#define MonsterUnsichtbar (1<<11)  /* ist unsichtbar */
#define MonsterLangsam (1<<12)     /* Monster bewegt sich nur mit 50% pro Zug */


/* Die Textpuffer der Engine tragen UTF-8. Ein Zeichen der Codepage, aus
   der die alten Spiele kommen, braucht darin bis zu drei Bytes, also
   fassen diese Typen dieselbe Zahl *Zeichen* wie frueher, nur mit
   Platz dafuer. Wie breit ein Name in einer Atari-Datei steht, sagt
   AtariNameBytes in Disk.h -- das ist eine andere Frage. */
typedef char String20Typ[20 * Utf8ProZeichen + 1];
typedef char String60Typ[60 * Utf8ProZeichen + 1];

typedef unsigned char CardSet[1000/CHAR_BIT]; /* Menge der alten Levels */

typedef struct {
    unsigned x, y;           /* Koordinaten */
    String20Typ Name;        /* Bezeichnung */
    BITSET Flags;            /* magisch, verlfucht ... */
    unsigned Dialog, Sprite; /* Dialognummer, Spritenummer */
    BITSET Spezial;          /* Sondereigenschaften */

    unsigned KennNummer;

    /* Which bank the icon comes from, resolved when the item loads rather
     * than re-derived at every draw. 0 is SystemSprite, which is what an
     * item that nobody set carries -- the common case and today's default.
     * HASCS I draws items from the terrain bank by kind instead. */
    unsigned SpriteBank;

    /* Was dieser Ring tut, aufgeloest beim Laden -- wie SpriteBank, und aus
       demselben Grund: die Generationen schreiben es verschieden auf, und
       das laufende Spiel soll nicht fragen muessen, welche es war.

       HASCS III schreibt allgemein: Ring 1 heisst "diese Statusbits", 10-15
       und 20-25 heben und senken einen Basiswert
       (HASCSIII/250295/HASCSSPI.I:134-145). HASCS I und II fuehren
       stattdessen einen festen Katalog benannter Ringe
       (HASCS_I.2_0/HASCSGLO.MOD:757-761), und fuenf der sieben Namen sind
       genau Statusbits, die HASCS IV ohnehin schon auswertet. Der Lader
       uebersetzt den Katalog in die allgemeine Form. */
    /* Und was er bewirkt, wenn man ihn benutzt: die Wirkungsnummer in der
       Zaehlung von HASCS IV und ihr Parameter. Die drei Generationen
       zaehlen Phiolen, Pergamente und Zauberstaebe verschieden -- HASCS I
       und II gleich, HASCS III neu -- und der Lader rechnet um. */
    unsigned WirkArt;
    unsigned WirkWert;
    /* Welche Meldung dieser Gegenstand macht, wenn er einen Status
       setzt oder loescht -- vom Lader aufgeloest, wie die Wirkung auch.
       HASCS I und II geben jeder Phiole und jeder Rolle ihre eigene
       (HASCS_II.204/HASCSSPI.MOD:735-830), HASCS III hat den Katalog
       verallgemeinert und druckt fuer jede Statusaenderung #651#
       (HASCSIII/250295/HASCSSPI.I:702-705). 0 heisst "die allgemeine
       Meldung", WirkTextStumm heisst "gar keine". */
    unsigned WirkText;

    unsigned RingStatus;   /* Statusbits, solange er getragen wird */
    unsigned RingSonder;   /* Wirkungen, fuer die es kein Statusbit gibt */
    unsigned RingWertNr;   /* 0 = keiner, sonst 1 + Basiswertindex */
    int      RingWertUm;   /* um wieviel, plus oder minus */

    union { /* maximal 3 unsigned ints */
        /* The three parameter words, under a name that does not presume a
         * kind. HASCS I stores them as P1, P2, P3 of its own record and every
         * kind reads them differently; the named views below are what each
         * kind calls them. */
        struct { unsigned Par1, Par2, Par3; };
        struct { unsigned Ring, RingWirkung, RingDauer; };
        struct { unsigned Zauberstab, ZStabWirkung, ZStabAbw; };
        struct { unsigned Pergament, PergamentWirkung, PergamentAnwendungen; };
        struct { unsigned Phiole, PhioleWirkung, PhioleAnwendungen; };
        struct { unsigned WaffenSchaden, WaffenBonus, WaffenAnwendungen; };
        struct { unsigned RuestSchutz, RuestBonus, RuestAnwendungen; };
        struct { unsigned Gold; };
        struct { unsigned SchluesselX, SchluesselY, SchluesselLevel; };
        struct { unsigned Nahrung; };
        struct { unsigned LichtArt, LichtWeite, LichtDauer; };
        struct { unsigned DialogNr, DialogWirkung, DialogAnzahl; };
    };
} GegenstandTyp;

typedef struct {
	String20Typ Name;
	BITSET Spezial; /* begehbar, durchsichtig, Wasser etc. */
	/* Was ein Feld dieser Art *ist*, wenn seine Nummer es sagt: in
	   HASCS I ist Feld 21 ein Teleport, 15 eine geschlossene Tuer, und
	   das bleibt so, wenn sich das Feld zur Laufzeit aendert. 0, wo die
	   Nummer nichts ueber den Parameter sagt -- in jedem Spiel von
	   HASCS II und III, deren Parameter ihre Art selbst tragen.
	   FeldWechseln() haelt beides in Schritt. */
	unsigned ParameterArt;
} FeldTyp;

typedef struct {
	unsigned x, y;
	unsigned Art;
	union { /* maximal 6 unsigned ints */
		struct { unsigned xhoch, yhoch, Levelhoch, xrunter, yrunter, Levelrunter; };
		struct { unsigned ZielX, ZielY, ZielLevel; };
		struct { unsigned Schaden, Anzahl, Chance1, Chance2, Flag; };
		struct { unsigned Nummer, Zaehler, automatisch; };
		struct { unsigned FeldX, FeldY, FeldNummer, ParNummer; };
		struct { unsigned SpriteOffen, SpriteZu, SpriteVerschlossen; };
		struct { unsigned alterTyp, alterStatus, neuerStatus; };
		struct { unsigned Weite, Dauer; };
	};
} ParameterTyp;


/* Die Werte, die HASCS IV einem Monster gibt (MonsterWerte.h). Ein Wert
   ist 0, solange ihn niemand gesetzt hat; der Lader setzt ihn. Neue Werte
   werden angehaengt, nie eingefuegt -- ihr Platz ist ihr Name im Level. */
enum { MWIntelligenz, MonsterWertAnzahl };

typedef struct {
	String20Typ Name;
	unsigned Trefferwurf, Schaden, Bonus, x, y, Typ, Status, TP;
	unsigned Sprich;
	unsigned Werte[MonsterWertAnzahl];
	BITSET Spezial; /* SpezialfÃ¤higkeiten */
} MonsterTyp;

typedef struct {
	String20Typ Name;
	unsigned x, y, TPMax, TP, Gold, Nahrung, Grad,
		St, Ko, Ge, In, Zt, Ch,
		Sprite, Sichtweite,
		AnzGegenstaende, LevelNumber, Lernen;
	BITSET Status, Permanent, Typ;
	unsigned long EP, EPnext, Moves;
	unsigned StartX, StartY;   /* where this game began; the revival
				      returns here */
	MonsterTyp ReitTier;
	GegenstandTyp rechteHand, linkeHand, Ruestung, Ring;
	GegenstandTyp Rucksack[MaxRuck+1];
	unsigned Flags[MaxFlags+1];
	CardSet OldLevels;
} SpielerTyp;

typedef struct {
	unsigned Feld;
	BITSET Spezial;
} LevelTyp;


/* Spielregeln *************************************************************
 *
 * What a game plays by, as data. Filled once by RulesInit() when a game is
 * activated, read by the running engine, never asked again which generation
 * the game came from.
 *
 * The line between this and the loader's own FormatTyp is deliberate:
 * differences in the SHAPE of the data are resolved while loading and die
 * there; differences in the RULES of the game live here and survive into
 * play. Leaving a shape difference to the runtime is what once made three
 * quarters of the HASCS I items invisible.
 *
 * It holds no pointers, so it can be written out and read back whole -- which
 * is what a native HASCS IV game will consist of, together with its texts and
 * levels.
 */
typedef struct {
	unsigned ToHitWeight, DamageWeight, BonusWeight, Divisor;
	int      DivideLast;   /* where the integer division falls */
} XPWeightTyp;

/* Where a piece of narration comes from. HASCS I keeps its intro and its
 * ending in inscriptions, the later generations in dialogs; one reference
 * type makes that a per-game fact instead of three branches. */
typedef enum { TextNone, TextDialog, TextInscription } TextSourceTyp;
typedef struct { TextSourceTyp Source; unsigned Nummer; } TextRefTyp;

/* "Roll Dice dice of Sides sides and add Base." */
typedef struct { int Base; unsigned Dice, Sides; } RollTyp;

/* What a class brings to the game.
 *
 * The bonus rolls are an ORDERED list, not a value per attribute, and that is
 * the whole point: each class throws its dice in its own order -- Krieger St,
 * Ge, Ko; Magier Zt, In, Ge -- and rolling "each attribute in turn" instead
 * would keep every rule and still hand out different characters, because the
 * PRNG sequence would shift.
 *
 * The kit is a recipe rather than finished items: the weapon and armour
 * tables come out of the game's DAT, which is not loaded yet when the rules
 * are filled. Par1 indexes that table; Par2 is the second word a few kinds
 * need (the Abenteurer's ammunition count, the Priester's potion effect). */
#define MaxClasses     5
#define MaxClassRolls  4
#define MaxStartItems  4

typedef enum { StatSt, StatGe, StatKo, StatIn, StatZt, StatCh } StatTyp;

typedef struct { unsigned Stat; RollTyp Roll; } StatBonusTyp;
/* Name: was ein Spiel dem Stueck statt des Tabellennamens gibt, mit den
   Werten des Originals (games.json "klassen", 2026-10-20); leer: der Name
   aus der Tabelle. */
typedef struct { unsigned Kind, Par1, Par2; String20Typ Name; } StartItemTyp;

typedef struct {
	unsigned RollCount;
	StatBonusTyp Roll[MaxClassRolls];
	unsigned ItemCount;
	StartItemTyp Item[MaxStartItems];
} ClassStartTyp;

/* HASCS I lets an experienced character buy his way back from death, at a
 * price. The later generations hand the whole question to dialog 999. */
typedef struct {
	int      Enabled;
	unsigned GoldPerGrad;      /* 100 */
	unsigned XPDivisor;        /* 2 -- applies to EP and EPnext */
	unsigned GradLoss;         /* 1 */
	RollTyp  TPMaxLoss;        /* 3 + Zufall(7) */
	unsigned MinNahrung;       /* 10 */
	unsigned TargetLevel;      /* 1 */
	int      ToStartField;     /* back to where the game began */
	int      ClassStatLoss;    /* the class's own attribute pays too */
	TextRefTyp ReviveText;     /* inscription 998 */
	TextRefTyp FinalDeathText; /* inscription 997 */
} ReviveTyp;

/* Was ein Gradaufstieg wuerfelt, und in welcher Folge.
 *
 * HASCS I (HASCS_I.2_0/HASCSGLO.MOD:495-518) fragt nicht, kennt kein
 * Lernen und steigt einmal je Erfahrung()-Aufruf: `t := 3+Zufall(7)` nur
 * auf TPMax, dann der Bonus `Zufall(2)`, dann das Attribut `Zufall(5)`;
 * ein Ko-Bonus hebt TPMax mit. HASCS II und III
 * (HASCS_II.204/HASCSGLO.MOD:589-640, HASCSIII/250295/HASCSGLO.I:626-671)
 * fragen -- ein Nein ist ein Lernpunkt --, steigen je ueberschrittener
 * Schwelle und werfen Attribut `Zufall(6)-1`, Bonus, dann
 * `Zufall(Ko) DIV 2 + 4` auf TPMax und TP.
 *
 * Die Folge ist eine Liste wie bei den Klassenboni, weil sie den PRNG mit
 * allem ringsum teilt. Wie viele Attribute der Wurf trifft, sagt
 * HasCharisma: fuenf ohne, sechs mit. */
typedef enum { StufeWurfAttribut, StufeWurfBonus, StufeWurfTP } StufeWurfTyp;
#define StufeWuerfe 3

typedef struct {
	int      Frage;          /* "sofort steigern?"; ein Nein ist Lernen */
	int      JeSchwelle;     /* jede ueberschrittene Schwelle (WHILE) */
	unsigned Folge[StufeWuerfe]; /* StufeWurfTyp, in Wurfreihenfolge */
	RollTyp  TP;             /* V1 3 + 1W7, sonst 4 */
	unsigned TPKoTeiler;     /* >0: dazu Zufall(Ko) / Teiler (sonst 2) */
	int      TPAuchAktuell;  /* TP steigt mit TPMax */
	int      KoHebtTPMax;    /* V1: ein Ko-Bonus zaehlt auch auf TPMax */
} StufeTyp;

typedef struct {
	/* character creation */
	unsigned StartNahrung;          /* V1 100, else 0 */
	unsigned StartGrad;             /* V1 1, else 0 */
	int      RerollTPMaxAfterBonus; /* V1 throws TPMax after the boni, once */
	ClassStartTyp ClassStart[MaxClasses];
	/* Was ein Spiel seine Klassen nennt, statt der Texte 0-4 (games.json
	   "klassen"); leer: der Text des Spiels. */
	char ClassName[MaxClasses][32 * Utf8ProZeichen + 1];

	/* melee */
	unsigned WMOneHand, WMTwoHand;  /* V1 0/4, else 1/4 */
	int      AdventurerMeleeBonus;  /* V1 no, else an Abenteurer gets -1 */
	/* Ein unwilliges Reittier (Status 1 oder 7) abzuschuetteln:
	   HASCS II wirft Zufall(15) + Ge und Zufall(15) + St gegen den
	   Trefferwurf (HASCS_II.204/HASCSSPI.MOD:423-425), HASCS III
	   Zufall(20) + Zufall(Ge) und Zufall(20) + Zufall(St)
	   (HASCSIII/250295/HASCSSPI.I:462-464). HASCS I reitet nicht; es
	   bekommt die Regel von HASCS II, aus dessen Quelle es stammt. */
	unsigned AufsitzenSeiten;       /* 15, HASCS III 20 */
	int      AufsitzenAttributWurf; /* HASCS III wuerfelt Ge und St */
	/* Picking up a magical item identifies it on a SchutzWurf(In); these
	   classes get a second roll. HASCS I gives it to `Typ = 2`
	   (HASCSGLO.MOD:576), and its Typ counts the classes from 0
	   (HASCSCHA.MOD:81, :112): the Magier. The later generations give
	   it to Magier and Priester. */
	unsigned IdentifyRerollClasses;
	XPWeightTyp XP;

	/* Hat dieses Spiel ueberhaupt ein Charisma?
	   HASCS Is Spielersatz ist St, Ko, Ge, In, Zt und sonst nichts
	   (HASCS_I.2_0/HASCSGLO.DEF:54-55); die Eigenschaft kommt mit
	   HASCS II, dessen Aenderungsliste sie datiert: "5.00 23.01.90
	   Charisma, maennlich/weiblich, AutoDialog" (HASCSGLO.DEF:17).
	   HASCS IV gab sie jedem Spiel -- und mit ihr fuenf Punkte mehr
	   in der Erschaffung, weil die Maske sechs Zeilen hatte statt
	   fuenf und das Budget entsprechend groesser war.
	   Die Geschlechtswahl bleibt ueberall: sie schadet nicht, und
	   HASCS IV darf freundlicher sein als seine Vorgaenger
	   (Entscheidung Lew Palm, 2026-09-23). */
	int      HasCharisma;
	unsigned StartPunkte;   /* V1 25, sonst 30 */

	/* Wie ein friedliches Monster von selbst feindlich wird.
	   HASCS I wuerfelt flach: Zufall(100) = 1, ohne Charisma
	   (HASCS_I.2_0/HASCSMON.MOD:272). HASCS II und III haengen es
	   daran: Zufall(1000) > 980 + Spieler.Ch
	   (HASCS_II.204/HASCSMON.MOD:519). Der Port benutzte die
	   spaetere Form fuer alle drei, und fuer ein HASCS-I-Spiel war
	   damit nicht nur der Charisma-Anteil falsch, sondern auch die
	   Chance. */
	unsigned FeindlichSeiten;     /* Zufall(Seiten) */
	unsigned FeindlichSchwelle;
	int      FeindlichGleich;     /* TRUE: == Schwelle, sonst > */
	int      FeindlichMitCharisma;

	/* What this game's own engine called maximum sight: 8 in HASCS I and
	   II (HASCSGLO.DEF:62), 11 in HASCS III (HASCSGLO.D:64). One number
	   in the originals, and it decided three things -- so it is one
	   number here too, rather than three that can drift apart:

	   - how close to the edge of a non-cyclic level counts as leaving
	     it. HASCS IV draws every game with the larger view on purpose,
	     but where a player gets teleported is a rule, not a way of
	     drawing. At 11 on an 80x70 village map the band swallows 48% of
	     the walkable tiles and throws the player out of a house.
	   - what a level or a lamp means by "the player sees everything":
	     this value or more. See SightFromGame().
	   - the scale every sight range in the game's data is written in. */
	unsigned OriginalSightMax;      /* V1/V2 8, V3 11 */

	/* Wie ein Ring sich abnutzt (2026-10-17, Abnutzungsvergleich;
	   ~/exchange/abnutzung_vergleich.md). Getragen sinkt seine RingDauer
	   je Zug mit RingZehrtProzent, bei 0 ist er weg, und 0 von Anfang an
	   heisst unbegrenzt: HASCS II und III 10 (HASCS_II.204/HASCSGAM.MOD:
	   588-598, HASCSIII/250295/HASCSGAM.I:467-478), HASCS I 1 -- dort
	   brennt jeder Ring je Zug zu 1 % aus (HASCS_I.2_0/HASCSGAM.MOD:
	   222-225), und der Lader gibt ihm dafuer die Dauer 1. Misslingt das
	   Anlegen, zerbricht er mit RingBrichtProzent (HASCS I 50,
	   HASCSSPI.MOD:600-605). Und in HASCS II brennt er beim Anlegen mit
	   seiner eigenen Chance aus (HASCS_II.204/HASCSSPI.MOD:839): die
	   steht im zweiten Wort des Rings, das HASCS II RingAbw nennt und
	   bei einem alten Ring sonst niemand liest. */
	unsigned RingZehrtProzent;
	unsigned RingBrichtProzent;
	int      RingBrenntBeimAnlegen;

	/* Wozu eine entschaerfte Falle wird, deren Feld sie ist, und wie eine
	   ungefundene heisst: HASCS I 10, Boden -- dort ist eine Falle Feld
	   20 und heisst im DAT "Falle", und entschaerft setzt das Original
	   Feld 10 (HASCS_I.2_0/HASCSSPI.MOD:266). 0, wo eine Falle ein
	   Parameter auf einem gewoehnlichen Feld ist (HASCS II und III). */
	unsigned FalleBoden;

	/* the system menu's labels: text ids where the game defines them,
	   literals where it does not */
	char     MenuLoad[24], MenuSave[24], MenuQuit[24],
	         MenuBack[24], MenuSound[24];

	/* What this game says about a figure the player addresses.
	   HASCS I and II had their own Ansprechen action, which printed the
	   name and #581# when the figure would not talk, and named its mood
	   on every look (#681#..#684#, by status). HASCS III has neither --
	   it never had the action -- so it gets empty strings and says
	   nothing, which is what it always did. Empty means silent, never a
	   borrowed number: asking for a text a game does not define draws a
	   black bar where a word belongs (pitfall 28). */
	char     TalkNoReaction[24];
	char     Mood[4][24];        /* aggressiv, neutral, aengstlich, ruhig */

	/* narration */
	TextRefTyp IntroText, DeathText, VictoryText;
	int      VictoryTextFirst;   /* V1 saves first and then speaks */
	ReviveTyp Revive;

	/* experience */
	StufeTyp Stufe;           /* der Gradaufstieg, siehe StufeTyp */

	/* how the text table gets filled -- load-time facts, kept here so
	   StartGame does not have to ask which generation it is running */
	int      IniFromDialog;       /* run dialog 1000 when no INI file */
	int      RequireIniTexts;     /* no texts at all is fatal */
	int      SynthesiseTitleTexts;/* fill #100#/#105# from the game title */
	/* Die Tabelle steht schon, seit ActivateGame sie aus texts.json
	   genommen hat -- ein natives Spiel bringt seine Texte mit. Ohne das
	   Wort fragte StartGame trotzdem die INI-Datei, fand keine, und
	   trug die HASCS-I-Vorgaben ueber das ein, was das Spiel gesagt
	   hatte. */
	int      TextsShipped;
	char     ChecksumImage[24];   /* title picture the copy protection needs */
} RulesTyp;

extern RulesTyp Rules;

/* Sprite banks an item can be drawn from. */
#define SpriteBankSystem 0
#define SpriteBankFelder 1

/* The banded sprite number the renderer uses: below 256 terrain, below 512
   monsters, below 1024 the system bank. One place, three former copies. */
unsigned GegenSpriteNummer(const GegenstandTyp *g);

/* One sprite out of a bank, with the index checked. Every bank is MaxSprites
   long and the indices come out of game files. */
SpriteType *SpriteInBank(SpriteArrayType bank, unsigned index);
/* Was die Karte auf dem Feld x,y zeigt, als ein Bild: ein Monster, sonst
   ein Gegenstand, sonst das Feld. Fuer den Editor und das Levelbild. */
SpriteType *KartenSpriteBei(unsigned x, unsigned y);

/* EP for a kill, from the weights above. One evaluation covering both
   originals, including where the division falls. */
unsigned RulesExperience(unsigned tohit, unsigned schaden,
                         unsigned bonus, unsigned dealt);

/* Level-Variablen ********************************************************/

/* The world grid. Allocated by WorldAlloc(), so a game may declare a level
 * larger than the Atari ST could address; MaxBreite/MaxHoehe are only the
 * legacy default the old loaders ask for. Indexing is unchanged:
 * Level[x][y] with x < CapBreite and y < CapHoehe. */
extern LevelTyp **Level;
extern unsigned CapBreite, CapHoehe;   /* allocated size, in tiles */

/* Dafuer sorgen, dass die Welt mindestens so gross ist. Waechst, aber
   schrumpft nie -- das ist der Unterschied zu WorldAlloc, und der Grund,
   warum ein Lader dies rufen muss und nicht jenes. */
void WorldEnsure(unsigned breite, unsigned hoehe);
extern unsigned LevelBreite, LevelHoehe;

/* (Re)allocate the world grid and clear it. Fatal on out of memory.
 * Allocating the size it already has is free and keeps the contents. */
void WorldAlloc(unsigned breite, unsigned hoehe);
void WorldClear(void);   /* zero every tile of the allocated world */
void WorldFree(void);

/* The tiles as one contiguous block, column-major: tile (x,y) sits at index
 * x * CapHoehe + y. Anything that copies the WHOLE world must go through
 * here -- Level is a table of column pointers, so memcpy(dst, Level, n)
 * copies pointers and compiles without complaint. */
LevelTyp *WorldTiles(void);
size_t    WorldTileCount(void);

/* TRUE if (x,y) addresses a tile of the allocated world. This is the bound
 * the insert functions enforce; ValidCoord() is the narrower question of
 * whether the tile is inside the CURRENT level. */
#define InWorld(x, y) ((x) < CapBreite && (y) < CapHoehe)

/* Coordinate validation — checks against current level dimensions */
static inline int ValidCoord(unsigned x, unsigned y) {
	return x <= LevelBreite && y <= LevelHoehe;
}

extern String20Typ LevelName, LevelSprites;
extern BITSET LevelFlags; /* raw value: bitfield for V3, starting X for V1/V2 */
extern unsigned LevelSichtweite, LevelDialog, LevelMaxMonster, LevelV2AutoDialog;
extern unsigned LevelSpezial[10];

/* How many tiles a level load had to normalise because the map named a field
   the DAT does not define. Reading such a tile would go past the end of
   Felder[] and FelderSprite[], both MaxSprites long. Never reset by the
   engine, so a test can watch it across a whole corpus. */
extern unsigned long LevelTileFixups;

/* Computed boolean flags — set by ComputeLevelFlags() after each LoadLevel.
 * These abstract away the V1/V2 vs V3 semantics of LevelFlags.
 * For V3: derived from LevelFlags bitfield.
 * For V1/V2: sensible defaults (cyclic, saveable, map available, etc.) */
extern int LvlCyclic;       /* level wraps around (coordinates cycle) */
/* Ob der Spieler die Naht in x bzw. y ueberqueren kann (Global.c,
   NahtPruefen): nur dann zeigt die Welt ein zyklisches Level als
   zyklisch. Die Regeln fragen LvlCyclic. */
extern int NahtOffenX, NahtOffenY;
void NahtPruefen(void);
extern int LvlCanSave;      /* saving is allowed on this level */
extern int LvlHasMap;       /* map feature is available */
extern int LvlMonAllAlert;  /* hitting one monster alerts ALL monsters */
extern int LvlMonTypeAlert; /* hitting one monster alerts same-type monsters */
extern unsigned LvlBaseSight;    /* base sight range from level data */
extern unsigned LvlAutoDialogNr; /* dialog executed every move (0 = none) */
extern unsigned LvlEdgeDialogNr; /* dialog executed at non-cyclic edge (0 = none, V3 only) */
extern unsigned LvlEdgeTeleportX, LvlEdgeTeleportY, LvlEdgeTeleportLevel; /* V2 edge teleport */
extern int LvlEdgeTeleport; /* TRUE if edge triggers direct teleport (V2) */

/* Daten-Felder ***********************************************************/

extern FeldTyp Felder[MaxSprites];
extern GegenstandTyp Gegenstand[MaxGegen+1];
extern MonsterTyp Monster[MaxMonster+1];
extern ParameterTyp Parameter[MaxPar+1];

extern MonsterTyp MonsterKlasse[MaxSprites];
extern GegenstandTyp GegenKlasse[MaxSprites];

/* Screen-Variablen *******************************************************/

/* Allocated, not fixed: SichtBereich[x][y] reads exactly as it always did,
   so none of its uses changed when the radius stopped being a constant. */
extern LevelTyp **SichtBereich;

/* Wie hell eine Sichtbereichs-Kachel ist: 255 dort, wo der Spieler
   steht, 0 wo er nichts sieht. Dazwischen faellt es mit dem
   Strahlabstand ab, den MakeSichtBereich beim Markieren ohnehin kennt.
   Der Mono-Pfad rundet das auf sichtbar/unsichtbar und sieht aus wie
   immer; der Kachel-Renderer zeichnet den Abfall. */
extern unsigned char *SichtLicht;

/* Wie hell das Grundlicht eines Levels ist -- hell, aber **nicht voll**.
 *
 * Hier stand 255, und das war gesaettigt: wo es ohnehin ganz hell ist,
 * laesst die Saettigung fuer eine Lampe oder eine Fackel nichts mehr
 * uebrig, und beide hoerten auf zu waermen und zu flackern. Gemeldet aus
 * Das Grab von Manuleos, wo die gesetzten Lampen daraufhin gar nicht mehr
 * flackerten.
 *
 * Etwas Luft nach oben ist also kein Schoenheitsfehler, sondern die
 * Bedingung dafuer, dass Licht ueberhaupt additiv sein kann: ein Raum bei
 * Tag ist hell, eine Fackel darin macht ihn noch ein wenig heller und
 * waermer, und dunkler wird er nie. */
#define Grundhelligkeit 217
extern unsigned SichtLichtSpan;
unsigned char SichtHelligkeit(unsigned x, unsigned y);

/* Wie nah eine Kachel an einer vom Autor gesetzten Lichtquelle liegt
   (Parameter[].Art == FLicht). SetOneLight markiert ein Quadrat und
   vergisst den Abstand; fuer einen Schein, der nach aussen ausgeht, wird
   er hier wieder ausgerechnet. */
extern unsigned char *SichtWarm;
unsigned char SichtWaerme(unsigned x, unsigned y);
/* Die Phase der Quelle, die diese Kachel waermt. */
extern unsigned char *SichtWarmPhase;
unsigned char SichtWaermePhase(unsigned x, unsigned y);

/* Das vorige Lichtfeld, und wohin der Schritt ging.
 *
 * Die Ansicht gleitet ueber einen Schritt, das Lichtfeld wird aber fuer
 * die Zielkachel gerechnet, bevor das Gleiten beginnt. Ohne eine Kopie
 * des vorigen steht die Beleuchtung des Ziels schon im ersten Bild und
 * wird danach nur noch starr mitgeschoben -- wer um eine Ecke tritt,
 * sieht den neuen Raum aufblitzen und dann hereinfahren.
 *
 * Gemerkt wird, was der Renderer braucht und sonst neu herleiten
 * muesste: Helligkeit, Waerme, deren Phase und der Zustand einer Kachel
 * (0 nichts, 1 erinnert, 2 sichtbar). Der Zustand ist eine Kopie und
 * keine Frage an die Welt, weil sein Mittelpunkt der *alte* ist und
 * Spieler.x zum Zeitpunkt der Aufnahme schon der neue. */
#define SichtZustandNichts    0
#define SichtZustandErinnert  1
#define SichtZustandSichtbar  2
unsigned char SichtVorherLicht(unsigned x, unsigned y);
unsigned char SichtVorherWaerme(unsigned x, unsigned y);
unsigned char SichtVorherPhase(unsigned x, unsigned y);
unsigned char SichtVorherZustand(unsigned x, unsigned y);
/* Liefert 1 und die Schrittrichtung, solange eine Aufnahme steht. Die
   Richtung ist noetig, weil die beiden Felder verschiedene Mittelpunkte
   haben: die alte Kachel zu Sichtkachel (x,y) liegt bei (x+dx, y+dy). */
int  SichtVorherGueltig(int *dx, int *dy);

/* Sieht der Spieler die Mitte dieser Sichtkachel? Exakt gerechnet, gegen
   die Quadrate der undurchsichtigen Kacheln -- die Frage, die ein
   Sichtbarkeitspolygon beantwortet, fuer eine einzelne Kachel. Aendert am
   Spiel nichts; sie ist der zweite Zeuge neben MakeLines Strahlen.
   Siehe Game.c. */
int SichtFreiExakt(unsigned vx, unsigned vy);
/* Dieselbe Frage fuer einen beliebigen Punkt in Sichtkachel-Koordinaten,
   und fuer "irgendein Stueck dieser Kachel" statt "ihre Mitte" -- die
   zweite Lesart ist die, nach der ein Polygon-Renderer schattiert. */
int SichtFreiExaktPunkt(double zielx, double ziely);
int SichtFreiExaktTeil(unsigned vx, unsigned vy);

void SichtVorherMerken(int dx, int dy);
void SichtVorherVergessen(void);

/* Woher ein Monster kam, und wie weit sein Schritt gediehen ist.
 *
 * Parallel zu Monster[] und **nicht** in MonsterTyp: dort ginge das Feld
 * in den Spielstand und ins native Levelformat, und die Vorgaengerstelle
 * ist nichts, was ein Spielstand aufheben muesste -- sie ist neunzig
 * Millisekunden lang interessant. Dasselbe Muster wie SichtVorher* fuer
 * das Lichtfeld.
 *
 * MonsterGleitRest liefert 1 unmittelbar nach dem Schritt und 0, sobald
 * er abgelaufen ist; dx/dy ist die Strecke von der alten zur neuen
 * Kachel. Ein Monster, das sich nicht bewegt hat, liefert 0 -- der
 * Renderer zeichnet es dann genau auf seiner Kachel, so wie bisher. */
#define MonsterGleitMs 90
void  MonsterKamVon(unsigned nr, unsigned x, unsigned y);
float MonsterGleitRest(unsigned nr, int *dx, int *dy);
void  MonsterHerkunftVergessen(void);
/* Ein Monster aus `Monster[]` nehmen und die Liste aufruecken -- die
   einzige Stelle, die das tut, damit die parallele Herkunft mitwandert. */
void  MonsterAusListeNehmen(unsigned nr);
/* Eine Vorlage ans Ende der Liste haengen (der Generator-Nachschub).
   Liefert den neuen Index oder 0. Die Herkunft des Platzes wird dabei
   geloescht -- ein neues Wesen hat keine. */
unsigned MonsterVorlageAnhaengen(unsigned von);
/* Ein Reittier, von dem der Spieler absteigt, ans Ende der Liste setzen.
   Ist sie voll, geschieht nichts und es liefert 0 -- das Original nahm
   den letzten Platz (HASCS_II.204/HASCSSPI.MOD:405-408), der Port
   verweigert das Absteigen (Lew Palm, 2026-10-09). Die Herkunft des
   Platzes wird geloescht. Liefert den Index. */
unsigned MonsterAbsetzen(const MonsterTyp *m);

/* Der kurze Stoss bei einem Treffer.
 *
 * Dieselbe Mechanik wie das Gleiten -- eine Figur wird von ihrer Kachel
 * weg gezeichnet und kehrt ueber eine Frist zurueck --, nur ist die
 * Richtung hier die des Schlags und nicht die des Schritts. Er liegt im
 * *selben* Datensatz wie die Herkunft, und das ist der Punkt: was
 * parallel zur Monsterliste liegt, muss deren Umbau mitmachen
 * (Pitfall 72). Ein zweites paralleles Feld waere dieselbe Falle noch
 * einmal.
 *
 * MonsterStossRest liefert 1 zu Beginn und 0, sobald die Frist um ist,
 * dazu die Richtung. Der Ausschlag selbst -- wie weit eine Figur
 * ausweicht -- ist Sache des Zeichners. */
#define MonsterStossMs 160
void  MonsterStoss(unsigned nr, int dx, int dy, unsigned ms);
float MonsterStossRest(unsigned nr, int *dx, int *dy);
/* Wie oft ein Stoss gesetzt wurde, und wohin der letzte ging.
 *
 * Die Naht, an der ein Test `HitMonster` pruefen kann. Der Stoss laeuft
 * *innerhalb* von BlinkeFelds blockierendem Warten ab -- genau da soll
 * ihn der Spieler ja sehen --, ist danach also nicht mehr zu befragen.
 * `WaitInputTestLimitMs` hilft hier nicht: es kappt erst ab dem zweiten
 * Schleifendurchlauf, und solange es gesetzt ist, laeuft der
 * Animationstakt absichtlich gar nicht. Dieselbe Loesung wie SceneBlitze
 * beim Aufblitzen. */
unsigned long MonsterStoesse(int *dx, int *dy);

/* Ein Treffer blitzt auf seiner Kachel auf.
 *
 * Die Rueckmeldung des Originals ist InvertFeld: die Kachel wird
 * umgedreht, dreihundert Millisekunden gewartet, zurueckgedreht. In der
 * Mono-Ebene ist das die richtige und einzige Antwort. Sobald die
 * Kachelebene malt, ist es die falsche -- eine umgedrehte Kachel faellt
 * aus der Farbebene (Pitfall 60) und steht dann als harter, *unbeleuchteter*
 * weisser Klotz im Bild, mitten in einer dunklen Hoehle. Genau davon
 * spricht der Kommentar zu SetOldSprite in Global.c bereits, fuer den
 * Flugweg eines Geschosses.
 *
 * TrefferBlitz meldet denselben Vorgang der Kachelebene an: sie faerbt
 * die Kachel fuer die Dauer rot und hell, und der Bildtakt wird so lange
 * wachgehalten (dieselbe Frist wie beim Monsterschritt -- wer eine
 * Bewegung anfaengt, setzt seine eigene). Mono-Umkehr und Blitz stehen
 * nebeneinander: welche von beiden der Spieler sieht, entscheidet, ob die
 * Kachelebene laeuft.
 *
 * Die Koordinaten sind **Sichtbereichskoordinaten**, wie bei BlinkeFeld
 * und SetOldSprite, und genau ein Feld blitzt zur Zeit. Beides ist
 * dasselbe Zugestaendnis: BlinkeFeld wartet blockierend, waehrend es
 * blitzt, also kann sich der Ausschnitt nicht verschieben und es kann
 * kein zweiter Blitz daneben stehen. MakeShoot blitzt Kachel um Kachel,
 * jede fuer sich.
 *
 * TrefferBlitzRest liefert 1 zu Beginn und 0, sobald die Zeit um ist. */
float TrefferBlitzRest(unsigned vx, unsigned vy);
/* Ob Sichtkachel (vx, vy) gerade in BlinkeFeld steht -- umgedreht nur fuer
   Kirchners Grafik; die neue zeigt dort den Blitz, nie das Negativ. */
int SichtBlinktAm(unsigned vx, unsigned vy);
void  TrefferBlitz(unsigned vx, unsigned vy, unsigned ms);
/* Wie oft geblitzt wurde, und auf welcher Sichtkachel zuletzt -- die Naht
   fuer einen Test, aus demselben Grund wie MonsterStoesse: der Blitz
   laeuft innerhalb von BlinkeFelds blockierendem Warten ab. */
unsigned long TrefferBlitze(int *vx, int *vy);

/* Der Spieler wird getroffen und weicht zurueck -- derselbe Stoss wie
   bei einem Monster (MonsterStoss), weg vom Angreifer. Er hat keinen
   Platz in Monster[], also einen eigenen, einzigen Zustand.
   SpielerStossRest liefert 1 zu Beginn und 0 nach der Frist, dazu die
   Richtung; SpielerStoesse zaehlt fuer Tests. */
void  SpielerStoss(int dx, int dy, unsigned ms);
float SpielerStossRest(int *dx, int *dy);
unsigned long SpielerStoesse(int *dx, int *dy);

/* Die Schadenszahl: ueber der getroffenen Kachel steigt eine Zahl auf
 * und verblasst, der dritte Teil der Trefferrueckmeldung neben Blitz und
 * Stoss (Lew Palm, 2026-10-12). Nur Zahlen; was sie bedeutet, sagt ihre
 * Farbe, wie in heutigen Rollenspielen -- weiss ein Treffer, gold und
 * groesser ein kritischer (die natuerliche 20), violett Magie, rot was
 * der Spieler einsteckt, stahlblau eine 0, die etwas abgehalten hat
 * (Parade, Ruestung, Immunitaet), grau eine 0 daneben. Die Meldung im
 * Textfenster bleibt, die Zahl ist Darstellung: sie zieht keinen Wurf
 * und unter Kirchners Grafik (F1) wird sie nicht gezeichnet.
 *
 * Gesetzt wird in Levelkoordinaten, und nur, wo der Spieler etwas
 * sieht: auf seiner eigenen Kachel oder auf einem Monster, das gezeichnet
 * wird (MonsterGesehen) -- eine Zahl mitten in einer leeren Kachel
 * verriete ein unsichtbares Monster. Wer trifft, setzt sie *vor*
 * BlinkeFeld, das blockierend wartet. */
typedef enum {
	ZahlTreffer = 1, ZahlKritisch, ZahlMagie,
	ZahlErlitten, ZahlErlittenKritisch,
	ZahlAbgewehrt, ZahlDaneben
} ZahlArt;
/* Partikel (PLAN-UI, "Partikel", 2026-10-20): Funken, wo ein Schlag
 * sitzt (gesetzt mit seiner Schadenszahl, also nur, wo der Spieler sieht,
 * und nicht fuer einen Fehlschlag), violette bei Magie, und ein Schritt
 * dort, wo der Fuss des Spielers auftritt -- ob er staubt, spritzt oder
 * nichts zeigt, entscheidet der Renderer am Boden. Darstellung: kein Wurf
 * aus dem Zufall des Spiels; was ein Teilchen tut, folgt aus seinem Keim
 * (einem Zaehler) und SceneUhr. Glut ueber einer Lampe hat kein Ereignis
 * und steht nur im Renderer. PartikelGesetzt zaehlt fuer Tests. */
typedef enum {
	PartikelFunken = 1, PartikelMagie, PartikelSchritt,
	/* nur gezeichnet: was ein Schritt ist, und die Glut */
	PartikelStaub, PartikelSpritzer, PartikelGlut, PartikelArten
} PartikelArt;
#define PartikelMax 24
#define PartikelFunkenMs 420
#define PartikelMagieMs 650
#define PartikelSchrittMs 520
void Partikel(unsigned lx, unsigned ly, PartikelArt art);
/* Teilchen i: Ort, Art, Alter (0..1) und Keim; 0, wenn es keins (mehr)
   gibt. */
int  PartikelLesen(unsigned i, unsigned *lx, unsigned *ly, PartikelArt *art,
                   float *alter, unsigned *keim);
unsigned long PartikelGesetzt(PartikelArt *letzte);
#define SchadenszahlMs 900
#define SchadenszahlMax 16
void Schadenszahl(unsigned lx, unsigned ly, unsigned wert, ZahlArt art);
/* Fuer den Zeichner: die i-te Zahl, 0 wenn sie nicht (mehr) steht. `alter`
   laeuft von 0 bis 1, `stapel` zaehlt die juengeren auf derselben Kachel
   -- damit zwei Zahlen dort nicht uebereinander stehen. */
int  SchadenszahlLesen(unsigned i, unsigned *lx, unsigned *ly, unsigned *wert,
                       ZahlArt *art, float *alter, unsigned *stapel);
/* Wie viele gesetzt wurden, und die letzte -- die Naht fuer Tests, wie
   SceneBlitze: gezeigt wird waehrend BlinkeFelds Warten. */
unsigned long Schadenszahlen(unsigned *wert, ZahlArt *art);
/* Sieht der Spieler auf (x, y) ein Monster? Die Regel, nach der SceneCels
   zeichnet: die Kachel ist im Blick und traegt ein Monsterbild. Ein
   unsichtbares, eines im Dunkeln oder hinter der Wand sieht er nicht. */
int  MonsterGesehen(unsigned x, unsigned y);
/* Die Spur, die ein Verfolger im Kopf hat (Lew Palm, 2026-10-22): wo er
   den Helden zuletzt sah. Gesetzt, solange er ihn sieht; verliert er ihn,
   geht er dorthin, sucht dort ein paar Zuege und vergisst sie. Im
   Datensatz der Herkunft (Pitfall 72): sie wandert mit, wenn die
   Monsterliste umgebaut wird, und ein neues Level beginnt ohne. */
void MonsterSpurSetzen(unsigned nr, unsigned x, unsigned y);
int  MonsterSpur(unsigned nr, unsigned *x, unsigned *y);
/* Ein Zug ohne Sicht: zaehlt mit und gibt zurueck, wie viele es am Punkt
   schon sucht (amPunkt) bzw. wie viele es ihn nicht mehr sah. */
unsigned MonsterSpurZug(unsigned nr, int amPunkt);
void MonsterSpurVergessen(unsigned nr);
/* Wie viele verschiedene Bilder die vier geladenen Baenke haben, wie viele
   davon ein Ersatzbild, wie viele Varianten diese haben, und wie viele
   Felder ein eigenes Bild der Spielebene (FeldErsatz). Die Web-Fassung
   gibt jedem Spiel nur seine Bilder mit (tools/web_pakete.py); dieselben
   Zahlen wie am Desktop, der alle hat, heissen: keines fehlt. Puppet
   meldet sie als ersatz_banken=. */
unsigned ErsatzInBanken(unsigned *verschieden, unsigned *varianten,
                        unsigned *felder);
/* Das Kontextmenue (Lew Palm, 2026-10-20): die Leiter unter dem Helden,
   hinauf und hinunter nach ihrer Art, als Knoepfe neben ihm -- nicht im
   Sattel. Reiten gehoert seit 2026-10-21 nicht mehr dazu: Absteigen steht
   in der Leiste, Aufsteigen ist ein Klick auf das Tier (ReitFrage,
   Spieler.c). `feld` ist das Feld der Symbolreihe, das die Aktion
   ausloest. Hoechstens `max`. */
#define KontextMax 3
/* Seit 2026-10-23 auch, was neben ihm von Hand geht (Lew Palm: "Wann ein
   Knopf, wann eine Frage"): ein Schild oder Hebel daneben untersuchen.
   Das ist kein Feld der Symbolreihe, sondern ein Rechtsklick auf
   zielX/zielY (KontextUntersuchen, in Layout.h, das ihn zeichnet). Eine
   offene Tuer bekam bis 2026-10-24 "Tuer schliessen" und ist wieder
   draussen: der Knopf tauchte an jeder Tuer auf, durch die der Held ging
   (Lew Palm: "nervt total"); geschlossen wird mit der Lupe. */
typedef struct { int feld; unsigned zielX, zielY; } KontextAktion;
unsigned KontextAktionen(KontextAktion *aus, unsigned max);
/* Was ein Druck auf den Knopf ist: die Kachel des Feldes der Symbolreihe
   mit MausLinks, oder die Sichtkachel des Ziels mit MausRechts|MausSicht.
   0, wenn das Ziel nicht im Sichtbereich liegt. */
BITSET KontextWaehlen(const KontextAktion *a, unsigned *tx, unsigned *ty);
/* Die Lupe der kurzen Leiste (Lew Palm, 2026-10-23): danach ist der
   naechste Linksklick auf die Welt ein Rechtsklick, der nur ansieht
   (MausAnsehen). Bis 2026-10-24 tat sie neben dem Helden alles, was der
   Rechtsklick des Originals tut -- Tuer schliessen, Schild lesen,
   ansprechen --, und Lew Palm: "Niemand kommt drauf, auf eine Lupe zu
   klicken, wenn er eine Tuer schliessen will." Das tut jetzt ein Tippen
   auf den Helden (HeldMenue, Spieler.c). LupeNimmt gibt zurueck, was ein
   Klick mit ihr meint, und legt sie danach weg. */
/* Was der Held gerade waehlt, waehrend das Spiel auf ein Feld wartet
   (Lew Palm, 2026-10-24: "Dieser Zielmodus muss irgendwie optisch
   erkennbar sein"): zielen mit dem, was in `teil` liegt (ein Teil der
   Anzeige, AnzHandRechts ...; -1 fuer keines), oder ablegen. Die Anzeige
   hebt den Teil hervor, die Welt markiert beim Ablegen die Felder, die
   das Ding nehmen (WahlFeldFrei: sein eigenes Feld oder ein Nachbar --
   Near, wie in allen drei Originalen --, und LegeGegenstand naehme es;
   wer reitet, hat das Tier unter sich, also nicht sein Feld). WahlSetzen(WahlKeine, -1) beendet es. */
enum { WahlKeine, WahlZiel, WahlAblegen };
void WahlSetzen(int art, int teil);
int WahlArt(void);
int WahlTeil(void);
int WahlFeldFrei(int vx, int vy);

/* Der Zielmodus (Lew Palm, 2026-10-26): ein fernes Ziel ohne Maus.
   ZielWaehlen (Spieler.c) fuehrt ihn, und hier steht, was der Renderer
   zeichnet und Puppet meldet: das Kreuz (kx, ky, Sichtkacheln) und die
   Ziele mit Nummer 1..n. */
enum { ZielAnsprechen = 1, ZielAnsehen, ZielSchuss, ZielGehen };
#define ZielMarkenMax 9
typedef struct {
	int aktiv;
	int art;
	int kx, ky;
	unsigned n;
	int vx[ZielMarkenMax], vy[ZielMarkenMax];
} ZielBildTyp;
extern ZielBildTyp ZielBild;
int ZielAktiv(void);
void LupeSetzen(int an);
int LupeAktiv(void);
BITSET LupeNimmt(BITSET mt);
/* Der Mund der kurzen Leiste (Lew Palm, 2026-10-24): danach spricht der
   naechste Linksklick auf die Welt die Figur dort an (MausSprechen),
   auch eine feindliche und auch von weitem. Ein Tippen auf eine
   feindliche Figur greift an; die Galgenvoegel in Agent des Herzogs sind
   feindlich und wollen Tabak, die Wachen dort wollen Pruegel -- welche
   welche ist, kann die Engine nicht wissen, also sagt es der Spieler mit
   einem Werkzeug, dessen Bild sagt, was es tut. Mund und Lupe schliessen
   einander aus. */
void MundSetzen(int an);
int MundAktiv(void);
BITSET MundNimmt(BITSET mt);
/* Das Tier, auf das Besteigen ohne "Wohin?" steigt: gesetzt, wenn ein
   Klick auf ein reitbares Tier mit "Aufsteigen" beantwortet wurde, und
   einmal genommen. */
void AufsitzZielSetzen(unsigned x, unsigned y);
int  AufsitzZielNehmen(unsigned *x, unsigned *y);
void AufsitzZielVergessen(void);
/* Ob ein Monster dieses Status aggressiv ist: 1 greift an, 7 ist feindlich
   geworden, 9 wartet und greift an, wenn es erwacht -- die Zuordnung des
   Originals (HASCS_II.204/HASCSSPI.MOD:949-954), nach der die Info "Du
   siehst: ... (aggressiv)" sagt und ein Gang anhaelt (Weg.c). */
int  MonsterAggressiv(unsigned status);

extern unsigned **OldScreen;

/* allgemeine Variablen ***************************************************/

extern SpielerTyp Spieler;
extern unsigned AnzahlGegen, AnzahlMonster, AnzahlParameter;
extern int Editor, /* Editiermodus */
    SoundAusgabe, /* Ton an */
    DebugMode, /* Sonderfunktionen während des Spieles */
    MonsterKlassisch, /* 1: jedes Monster laeuft wie im Original */
    Hunger; /* 1 (Vorgabe): ein Zug kostet Nahrung; 0 schaltet ihn ab */

/* Bildschirm-Ausgaben ****************************************************/

/* Die Szene: was auf einer Sichtbereichs-Kachel liegt, von hinten nach
   vorn. Die Zahlen sind die des Renderers -- unter 256 ein Feld, unter 512
   ein Monster, sonst 512 + Systemsprite. Gibt zurueck, wie viele es sind;
   0 heisst, dass der Spieler diese Kachel nie gesehen hat.

   Heute zeichnet die Darstellung nur das oberste davon, genau wie bisher.
   Die Liste ist die Naht fuer alles Weitere: mit Alphakanal steht ein
   Monster auf dem Boden, statt ihn zu ersetzen. */
/* Liegt ein Fenster ueber dem Spielfeld? */
int ScreenIsReserved(void);

/* Ist das Spielfeld das, was gerade auf dem Schirm steht? Falsch, solange
   ein Fenster darueber liegt, die Charaktermaske laeuft oder der Schirm
   ohne Spiel geraeumt wurde. */
int WorldIsVisible(void);
/* Der Editor zeigt kein Spielfeld (siehe Global.c). */
void SpielfeldAusDemBild(void);
/* Verdeckt ein Fenster die Welt, und wo? Der Bildaufbau malt die
   Weltflaeche durch und stellt das Fenster danach wieder her. */
int FensterOffen(unsigned *x1, unsigned *y1, unsigned *x2, unsigned *y2);

#define MaxSceneCels 4

/* Was der Spieler von einer Kachel weiss. Frueher gab es zwei Zustaende --
   sichtbar oder nicht --, und alles Nichtsichtbare war dieselbe schwarze
   Ersatzkachel, auch das laengst Gesehene. */
typedef enum {
	SichtUnbekannt = 0,   /* nie gesehen */
	SichtErinnert,        /* gesehen, jetzt nicht im Blick */
	SichtSichtbar         /* jetzt im Blick */
} SichtZustandTyp;

/* `zustand` darf NULL sein. Im Zustand *Erinnert* steht genau ein Eintrag
   in `out`: der Boden. Monster und Gegenstaende nicht -- ob die noch da
   sind, weiss der Spieler von dort aus nicht. */
unsigned SceneCels(unsigned x, unsigned y, unsigned *out, unsigned max,
		   unsigned char *zustand);

void SetNewSprite(unsigned x, unsigned y);
void SetOldSprite(unsigned x, unsigned y);
/* Eine Kachel kurz umdrehen und danach der Farbebene zurueckgeben --
   Sichtbereichskoordinaten. Wer von Hand zweimal InvertFeld ruft, laesst
   die Kachel fuer immer bei der Mono-Ebene. */
void BlinkeFeld(unsigned vx, unsigned vy, unsigned ms);
int MakeShoot(unsigned *qx, unsigned *qy, unsigned zx, unsigned zy, unsigned time,
	int mode);
void FillRectangle(int x0, int y0, int x1, int y1, SpriteType *Sprite);
void RestoreScreen();

/* Clears the screen without painting the in-game HUD. For masks that run
 * before a game is active — there is no level, no player and no text table
 * yet, so RestoreScreen() would print unresolved #NNN# tokens. */
void ClearScreenNoGame(void);
void ReserveScreen(unsigned x1, unsigned y1, unsigned x2, unsigned y2);

void PrintGegenstand(GegenstandTyp g);
/* Was PrintGegenstand schreibt, als eine Zeile -- ohne Klang, ohne den
   alten Schirm. */
void GegenstandText(const GegenstandTyp *g, char *buf, size_t size);

/* Das Wort fuer die Art eines Gegenstands ("Ring", "Waffe", ...; ueber 10
   "Gegenstand"), und der Name, unter dem er genannt wird: sein eigener,
   und wo die Daten keinen haben, das Wort fuer seine Art. Sieben
   Gegenstaende im Korpus sind namenlos, und Kirchner druckte sie so --
   "Du findest:" und nichts (2026-10-13). */
const char *GegenstandArtWort(unsigned kennNummer);
const char *GegenstandName(const GegenstandTyp *g);

/* Get the sprite for an item. V1 uses FelderSprite[KennNummer] (items share
 * the terrain sprite bank), V2/V3 use SystemSprite[item.Sprite]. */
SpriteType *GetItemSprite(GegenstandTyp *item);

/* Hilfsprozeduren ********************************************************/

unsigned FindMonster(unsigned mx, unsigned my);
unsigned FindGegenstand(unsigned x, unsigned y);
unsigned FindParameter(unsigned x, unsigned y);
void DeleteMonster(unsigned mx, unsigned my);
void DeleteGegenstand(unsigned gx, unsigned gy);
void DeleteParameter(unsigned px, unsigned py);
void NewMonster(unsigned mx, unsigned my, MonsterTyp *m);
void NewGegenstand(unsigned gx, unsigned gy, GegenstandTyp *g);
void NewParameter(unsigned px, unsigned py, ParameterTyp *p);

/* Ein Feld zur Laufzeit aendern (eine Feldaenderung, eine Dialogzeile).
   Sagt die Feldtabelle, was die alte oder die neue Nummer bedeutet
   (FeldTyp.ParameterArt), folgt der Parameter des Feldes: ein Teleport,
   der zu Boden wird, tut nichts mehr, und einer, der wieder Teleport
   wird, wieder etwas; eine Tuer, die erst jetzt eine ist, bekommt ihren
   Parameter. Gibt TRUE zurueck, wenn die Tabelle entschieden hat -- dann
   hat ein Aufrufer die Art nicht selbst zu setzen. */
int FeldWechseln(unsigned x, unsigned y, unsigned feld);

/* Nach dem Laden eines Levels: jeder Parameter bekommt die Art, die die
   Nummer seines Feldes sagt, und jede Tuer ohne Parameter einen. Ein
   Spielstand von vor FeldWechseln traegt sonst den alten Widerspruch
   weiter. Ohne Bedeutungen in der Feldtabelle (HASCS II, III) nichts. */
void FeldBedeutungenAbgleichen(void);

/* Spieler ****************************************************************/

unsigned W6(unsigned i);
int SchutzWurf(unsigned x);

/* Gefundene Fallen (Lew Palm, 2026-10-26): eine Falle, die der Held
   gesucht und entdeckt oder ausgeloest hat, merkt er sich -- im
   Parameter selbst (FalleGemerkt im Flag), damit es im Spielstand
   steht. Entschaerft oder verbraucht (Art 0) ist sie keine mehr. */
#define FalleGemerkt 0x8000u
void FalleMerken(ParameterTyp *p);
/* Ob auf Levelfeld (x, y) eine Falle liegt, die der Held kennt. */
int FalleBekanntAm(unsigned x, unsigned y);
/* Eine Falle, die ihr Feld ist (HASCS I, Feld 20), hoert auf, wenn das
   Feld Rules.FalleBoden wird: sonst lebte sie beim Laden wieder auf
   (FeldBedeutungenAbgleichen). Nach dem Entschaerfen oder Verbrauchen. */
void FalleFeldRaeumen(unsigned x, unsigned y);
/* Wie Feld (x, y) heisst, wie der Held es sieht: eine ungefundene Falle,
   die ihr Feld ist, heisst wie der Boden, den sie vorgibt -- in HASCS I
   heisst Feld 20 "Falle" (Lew Palm, 2026-11-17). */
char *FeldNameGesehen(unsigned x, unsigned y);
/* Ob Sichtkachel (vx, vy) eine bekannte Falle zeigt: nur wo der Held
   das Feld sieht oder erinnert, nicht in der Wiederholung eines
   zyklischen Levels. */
int SichtFalleGezeigt(unsigned vx, unsigned vy);
unsigned SetLightRange();
void SetOneLight(int x, int y, int w, int on);
void SetLightLevel(int clear);
unsigned GetBasiswert(unsigned n);
void ChangeBasiswert(unsigned n, int x);

void Erfahrung(unsigned Punkte);
void TrefferPunkte(unsigned Punkte, int Plus);

/* Der Rucksack zaehlt sich ueber seine Plaetze. Spieler.AnzGegenstaende ist
   kein verlaesslicher Stand: NimmGegenstand legt auf den ersten freien Platz
   und erhoeht ihn nicht -- HASCS IIs Original pflegt den Zaehler sehr wohl
   (HASCSGLO.MOD:701), der Port hat ihn auf dem Aufnahmepfad fallen lassen. */
unsigned RucksackFrei(void);         /* erster freier Platz, 0 = voll */
unsigned RucksackFreieAnzahl(void);  /* wie viele Plaetze frei sind */

/* --- Der Schluesselbund ------------------------------------------------
 *
 * Schluessel liegen nicht im Rucksack. HASCS I und II halten sie auf einem
 * eigenen Bund neben ihm (`SchluesselBund : ARRAY [1..50]`,
 * HASCS_I.2_0/HASCSGLO.DEF:47 und HASCS_II.204/HASCSGLO.DEF:300); erst
 * HASCS III hat sie zu Gegenstaenden gemacht, und HASCS IV war ihm darin
 * fuer alle drei Generationen gefolgt. Das kostete Kapazitaet: Das
 * Singende Schwert legt 55 Schluessel aus, 14 davon in einem Level, und der
 * Rucksack hat zwanzig Plaetze. Wer sie aufhob, konnte nichts mehr tragen.
 *
 * Hier ist der Bund wieder eigenstaendig, aber in der reicheren Form: ganze
 * GegenstandTyp-Saetze, weil HASCS IIs Bund das auch tut und HASCS IIIs
 * Muster-Schluessel `Spezial` braucht. Unbegrenzt, weil `MaxRuck` = 20
 * genau die Atari-Grenze ist, die das Problem erzeugt hat.
 *
 * **Ablegen geht nicht**, in keiner Generation. Gemessen ueber den ganzen
 * Korpus: kein Spiel verlangt es -- 1499 zeilenbasierte Dialoge fragen nie,
 * ob ein Schluessel getragen wird, und die vier "liegt hier etwas"-Pruefungen
 * koennen nicht sagen, *welcher* Gegenstand dort liegt; HASCS IIIs 233
 * Dialoge fragen ueberhaupt nie nach dem Inventar. Siehe
 * test_kein_spiel_verlangt_das_ablegen_eines_schluessels.
 *
 * 1-basiert wie alles andere hier: Platz 0 bleibt ungenutzt. */
extern GegenstandTyp *SchluesselBund;
extern unsigned AnzahlSchluessel;   /* wie viele getragen werden */

/* Nimmt einen Schluessel auf. `entdoppeln` laesst einen weg, den der
   Spieler schon hat -- so macht es die Dialoguebergabe des Originals
   (HASCSKOM.MOD:58-71); beim Aufheben vom Boden entdoppelt es nicht, weil
   das Original dort auch nicht entdoppelt (HASCSGLO.MOD:556-565).
   Gibt FALSE nur, wenn kein Speicher da ist. */
int SchluesselAufnehmen(const GegenstandTyp *k, int entdoppeln);
/* Ein Schluessel, den ein Gespraech gibt (V2-Aktion 3), hat kein Bild und
   keinen Namen -- er bekommt die eines Schluessels, den es schon gibt: am
   Bund, sonst im Level; sonst heisst er wenigstens "Schluessel" (Lew
   Palm, 2026-10-17: der Bund stand ohne Bild im Rucksack). */
void SchluesselGestalt(GegenstandTyp *k);
/* Ob der Held das Feld, auf dem er steht, seit dem letzten Fragen neu
   betreten hat (FeldBetreten, Game.c: Text, Bild und Ton nur dann).
   FeldVergessen sagt "neu" fuer das naechste Fragen -- LoadLevel ruft es:
   ein geladenes Level betritt man. */
int FeldNeuBetreten(void);
void FeldVergessen(void);

/* Traegt der Spieler einen, der auf diese Tuer passt? */
int SchluesselImBund(unsigned x, unsigned y, unsigned level);

/* Alles weg -- ein neuer Charakter faengt ohne an. */
void SchluesselBundLeeren(void);

/* Was ein Schluessel und was der ganze Bund dem Spieler sagt. Beides
   liefert Text statt zu zeichnen, damit es sich befragen laesst. */
int SchluesselBeschriftung(const GegenstandTyp *k, char *aus, size_t n);
int SchluesselbundZeile(char *aus, size_t n);

int NimmGegenstand(unsigned px, unsigned py, int Einmal,
                          GegenstandTyp *g);
int LegeGegenstand(unsigned px, unsigned py, GegenstandTyp g);


/* Koordinatentransformationen ********************************************/

void NormalKoords(int xh, int yh, unsigned *i, unsigned *j);
void SichtLevelUmrechnung(unsigned x, unsigned y, unsigned *i, unsigned *j);
int LevelSichtUmrechnung(unsigned x, unsigned y, unsigned *i, unsigned *j);

void InitGlobal(void);

#endif /* HASCS4_GLOBAL_H */

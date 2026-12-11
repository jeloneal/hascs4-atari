#ifndef HASCS4_SYSTEM_H
#define HASCS4_SYSTEM_H

/*

    SystemabhÃ¤ngige Programmfunktionen fÃ¼r HASCS II

    written by Alexander Kirchner

    Version 2.0  29.06.91
            3.0  02.07.91
            4.0  01.09.91
            5.0  21.05.92
            6.0  23.09.92 Timer
            7.0  07.02.93 GEM
            7.1  06.06.93 Fehler mit DTA Buffer behoben
            7.2  07.06.93 Rename
            7.3  16.06.93 ExitWorkstation(result), Error(s, type)
            8.0  01.08.93 32K Bildschirm
            8.2  18.08.93 ShowError
            8.5  21.08.93 SetzeZufall

           10.0  16.09.94 Umsetzung auf Megamax Compiler
           11.0  13.10.94 GetBuffer, Cache
*/

#define MausLinks   (1<<0) /* linker Mausknopf */
#define MausRechts  (1<<1) /* rechter Mausknopf */
/* Kein Knopf, sondern eine Aussage ueber x und y: sie sind eine
   Sichtkachel, keine Schirmkachel (PLAN-UI Schritt 7, L6). */
#define MausSicht   (1<<7)
/* Kein Knopf, sondern eine Absicht: ein Rechtsklick, der nur ansieht --
   beschreibt, was dort ist, und nichts tut (die Lupe, Lew Palm,
   2026-10-24). */
#define MausAnsehen (1<<6)
/* Ebenso eine Absicht: ein Rechtsklick, der nur eine Figur anspricht --
   ein Schild liest er nicht, und wo keine steht, sagt er das (der Mund,
   Lew Palm, 2026-10-24). */
#define MausSprechen (1<<5)
/* Ebenso: ein Rechtsklick, der nach einer Falle sucht ("Falle suchen",
   die Taste S). Er sagt, was er fand -- auch, dass es nichts war --,
   statt das Feld zu nennen, wie es die Originale taten (HASCS I "nichts!",
   HASCS II #573#; Lew Palm, 2026-11-17). */
#define MausSuchen (1<<4)
#define MaxCache  100

typedef struct {
	int CacheId, CacheUsed, CacheInfo1, CacheInfo2;
	void *CacheBuffer;
	int CacheLength;   /* how much was allocated */
	int CachePayload;  /* how much of it is in use; 0 when nobody said */
	/* Which game, and which language of it, put this here. The ids are
	   only numbers -- a dialog is `n + 1` and a picture `n + 1024` --
	   so without this the second language of a two-language game is
	   handed the first one's program under the same number. */
	unsigned CacheGeneration;
} CacheType;

/* Everything cached belongs to the game that was active when it was cached.
   ActivateGame() calls this, and entries from an earlier generation stop
   being found -- the LRU reclaims them in its own time. */
void CacheNewGeneration(void);

extern char *Name, *Command, *ActPath;
/* How much room Command actually points at. It is a static buffer inside
   InitSystem(), so nothing else can take its sizeof -- and writing into it
   blind is how a long path once corrupted the allocator's bookkeeping. */
extern size_t CommandSize;
extern int FileError; /* Fehler bei Fileroutinen */
extern int ShowError; /* nicht fatale Fehlermeldungen anzeigen */

extern unsigned NewXMin, NewXMax, NewYMin, NewYMax;

extern CacheType Cache[MaxCache+1];
extern unsigned AnzCache, CacheCounter;


/* Programmverwaltung ***********************************************/

void InitWorkstation(char *WinName);
void ExitWorkstation(int result);

void Error(char *s, int Mode);
/* Ein Fenster mit einer Meldung, das der Spieler wegklickt -- fuer das,
   was vor dem Spiel scheitert und darum kein Textfenster hat. Ohne
   Anzeige (dummy) kommt nichts, die Meldung steht dann nur auf stderr,
   wohin Error sie ohnehin schreibt. */
void MeldungsFenster(const char *titel, const char *text);

/* Test hook: if ErrorJmpActive is nonzero, Error() longjmps here
 * instead of calling ExitWorkstation.  Tests use this to survive
 * intentionally provoked errors (e.g. dialog OOB, text table full). */
#include "Layout.h"
#include <setjmp.h>
extern jmp_buf ErrorJmpBuf;
extern int ErrorJmpActive;
/* Wie oft Error() gerufen wurde, jeder Mode. Die Zeile auf stderr liest
   ein Lauf ueber das echte Binary (make playtest); eine C-Suite, die
   ShowError abschaltet, hat sonst nichts in der Hand, das sie fordern
   koennte. Nur Tests lesen und setzen ihn. */
extern unsigned ErrorAufrufe;

int LoadAndRun(char *Prg, char *Arg);

void *Allocate(unsigned long Bytes);
void Deallocate(void **Ptr);
void *GetBuffer(unsigned long Bytes);

unsigned GetCache(unsigned id);
unsigned NewCache(unsigned id, unsigned long Bytes);
void FreeCache(unsigned n);

/* Bildschirmverwaltung *********************************************/

void Copy(int direction, int sx, int sy, int width, int height, int dx, int dy);
/* Das zuletzt gesetzte Bild (SetPicture): ein Bit je Punkt, das hoechste
   zuerst, 1 ist Tinte; NULL, wenn keines da ist. */
const unsigned char *BildPunkte(unsigned *w, unsigned *h, unsigned *pitch);
void SetPicture(unsigned width, unsigned height, void *Picture);
void SetBuffer(unsigned width, unsigned height, void *Buffer);

/* Dateiverwaltung **************************************************/

int OpenFile(char *Name);
void CloseFile(int Handle);
int CreateFile(char *Name);
void DeleteFile(char *Name);
void ReadFile(int Handle, unsigned long Bytes, void *Ptr);
void WriteFile(int Handle, unsigned long Bytes, void *Ptr);
unsigned long FileLength(char *Filename);
/* Next match for a glob pattern, written bounded into Result.
 * Result is always NUL-terminated, also when there is no match. */
int FileName(char *Pattern, char *Result, size_t ResultSize);
void FileSeek(int Handle, unsigned long pos);
void RenameFile(char *s, char *d);
/* Spielstaende, die ein Neuladen der Seite ueberleben (Schritt 3 der
   Web-Fassung, 2026-10-16). Im Browser liegt das Dateisystem im
   Speicher; SpielstaendeHolen haengt /spielstaende als IDBFS ein, holt
   den Inhalt aus der IndexedDB und leitet HASCS_SAVE_DIR dorthin, bevor
   ein Spiel aktiviert wird. SpielstaendeBewahren schreibt ihn zurueck --
   wer einen Spielstand geschrieben oder geloescht hat, ruft es.
   Am Desktop tun beide nichts: dort ist eine Datei schon bewahrt. */
void SpielstaendeHolen(void);
/* Wie weit der Start ist, fuer die Seite im Browser (web/shell.html): sie
   zeigt den Schritt unter "HASCS IV", bis das erste Bild steht, und sagt
   nach einer Frist, wo es haengt (Robert Virkus, 2026-10-23: Vivaldi,
   nur ein schwarzer Schirm, und die Konsole sagte nichts). Am Desktop
   nichts. */
void WebSchritt(const char *was);
/* Was gerade gewischt werden kann -- ein Gespraech (Output.c), die
   Spielwahl --, oder NULL: die Seite gibt die Pixel des Fingers dann
   direkt an WebWischen, und der schiebt `schieben` um so viele
   Fensterpixel zum Ende hin; `oben` und `zeile` sagen, wo es steht und
   wie hoch eine Zeile ist (fuer den Webtest). Am Desktop wird es nur
   gemerkt. */
typedef struct {
	void  (*schieben)(float pixel);
	float (*oben)(void);
	float (*zeile)(void);
} WischZiel;
void WischenAnbieten(const WischZiel *ziel);
const WischZiel *WischenAngeboten(void);
/* Das Fenster neu zeichnen und zeigen, wie ein SDL_EVENT_WINDOW_EXPOSED
   in WaitInput es tut -- fuer Puppet.c, das beim Warten auf einen Befehl
   die Ereignisse selbst liest (ein Wischen im Gespraech weckt mit einem
   EXPOSED, und die Puppe zeigte das alte Bild). */
void FensterNeuZeichnen(void);
/* Das erste Bild steht: die Seite nimmt ihren Ladeschirm weg. Gemeldet
   vom ersten Vorzeigen -- und vom ersten Bild der Puppe, die auf der
   Seite ihre Rahmen selbst nimmt, bevor die Engine vorzeigt (der Webtest
   rollte sonst die Spielauswahl unter dem Ladeschirm). Einmal. */
void WebErstesBild(void);
/* 1, wenn die Seite keinen Speicher bekam (ein privates Fenster, ein
   Browser ohne IndexedDB): ein Spielstand haelt dann nur, bis die Seite
   zugeht, und der Spieler erfaehrt es beim Start und bei jedem Speichern
   (Spieler.c, Start.c). Am Desktop immer 0. */
extern int SpielstaendeFluechtig;
/* Die Dateien eines Spiels, bevor es aktiviert wird (ActivateGame). Im
   Browser liegt bis dahin nur sein Geruest -- Namen, leere Dateien, was
   die Spielauswahl liest (tools/web_pakete.py) --, und das Paket des
   Spiels wird jetzt geholt und darueber geschrieben, einmal je Seite
   (Lew Palm, 2026-10-17: nicht alle 27 laden, nur das gewaehlte). `pfad`
   und `name` sind dir_path und dir_name des Katalogeintrags. Am Desktop
   liegt alles schon da: 1. Im Browser 0, wenn das Paket nicht kam. */
int SpielDatenHolen(const char *pfad, const char *name);
void SpielstaendeBewahren(void);
/* Die Bildschirmtastatur (Lew Palm, 2026-10-16, am Handy): wer Text
   erfragt, sagt es mit 1 und danach mit 0. Ein Browser oeffnet sie nur
   fuer ein fokussiertes Eingabeelement, und Gboard schickt Buchstaben
   nicht als Tastendruck, sondern als Text an dieses Element; die Seite
   haelt eins bereit (web/shell.html) und gibt jedes Zeichen als
   Tastendruck weiter (WebZeichen). Am Desktop merkt es sich nur, was
   gewuenscht ist -- Puppet meldet es als tastatur=. */
void BildschirmTastatur(int an);
/* Vollbild (Lew Palm, 2026-10-17: ein Knopf im Systemmenue, am Desktop
   und im Browser). Am Desktop das Fenster ueber den ganzen Schirm (wie
   F11), im Browser die Seite -- ein Browser erlaubt es nur kurz nach
   einer Beruehrung oder einem Klick, und der Knopf ist eine. */
int VollbildAn(void);
void VollbildSchalten(int an);
extern int BildschirmTastaturAn;
/* Der Animationstakt `takt` (ms, 0 keiner), gedrosselt fuer ein Bild,
   das `bildMs` kostet: hoechstens so oft, dass Zeichnen die Haelfte der
   Zeit belegt. */
unsigned AnimTaktGedrosselt(unsigned takt, unsigned bildMs);
/* Schliesst einen Abschnitt des Bildes ab, das gerade entsteht, fuer die
   Messanzeige der Seite (?messen=1): wohin die Zeit eines Bildes geht.
   Ohne Messanzeige -- und am Desktop immer -- tut es nichts. */
void LeistungAbschnitt(const char *name);
/* Den Zoom des Spielers um faktor aendern (Strg und Mausrad), und das
   Bild folgt. */
void ZoomUm(float faktor);
/* Ein Tastendruck zoomt wie zwei Rastungen des Rads (Strg und Plus/Minus,
   im Spiel auch + und -). */
#define ZoomTastenSchritt (1.1f * 1.1f)
/* Wie gross das Fenster in Pixeln ist, in die gezeichnet wird. */
void FensterPixel(int *w, int *h);
/* Der Systemdialog zur Dateiauswahl: der ganze Pfad der gewaehlten Datei
   nach file (groesse Bytes). FALSE, wenn nichts gewaehlt wurde oder der
   Pfad nicht passt. Das Arbeitsverzeichnis bleibt, wo es war. */
int SelectFile(char *msg, char *path, char *file, size_t groesse);

/* Spielstaende als Datei (Austausch.c): eine Datei anbieten -- am Desktop
   ein Speichern-Dialog, im Browser ein Download -- und eine holen --
   Oeffnen-Dialog oder die Dateiauswahl der Seite. HASCS_AUSTAUSCH=<ordner>
   nimmt beides ohne Dialog in diesen Ordner (Puppe, make playtest); holen
   nimmt dort die juengste .hascs4save. DateiAnbieten liefert 0, wenn
   abgebrochen oder nicht schreibbar, und sagt in ort, wohin; DateiHolen
   liefert NULL, wenn nichts kam, sonst einen Puffer fuer free(). */
int DateiAnbieten(const char *name, const void *daten, size_t laenge, char *ort, size_t n);
void *DateiHolen(size_t *laenge);
/* Der Teil davon, der kein Fenster braucht. */
int DateiAuswahlUebernehmen(const char *ergebnis, char *file, size_t groesse);

/* Eingaben *********************************************************/

void WaitInput(unsigned *x, unsigned *y, BITSET *b, char *ch, int WarteZeit);
/* Eine Taste, die die naechste Wartestelle sofort bekommt, ohne zu warten:
   wer einen Vorspann mit einer Taste beendet, meint sie schon fuer das,
   was danach kommt (TitelbildVorspann, Start.c). */
extern char WaitInputNachgereicht;

/* Der Codepoint des letzten Tastendrucks, 0 wenn es reines ASCII war
   -- dann steht alles Noetige schon im gelieferten Byte. */
extern unsigned WaitInputCodepoint;

/* 1, wenn die letzte Taste (WaitInput, Eingabe) aus den Pfeiltasten kam.
   Sie kommt als Richtungsziffer wie vom Ziffernblock -- zwei Pfeile
   zugleich als eine schraege (PfeilFensterMs) --, und wer eine Ziffer
   als Wahl liest (HandleScreen, die Klasse, der Vorspann), fragt hier,
   ob es eine Richtung war. */
extern int TastePfeil;
/* 1, wenn bei der letzten Taste Umschalt gehalten wurde (H, Umschalt+H:
   rechte, linke Hand). */
extern int TasteUmschalt;
/* 1, wenn die letzte Ziffer vom Ziffernblock kam: im Zielmodus fuehrt sie
   das Kreuz, die obere Reihe waehlt eine Nummer. */
extern int TasteZiffernblock;

/* Ob hascs4 im Vollbild startet: ja, ausser es verlangt ein Fenster
   (-f), Puppet laeuft oder HASCS_FENSTER gibt eine Groesse vor. Im
   Browser nie -- dort schaltet die Seite, und nur nach einer Beruehrung. */
int StartImVollbild(int fensterVerlangt, int puppe, const char *fensterGroesse);

/* Legt den Text in der Zielaufloesung ueber ein bereits expandiertes
   Bild. Beide Wege zum Bild -- der Schirm und Puppets PNG -- rufen sie,
   sonst zeigt der eine etwas anderes als der andere. */
void TextHiResUeberlagern(uint32_t *dst, unsigned dstW, unsigned dstH,
                          unsigned cs, unsigned x0, unsigned y0,
                          unsigned x1, unsigned y1);

/* Test-only: the longest a single WaitInput may block, in milliseconds.
 *
 * A wait with WarteZeit < 0 waits for a person, and in a headless test there
 * is not one. Feeding a dialog the words it asks for gets most of the way,
 * but a dialog that asks again -- because the answer did not match, or
 * because it loops -- outlives any script, and the run then hangs rather than
 * failing. With this set, such a wait ends after the limit and reports a
 * carriage return, which is what an empty answer looks like. 0, the default,
 * leaves the wait exactly as it was; nothing in the engine sets it. */
extern unsigned WaitInputTestLimitMs;

/* Wird zu Beginn jedes WaitInput gerufen, wenn gesetzt -- test-only, wie
   WaitInputTestLimitMs; nichts in der Engine setzt es. Jedes Warten ist
   ein Augenblick, in dem der Spieler das Bild sieht, also der Ort, an dem
   ein Test pruefen kann, ob das Bild stimmt. */
extern void (*WaitInputBeobachter)(void);

/* Test-only, wie WaitInputTestLimitMs: WaitInput zeigt kein neues Bild.
   Fuer die Pruefstaende, die nur den Zustand der Welt vergleichen, nie
   Pixel -- das V3-Differential renderte bei jeder Eingabe einer Schleife
   ein ganzes Bild, und die drei Dialoge, die nie enden, kosteten damit je
   zehn Minuten (2026-10-26: 30 Minuten, ueber dem Waechter). */
extern int WaitInputOhneBild;

/* Ein Eingabeereignis, so roh, wie WaitInput es nicht liefert.
 *
 * WaitInput ist eine Nachbildung der GEM-Ereignisschleife: es meldet einen
 * Klick, wenn ein Knopf gedrueckt *und* losgelassen ist, und eine Taste --
 * aber weder einen gehaltenen Knopf, der wandert, noch die Stelle, an der
 * das Mausrad gedreht wurde. Die Karte braucht beides. Eingabe() wartet
 * auf das naechste Ereignis und liefert es in Pixeln des 640x400-Schirms,
 * zeigt vorher ein Bild, wenn keines mehr ansteht, und haelt sich an
 * WaitInputTestLimitMs (danach EingabeEnde). Im Puppet-Modus kommen die
 * Ereignisse aus cmd.txt, einschliesslich DRAG und WHEEL. */
typedef enum {
	EingabeNichts = 0,
	EingabeTaste,      /* Taste: das Zeichen, '\r', 27 fuer ESC */
	EingabeDruck,      /* Knopf gedrueckt, an x/y */
	EingabeLos,        /* Knopf losgelassen, an x/y */
	EingabeBewegung,   /* Maus an x/y */
	EingabeRad,        /* Rad um Rad Rastungen, positiv hinein, an x/y */
	EingabeEnde        /* die Testfrist oder die Frist ist abgelaufen */
} EingabeArt;
enum { EingabeLinks = 1, EingabeRechts = 2 };
typedef struct {
	EingabeArt Art;
	int x, y;
	int Taste;
	int Knopf;
	float Rad;
} EingabeTyp;
void Eingabe(EingabeTyp *e);
/* Dasselbe mit einer Frist: bis (SDL_GetTicks) ist sie um, und es kommt
   EingabeEnde -- 0 ist keine. Im Puppet-Modus wartet es auf den naechsten
   Befehl, wie jede Wartestelle dort. */
void EingabeBis(EingabeTyp *e, unsigned long long bis);

/* Die Sichtkachel, auf die der letzte Mausknopf traf, wenn er auf der
   Welt lag (PLAN-UI Schritt 7, L6) -- ein Klick nach Bedeutung. Ein
   breiter Schirm zeigt mehr Welt, als der alte Schirm traegt, und dort
   hat ein Klick keine alten Koordinaten. 0, wenn er nicht auf der Welt
   lag. */
int MausWeltKlick(unsigned *vx, unsigned *vy);
/* Fuer einen Klick, der nicht als SDL-Ereignis kommt (Puppet): was er auf
   der Welt meint, oder da = 0 fuer nichts. */
void MausWeltSetzen(int da, unsigned vx, unsigned vy);
/* Lag der letzte Mausknopf (bewegung = 0) oder die letzte Bewegung (1) in
   einem offenen Fenster? 1 ja, 0 nein, -1 unbekannt (ein Klick der Puppe,
   der in Koordinaten des alten Schirms kommt). Und welcher Teil der
   Anzeige (Layout.h) es war, oder -1. Ein Fenster kann im alten Schirm
   ueber den Spalten der alten Anzeige liegen, und dann sagen die alten
   Koordinaten nicht mehr, was getroffen ist (der Rucksack, Rucksack.h). */
int MausImFenster(int bewegung);
/* Wo im Fenster (in Fensterpixeln) der letzte Mausknopf lag, 1, wenn in
   einem offenen Fenster -- fuer ein Wort, das im gesetzten Text eines
   Gespraechs angetippt wird. MausPunktSetzen fuer Tests. */
int MausFensterPunkt(float *x, float *y);
void MausPunktSetzen(float x, float y);
int MausAnzeigeTeil(int bewegung);
void MausOrtSetzen(int imFenster, int teil);
/* Die Kachel des alten Schirms, auf der die Maus im offenen Fenster steht
   -- 1, wenn sie dort steht. Ein Wechsel fordert ein Bild an, damit der
   Knopf darunter hervorgehoben wird (Anzeige.c). */
int FensterMausKachel(unsigned *tx, unsigned *ty);
/* Ob mit einer Maus gezeigt wird: dann leuchtet, was unter ihr liegt
   (die Weltkachel, ein Knopf der Anzeige, ein Menueknopf). Ein Finger
   zeigt nicht -- wo er zuletzt tippte, bliebe es sonst hell (Lew Palm,
   2026-10-17). Am Desktop immer 1; im Browser sagt die Seite, womit
   zuletzt gezeigt wurde (WebMaus). */
extern int MausZeigt;
/* Ob das Rad (und ein Wischen am Handy) das Warten weckt: nur wo jemand
   scrollt (DialogViewport); sonst tut es nichts, ausser mit Strg zu
   zoomen. */
extern int RadWecktWarten;

/* Zurueck (Lew Palm, 2026-10-17): die Zurueck-Taste eines Handys
   (SDLK_AC_BACK; im Browser die Zurueck-Geste, web/shell.html) kommt als
   dieses Zeichen -- nicht als Escape, das in der Spielwahl HASCS IV
   beendet. Wer es versteht, schliesst sein Fenster: ein Menue waehlt
   seinen Rueckweg (ScreenZurueck), der Rucksack und ein Textfenster gehen
   zu; sonst tut es nichts. Wer gerade Zurueck versteht, sagt es mit
   ZurueckAnbieten: am Handy steht dann oben rechts im Fenster ein Kreuz
   (LayoutZurueckKnopf), und ein Tippen darauf ist dieses Zeichen. */
#define ZurueckTaste 0x1c
/* Ein Zeichen, das der Atari nicht kennt (Ù, Ê, Í ...): das Byte sagt
   nur "ein Zeichen kam", was es ist, steht in WaitInputCodepoint -- und
   nur wer Text einsammelt, nimmt es. Keine Taste des Spiels. */
#define FremdesZeichen 0xFF
void ZurueckAnbieten(int an);
int ZurueckAngeboten(void);
/* Ob das offene Fenster gerade sein Kreuz zeigt: Zurueck angeboten, ein
   Finger, und das Fenster gross genug dafuer (LayoutZurueckKnopf). */
int ZurueckKreuzSichtbar(void);
/* Weiter (Lew Palm, 2026-10-24): ein Gespraech, das auf "weiter" wartet,
   sagt es -- 1 "Weiter", 2 "Fertig" (das Ende), 0 nichts --, und unten
   rechts im Fenster steht ein Knopf (LayoutWeiterKnopf), auf Handy und
   Desktop. Ein Klick darauf ist Return. */
void WeiterAnbieten(int art);
int WeiterAngeboten(void);
/* Ob Ziehen mit dem Finger ein Ziehen mit gedrueckter Taste ist (die
   Karte) -- sonst macht die Seite daraus das Rad. Am Desktop nichts. */
void ZiehenMitTaste(int an);

/* Was ueber der Welt gemalt wird, in Fensterpixeln und nach allem
   anderen -- die Karte (PLAN-UI Schritt 7, L4). NULL heisst: nichts.
   Solange er gesetzt ist, liefert Eingabe() die Maus in Fensterpixeln,
   wie fuer VollbildZeichnen. Ein Zeiger statt eines Aufrufs, damit
   System.c nicht wissen muss, was eine Karte ist (die Unit-Tests und das
   SDLDemo linken System.c ohne den Rest der Engine). */
struct SDL_Renderer;
extern void (*WeltUeberlagerung)(struct SDL_Renderer *r, const LayoutTyp *l);

/* Ein Schirm, der das ganze Fenster selbst zeichnet, in Fensterpixeln und
   ohne den alten 640x400-Schirm (PLAN-UI Schritt 7, L4: die Spielwahl).
   Solange er gesetzt ist, zeigt ComposeFrame nur ihn, und Eingabe()
   liefert die Maus in Fensterpixeln statt in Punkten des alten Schirms --
   im Puppet-Modus heissen CLICK-Koordinaten dann ebenfalls Fensterpixel,
   die des Abzugs, den der Treiber sieht. */
extern void (*VollbildZeichnen)(struct SDL_Renderer *r, float w, float h);

void WaitKey(void);
/* WaitInput mit Frist, das auch einen Klick meldet. Mit Frist meldet
   WaitInput nur Tasten, wie GEMs Ereignisschleife, und die Wartenden mit
   Frist im Spiel rechnen damit; der Gang (Weg.c) braucht den Klick. */
void WaitInputMitKlick(unsigned *x, unsigned *y, BITSET *b, char *ch, int WarteZeit);
extern int ResetMouseButtons; /* set to 1 to clear stale mouse state in WaitInput */
void WaitTime(unsigned t);
unsigned long GetTime();

/* Zufallszahl zwischen 1 und n *************************************/

unsigned Zufall(unsigned n);
void SetzeZufall(unsigned long n);

/* Skalierungsmodus *************************************************/

typedef enum {
	HASCS_SCALE_NEAREST = 0,  /* pixel-perfect, retro aesthetic */
	HASCS_SCALE_LINEAR  = 1   /* bilinear smoothing */
} HASCSScaleMode;

void UpdateScaleMode(HASCSScaleMode mode);
HASCSScaleMode GetScaleMode(void);

/* Color sprite resolution upgrade.
 * Call after LoadSpriteReplacements() if HasColorSprites > 0.
 * Recreates ScreenMFDBAdr and texture at 640*scale x 400*scale. */
void UpgradeToColorResolution(unsigned scale);
/* Neue Darstellung <-> Kirchners Original (F1, im Spiel auch o). */
void GrafikUmschalten(void);
unsigned GetColorScale(void);

/* Counts passes through WaitInput's event loop, and how many of those passes
 * actually got an event, so a test can tell a blocking wait from a polling
 * one.  Passes minus events is the number of times the wait woke for nothing;
 * a sleeping loop wakes for nothing only when its deadline expires. */
extern unsigned long WaitInputWakeups;
extern unsigned long WaitInputEvents;

/* Size of the shared system buffer (GetBuffer). Exposed so tests can see
 * whether something scribbled over the allocator's bookkeeping. */
unsigned long GetBufferLen(void);

/* Actual dimensions of the screen surface the renderer writes into.
 * GetColorScale() is derived from these, so the two can never disagree. */
unsigned GetScreenSurfaceWidth(void);
unsigned GetScreenSurfaceHeight(void);

/* Alles, was gezeichnet wurde, auf den Schirm bringen. Lag bis vor kurzem
   als Schwanz in einer verschachtelten Funktion in WaitInput; jetzt kann
   ein Test ein Bild ausloesen und zuruecklesen. */
void PresentFrame(void);

/* Der Bildtakt. Solange eine Frist laeuft, wacht die Wartschleife im
   Bildtakt auf und zeigt ein Bild; danach schlaeft sie wieder, wie die
   Engine es seit Pitfall 16 tut. Eine Frist statt eines Schalters: ein
   Schalter, den jemand zu loeschen vergisst, laesst die Schleife fuer
   immer pollen -- eine Frist laeuft von selbst ab. */
void AnimationBis(unsigned long ticks);
void AnimationEnde(void);
int  AnimationLaeuft(void);
/* Bis wann die laengste offene Frist laeuft (SDL_GetTicks), 0 ohne eine.
   Fuer Tests: ob etwas den Takt lange genug wachhaelt, ist an der Frist
   zu sehen, nicht an gezaehlten Bildern -- die drosselt eine belastete
   Maschine zu Recht (AnimTaktGedrosselt). */
unsigned long AnimationFrist(void);

/* Das Flackern der gesetzten Lichter. Als einzige Bewegung dauerhaft,
   darum ein Schalter und keine Frist -- es endet, wenn keine Fackel mehr
   zu sehen ist, nicht nach einer Zeit. */
void AnimationFlackert(int an);
int  AnimationFlackertAn(void);
/* Der Zettel der Meldungen blendet zwischen ab und bis aus (SDL_GetTicks):
   bis dahin darf das Warten schlafen, waehrenddessen laeuft ein Takt,
   danach nichts mehr. Ein neuer Aufruf ersetzt den alten. */
void AnimationMeldungen(unsigned long ab, unsigned long bis);
int  FlackernLaeuft(void);
/* Fliessendes Wasser ist zu sehen: wie das Flackern ein Schalter, gesetzt
   von der Kachelebene nach jedem Bild (SceneRender.c). */
void AnimationWasser(int an);
int  WasserLaeuft(void);
/* Ob das Wasser jetzt anders stuende als im letzten Bild -- die
   Kachelebene setzt es (System.c kennt kein Wasser). Ohne: immer. */
extern int (*WasserNeuesBild)(void);
/* Ob ein Takt der Wartschleife ein Bild zeigen muss: bei einer Frist, bei
   Feuer, fuer die Meldungen -- und fuer das Wasser nur, wenn es sich
   verschoben hat. Es rueckt fuenfmal je Sekunde einen Texel, der Takt
   kommt zwoelfmal (Lew Palm, 2026-10-17, am Handy). */
int  TaktBildNoetig(void);

/* Wie oft ein Bild tatsaechlich auf dem Schirm gelandet ist.
   Es gibt genau eine Stelle, die SDL_RenderPresent ruft, und sie zaehlt
   hier mit -- damit ein Test die Frage "sieht der Spieler etwas?" stellen
   kann, ohne ein Fenster zu haben. Dass niemand sie stellen konnte, ist
   der Grund, warum das Fenster einmal leer blieb, waehrend alle Suiten
   gruen waren. */
extern unsigned long FramesPresented;
/* Wie viele Bilder den alten Schirm im Ganzen zeigten, waehrend ihn
   niemand beschreibt -- im Spiel ein leeres Bild. Puppet meldet es
   (altschirm_bilder), der Playtest verlangt 0. */
extern unsigned long AltschirmBilder;
/* Wie oft der alte Schirm zu einem Bild zusammengesetzt wurde (das
   Renderziel SzeneZiel). Nur wer ihn liest oder ganz zeigt, braucht ihn;
   im Spiel kostete er jedes Bild zwei Durchgaenge in 1920x1200, die
   niemand ansah (Lew Palm, 2026-10-17, am Handy). Fuer Tests. */
extern unsigned long AltschirmZusammengesetzt;
/* Zaehlt die Bilder, die neu aufgebaut wurden, weil sich etwas geaendert
   hat (DrawFrameRect: RedrawWindow, PresentFrame, die Aufnahmen) -- der
   Animationstakt zeigt nur vor und zaehlt nicht. Wer seinen Inhalt nur
   bei einer Aenderung neu setzt (die Anzeige), fragt hier. */
extern unsigned long BildStand;

/* Dasselbe Bild zurueckgelesen statt vorgezeigt -- was der Spieler
   tatsaechlich sieht. Der Aufrufer gibt die Oberflaeche frei
   (SDL_DestroySurface). NULL, wenn es kein Renderziel gibt. */
struct SDL_Surface;
struct SDL_Surface *CaptureFrame(void);
/* Das Fenster, wie es vorgezeigt wird -- im Layout, nicht im alten
   Schirm (PLAN-UI, Schritt 7). */
struct SDL_Surface *CaptureFenster(void);
/* Das Layout fuer das, was gerade auf dem Schirm steht (Layout.h):
   Spielansicht, wenn die Welt zu sehen ist, sonst der alte Schirm. */
void LayoutJetzt(LayoutTyp *l);
/* Dasselbe, aber nur zusammengesetzt und nicht neu gezeichnet -- der
   Weg, den die Wartschleife im Animationstakt geht. */
struct SDL_Surface *CaptureTaktFrame(void);

/* Das Renderziel. Nur fuer den Szenen-Renderer und fuer Tests, die das
   tatsaechlich Praesentierte zuruecklesen wollen. */
struct SDL_Renderer;
struct SDL_Renderer *GetRenderer(void);

#endif /* HASCS_SYSTEM */

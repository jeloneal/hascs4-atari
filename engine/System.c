/* System — SDL3 core: window, framebuffer, input, Copy(), cache */
#include <stdio.h>
#include <stdlib.h>
#include <arpa/inet.h>
#include <SDL3/SDL.h>
#include <limits.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <glob.h>
#include <sys/stat.h>
#include <errno.h>
#include <dirent.h>
#include <string.h>
#include <math.h>
#include <strings.h>

#include "compat.h"
#include "Charset.h"
#include "Font.h"
#include "System.h"
#include "Graphics.h"
#include "Global.h"
#include "Layout.h"
#include "Anzeige.h"
#include "Screen.h"
#include "SceneRender.h"
#include "Sound.h"
#include "Puppet.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

static void MassVomSystem(void);

/* Definitions of the globals System.h declares.
 * Every header declares these extern; this is where they live. */
char *Name, *Command, *ActPath;
size_t CommandSize;
CacheType Cache[MaxCache+1];
int ResetMouseButtons;

/* --- Event Category System ---
 * SDL 3 event types are large values (0x100-0x8000), so the SDL 1.x
 * approach of (1 << event_type) bitmasks is impossible. We categorize
 * events into a small set of flags that can be used as bitmasks.
 */
typedef enum {
	EVT_KEYBOARD     = (1 << 0),
	EVT_MOUSE_BUTTON = (1 << 1),
	EVT_MOUSE_MOTION = (1 << 2),
	EVT_WINDOW       = (1 << 3),
	EVT_TIMER        = (1 << 4),
	EVT_QUIT         = (1 << 5),
} EventCategory;

static EventCategory CategorizeEvent(uint32_t sdl_event_type)
{
	switch (sdl_event_type) {
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
		return EVT_KEYBOARD;

	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
		return EVT_MOUSE_BUTTON;

	case SDL_EVENT_MOUSE_MOTION:
		return EVT_MOUSE_MOTION;

	case SDL_EVENT_WINDOW_RESIZED:
	case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
	case SDL_EVENT_WINDOW_EXPOSED:
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
	case SDL_EVENT_WINDOW_FOCUS_LOST:
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
		return EVT_WINDOW;

	case SDL_EVENT_QUIT:
		return EVT_QUIT;

	default:
		if (sdl_event_type >= SDL_EVENT_USER)
			return EVT_TIMER;
		return 0;
	}
}

#define StrEqual(p,q) (!strcmp(p,q))

/* Verzeichnis (mit Trenner) und Dateiname, beide begrenzt. Was nicht
   passt, wird gekuerzt -- die Aufrufer hier bauen daraus nur Pfade, deren
   Laenge sie selbst begrenzen. */
static void SplitPath(const char *n, char *p, size_t ps, char *f, size_t fs) {
    const char *x = strrchr(n, DIRSEPCHR);
    if (!x) {
        snprintf(f, fs, "%s", n);
        snprintf(p, ps, "./");
    } else {
        snprintf(f, fs, "%s", x + 1);
        snprintf(p, ps, "%.*s", (int)(x - n + 1), n);
    }
}

/* From Output.c. Not via its header: that defines a two-argument Assign
   macro, and this file has its own three-argument one with the destination
   last. */
extern void AssignN(char *s, size_t ssize, const char *p);
extern void ConcatN(char *s, size_t ssize, const char *p, const char *r);

/* Note the argument order in this file: the destination comes LAST, the
   opposite of Output.c's Assign(dest, src) and Concat(dest, a, b). That
   is a Modula-2 inheritance and it has caught people out; check which one is
   in scope before adding a call.

   Both are bounded by the destination now. AssignN and ConcatN handle the
   overlap that the old stack temporaries were there for. */
void XConcatN(const char *s, const char *p, char *r, size_t rsize, int *ok) {
    ConcatN(r, rsize, s, p);
    *ok = 1;
}

void XAssignN(const char *s, char *p, size_t psize, int *ok) {
    AssignN(p, psize, s);
    *ok = 1;
}

#define Concat(x, y, z, a) XConcatN(x, y, z, DESTSIZE(z), &a)
#define Assign(x, y, a)    XAssignN(x, y, DESTSIZE(y), &a)

static char WName[60];
static SDL_Window *window;
static SDL_Renderer *renderer;

/* Nur fuer Tests und den Szenen-Renderer: das Geraet, in das gezeichnet
   wird. System.c besitzt es weiterhin; wer es benutzt, bekommt es geliehen. */
SDL_Renderer *GetRenderer(void) { return renderer; }

static SDL_Texture *texture;

static SDL_Rect work;
#ifndef __EMSCRIPTEN__
/* Das Fenster vor dem Vollbild (VollBild); im Browser schaltet die Seite. */
static SDL_Rect save;
static int type;
#endif
static int XOff, YOff;

int ShowError = TRUE;
int FileError = FALSE;
unsigned NewXMin = RasterBreite, NewYMin = RasterHoehe,
         NewXMax = 0, NewYMax = 0;

unsigned AnzCache = 0, CacheCounter = 0;

static SDL_Surface *ScreenMFDBAdr, *BufferMFDBAdr, *PicMFDBAdr;
static SDL_Palette *MonoPalette; /* shared B/W palette for indexed surfaces */
static HASCSScaleMode currentScaleMode = HASCS_SCALE_NEAREST;

static struct stat StatBuf;
static glob_t DTABuffer;
static int GlobCounter;
/* Holds the last glob pattern, so a repeated lookup can skip the glob.
   It has to hold the pattern in full: a truncated copy would compare equal
   for two different patterns sharing a prefix, and the second lookup would
   silently be served the first one's files. Sized to match HIGH(). */
static char LastFileName[1024] = "";

static unsigned char *BufferAdr = NULL;
static unsigned long BufferLen = 0;

/* Passes through MultiEvent's event loop, and the subset of those that
   received an event. An idle wait should cost one pass, not one per polling
   interval — see the note at the SDL_WaitEventTimeout call. */
/* Der Bildtakt, und wie lange er laufen soll.
 *
 * Die Engine hat keine Bildschleife -- MultiEvent schlaeft, bis etwas
 * passiert, und das soll so bleiben: vorher kostete der Leerlauf ein
 * Fuenftel Prozent eines Kerns (Pitfall 16). Bewegung braucht aber einen
 * Takt. Also lernt die Wartschleife, *waehrend* des Wartens zu zeichnen:
 * solange AnimationBis eine Frist gesetzt hat, wacht sie im Bildtakt auf
 * und zeigt ein Bild; danach schlaeft sie wieder wie zuvor.
 *
 * Eine Frist statt eines Schalters, weil ein Schalter, den jemand zu
 * setzen vergisst, die Schleife fuer immer pollen laesst. Eine Frist
 * laeuft von selbst ab. */
#define AnimBildMs 16      /* ~60 Bilder je Sekunde: Bewegung */
#define FlackerBildMs 83   /* ~12 je Sekunde: Feuer flackert langsam */
static Uint64 AnimBis;
/* Wann zuletzt ein Bild im Takt vorgezeigt wurde. */
static Uint64 LetztesTaktBild;
static int Flackert;

/* Die spaeteste Frist gilt: eine kurze (ein Gleiten) kuerzt keine lange
   (eine aufsteigende Zahl). Bis 2026-10-17 ueberschrieb jede die vorige,
   und die Warteschleife schlief, waehrend eine Zahl noch stieg. */
void AnimationBis(unsigned long ticks)
{
	if (AnimBis == 0 || SDL_GetTicks() >= AnimBis || (Uint64)ticks > AnimBis)
		AnimBis = (Uint64)ticks;
}
void AnimationEnde(void)               { AnimBis = 0; }
unsigned long AnimationFrist(void)     { return (unsigned long)AnimBis; }
int  AnimationLaeuft(void)
{
	return AnimBis != 0 && SDL_GetTicks() < AnimBis;
}

/* Das Flackern ist als einziges *dauerhafte* Bewegung, und darum ein
   Schalter statt einer Frist: es endet nicht von selbst, sondern wenn
   keine Fackel mehr zu sehen ist. Der Preis ist ein Aufwachen alle 83
   Millisekunden statt gar keinem -- ein Achtel dessen, was das Pollen
   vor Pitfall 16 gekostet hat, und nur solange wirklich etwas brennt. */
int AnimationFlackertAn(void) { return Flackert; }

void AnimationFlackert(int an) { Flackert = an != 0; }
int  FlackernLaeuft(void)      { return Flackert; }

/* Fliessendes Wasser, ebenso dauerhaft -- und ebenso nur, solange es zu
   sehen ist. Die Kachelebene sagt es nach jedem Bild. */
static int Wasser;
void AnimationWasser(int an) { Wasser = an != 0; }
int  WasserLaeuft(void)      { return Wasser; }
int (*WasserNeuesBild)(void);

/* Wie lange hoechstens geschlafen werden darf, 0 wenn gar nichts
   laeuft. Das Kleinere der beiden Takte gewinnt. */
/* Der Zettel der Meldungen (Anzeige.c): wann er auszublenden beginnt und
   wann er weg ist. Vorher wird hoechstens bis zum Beginn geschlafen,
   waehrenddessen im Takt gezeigt, und ein Bild danach steht er nicht
   mehr -- dann faellt die Frist weg, und es wird wieder ganz geschlafen. */
static Uint64 MeldAb, MeldBis;
void AnimationMeldungen(unsigned long ab, unsigned long bis)
{
	MeldAb = (Uint64)ab;
	MeldBis = (Uint64)bis;
}

#define MeldBildMs 33

/* Was ein Bild zuletzt gekostet hat, in ms, gleitend gemittelt
   (ShowFrame). Am Desktop ein paar Millisekunden, am Handy im Browser
   100 (Lew Palm, 2026-10-16). */
static float BildKostetMs;
static Sint32 AnimTaktRoh(void);

unsigned AnimTaktGedrosselt(unsigned takt, unsigned bildMs)
{
	if (takt == 0) return 0;
	return takt < 2 * bildMs ? 2 * bildMs : takt;
}

static Sint32 AnimTaktMs(void)
{
	return (Sint32)AnimTaktGedrosselt((unsigned)AnimTaktRoh(),
	                                  (unsigned)(BildKostetMs + 0.5f));
}

int TaktBildNoetig(void)
{
	if (AnimationLaeuft() || Flackert || MeldBis || !Wasser) return 1;
	return WasserNeuesBild ? WasserNeuesBild() : 1;
}

static Sint32 AnimTaktRoh(void)
{
	Sint32 t = 0;
	if (AnimationLaeuft()) return AnimBildMs;
	if (Flackert || Wasser) t = FlackerBildMs;
	if (MeldBis) {
		Uint64 jetzt = SDL_GetTicks();
		Sint32 m;
		if (jetzt < MeldAb) m = (Sint32)(MeldAb - jetzt);
		else if (jetzt < MeldBis + 2 * MeldBildMs) m = MeldBildMs;
		else { MeldBis = 0; m = 0; }
		if (m > 0 && (t == 0 || m < t)) t = m;
	}
	return t;
}

unsigned long WaitInputWakeups;
unsigned long WaitInputEvents;

static unsigned long mousetime = 1;
static int losgelassen = TRUE;

static unsigned long Rand;


/* Min max */

static int Max(int a, int b) {
    return a > b ? a : b;
}

static int Min(int a, int b) {
    return a < b ? a : b;
}

static int RcIntersect(SDL_Rect *ref_p1, SDL_Rect *ref_p2) {
#define p1 (*ref_p1)
#define p2 (*ref_p2)
    SDL_Rect r;

    r.x = Max(p2.x, p1.x);
    r.y = Max(p2.y, p1.y);
    r.w = Min(p2.x + p2.w, p1.x + p1.w);
    r.h = Min(p2.y + p2.h, p1.y + p1.h);
    r.w = r.w - r.x;
    r.h = r.h - r.y;
    p2  = r;
    return p2.w > 0 && p2.h > 0;
#undef p1
#undef p2
}

 /* Programmverwaltung ***********************************************/

void InitWorkstation(char *WinName) {
    extern int __argc; extern char **__argv;
    /* Das Arbeitsverzeichnis mit Schraegstrich. Es stand in 128 Bytes,
       und strcat(getcwd(cwd, 128), "/") schrieb ab 128 Zeichen nach NULL
       und bei genau 127 ein Byte hinter cwd (Review M8) -- ein Worktree
       liegt leicht darueber. PATH_MAX fasst jeden Pfad, den getcwd
       liefern kann, und den Schraegstrich dazu. */
    static char cwd[PATH_MAX + 2], cmd[PfadLaenge] = {};
    extern char *program_invocation_name;

    Name = program_invocation_name;
    Command = strncpy(cmd, __argc > 1 ? __argv[1] : "", sizeof cmd - 1);
    CommandSize = sizeof cmd;
    if (getcwd(cwd, sizeof cwd - 1) == NULL) {
        /* Ohne Arbeitsverzeichnis gilt das relative "./"; gesagt wird
           es trotzdem. */
        Error("Arbeitsverzeichnis nicht lesbar, benutze ./", 1);
        snprintf(cwd, sizeof cwd, ".");
    }
    strcat(cwd, "/");
    ActPath = cwd;

    if (!SDL_Init(SDL_INIT_AUDIO|SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL konnte nicht initialisiert werden: %s\n", SDL_GetError());
        exit(1);
    }

    InitGraphics();
    InitSound();

#ifndef __EMSCRIPTEN__
    type = 1;
#endif
    work.x = 0; work.y = 0; work.w = 640; work.h = 400;

    XOff = 0;
    YOff = 0;

    /* Ein zweiter Aufruf -- der zweite Spielstart, und viele Tests --
       benutzt Fenster und Renderer weiter, statt daneben neue anzulegen.
       Bis 2026-10-07 entstanden jedes Mal neue, die alten blieben liegen,
       und alles, was an den alten Renderer gebunden war, galt nicht mehr:
       das Renderziel der Komposition (SzeneZiel) liess sich nicht mehr
       setzen, ComposeFrame fiel still auf seinen Notweg, und das Fenster
       zeigte wieder den alten Schirm im Ganzen statt des Layouts. */
    if (window == NULL) {
        /* HASCS_FENSTER=BxH gibt die Groesse vor -- fuer Puppet und
           Playtest, die sonst nie ein breites Fenster saehen (PLAN-UI
           Schritt 7: "Puppet bekommt ... eine Fenstergroesse"). */
        int fw = 1280, fh = 800;
        const char *fg = getenv("HASCS_FENSTER");
        if (fg && (sscanf(fg, "%dx%d", &fw, &fh) != 2
                   || fw < 320 || fh < 200 || fw > 8192 || fh > 8192)) {
            fw = 1280; fh = 800;
        }
        /* Im Browser fuellt das Fenster die Seite und folgt ihr, in
           Geraetepixeln. Bis 2026-10-16 bestimmte CSS die Groesse der
           Leinwand, und bei hoher Pixeldichte (jedes Handy) zeichnete
           die Seite ein festes 1280x800 und schnitt es ab. */
        SDL_WindowFlags art = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef __EMSCRIPTEN__
        art |= SDL_WINDOW_FILL_DOCUMENT;
#endif
        window = SDL_CreateWindow(WinName, fw, fh, art);
        if (window == NULL) {
            fprintf(stderr, "Ich konnte kein Fenster öffnen: %s\n",
                    SDL_GetError());
            exit(1);
        }
        MassVomSystem();
    } else
        SDL_SetWindowTitle(window, WinName);

    if (renderer == NULL) {
#ifdef __EMSCRIPTEN__
        /* Ein Tiefenpuffer, den nichts benutzt, kostet am Handy Speicher
           und Bandbreite; SDL legt ihn sonst an (16 Bit). */
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
        /* ?alpha=0 auf der Seite: die Leinwand ohne Alphakanal. Ein
           Versuch fuer Vivaldi auf einer RX 9060 XT unter KDE, wo das Bild
           gezeichnet wird und schwarz bleibt (2026-10-23). */
        {
            const char *a = getenv("HASCS_GL_ALPHA");
            if (a && a[0] == '0') SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
        }
#endif
        renderer = SDL_CreateRenderer(window, NULL);
        if (renderer == NULL) {
            fprintf(stderr, "Renderer konnte nicht erstellt werden: %s\n",
                    SDL_GetError());
            exit(1);
        }
    }

    if (texture)
        SDL_DestroyTexture(texture);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888,
                                SDL_TEXTUREACCESS_STREAMING, 640, 400);
    if (texture == NULL) {
        fprintf(stderr, "Textur konnte nicht erstellt werden: %s\n",
                SDL_GetError());
        exit(1);
    }
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    /* Keine logische Groesse: gezeichnet wird in echten Fensterpixeln,
       und wohin was kommt, sagt das Layout (Layout.c). */

    /* Ein zweiter Aufruf gibt die alte Flaeche frei; nach
       UpgradeToColorResolution(3) waren das gut 9 MB je Start (Review
       N4). */
    if (ScreenMFDBAdr)
        SDL_DestroySurface(ScreenMFDBAdr);
    ScreenMFDBAdr = SDL_CreateSurface(640, 400, SDL_PIXELFORMAT_XRGB8888);

    snprintf(WName, sizeof WName, "%s", WinName);

    srand(time(NULL));
}

/**
 * Beendet das gesamte Programm.
 */
void ExitWorkstation(int result)
{
    FreeColorSprites();
    if (PicMFDBAdr)
        SDL_DestroySurface(PicMFDBAdr);
    if (BufferMFDBAdr)
        SDL_DestroySurface(BufferMFDBAdr);
    if (ScreenMFDBAdr)
        SDL_DestroySurface(ScreenMFDBAdr);
    if (MonoPalette)
        SDL_DestroyPalette(MonoPalette);
    MonoPalette = NULL;
    if (texture)
        SDL_DestroyTexture(texture);
    if (renderer)
        SDL_DestroyRenderer(renderer);
    if (window)
        SDL_DestroyWindow(window);
    atexit(SDL_Quit);
    exit(result);
}

void UpdateScaleMode(HASCSScaleMode mode)
{
    currentScaleMode = mode;
    if (texture)
        SDL_SetTextureScaleMode(texture,
            mode == HASCS_SCALE_LINEAR ? SDL_SCALEMODE_LINEAR
                                       : SDL_SCALEMODE_NEAREST);
}

HASCSScaleMode GetScaleMode(void)
{
    return currentScaleMode;
}

/* The colour scale is not stored, it is read back off the surface the
   renderer actually writes into. Anything that recreates that surface —
   InitWorkstation() at a plain 640x400, UpgradeToColorResolution() at
   640*scale — therefore changes the scale with it, and the two can never
   drift apart. They used to, and the colour path then indexed a 640x400
   surface as though it were 1920x1200. */
unsigned GetColorScale(void)
{
    if (!ScreenMFDBAdr || ScreenMFDBAdr->w < 640)
        return 1;
    return (unsigned)ScreenMFDBAdr->w / 640;
}

unsigned long GetBufferLen(void)
{
    return BufferLen;
}

unsigned GetScreenSurfaceWidth(void)
{
    return ScreenMFDBAdr ? (unsigned)ScreenMFDBAdr->w : 0;
}

unsigned GetScreenSurfaceHeight(void)
{
    return ScreenMFDBAdr ? (unsigned)ScreenMFDBAdr->h : 0;
}

void UpgradeToColorResolution(unsigned scale)
{
    if (scale <= 1) return;

    unsigned cw = 640 * scale, ch = 400 * scale;

    if (ScreenMFDBAdr)
        SDL_DestroySurface(ScreenMFDBAdr);
    ScreenMFDBAdr = SDL_CreateSurface(cw, ch, SDL_PIXELFORMAT_XRGB8888);
    if (!ScreenMFDBAdr) {
        /* SDL dummy video may fail to create large surfaces */
        fprintf(stderr, "UpgradeToColorResolution: surface creation failed, "
                "staying at mono\n");
        ScreenMFDBAdr = SDL_CreateSurface(640, 400, SDL_PIXELFORMAT_XRGB8888);
        return;   /* GetColorScale() now reports 1 again by itself */
    }

    if (texture)
        SDL_DestroyTexture(texture);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888,
                                SDL_TEXTUREACCESS_STREAMING, cw, ch);
    if (texture) {
        SDL_SetTextureScaleMode(texture,
            currentScaleMode == HASCS_SCALE_LINEAR ? SDL_SCALEMODE_LINEAR
                                                   : SDL_SCALEMODE_NEAREST);
    }

    printf("Upgraded to color resolution: %ux%u (scale=%u)\n", cw, ch, scale);
}

/**
 * Alloziert einen Speicherbereich von Bytes Größe im RAM und liefert
 * einen Pointer darauf zurück.
 */
void *Allocate(unsigned long Bytes) {
    return Bytes ? malloc(Bytes) : NULL;
}

/**
 * Liefert einen Pointer auf den HASCS-Systempuffer. Übergeben wird
 * die erwünschte Puffergröße in Bytes. Sollte der Systempuffer zu
 * klein sein, so wird er vergrößert. Dabei werden jedoch die
 * bisherigen Inhalte gelöscht.
 */
void *GetBuffer(unsigned long Bytes) {
#ifdef DEBUG_CACHE
    printf("GetBuffer: Bytes = %lu", Bytes);
#endif

    if (Bytes >= BufferLen) {
        BufferLen = Bytes + 1;
        if (BufferAdr != NULL) {
            free(BufferAdr);
            BufferAdr = NULL;
        }
        BufferAdr = malloc(BufferLen);
        if (BufferAdr == NULL)
            Error("Kein Speicher mehr frei!", -1);
        else if (((unsigned long)BufferAdr % 2) != 0)
            Error("Ungerade Pufferadresse!", -1);
    }
    BufferAdr[Bytes] = 0; // Endmarkierung
#ifdef DEBUG_CACHE
    printf("  BufferAdr = %p", BufferAdr);
    printf("\n");
#endif

    return BufferAdr;
}

/**
 * Liefert den index des Caches mit der übergebenen id. Gibt es keinen
 * Cache mit dieser id, so wird 0 zurückgegeben.
 */
static unsigned CacheGeneration;

void CacheNewGeneration(void)
{
	CacheGeneration++;
}

unsigned GetCache(unsigned id)
{
	unsigned i;

#ifdef DEBUG_CACHE
	printf("GetCache: id = %u", id);
#endif

	for (i = 1; i <= AnzCache; i++)
		if (id == Cache[i].CacheId
		 && Cache[i].CacheGeneration == CacheGeneration) {
			CacheCounter++;
			Cache[i].CacheUsed = CacheCounter;
#ifdef DEBUG_CACHE
			printf("  index = %u", i);
			printf("  buffer = %p", Cache[i].CacheBuffer);
			printf("  bytes = %i", Cache[i].CacheLength);
			printf("\n");
#endif

			return i;
		}
#ifdef DEBUG_CACHE
	printf("\n");
#endif
	return 0;
}

/**
 * Ein Cache wird gelöscht. Der übergebene Parameter ist der index,
 * nicht die id des Caches.
 */
void FreeCache(unsigned n)
{
	unsigned i;
	if (n == 0) { /* alles löschen */
		for (i = 1; i <= AnzCache; i++)
			free(Cache[i].CacheBuffer);
		AnzCache = 0;
	} else {
		free(Cache[n].CacheBuffer);
		for (i = n; i <= AnzCache - 1; i++)
			Cache[i] = Cache[i+1];
		--AnzCache;
	}
}

/**
 * Legt einen neuen Cache mit der ID id und der Größe Bytes an.
 * Liefert den index des neues Caches zurück.
 */
static unsigned LRUCache(void)
{
	unsigned i, j, Min;
	Min = UINT_MAX;
	j = 0;
	for (i = 1; i <= AnzCache; i++)
		if (Cache[i].CacheUsed <= Min) {
			j = i;
			Min = Cache[i].CacheUsed;
		}
	if (j != 0)
		return j;
	else
		Error("Kein Speicher mehr frei!", -1);

	return 0; // Der Rückgabewert wird vom Aufrufer (unten) gar nicht verwendet.
}

unsigned NewCache(unsigned id, unsigned long Bytes)
{
	unsigned i;
	void *adr;

#ifdef DEBUG_CACHE
	printf("NewCache: id = %u", id);
	printf("  Bytes = %lu", Bytes);
	printf("\n");
#endif

	i = GetCache(id);
	if (i != 0)
		FreeCache(i);
	adr = NULL;
	do {
		if (AnzCache < MaxCache)
			adr = malloc(Bytes);
		if (adr == NULL) {
			i = LRUCache();
			FreeCache(i);
		}
	} while (adr == NULL);
	++CacheCounter;
	++AnzCache;
	Cache[AnzCache].CacheId = id;
	Cache[AnzCache].CacheBuffer = adr;
	Cache[AnzCache].CacheLength = Bytes;
	Cache[AnzCache].CachePayload = 0;
	Cache[AnzCache].CacheUsed = CacheCounter;
	Cache[AnzCache].CacheGeneration = CacheGeneration;

	return AnzCache;
}

void Deallocate(void **ref_Ptr)
{
#define Ptr (*ref_Ptr)
	if (Ptr != NULL) {
		free(Ptr);
		Ptr = NULL;
	}
#undef Ptr
}

/**
 * Startet ein externes Programm. Wird momentan nur vom Editor
 * zum Starten eines externen Texteditors genutzt. IMHO brauchen wir
 * das nicht, da man heutzutage in einer Multitasking-Umgebung lebt,
 * in der man sich den Texteditor auch anderweitig starten kann.
 *
 * Ich ignoriere die Args, da sie nirgends in HASCS übergeben werden.
 */
int LoadAndRun(char *Prg, char *Arg)
{
	long result;
	char path[DateiPfadLaenge], file[DateiPfadLaenge];
	int ok;

	if (StrEqual(Prg, "EDITOR.PRG") || StrEqual(Prg, "HASCSSPR.PRG")
		|| StrEqual(Prg, "HASCSIII.PRG"))
	{
		SplitPath(Name, path, sizeof path, file, sizeof file);
		Concat(path, Prg, file, ok);
	} else
		Assign(Prg, file, ok);

	result = system(Prg);

	if (result < 0) {
		Concat("Programmstart nicht möglich: ",file, file, ok);
		Error(file, 1);
	}

	return result;
}

/* Bildschirmverwaltung *********************************************/

/**
 * Kopiert einen rechteckigen Bereich auf dem Bildschirmpuffer oder
 * zwischen Pic-Buffer und Bildschirmpuffer.
 */
void Copy(int direction, int sx, int sy, int width, int height, int dx, int dy)
{
	/* SDL_BlitSurface kann INDEX1MSB weder in sich selbst noch zwischen
	   zwei Flaechen kopieren; die Leinwaende rechnen bytebreit selbst
	   (Graphics.c), und auf der des offenen Fensters landet, was in
	   dessen Rechteck faellt. */
	if (direction == 4)       /* Pic -> Buffer */
		LeinwandKopieren((const unsigned char *)PicMFDBAdr->pixels,
		                 PicMFDBAdr->pitch, sx, sy, width, height, dx, dy);
	else                      /* Buffer -> Buffer */
		LeinwandKopieren(NULL, 0, sx, sy, width, height, dx, dy);

	/* Mark destination region as dirty so WaitInput redraws it */
	{
		unsigned tx1 = dx / KachelKante;
		unsigned ty1 = dy / KachelKante;
		unsigned tx2 = (dx + width - 1) / KachelKante;
		unsigned ty2 = (dy + height - 1) / KachelKante;
		if (tx2 >= RasterBreite) tx2 = RasterBreite - 1;
		if (ty2 >= RasterHoehe)  ty2 = RasterHoehe - 1;
		if (NewXMin > tx1) NewXMin = tx1;
		if (NewYMin > ty1) NewYMin = ty1;
		if (NewXMax < tx2) NewXMax = tx2;
		if (NewYMax < ty2) NewYMax = ty2;
	}
}

/* Return the shared monochrome palette, creating it on first call.
 * Atari ST convention: index 0 = white (paper), index 1 = black (ink). */
static SDL_Palette *GetMonoPalette(void)
{
	if (!MonoPalette) {
		MonoPalette = SDL_CreatePalette(2);
		if (MonoPalette) {
			SDL_Color bw[2] = {
				{255, 255, 255, 255}, /* index 0: white (paper) */
				{0, 0, 0, 255}       /* index 1: black (ink)   */
			};
			SDL_SetPaletteColors(MonoPalette, bw, 0, 2);
		}
	}
	return MonoPalette;
}

/**
 * Übergibt ein existierendes monochrome-Bitmap an die Verwaltung von
 * System.
 */
const unsigned char *BildPunkte(unsigned *w, unsigned *h, unsigned *pitch)
{
	if (!PicMFDBAdr) return NULL;
	*w = (unsigned)PicMFDBAdr->w;
	*h = (unsigned)PicMFDBAdr->h;
	*pitch = (unsigned)PicMFDBAdr->pitch;
	return (const unsigned char *)PicMFDBAdr->pixels;
}

void SetPicture(unsigned width, unsigned height, void *Picture)
{
	if (PicMFDBAdr)
		SDL_DestroySurface(PicMFDBAdr);

	PicMFDBAdr = SDL_CreateSurfaceFrom(width, height,
		SDL_PIXELFORMAT_INDEX1MSB, Picture, (width + 15)/16*16/8);
	SDL_SetSurfacePalette(PicMFDBAdr, GetMonoPalette());
}

/**
 * Übergibt ein existierendes monochrome-Bitmap als Puffer an die
 * Verwaltung von System.
 */
void SetBuffer(unsigned width, unsigned height, void *Buffer)
{
	unsigned pitch = width/8;

	if (BufferMFDBAdr)
		SDL_DestroySurface(BufferMFDBAdr);

	BufferMFDBAdr = SDL_CreateSurfaceFrom(width, height,
		SDL_PIXELFORMAT_INDEX1MSB, Buffer, pitch);
	SDL_SetSurfacePalette(BufferMFDBAdr, GetMonoPalette());
}


/* Speicherverwaltung ***********************************************/

int FileName(char *Pattern, char *Result, size_t ResultSize)
{
	int result;
	if (ResultSize > 0)
		Result[0] = '\0';   /* never hand back an unwritten buffer */
	if (StrEqual(LastFileName, Pattern)) {
		GlobCounter++;
		result = 0;
	} else {
		if (DTABuffer.gl_pathv)
			globfree(&DTABuffer);
		result = glob(Pattern, 0, NULL, &DTABuffer);
		GlobCounter = 0;
		if (strlen(Pattern) >= sizeof LastFileName)
			Error("Suchmuster zu lang!", -1);
		snprintf(LastFileName, sizeof LastFileName, "%s", Pattern);
	}
	if (!result) {
		char *sep;
		if (GlobCounter >= DTABuffer.gl_pathc)
			result = -1;
		else if ((sep = strrchr(DTABuffer.gl_pathv[GlobCounter],
					DIRSEPCHR)))
			snprintf(Result, ResultSize, "%s", sep + 1);
		else
			snprintf(Result, ResultSize, "%s",
				 DTABuffer.gl_pathv[GlobCounter]);
	}
	return result >= 0;
}

/**
 * Liefert die Größe einer Datei in Bytes zurück. Falls die Datei
 * nicht existiert, so wird 0 zurückgegeben.
 */
unsigned long FileLength(char *Filename)
{
	int result;

	result = stat(Filename, &StatBuf);

	FileError = result < 0;
	if (FileError) /* nicht gefunden */
		return 0;
	else
		return StatBuf.st_size;
}

/* Try to open a file case-insensitively.
 * Splits path into dir + basename, scans the directory for a
 * case-insensitive match, and opens the actual file.
 *
 * Das Verzeichnis darf so lang sein wie jeder Pfad der Engine
 * (DateiPfadLaenge, compat.h). Hier standen 512 Byte, und dahinter gab
 * die Suche still auf: das Grab unter einem langen Pfad fand "tomb.SPR"
 * nicht mehr, sobald es TOMB.SPR nachlud (2026-10-11). */
static int open_ci(const char *path)
{
	/* Find the last / to split dir from basename */
	const char *slash = strrchr(path, '/');
	if (!slash) return -1;

	int dirlen = slash - path;
	char dir[DateiPfadLaenge];
	if (dirlen >= (int)sizeof dir) return -1;
	memcpy(dir, path, dirlen);
	dir[dirlen] = '\0';

	const char *basename = slash + 1;

	DIR *d = opendir(dir);
	if (!d) return -1;

	struct dirent *e;
	while ((e = readdir(d)) != NULL) {
		if (strcasecmp(e->d_name, basename) == 0) {
			char resolved[DateiPfadLaenge + 256];
			snprintf(resolved, sizeof resolved, "%s/%s", dir, e->d_name);
			closedir(d);
			return open(resolved, 0);
		}
	}
	closedir(d);
	return -1;
}

int OpenFile(char *Name)
{
	int Handle;

	Handle = open(Name, 0);
	if (Handle < 0)
		Handle = open_ci(Name);
	FileError = Handle < 0;
	return Handle;
}

/* Was an einer offenen Datei geschieht -- lesen, schreiben, springen,
 * schliessen --, *setzt* FileError und loescht es nie.
 *
 * Kirchners Fassung wies zu (`FileError := Bytes # Count`,
 * HASCSIII/011195/HASCSSYS.I:444-488), und jeder gelungene Aufruf nach
 * einem misslungenen nahm den Fehler zurueck. Wer -- wie fast jeder
 * Aufrufer -- erst am Ende einer Folge nachsah, sah nichts: ein
 * Pruefsummenfehler im Kopf eines Levels verschwand im naechsten ReadFile,
 * ein Schreibfehler im CloseFile. Das Original kam damit aus, weil sein
 * ReadBlock bei falscher Pruefsumme das Programm beendete; der Port meldet
 * ihn, und dann muss die Meldung auch ankommen.
 *
 * Was eine Folge *beginnt* -- OpenFile, CreateFile, FileLength,
 * DeleteFile --, sagt weiter neu, wie es ausging: das ist die neue Frage,
 * und jeder dieser Aufrufer prueft gleich danach. */
void CloseFile(int Handle)
{
	if (close(Handle) < 0) FileError = TRUE;
}

void DeleteFile(char *Name)
{
	if (strchr(Name, '*') || strchr(Name, '?')) {
		/*
		 * Refused on purpose. The one caller that used to pass a pattern
		 * was DeleteLevels(), clearing a character's saved levels, and a
		 * wildcard delete on a save directory is one careless glob away
		 * from taking somebody's game with it: "NAME.???" matches
		 * NAME.txt and a directory called NAME.dir just as happily as
		 * NAME.001. DeleteLevels() enumerates the exact names the engine
		 * itself writes instead.
		 *
		 * (The remove() here was commented out for years, so nothing was
		 * ever deleted. It would not have worked either: the path came
		 * from FileName(), which returns the basename, so it would have
		 * gone at the current working directory rather than the one the
		 * pattern names.)
		 */
		FileError = TRUE;
		return;
	}
	FileError = remove(Name) < 0;
}

/**
 * Erzeugt eine neue Datei -- oder überschreibt eine
 * existierende. TODO: soll auch Pfade erzeugen, wenn die noch nicht
 * da sind.
 */
int CreateFile(char *Name)
{
	int Handle;
	char path[DateiPfadLaenge], file[DateiPfadLaenge];
	Handle = creat(Name, 0666);
	if (Handle < 0 && errno == ENOENT) { /* Path not found */
		SplitPath(Name, path, sizeof path, file, sizeof file);
		path[LENGTH(path)-1] = '\0';
		if (mkdir(path, 0777) < 0) {
		}
		Handle = creat(Name, 0666);
	}
	FileError = Handle < 0;
	return Handle;
}

void ReadFile(int Handle, unsigned long Bytes, void *Ptr)
{
	unsigned long Count;
	Count = read(Handle, Ptr, Bytes);
	if (Bytes != Count) FileError = TRUE;   /* sammeln, siehe CloseFile */
}

void WriteFile(int Handle, unsigned long Bytes, void *Ptr)
{
	unsigned long Count;
	Count = write(Handle, Ptr, Bytes);
	if (Bytes != Count) FileError = TRUE;   /* sammeln, siehe CloseFile */
}

void FileSeek(int Handle, unsigned long pos)
{
	unsigned long ret;
	ret = lseek(Handle, pos, SEEK_SET);
	if (ret != pos) FileError = TRUE;       /* sammeln, siehe CloseFile */
}

void RenameFile(char *s, char *d)
{
	rename(s, d);
}

#ifdef __EMSCRIPTEN__
/* Module.spielstaende sagt, wie es steht -- der Webtest wartet darauf,
   und ein Fehlerbericht aus der Konsole kann es lesen: geholt (die
   IndexedDB war lesbar), gesichert (so oft zurueckgeschrieben),
   laeuft/ausstehend (ein Schreiben ist unterwegs, ein weiteres wartet).
   Ein syncfs zur Zeit; wer waehrenddessen speichert, bekommt eins
   danach, damit das letzte Speichern nicht im laufenden untergeht. */
EM_ASYNC_JS(int, SpielstaendeHolenJS, (void), {
	var s = Module.spielstaende = { geholt: false, gesichert: 0,
	                                laeuft: false, ausstehend: false };
	/* Ohne IndexedDB gar nicht erst einhaengen: IDBFS bricht dann die
	   ganze Laufzeit ab (der Asyncify-Bau prueft es mit einer
	   Zusicherung), und die Seite stand still -- im privaten Fenster,
	   genau dort, wo der Spieler den Hinweis braucht (2026-10-18). */
	if (typeof indexedDB === 'undefined' || !indexedDB) {
		console.warn('Spielstaende: dieser Browser hat keine IndexedDB, sie gehen beim Schliessen verloren');
		return 0;
	}
	try {
		FS.mkdir('/spielstaende');
		FS.mount(IDBFS, {}, '/spielstaende');
	} catch (e) {
		console.warn('Spielstaende: /spielstaende nicht einhaengbar: ' + e);
		return 0;
	}
	s.sichern = function () {
		if (s.laeuft) { s.ausstehend = true; return; }
		s.laeuft = true;
		FS.syncfs(false, function (err) {
			s.laeuft = false;
			if (err) console.warn('Spielstaende: nicht gesichert: ' + err);
			else s.gesichert++;
			if (s.ausstehend) { s.ausstehend = false; s.sichern(); }
		});
	};
	/* Wer die Seite schliesst, waehrend ein Schreiben wartet. */
	addEventListener('pagehide', function () { s.sichern(); });
	await new Promise(function (fertig) {
		FS.syncfs(true, function (err) {
			if (err) console.warn('Spielstaende: IndexedDB nicht lesbar, sie gehen beim Neuladen verloren: ' + err);
			else s.geholt = true;
			fertig();
		});
	});
	return s.geholt ? 1 : 0;
});

EM_JS(void, SpielstaendeBewahrenJS, (void), {
	if (Module.spielstaende && Module.spielstaende.sichern)
		Module.spielstaende.sichern();
});

EM_ASYNC_JS(int, SpielDatenHolenJS, (const char *wurzel, const char *name), {
	var w = UTF8ToString(wurzel), n = UTF8ToString(name);
	var geholt = Module.spieleGeholt = Module.spieleGeholt || {};
	if (geholt[n]) return 1;
	/* Solange das Paket kommt, steht das Bild still: ein Hinweis
	   darueber, an <html> -- SDL raeumt die Kinder des body weg. */
	var hinweis = document.createElement('div');
	hinweis.id = 'spiellaedt';
	hinweis.textContent = 'Lade das Spiel \u2026';
	hinweis.style.cssText = 'position:fixed;left:50%;top:50%;transform:translate(-50%,-50%);'
		+ 'padding:0.8em 1.4em;background:#e9e1cf;color:#2a211b;border:2px solid #2a211b;'
		+ 'font:20px Georgia,serif;z-index:20;box-shadow:0 4px 18px rgba(0,0,0,0.4)';
	document.documentElement.appendChild(hinweis);
	Module.ladeHinweise = (Module.ladeHinweise || 0) + 1;
	try {
		var a = await fetch('spiele/' + encodeURIComponent(n) + '.json');
		var b = await fetch('spiele/' + encodeURIComponent(n) + '.dat');
		if (!a.ok || !b.ok) throw new Error('HTTP ' + a.status + '/' + b.status);
		var inhalt = await a.json(), liste = inhalt.dateien;
		var daten = new Uint8Array(await b.arrayBuffer());
		for (var i = 0; i < liste.length; i++) {
			var ziel = '/' + w + n + '/' + liste[i][0];
			FS.mkdirTree(ziel.substring(0, ziel.lastIndexOf('/')));
			FS.writeFile(ziel, daten.subarray(liste[i][1], liste[i][1] + liste[i][2]));
		}
		/* Die Ersatzbilder des Spiels (tools/web_pakete.py, 2026-10-21):
		   an ihrem eigenen Pfad unter /sprites, bevor ActivateGame sie
		   liest. Ein Bild, das zwei Spiele zeigen, steht danach einmal
		   da. */
		var bilder = inhalt.bilder || [];
		for (var k = 0; k < bilder.length; k++) {
			var bz = bilder[k][0];
			FS.mkdirTree(bz.substring(0, bz.lastIndexOf('/')));
			FS.writeFile(bz, daten.subarray(bilder[k][1], bilder[k][1] + bilder[k][2]));
		}
		geholt[n] = true;
		hinweis.remove();
		return 1;
	} catch (e) {
		hinweis.remove();
		console.error('Spiel ' + n + ' nicht geladen: ' + e);
		return 0;
	}
});

int SpielDatenHolen(const char *pfad, const char *name)
{
	/* Ein Paket je Verzeichnis unter games/: "Agent/AGENT" und
	   "Agent/KREH" teilen eines. */
	char wurzel[PfadLaenge], oben[256];
	size_t lp = strlen(pfad), ln = strlen(name), k;
	if (ln + 1 > lp || strncmp(pfad + lp - ln - 1, name, ln) != 0) return 0;
	snprintf(wurzel, sizeof wurzel, "%.*s", (int)(lp - ln - 1), pfad);
	for (k = 0; name[k] && name[k] != '/' && k + 1 < sizeof oben; k++) oben[k] = name[k];
	oben[k] = '\0';
	return SpielDatenHolenJS(wurzel, oben);
}

int SpielstaendeFluechtig;

EM_JS(void, WebSchrittJS, (const char *was), {
	var t = UTF8ToString(was);
	console.log('HASCS: ' + t);
	if (Module.schritt) Module.schritt(t);
});
EM_JS(void, WebErstesBildJS, (void), {
	console.log('HASCS: erstes Bild');
	if (Module.ersteBild) Module.ersteBild();
});
void WebSchritt(const char *was) { WebSchrittJS(was); }
/* Was in den ersten Bildern wirklich im Zeichenpuffer steht, gelesen,
   bevor der Browser das Bild uebernimmt -- und ob WebGL einen Fehler
   meldet. Ein Spieler sah in Vivaldi auf einer RX 9060 XT unter KDE nur
   Schwarz, waehrend die Engine "erstes Bild" meldete (Robert Virkus,
   2026-10-23): so trennt die Konsole "das Zeichnen misslingt" von "das
   Bild kommt nicht auf den Schirm". Fuenf Punkte, die ersten drei Bilder. */
EM_JS(void, WebBildPruefenJS, (unsigned nr), {
	try {
		var g = GLctx;
		if (!g) { console.log('HASCS: Bild ' + nr + ': kein GL-Kontext'); return; }
		var w = g.drawingBufferWidth, h = g.drawingBufferHeight, fehler = g.getError();
		var px = new Uint8Array(4), punkte = [[0.5, 0.5], [0.1, 0.1], [0.9, 0.1], [0.1, 0.9], [0.9, 0.9]], aus = [];
		var gebunden = g.getParameter(g.FRAMEBUFFER_BINDING);
		for (var i = 0; i < punkte.length; i++) {
			g.readPixels(Math.floor(punkte[i][0] * w), Math.floor(punkte[i][1] * h), 1, 1, g.RGBA, g.UNSIGNED_BYTE, px);
			aus.push(px[0] + ',' + px[1] + ',' + px[2] + ',' + px[3]);
		}
		var zeile = 'HASCS: Bild ' + nr + ': Puffer ' + w + 'x' + h + ', Leinwand '
		          + Module.canvas.width + 'x' + Module.canvas.height
		          + (gebunden ? ', Ziel gebunden' : '') + ', GL-Fehler ' + fehler + ' -> ' + g.getError()
		          + ', Pixel ' + aus.join(' ');
		if (nr === 0) {
			var a = g.getContextAttributes();
			zeile += ' | WebGL' + (typeof WebGL2RenderingContext !== 'undefined' && g instanceof WebGL2RenderingContext ? '2' : '1')
			       + ' alpha=' + a.alpha + ' premult=' + a.premultipliedAlpha + ' preserve=' + a.preserveDrawingBuffer
			       + ' aa=' + a.antialias + ' desync=' + a.desynchronized + ' verloren=' + g.isContextLost();
		}
		console.log(zeile);
	} catch (e) { console.warn('HASCS: Bild ' + nr + ' nicht pruefbar: ' + e); }
});
void WebErstesBild(void)
{
	static int gemeldet;
	if (!gemeldet) { gemeldet = 1; WebErstesBildJS(); }
}

void SpielstaendeHolen(void)
{
	SpielstaendeFluechtig = !SpielstaendeHolenJS();
	/* Wer die Variable selbst setzt (ein Test), behaelt sie. */
	setenv("HASCS_SAVE_DIR", "/spielstaende", 0);
}

void SpielstaendeBewahren(void)
{
	SpielstaendeBewahrenJS();
}
#else
int SpielDatenHolen(const char *pfad, const char *name)
{
	(void)pfad; (void)name;
	return 1;
}
int SpielstaendeFluechtig;
void SpielstaendeHolen(void) {}
void WebSchritt(const char *was) { (void)was; }
void WebErstesBild(void) {}
void SpielstaendeBewahren(void) {}
#endif

int BildschirmTastaturAn;

int TastePfeil;
int TasteUmschalt;
int TasteZiffernblock;

int StartImVollbild(int fensterVerlangt, int puppe, const char *fensterGroesse)
{
#ifdef __EMSCRIPTEN__
	(void)fensterVerlangt; (void)puppe; (void)fensterGroesse;
	return 0;
#else
	return !fensterVerlangt && !puppe
	    && !(fensterGroesse && fensterGroesse[0]);
#endif
}

/* Die Richtung einer Pfeiltaste als Bit: hoch 1, runter 2, links 4,
   rechts 8; 0 fuer jede andere Taste. */
static unsigned PfeilBit(SDL_Keycode k)
{
	switch (k) {
	case SDLK_UP:    return 1;
	case SDLK_DOWN:  return 2;
	case SDLK_LEFT:  return 4;
	case SDLK_RIGHT: return 8;
	default:         return 0;
	}
}

/* Die Richtungsziffer des Ziffernblocks fuer gedrueckte Pfeile, 0 fuer
   keine oder zwei entgegengesetzte. */
static char PfeilZiffer(unsigned bits)
{
	int dx = 0, dy = 0;
	if ((bits & 3) == 1) dy = -1;
	else if ((bits & 3) == 2) dy = 1;
	else if (bits & 3) return 0;
	if ((bits & 12) == 4) dx = -1;
	else if ((bits & 12) == 8) dx = 1;
	else if (bits & 12) return 0;
	if (!dx && !dy) return 0;
	return (char)('5' + dx - 3 * dy);
}

/* Wie lange nach einem Pfeil auf einen zweiten gewartet wird, der mit
   ihm einen Schraegschritt macht. Zwei "zugleich" gedrueckte Tasten
   kommen meist binnen 30 ms; 70 ms merkt beim Laufen niemand. */
#define PfeilFensterMs 70

/* Ein Pfeil wurde gedrueckt: die Richtung, die er meint. Ein zweiter
   Pfeil quer zu ihm, der schon gehalten wird oder gleich nachkommt, macht
   daraus einen Schritt schraeg -- und sein eigener Druck wird verbraucht,
   damit es ein Schritt bleibt (Lew Palm, 2026-10-26). Eine Wiederholung
   beim Halten fragt nur, was gehalten wird. Andere Ereignisse bleiben in
   der Schlange. */
static char PfeilRichtung(const SDL_KeyboardEvent *k)
{
	static const SDL_Scancode sc[4] = {
		SDL_SCANCODE_UP, SDL_SCANCODE_DOWN,
		SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT
	};
	unsigned bit = PfeilBit(k->key), gehalten = 0, i;
	const bool *zustand = SDL_GetKeyboardState(NULL);
	Uint64 bis;
	for (i = 0; i < 4; i++)
		if (zustand && zustand[sc[i]]) gehalten |= 1u << i;
	gehalten &= ~bit;
	/* Nur ein Pfeil quer zu diesem zaehlt mit. */
	gehalten &= (bit & 3) ? 12u : 3u;
	if (gehalten && PfeilZiffer(bit | gehalten)) {
		/* Der Zustand kennt schon, was in der Schlange noch kommt:
		   wurden beide zugleich gedrueckt, steht der Druck des
		   zweiten dort und waere ein zweiter Schritt. */
		SDL_Event n;
		if (SDL_PeepEvents(&n, 1, SDL_PEEKEVENT,
		                   SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN) > 0
		 && (PfeilBit(n.key.key) & gehalten) && !n.key.repeat)
			SDL_PeepEvents(&n, 1, SDL_GETEVENT,
			               SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN);
		return PfeilZiffer(bit | gehalten);
	}
	if (k->repeat) return PfeilZiffer(bit);
	bis = SDL_GetTicks() + PfeilFensterMs;
	for (;;) {
		SDL_Event n;
		SDL_PumpEvents();
		if (SDL_PeepEvents(&n, 1, SDL_PEEKEVENT,
		                   SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN) > 0) {
			unsigned b2 = PfeilBit(n.key.key);
			if (b2 && !(b2 & ((bit & 3) ? 3u : 12u))) {
				SDL_PeepEvents(&n, 1, SDL_GETEVENT,
				               SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN);
				return PfeilZiffer(bit | b2);
			}
			break;   /* eine andere Taste: sie gilt fuer sich */
		}
		if (SDL_GetTicks() >= bis) break;
		SDL_Delay(5);
	}
	return PfeilZiffer(bit);
}

/* Der Zoom des Spielers (LayoutZoomSetzen): neu gesetzt, und das Bild
   folgt. Die Welt zeigt mehr oder weniger Kacheln; den Sichtbereich
   passt der naechste Zug an (SichtFensterAnpassen). */
void ZoomUm(float faktor)
{
	LayoutZoomSetzen(LayoutZoom() * faktor);
	BildGeaendert();
}

#ifdef __EMSCRIPTEN__
EM_JS(void, ZiehenMitTasteJS, (int an), { Module.ziehenMitTaste = !!an; });
void ZiehenMitTaste(int an) { ZiehenMitTasteJS(an); }
#else
void ZiehenMitTaste(int an) { (void)an; }
#endif
static const WischZiel *Wischziel;
const WischZiel *WischenAngeboten(void) { return Wischziel; }
#ifndef __EMSCRIPTEN__
void WischenAnbieten(const WischZiel *ziel) { Wischziel = ziel; }
#endif

#ifdef __EMSCRIPTEN__
/* Womit zuletzt gezeigt wurde (web/shell.html): eine Maus (1) oder ein
   Finger oder Stift (0). Weckt die Engine, damit das Leuchten unter dem
   Zeiger kommt oder geht. */
EMSCRIPTEN_KEEPALIVE void WebMaus(int maus)
{
	SDL_Event ev;
	if ((maus != 0) == (MausZeigt != 0)) return;
	MausZeigt = maus != 0;
	if (!SDL_WasInit(SDL_INIT_VIDEO)) return;
	BildGeaendert();
	SDL_zero(ev);
	ev.type = SDL_EVENT_WINDOW_EXPOSED;
	ev.window.windowID = window ? SDL_GetWindowID(window) : 0;
	SDL_PushEvent(&ev);
}

/* Zwei Finger in der Seite (web/shell.html): der Zoom, den sie halten,
   und ein Ereignis, das die wartende Engine weckt und neu zeichnen
   laesst. */
/* Ein Gespraech oder die Spielwahl will gewischt werden: die Seite
   schickt dann die Pixel des Fingers statt Radschritten (web/shell.html,
   rad()). */
EM_JS(void, WischenAnbietenJS, (int an), { Module.wischen = !!an; });
void WischenAnbieten(const WischZiel *ziel)
{
	Wischziel = ziel;
	WischenAnbietenJS(ziel != NULL);
}

/* Ein Finger schiebt den Text: `pixel` Leinwandpixel nach unten. Der Text
   folgt ihm, ohne Nachgleiten, und die wartende Engine zeichnet neu --
   ein EXPOSED weckt sie, ohne dass das Warten endet. */
EMSCRIPTEN_KEEPALIVE void WebWischen(float pixel)
{
	SDL_Event ev;
	if (!Wischziel || !SDL_WasInit(SDL_INIT_VIDEO)) return;
	Wischziel->schieben(-pixel);
	BildGeaendert();
	SDL_zero(ev);
	ev.type = SDL_EVENT_WINDOW_EXPOSED;
	ev.window.windowID = window ? SDL_GetWindowID(window) : 0;
	SDL_PushEvent(&ev);
}
EMSCRIPTEN_KEEPALIVE float WebWischOben(void)
{
	return Wischziel && Wischziel->oben ? Wischziel->oben() : -1.0f;
}
EMSCRIPTEN_KEEPALIVE float WebWischZeile(void)
{
	return Wischziel && Wischziel->zeile ? Wischziel->zeile() : 0.0f;
}

EMSCRIPTEN_KEEPALIVE void WebZoom(float zoom)
{
	SDL_Event ev;
	LayoutZoomSetzen(zoom);
	if (!SDL_WasInit(SDL_INIT_VIDEO)) return;   /* vor dem Fenster: gemerkt */
	BildGeaendert();
	SDL_zero(ev);
	ev.type = SDL_EVENT_WINDOW_EXPOSED;
	ev.window.windowID = window ? SDL_GetWindowID(window) : 0;
	SDL_PushEvent(&ev);
}
#endif

/* Wie gross ein Punkt ist und ob ein Finger tippt, fuer die Mindestmasse
   des Layouts (LayoutMassSetzen). SDL sagt den Punkt: Pixeldichte mal
   die Skalierung, die der Spieler im System gewaehlt hat -- im Browser
   devicePixelRatio, Zoom eingerechnet. Ob ein Finger tippt, sagt dort
   der Browser (pointer: coarse); am Desktop zaehlt die Maus.
   HASCS_PUNKT und HASCS_FINGER setzen beides von Hand: so spielt Puppet
   am Desktop ein Handy, und die Tests schalten mit HASCS_PUNKT=0 die
   Mindestmasse ab. Gefragt wird, wenn das Fenster entsteht und wenn es
   auf einen Schirm mit anderer Skalierung wandert. */
static void MassVomSystem(void)
{
	const char *p = getenv("HASCS_PUNKT"), *f = getenv("HASCS_FINGER");
	float punkt = window ? SDL_GetWindowDisplayScale(window) : 1.0f;
	int finger = 0;
#ifdef __EMSCRIPTEN__
	finger = EM_ASM_INT({
		return window.matchMedia && matchMedia('(pointer: coarse)').matches ? 1 : 0;
	});
#endif
	if (p) punkt = (float)atof(p);
	if (f) finger = atoi(f) != 0;
	if (punkt < 0.0f) punkt = 0.0f;
	LayoutMassSetzen(punkt, finger);
}

#ifdef __EMSCRIPTEN__
EM_JS(void, BildschirmTastaturJS, (int an), {
	if (Module.tastatur) Module.tastatur(an);
});

/* Wo die Eingabezeile steht (Anzeige.h, EingabeZeileOrt), in Pixeln der
   Leinwand; null, wenn die Seite es nicht weiss -- dann oeffnet jedes
   Tippen die Tastatur, wie bisher. */
EM_JS(void, EingabeZeileJS, (int gilt, float x, float y, float w, float h), {
	Module.tastaturFeld = gilt ? [x, y, w, h] : null;
});

/* Zwei Finger auf der Karte (web/shell.html): sie zoomt um die Mitte
   zwischen ihnen, wie mit dem Rad -- `rasten` sind Rastungen, auch
   Bruchteile, (x, y) die Mitte in Punkten der Seite. Die Welt behaelt
   ihren Zoom. */
EMSCRIPTEN_KEEPALIVE void WebKarteZoom(float rasten, float x, float y)
{
	SDL_Event ev;
	SDL_zero(ev);
	ev.type = SDL_EVENT_MOUSE_WHEEL;
	ev.wheel.y = rasten;
	ev.wheel.mouse_x = x;
	ev.wheel.mouse_y = y;
	ev.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
	ev.wheel.windowID = window ? SDL_GetWindowID(window) : 0;
	SDL_PushEvent(&ev);
}

/* Die Zurueck-Geste der Seite (web/shell.html): die Zurueck-Taste. */
EMSCRIPTEN_KEEPALIVE void WebZurueck(void)
{
	SDL_Event ev;
	SDL_zero(ev);
	ev.type = SDL_EVENT_KEY_DOWN;
	ev.key.key = SDLK_AC_BACK;
	ev.key.down = true;
	ev.key.windowID = window ? SDL_GetWindowID(window) : 0;
	SDL_PushEvent(&ev);
}

/* Ein Zeichen vom Eingabeelement der Seite, als Tastendruck -- dieselbe
   Gestalt, die SDL einem echten gibt: der Codepoint als Taste. */
EMSCRIPTEN_KEEPALIVE void WebZeichen(unsigned cp)
{
	SDL_Event ev;
	SDL_zero(ev);
	ev.type = SDL_EVENT_KEY_DOWN;
	ev.key.key = cp;
	ev.key.down = true;
	ev.key.windowID = window ? SDL_GetWindowID(window) : 0;
	SDL_PushEvent(&ev);
}
#endif

void BildschirmTastatur(int an)
{
	BildschirmTastaturAn = an;
	LayoutTastaturSetzen(an);
	BildGeaendert();          /* die Seite gehoert dem Fenster, oder nicht mehr */
#ifdef __EMSCRIPTEN__
	BildschirmTastaturJS(an);
#endif
}

void FensterPixel(int *w, int *h)
{
	*w = *h = 0;
	if (renderer)
		SDL_GetRenderOutputSize(renderer, w, h);
}

/* SDL 3 file dialog callback state */
static struct {
    int done;
    char result_path[PATH_MAX];
} FileDialogState;

static void FileDialogCallback(void *userdata, const char * const *filelist, int filter)
{
    (void)userdata; (void)filter;
    FileDialogState.result_path[0] = '\0';
    if (filelist && *filelist) {
        /* Gekuerzt hiesse: eine andere Datei. Dann lieber keine. */
        if (snprintf(FileDialogState.result_path,
                     sizeof FileDialogState.result_path, "%s", *filelist)
            >= (int)sizeof FileDialogState.result_path) {
            fprintf(stderr, "Dateiauswahl: Pfad zu lang: %s\n", *filelist);
            FileDialogState.result_path[0] = '\0';
        }
    }
    FileDialogState.done = 1;
}

/* Wo die naechste Auswahl beginnt: der Ordner der letzten. */
static char AuswahlOrdner[DateiPfadLaenge];

/* Ein Dialog von SDL3 antwortet ueber seinen Rueckruf; bis dahin wartet
   das Spiel, wie es das an jeder anderen Stelle tut. */
static void DateiDialogAbwarten(void)
{
    while (!FileDialogState.done) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev))
            ; /* drain events */
        SDL_Delay(50);
    }
}

/* Bis 2026-10-09 (Review N5) legte das hier den Ordner aus dem
   Systemdialog (bis 255 Zeichen) per strcpy in ActPath (128 Bytes), den
   Dateinamen in die 21-Byte-Felder des Editors, und wechselte dann mit
   chdir das Arbeitsverzeichnis: alles Relative danach -- sprites/,
   games/, die Schrift -- suchte im Ordner des Levels. Jetzt bekommt der
   Aufrufer den ganzen Pfad, wenn er passt, und sonst nichts. */
int DateiAuswahlUebernehmen(const char *ergebnis, char *file, size_t groesse)
{
    char name[256];
    if (strlen(ergebnis) >= groesse) {
        fprintf(stderr, "Dateiauswahl: Pfad zu lang (%zu Zeichen, Platz fuer %zu): %s\n",
                strlen(ergebnis), groesse - 1, ergebnis);
        return FALSE;
    }
    snprintf(file, groesse, "%s", ergebnis);
    SplitPath(ergebnis, AuswahlOrdner, sizeof AuswahlOrdner, name, sizeof name);
    return TRUE;
}

int SelectFile(char *msg, char *path, char *file, size_t groesse) {
    (void)msg; /* SDL_ShowOpenFileDialog title comes from OS */

    SDL_DialogFileFilter filters[] = {
        { "All Files", "*" }
    };

    FileDialogState.done = 0;
    FileDialogState.result_path[0] = '\0';

    SDL_ShowOpenFileDialog(FileDialogCallback, NULL, window, filters, 1,
                           AuswahlOrdner[0] ? AuswahlOrdner : ActPath, false);

    DateiDialogAbwarten();

    if (FileDialogState.result_path[0] != '\0')
        return DateiAuswahlUebernehmen(FileDialogState.result_path, file, groesse);
    return FALSE;
}

/* Spielstaende als Datei (Austausch.c; Lew Palm, 2026-10-15): am Desktop
   die Dateidialoge von SDL3, im Browser Download und Dateiauswahl. Mit
   HASCS_AUSTAUSCH=<ordner> geht beides ohne Dialog in diesen Ordner --
   fuer die Puppe und make playtest, die keinen Dialog bedienen. */
static const char *AustauschOrdner(void)
{
	const char *d = getenv("HASCS_AUSTAUSCH");
	return d && *d ? d : NULL;
}

static void *GanzLesen(const char *pfad, size_t *laenge)
{
	FILE *f = fopen(pfad, "rb");
	long l;
	void *b = NULL;
	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (l = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0) {
		b = malloc(l ? (size_t)l : 1);
		if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
		if (b) *laenge = (size_t)l;
	}
	fclose(f);
	return b;
}

static int GanzSchreiben(const char *pfad, const void *b, size_t l)
{
	FILE *f = fopen(pfad, "wb");
	int ok;
	if (!f) return 0;
	ok = fwrite(b, 1, l, f) == l;
	if (fclose(f) != 0) ok = 0;
	return ok;
}

#ifdef __EMSCRIPTEN__
EM_JS(void, DateiAnbietenJS, (const char *name, const void *daten, size_t laenge), {
	var n = UTF8ToString(name);
	var b = new Blob([HEAPU8.slice(daten, daten + laenge)], { type: 'application/zip' });
	var u = URL.createObjectURL(b), a = document.createElement('a');
	a.href = u; a.download = n; a.style.display = 'none';
	document.documentElement.appendChild(a);
	a.click();
	a.remove();
	setTimeout(function () { URL.revokeObjectURL(u); }, 60000);
	Module.letzterExport = { name: n, groesse: laenge };
});

/* Die Dateiauswahl der Seite: ein unsichtbares <input type=file>. Der
   Browser oeffnet sie nur kurz nach einer Beruehrung -- wie das Vollbild;
   wer "Importieren" tippt, hat eben beruehrt. Kommt nichts (abgebrochen),
   ist das Ergebnis 0. Die Datei landet im Dateisystem der Seite. */
EM_ASYNC_JS(int, DateiHolenJS, (const char *ziel), {
	var z = UTF8ToString(ziel);
	var e = document.createElement('input');
	e.type = 'file'; e.accept = '.hascs4save,.zip';
	e.style.display = 'none';
	document.documentElement.appendChild(e);
	var datei = await new Promise(function (fertig) {
		e.addEventListener('change', function () { fertig(e.files && e.files[0]); });
		e.addEventListener('cancel', function () { fertig(null); });
		e.click();
	});
	e.remove();
	if (!datei) return 0;
	FS.writeFile(z, new Uint8Array(await datei.arrayBuffer()));
	return 1;
});
#endif

int DateiAnbieten(const char *name, const void *daten, size_t laenge, char *ort, size_t n)
{
	char pfad[DateiPfadLaenge];
	const char *d = AustauschOrdner();
	if (ort && n) ort[0] = '\0';
	if (d) {
		if (snprintf(pfad, sizeof pfad, "%s/%s", d, name) >= (int)sizeof pfad) return 0;
	} else {
#ifdef __EMSCRIPTEN__
		DateiAnbietenJS(name, daten, laenge);
		if (ort && n) snprintf(ort, n, "%s", name);
		return 1;
#else
		SDL_DialogFileFilter filter[] = { { "HASCS IV", "hascs4save" } };
		const char *heim = getenv("HOME");
		char vorschlag[DateiPfadLaenge];
		/* Passt der Ordner nicht dazu, schlaegt der Dialog nur den
		   Namen vor -- nie einen gekuerzten Ordner. */
		if (snprintf(vorschlag, sizeof vorschlag, "%s%s%s",
		             AuswahlOrdner[0] ? AuswahlOrdner : (heim ? heim : "."),
		             AuswahlOrdner[0] ? "" : "/", name) >= (int)sizeof vorschlag)
			snprintf(vorschlag, sizeof vorschlag, "%.255s", name);
		FileDialogState.done = 0;
		FileDialogState.result_path[0] = '\0';
		SDL_ShowSaveFileDialog(FileDialogCallback, NULL, window, filter, 1, vorschlag);
		DateiDialogAbwarten();
		if (!FileDialogState.result_path[0]) return 0;   /* abgebrochen */
		if (snprintf(pfad, sizeof pfad, "%s", FileDialogState.result_path) >= (int)sizeof pfad)
			return 0;
#endif
	}
	if (!GanzSchreiben(pfad, daten, laenge)) return 0;
	if (ort && n) snprintf(ort, n, "%s", pfad);
	return 1;
}

void *DateiHolen(size_t *laenge)
{
	char pfad[DateiPfadLaenge];
	const char *d = AustauschOrdner();
	*laenge = 0;
	if (d) {
		/* Die juengste, nach ihrer Zeit -- nicht nach dem Namen: der
		   beginnt mit dem Spiel, und das Alphabet nahm Das Grab. */
		DIR *o = opendir(d);
		struct dirent *e;
		struct stat st;
		char best[256] = "";
		time_t zeit = 0;
		if (!o) return NULL;
		while ((e = readdir(o)) != NULL) {
			size_t l = strlen(e->d_name);
			if (l <= 11 || l >= sizeof best
			 || strcmp(e->d_name + l - 11, ".hascs4save") != 0) continue;
			if (snprintf(pfad, sizeof pfad, "%s/%s", d, e->d_name) >= (int)sizeof pfad
			 || stat(pfad, &st) != 0) continue;
			if (!best[0] || st.st_mtime >= zeit) {
				zeit = st.st_mtime;
				snprintf(best, sizeof best, "%s", e->d_name);
			}
		}
		closedir(o);
		if (!best[0]) return NULL;
		if (snprintf(pfad, sizeof pfad, "%s/%s", d, best) >= (int)sizeof pfad) return NULL;
		return GanzLesen(pfad, laenge);
	}
#ifdef __EMSCRIPTEN__
	{
		void *b;
		if (!DateiHolenJS("/tmp/import.hascs4save")) return NULL;
		b = GanzLesen("/tmp/import.hascs4save", laenge);
		remove("/tmp/import.hascs4save");
		return b;
	}
#else
	{
		SDL_DialogFileFilter filter[] = { { "HASCS IV", "hascs4save" } };
		FileDialogState.done = 0;
		FileDialogState.result_path[0] = '\0';
		SDL_ShowOpenFileDialog(FileDialogCallback, NULL, window, filter, 1,
		                       AuswahlOrdner[0] ? AuswahlOrdner : getenv("HOME"), false);
		DateiDialogAbwarten();
		if (!FileDialogState.result_path[0]) return NULL;
		if (!DateiAuswahlUebernehmen(FileDialogState.result_path, pfad, sizeof pfad)) return NULL;
		return GanzLesen(pfad, laenge);
	}
#endif
}

/* Die Umrechnung Unicode -> Atari steht jetzt in Charset.c
   (AtariByteFor). Hier stand eine zweite, kuerzere Fassung. */

/* Decode first UTF-8 character from string, return Unicode codepoint.
 * Sets *len to the number of bytes consumed. Returns 0 on error. */
static unsigned utf8_decode(const char *s, unsigned *len)
{
	unsigned char c = (unsigned char)s[0];
	if (c < 0x80) {
		*len = 1;
		return c;
	} else if ((c & 0xE0) == 0xC0) {
		if (((unsigned char)s[1] & 0xC0) != 0x80) { *len = 1; return 0; }
		*len = 2;
		return ((c & 0x1F) << 6) | ((unsigned char)s[1] & 0x3F);
	} else if ((c & 0xF0) == 0xE0) {
		if (((unsigned char)s[1] & 0xC0) != 0x80 ||
		    ((unsigned char)s[2] & 0xC0) != 0x80) { *len = 1; return 0; }
		*len = 3;
		return ((c & 0x0F) << 12) | (((unsigned char)s[1] & 0x3F) << 6)
			| ((unsigned char)s[2] & 0x3F);
	}
	*len = 1;
	return 0;
}

/* Eingaberoutinen **************************************************/

unsigned WaitInputTestLimitMs;
int WaitInputOhneBild;

/* Der Codepoint des letzten Tastendrucks, 0 fuer reines ASCII.
   Daneben, weil WaitInput ein Byte liefert und achtundzwanzig
   Aufrufstellen daran haengen. */
unsigned WaitInputCodepoint;

/* Der Weg eines Bildes auf den Schirm, in drei Stuecken.
 *
 * DrawFrameRect expandiert die Mono-Flaeche nach XRGB und legt die
 * Farbsprites darueber; ComposeFrame macht daraus Textur plus Kachelebene;
 * ShowFrame zeigt vor. Alle drei standen als Schwanz einer verschachtelten
 * Funktion in WaitInput, und das hiess: kein Test konnte ein Bild erzeugen,
 * und keiner konnte fragen, ob ueberhaupt eines vorgezeigt wird. Das Zweite
 * ist teuer geworden -- beim Herausloesen ging genau das Vorzeigen
 * verloren, und alle neun Suiten blieben gruen, waehrend das Fenster leer
 * war.
 *
 * Dass die Weltflaeche zweimal gemalt wird -- einmal beim Expandieren der
 * Mono-Flaeche, einmal als Kacheln -- ist Absicht fuer diesen Schritt: das
 * Ergebnis muss identisch sein, und solange es das ist, kostet es nur Zeit,
 * keine Richtigkeit. Das Sparen kommt danach.
 */
/* Den Text in der Zielaufloesung ueber das expandierte Bild legen.
 *
 * Der Bildaufbau blaest jedes Ein-Bit-Pixel zu einem Klotz von cs mal cs
 * auf; fuer Flaechen und Sprites ist das richtig, fuer Schrift sieht es
 * aus wie Schrift unter der Lupe. Hier wird jede Textzelle neu gesetzt --
 * dieselbe Schrift, in der Groesse, die der Schirm wirklich hat, mit
 * Graustufen statt einem Bit.
 *
 * Vorder- und Hintergrund kommen aus dem Mono-Bild selbst: die Ecke der
 * Zelle ist der Hintergrund. Damit stimmt auch invertierter Text, ohne
 * dass diese Schicht wissen muss, wer ihn invertiert hat.
 *
 * Sie steht hier und nicht in DrawFrameRect, weil es zwei Wege zum Bild
 * gibt: den auf den Schirm und den in Puppets PNG. Dass der zweite den
 * ersten nicht kennt, hat schon einmal ein fehlendes Vorzeigen verdeckt
 * (Pitfall 33) -- und diesmal einen Fix, der auf dem Schirm wirkte und
 * im Screenshot nicht. */
void TextHiResUeberlagern(uint32_t *dst, unsigned dstW, unsigned dstH,
                          unsigned cs, unsigned x0, unsigned y0,
                          unsigned x1, unsigned y1)
{
	const unsigned *tm;
	unsigned zx0, zy0, zx1, zy1, zx, zy;

	if (!dst || cs == 0 || !FontAktiv() || !NeueGrafik) return;
	tm = GetTextMap();
	zx0 = x0 / ZeichenBreite; zy0 = y0 / ZeichenHoehe;
	zx1 = (x1 + ZeichenBreite - 1) / ZeichenBreite;
	zy1 = (y1 + ZeichenHoehe - 1) / ZeichenHoehe;
	if (zx1 > TextRasterBreite) zx1 = TextRasterBreite;
	if (zy1 > TextRasterHoehe)  zy1 = TextRasterHoehe;

	for (zy = zy0; zy < zy1; zy++)
	for (zx = zx0; zx < zx1; zx++) {
		/* Die Schrittweite ist die Hoehe der Ebene, nicht 25:
		   GetTextMap liefert sie spaltenweise, und eine hier
		   eingetragene Zahl verrechnete sich bei einer
		   Layoutaenderung still. */
		unsigned cp = tm[zx * TextRasterHoehe + zy];
		const unsigned char *g;
		unsigned gw, gh, px, py;
		uint32_t vg, hg;
		/* Das 8x16-Bitmuster, das diese Zelle im Mono-Bild geschrieben
		   hat -- eine Kopie, weil GlyphFor einen statischen Puffer
		   zurueckgeben darf. */
		unsigned char alt[16];

		if (cp == 0 || cp == ' ') continue;
		g = FontGlyphHiRes(cp, cs, &gw, &gh);
		if (!g) continue;
		{   /* Ist die Zelle umgedreht? Das sagt die Zelle selbst
		       (InvertFeld). Erst riet diese Stelle aus dem Eckpixel --
		       DOutlineBar zieht seine Linie genau dort durch, und der
		       "weiter..."-Knopf der Charaktererschaffung kam mit
		       schwarzem Grund heraus --, dann aus dem Vergleich mit
		       dem Negativ des Zeichens, bis 2026-10-11. */
			int tinte = SchirmLeinwand()->umgedreht[zx * TextRasterHoehe + zy];
			memcpy(alt, GlyphFor(cp), 16);
			hg = tinte ? 0xFF000000u : 0xFFFFFFFFu;
			vg = tinte ? 0xFFFFFFFFu : 0xFF000000u;
		}
		/* Nur das alte Zeichen wird ersetzt, nicht die ganze Zelle.
		   Was hier sonst noch Tinte traegt, hat jemand anderes gemalt
		   -- die Liste der Spielstaende zieht ihre Rahmen quer durch
		   die Textzellen, und ein Neusetzen des ganzen Feldes hat sie
		   ausradiert. Also: wo das alte Glyph war, kommt der Grund der
		   Zelle hin, ueberall sonst bleibt das Zielbild stehen, und
		   darueber liegt das neue Zeichen. */
		for (py = 0; py < gh; py++) {
			unsigned dy = zy * 16 * cs + py;
			unsigned qy = py / cs;               /* Zeile im alten Glyph */
			if (dy >= dstH) break;
			for (px = 0; px < gw; px++) {
				unsigned dx = zx * 8 * cs + px;
				unsigned a = g[py * gw + px];
				unsigned qx = px / cs;
				uint32_t grund;
				if (dx >= dstW) break;
				grund = (qy < 16 && qx < 8
				         && ((alt[qy] >> (7 - qx)) & 1))
				      ? hg : dst[dy*dstW+dx];
				if (a == 0)        { dst[dy*dstW+dx] = grund; continue; }
				if (a >= 255)      { dst[dy*dstW+dx] = vg; continue; }
				{
					unsigned vr=(vg>>16)&255, vgn=(vg>>8)&255, vb=vg&255;
					unsigned hr=(grund>>16)&255, hgn=(grund>>8)&255, hb=grund&255;
					unsigned rr=(vr*a + hr*(255-a))/255;
					unsigned gg=(vgn*a + hgn*(255-a))/255;
					unsigned bb=(vb*a + hb*(255-a))/255;
					dst[dy*dstW+dx] = 0xFF000000u|(rr<<16)|(gg<<8)|bb;
				}
			}
		}
	}
}

/* Hat sich die Mono-/Farbflaeche seit dem letzten Hochladen geaendert?
   Nur DrawFrameRect schreibt hinein. */
static int SchirmSchmutzig = 1;

/* Ist (tx,ty) eine Bodenkachel der Welt -- ein Feldbild auf der
 * Weltflaeche, und kein Fenster darueber? Sichtkachel (x,y) steht auf
 * Schirmkachel (x+1,y+1). */
static int BodenDerWelt(int bank, unsigned tx, unsigned ty)
{
	unsigned x1, y1, x2, y2;
	if (bank != 0) return 0;
	if (tx < 1 || ty < 1 || tx > MaxSichtmal2 + 1 || ty > MaxSichtmal2 + 1)
		return 0;
	if (FensterOffen(&x1, &y1, &x2, &y2)
	 && tx >= x1 && tx <= x2 && ty >= y1 && ty <= y2)
		return 0;
	return 1;
}

/* Die neue Darstellung oder Kirchners Original, auf einen Tastendruck
 * (Lew Palm, 2026-10-07): Kachel-Renderer, Ersatzbilder und Schrift
 * schalten zusammen. Unskaliert heisst: jedes Originalpixel als Block,
 * die logische Aufloesung bleibt dieselbe. */
void GrafikUmschalten(void)
{
	/* Die Kachelebene bleibt: sie zeichnet dann Kirchners Bilder
	   (SceneRender.c, KirchnerWeltZeichnen). */
	SchriftQuelleWechseln(!NeueGrafik);
}

static void DrawFrameRect(SDL_Rect frame)
{
	SchirmSchmutzig = 1;
	BildStand++;
	SDL_Rect r, s;
	unsigned cs;

	if (!ScreenMFDBAdr || !BufferMFDBAdr) return;
	cs = GetColorScale();

	r.x = r.y = 0;
	r.w = 640;
	r.h = 400;

	if (RcIntersect(&frame, &r)) {
		if (cs <= 1 || !HasColorSprites) {
			/* Monochrome path: unchanged */
			s.x = r.x - work.x + XOff;
			s.y = r.y - work.y + YOff;
			s.w = r.w; s.h = r.h;
			s.w += s.x-(s.x/8*8);
			s.x /= 8;
			SDL_BlitSurface(BufferMFDBAdr, &s,
			                ScreenMFDBAdr, &r);
		} else {
			/* Color path: expand mono + overlay sprites */
			unsigned pitch = ScreenMFDBAdr->pitch;
			uint32_t *dst = (uint32_t *)ScreenMFDBAdr->pixels;
			unsigned dstW = pitch / 4;

			/* Pass 1: expand monochrome to scaled XRGB */
			for (int py = r.y; py < r.y + r.h; py++) {
				for (int px = r.x; px < r.x + r.w; px++) {
					/* Read 1-bit pixel from Bildschirm */
					unsigned wi = (unsigned)py * 40 + (unsigned)px / 16;
					unsigned bit = 15 - (px % 16);
					uint16_t word = ntohs(GetBildschirmWord(wi));
					uint32_t color = (word >> bit) & 1
						? 0xFF000000  /* ink: black */
						: 0xFFFFFFFF; /* paper: white */
					/* Write scale×scale block */
					for (unsigned sy = 0; sy < cs; sy++)
						for (unsigned sx = 0; sx < cs; sx++)
							dst[(py*cs+sy)*dstW + px*cs+sx] = color;
				}
			}

			/* Pass 2: overlay color sprites on dirty tiles */
			unsigned tx0 = r.x / 16;
			unsigned ty0 = r.y / 16;
			unsigned tx1 = (r.x + r.w - 1) / 16;
			unsigned ty1 = (r.y + r.h - 1) / 16;
			if (tx1 >= 40) tx1 = 39;
			if (ty1 >= 25) ty1 = 24;

			for (unsigned ty = ty0; ty <= ty1; ty++) {
				for (unsigned tx = tx0; tx <= tx1; tx++) {
					TileInfo *ti = &((TileInfo(*)[25])GetTileMap())[tx][ty];
					if (ti->bank < 0) continue;
					ColorSpriteEntry *csp = ErsatzbildAufAltemSchirm(ti->bank, ti->index);
					if (!csp) continue;

					/* Erst das Papier, dann das Ersatzbild.
					   Pass 1 hat Kirchners Pixel gemalt, und wo
					   das neue Bild durchsichtig ist, schien
					   seine Tinte durch -- im Rucksack standen
					   die Gegenstaende in schwarzen Schatten
					   (Lew Palm, 2026-10-07). Papier ist weiss,
					   ausser die Kachel steht umgedreht: dann
					   stimmt der Bildspeicher mit dem Sprite
					   nicht ueberein, sondern mit dessen
					   Gegenteil.

					   Nur eine Bodenkachel der Welt behaelt
					   Kirchners Bild als Grund, genau wie im
					   Kachel-Renderer (DrawArtLage): dort ist
					   es der Boden, nicht ein Schatten. */
					if (!BodenDerWelt(ti->bank, tx, ty)) {
						const SpriteType *msp = NULL;
						unsigned row, gleich = 0, anders = 0, fy, fx;
						uint32_t papier = 0xFFFFFFFF;
						switch (ti->bank) {
						case 0: msp = SpriteInBank(FelderSprite, (unsigned)ti->index); break;
						case 1: msp = SpriteInBank(MonsterSprite, (unsigned)ti->index); break;
						case 2: msp = SpriteInBank(SystemSprite, (unsigned)ti->index); break;
						case 3: msp = SpriteInBank(GegenSprite, (unsigned)ti->index); break;
						}
						if (msp) {
							for (row = 0; row < 16; row++) {
								uint16_t w = ntohs(GetBildschirmWord((ty * 16 + row) * 40 + tx));
								uint16_t sw = (*msp)[row];
								gleich += (w == sw);
								anders += (w == (uint16_t)~sw);
							}
							if (anders > gleich) papier = 0xFF000000;
						}
						for (fy = ty * 16 * cs; fy < (ty + 1) * 16 * cs && fy < (unsigned)(400 * cs); fy++)
							for (fx = tx * 16 * cs; fx < (tx + 1) * 16 * cs && fx < dstW; fx++)
								dst[fy * dstW + fx] = papier;
					}

					unsigned sw = csp->w, sh = csp->h;
					uint8_t *rgba = csp->rgba;
					unsigned tile_scale = sw / 16;
					unsigned dest_x = tx * 16 * cs;
					unsigned dest_y = ty * 16 * cs;

					for (unsigned sy = 0; sy < sh && sy < 16*cs; sy++) {
						unsigned src_y = (tile_scale == cs) ? sy : sy * tile_scale / cs;
						for (unsigned sx = 0; sx < sw && sx < 16*cs; sx++) {
							unsigned src_x = (tile_scale == cs) ? sx : sx * tile_scale / cs;
							uint8_t *p = rgba + (src_y * sw + src_x) * 4;
							uint8_t a = p[3];
							if (a == 0) continue;
							unsigned dx = dest_x + sx;
							unsigned dy = dest_y + sy;
							if (dx >= dstW || dy >= (unsigned)(400*cs)) continue;
							uint32_t *d = &dst[dy * dstW + dx];
							if (a >= 255) {
								*d = 0xFF000000 | (p[0]<<16) | (p[1]<<8) | p[2];
							} else {
								/* Alpha blend */
								uint32_t bg = *d;
								unsigned br = (bg >> 16) & 0xFF;
								unsigned bg_ = (bg >> 8) & 0xFF;
								unsigned bb = bg & 0xFF;
								unsigned fr = p[0], fg = p[1], fb = p[2];
								br = (fr * a + br * (255 - a)) / 255;
								bg_ = (fg * a + bg_ * (255 - a)) / 255;
								bb = (fb * a + bb * (255 - a)) / 255;
								*d = 0xFF000000 | (br<<16) | (bg_<<8) | bb;
							}
						}
					}
				}
			}

			TextHiResUeberlagern(dst, dstW,
			        (unsigned)ScreenMFDBAdr->h, cs,
			        (unsigned)r.x, (unsigned)r.y,
			        (unsigned)(r.x + r.w),
			        (unsigned)(r.y + r.h));
		}

	}
}


unsigned long FramesPresented;
unsigned long AltschirmBilder;

/* Die beiden Ebenen zusammensetzen: die Mono-Flaeche als Textur, darueber
   die Weltflaeche als Kacheln. Zeigt bewusst *nicht* vor -- wer das Bild
   zurueckliest, darf es nicht vorgezeigt haben. */
/* Das Renderziel, in dem die Szene in voller logischer Aufloesung entsteht.
   Wird mit der Skalierung neu gebaut, sonst behalten. */
static SDL_Texture *SzeneZiel;
static unsigned SzeneZielScale;
unsigned long AltschirmZusammengesetzt;
unsigned long BildStand;

/* Ein offenes Fenster wieder nach vorn holen.
 *
 * Der Kachel-Renderer malt nach der Mono-Flaeche und wuerde ein
 * Dialogfenster zudecken. Frueher wurde er deshalb abgeschaltet, sobald
 * eines offen war -- und damit fiel die ganze Beleuchtung weg, was
 * irritierender war als der Dialog selbst. Jetzt malt die Welt durch, und
 * der Ausschnitt des Fensters wird aus der Mono-Ebene darueber
 * wiederhergestellt. Ein Rechteck, eine Textur, kein Sonderfall. */
/* Wird das offene Fenster neu gesetzt (L3)? In der Spielansicht immer:
 * es kommt aus seiner Leinwand (L5). Bis Schritt 7 von L5 nur, wo die
 * Kachelebene die Welt darunter selbst malte -- ohne sie kam die Welt
 * aus dem alten Schirm, und das Fenster stand an seinem alten Platz
 * mitten in ihr. Den alten Schirm beschreibt das Spiel nicht mehr. Die
 * Karte ist seit L4 kein Fenster, sie malt in Fensterpixeln ueber die
 * Welt (WeltUeberlagerung). */
static int FensterNeuSetzen(void)
{
	return FensterOffen(NULL, NULL, NULL, NULL) && WorldIsVisible();
}

static void FensterWiederherstellen(SDL_Renderer *r, unsigned cs)
{
	unsigned x1, y1, x2, y2;
	SDL_FRect rect;
	/* Ein neu gesetztes Fenster steht anderswo; hier liegt die Welt. */
	if (FensterNeuSetzen()) return;
	/* Der Editor laesst sein letztes Fenster als reserviert stehen
	   (InitGlobal: ScreenReserved = Editor), auch wenn es laengst zu
	   ist. Solange seine Maske wartet, ist keins offen. */
	if (SceneEditorZeichnet() && !SceneEditorFensterOffen()) return;
	if (!FensterOffen(&x1, &y1, &x2, &y2)) return;
	rect.x = (float)(x1 * 16 * cs);
	rect.y = (float)(y1 * 16 * cs);
	rect.w = (float)((x2 - x1 + 1) * 16 * cs);
	rect.h = (float)((y2 - y1 + 1) * 16 * cs);
	SDL_RenderTexture(r, texture, &rect, &rect);
}

/* Im Editor gehoert dem alten Schirm jede Kachel des Ausschnitts, die die
 * Kachelebene nicht selbst gezeichnet hat -- sie fragt dort die Pixel
 * (SceneRender.c, EditorKachelZeigt): ein Dialog, die Blockauswahl, die
 * Musterbearbeitung liegen darueber. Im Spiel gibt es das nicht mehr:
 * die Welt kommt ganz aus dem Modell (L5), bis Schritt 7 auch die
 * Kacheln, deren Pixel im alten Schirm nicht ihr Bild waren. */
static void EditorKachelnWiederherstellen(SDL_Renderer *r, unsigned cs)
{
	unsigned vx, vy;
	if (!SceneEditorZeichnet()) return;
	for (vx = 0; vx < SceneEditorSpanne; vx++)
		for (vy = 0; vy < SceneEditorSpanne; vy++) {
			SDL_FRect rect;
			if (SceneEditorKachelEigen(vx, vy)) continue;
			rect.x = (float)(vx * 16 * cs);
			rect.y = (float)(vy * 16 * cs);
			rect.w = rect.h = (float)(16 * cs);
			SDL_RenderTexture(r, texture, &rect, &rect);
		}
}

/* Die Welt ins Fenster (PLAN-UI Schritt 7, L5): die Kachelebene zeichnet
 * sie im Weltrechteck des Layouts, in dessen Aufloesung, ganz aus dem
 * Modell -- auch eine umgedrehte Kachel (SichtUmgedrehtAm). Bis dahin
 * wurde die Welt im alten Schirm gezeichnet und vergroessert, und bei 4K
 * stand alles, was keine Textur ist, in Stufen von zwei Pixeln da. Bis
 * 2026-10-11 kam noch jede Kachel aus dem alten Schirm dazu, deren Pixel
 * nicht das Bild der Kachelkarte waren; gezaehlt ueber den ganzen
 * Playtest war das nur Muell, den die Einleitung von DIM dort liegen
 * liess. 0, wenn die Kachelebene nicht zeichnet (keine Welt, oder ein
 * Test schaltet sie ab) -- dann kommt sie aus dem alten Schirm. */
static int WeltInsFenster(SDL_Renderer *r, const LayoutTyp *l)
{
	float k = l->kachel;
	/* Wo Sichtkachel (0, 0) laege: der sichtbare Teil beginnt bei
	   (weltVonX, weltVonY). */
	float ox = l->weltRasterX - (float)l->weltVonX * k;
	float oy = l->weltRasterY - (float)l->weltVonY * k;
	if (k <= 0.0f) return 0;
	return SceneRenderWorldIn(r, ox, oy, k, l->welt.x, l->welt.y, l->welt.w, l->welt.h);
}

/* Das Layout fuer das, was gerade auf dem Schirm steht: die Spielansicht,
 * wenn die Welt zu sehen ist, sonst der alte Schirm im Ganzen. Dieselbe
 * Funktion fuer das Zeichnen und fuer das Treffen eines Klicks -- zwei
 * Rechnungen koennten auseinanderlaufen, eine nicht. */
void LayoutJetzt(LayoutTyp *l)
{
	int ow = 0, oh = 0;
	float w, h, frei;
	unsigned x1, y1, x2, y2;
	int modus = WorldIsVisible() ? LayoutSpielansicht : LayoutAltschirm;
	if (!renderer || !SDL_GetRenderOutputSize(renderer, &ow, &oh)
	 || ow <= 0 || oh <= 0) {
		ow = 640; oh = 400;
	}
	/* Mit der Bildschirmtastatur schrumpft die Seite; gelegt wird ein
	   Gespraech nach der Groesse davor, im freien Streifen oben
	   (LayoutSeiteMessen). Alles andere -- ein Formular mit Eingabefeld --
	   nach der Seite, wie sie ist: es muss ganz ueber der Tastatur
	   stehen. */
	frei = LayoutSeiteMessen((float)ow, (float)oh, &w, &h);
	LayoutBerechnen(l, w, h, MaxSichtmal2 + 1, modus);
	l->tastaturFrei = frei;
	LayoutKontextUebernehmen(l);
	if (modus == LayoutSpielansicht && FensterOffen(&x1, &y1, &x2, &y2)) {
		int neu = FensterNeuSetzen();
		LayoutFenster(l, x1, y1, x2, y2, neu);
		if (frei > 0.0f && !l->fensterFliess) {
			LayoutBerechnen(l, (float)ow, (float)oh, MaxSichtmal2 + 1, modus);
			LayoutKontextUebernehmen(l);
			LayoutFenster(l, x1, y1, x2, y2, neu);
		}
	}
}

/* Die fertige Szene des alten Schirms (SzeneZiel) in die Rechtecke des
 * Layouts. Der alte Schirm ist hier Quelle, nicht mehr Schirm (PLAN-UI,
 * Schritt 7, L1): die Welt ohne ihren Rahmen, die Anzeige, der Levelname
 * und ein offenes Fenster liegen je an ihrem Platz, schwarz ist, was
 * keiner Flaeche gehoert. */
static void Bereich(LayoutRect q, LayoutRect z, unsigned cs)
{
	SDL_FRect qs, zs;
	if (z.w <= 0.0f || z.h <= 0.0f) return;
	qs.x = q.x * (float)cs; qs.y = q.y * (float)cs;
	qs.w = q.w * (float)cs; qs.h = q.h * (float)cs;
	zs.x = z.x; zs.y = z.y; zs.w = z.w; zs.h = z.h;
	SDL_RenderTexture(renderer, SzeneZiel, &qs, &zs);
}

static void InsFensterLegen(unsigned cs)
{
	LayoutTyp l;
	LayoutJetzt(&l);
	LayoutSetzen(&l);
	SDL_SetRenderLogicalPresentation(renderer, 0, 0,
					 SDL_LOGICAL_PRESENTATION_DISABLED);
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	if (VollbildZeichnen) {
		VollbildZeichnen(renderer, l.fensterW, l.fensterH);
		return;
	}
	if (l.modus == LayoutAltschirm) {
		/* Der alte Schirm im Ganzen: der Schirm des Editors. Im Spiel
		   ist er leer -- gezaehlt, weil es das nicht geben darf. */
		if (!AltschirmBeschreiben) AltschirmBilder++;
		Bereich(LayoutAltQuelle(), l.altschirm, cs);
		if (WeltUeberlagerung) WeltUeberlagerung(renderer, &l);
		return;
	}
	/* Die Welt aus der Kachelebene (L5); ohne sie -- ein Test schaltet
	   sie ab -- bleibt das Weltrechteck schwarz. */
	WeltInsFenster(renderer, &l);
	LeistungAbschnitt("welt");
	/* Die Anzeige kommt nicht mehr aus dem alten Schirm (L2). */
	AnzeigeSetzen(renderer, &l);
	LeistungAbschnitt("anzeige");
	/* Ein Fenster wird neu gesetzt, aus seiner Leinwand (L3, L5). */
	if (l.fensterOffen) {
		FensterZeichnen(renderer, &l);
		LeistungAbschnitt("fenster");
	}
	if (WeltUeberlagerung) WeltUeberlagerung(renderer, &l);
}

/* Ein Mausereignis kommt in Fensterpixeln an; die Spiellogik denkt bis
 * zum Ende des Umzugs in Punkten des alten Schirms, im Massstab cs. Was
 * keiner Flaeche gehoert, landet weit draussen und trifft nichts. */
/* Die Sichtkachel unter dem letzten Mausknopf [0] und der letzten
   Bewegung [1], wenn sie auf der Welt lagen. */
static int MausWeltDa[2];
static unsigned MausWeltV[2][2];

int MausWeltKlick(unsigned *vx, unsigned *vy)
{
	if (!MausWeltDa[0]) return 0;
	*vx = MausWeltV[0][0];
	*vy = MausWeltV[0][1];
	return 1;
}

static int MausFensterDa[2] = { -1, -1 };
static float MausPunkt[2];
static int FensterMausX = -1, FensterMausY = -1;

int MausZeigt = 1;
int RadWecktWarten;

int FensterMausKachel(unsigned *tx, unsigned *ty)
{
	if (FensterMausX < 0 || !MausZeigt) return 0;
	*tx = (unsigned)FensterMausX; *ty = (unsigned)FensterMausY;
	return 1;
}
static int MausTeilDa[2] = { -1, -1 };

int MausImFenster(int bewegung) { return MausFensterDa[bewegung ? 1 : 0]; }

int MausFensterPunkt(float *x, float *y)
{
	if (MausFensterDa[0] != 1) return 0;
	*x = MausPunkt[0];
	*y = MausPunkt[1];
	return 1;
}

void MausPunktSetzen(float x, float y)
{
	MausFensterDa[0] = 1;
	MausPunkt[0] = x;
	MausPunkt[1] = y;
}
int MausAnzeigeTeil(int bewegung) { return MausTeilDa[bewegung ? 1 : 0]; }

void MausOrtSetzen(int imFenster, int teil)
{
	MausFensterDa[0] = imFenster;
	MausTeilDa[0] = teil;
}

void MausWeltSetzen(int da, unsigned vx, unsigned vy)
{
	MausWeltDa[0] = da;
	MausWeltV[0][0] = vx;
	MausWeltV[0][1] = vy;
}

static int ZurueckDa, WeiterDa;
void ZurueckAnbieten(int an) { ZurueckDa = an != 0; }
void WeiterAnbieten(int art) { WeiterDa = art; BildGeaendert(); }
int WeiterAngeboten(void) { return WeiterDa; }
int ZurueckAngeboten(void) { return ZurueckDa; }

int ZurueckKreuzSichtbar(void)
{
	LayoutTyp l;
	LayoutRect k;
	if (!ZurueckDa || !LayoutFinger()) return 0;
	LayoutJetzt(&l);
	return LayoutZurueckKnopf(&l, &k);
}

/* Ein Tippen auf das Kreuz eines Fensters (LayoutZurueckKnopf) ist die
   Zurueck-Taste: der Druck wird zu ihr, das Loslassen dazu verschluckt
   -- auch wenn das Fenster dann schon zu ist, sonst kaeme es als
   Loslassen ohne Druck in der Welt an. Ebenso ein Klick auf "Weiter"
   (LayoutWeiterKnopf), der Return ist. */
static int KreuzGedrueckt;
static SDL_Keycode KreuzTaste;
static int ZumKreuz(SDL_Event *ev)
{
	LayoutTyp l;
	LayoutRect k;
	float x, y;
	if (ev->type != SDL_EVENT_MOUSE_BUTTON_DOWN
	 && ev->type != SDL_EVENT_MOUSE_BUTTON_UP) return 0;
	x = ev->button.x; y = ev->button.y;
	/* Ein neuer Druck heisst: das Loslassen von damals kommt nicht mehr
	   (weggeraeumt, ein anderes Fenster hat es genommen). Sonst
	   verschluckte es das Loslassen dieses Drucks. */
	if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN) KreuzGedrueckt = 0;
	if (ev->type == SDL_EVENT_MOUSE_BUTTON_UP && KreuzGedrueckt) {
		KreuzGedrueckt = 0;
	} else {
		if (!(ZurueckDa && LayoutFinger()) && !WeiterDa) return 0;
		LayoutJetzt(&l);
		if (ZurueckDa && LayoutFinger() && LayoutZurueckKnopf(&l, &k)
		 && x >= k.x && y >= k.y && x < k.x + k.w && y < k.y + k.h)
			KreuzTaste = SDLK_AC_BACK;
		else if (WeiterDa && LayoutWeiterKnopf(&l, &k)
		 && x >= k.x && y >= k.y && x < k.x + k.w && y < k.y + k.h)
			KreuzTaste = SDLK_RETURN;
		else
			return 0;
		KreuzGedrueckt = ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
	}
	{
		int druck = ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
		SDL_WindowID w = ev->button.windowID;
		SDL_zerop(ev);
		ev->type = druck ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		ev->key.key = KreuzTaste;
		ev->key.down = druck;
		ev->key.windowID = w;
	}
	return 1;
}

static void MausInAltKoordinaten(SDL_Event *ev)
{
	LayoutTyp l;
	float *x, *y, ax, ay;
	unsigned cs = GetColorScale();
	if (!cs) cs = 1;
	if (ZumKreuz(ev)) return;
	switch (ev->type) {
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
		x = &ev->button.x; y = &ev->button.y; break;
	case SDL_EVENT_MOUSE_MOTION:
		x = &ev->motion.x; y = &ev->motion.y; break;
	case SDL_EVENT_MOUSE_WHEEL:
		x = &ev->wheel.mouse_x; y = &ev->wheel.mouse_y; break;
	default:
		return;
	}
	/* Ein Vollbild und die Karte rechnen in Fensterpixeln. */
	if (VollbildZeichnen || WeltUeberlagerung) return;
	LayoutJetzt(&l);
	/* Was der Punkt auf der Welt meint, als Sichtkachel (L6): ein
	   breiter Schirm zeigt mehr Welt, als der alte Schirm traegt, und
	   dort hat ein Klick keine alten Koordinaten. Nicht durch ein
	   offenes Fenster hindurch. */
	{
		int i = ev->type == SDL_EVENT_MOUSE_MOTION ? 1 : 0;
		unsigned vx, vy;
		int imFenster = l.fensterOffen
			&& *x >= l.fensterZiel.x && *y >= l.fensterZiel.y
			&& *x < l.fensterZiel.x + l.fensterZiel.w
			&& *y < l.fensterZiel.y + l.fensterZiel.h;
		if (ev->type != SDL_EVENT_MOUSE_WHEEL) {
			MausFensterDa[i] = imFenster;
			if (i == 0) { MausPunkt[0] = *x; MausPunkt[1] = *y; }
			MausTeilDa[i] = imFenster ? -1 : LayoutAnzeigeBei(&l, *x, *y);
			/* Ein Knopf des Kontextmenues liegt ueber der Welt: wer
			   ihn trifft, meint nicht die Kachel darunter. */
			MausWeltDa[i] = !imFenster && !LayoutIstKontext(MausTeilDa[i])
				&& LayoutWeltBei(&l, *x, *y, &vx, &vy);
			if (MausWeltDa[i]) { MausWeltV[i][0] = vx; MausWeltV[i][1] = vy; }
		}
		/* Ein anderer Knopf der Symbolreihe unter der Maus: ein Bild,
		   damit er hervorgehoben wird und sein Name erscheinen kann --
		   nur beim Wechsel, wie bei einer Weltkachel (Pitfall 16). */
		if (ev->type == SDL_EVENT_MOUSE_MOTION) {
			static int knopf = -1;
			int k = imFenster ? -1 : LayoutAnzeigeBei(&l, *x, *y);
			if ((k < AnzMenue || k >= AnzMenue + AnzMenueFelder)
			 && !LayoutIstKontext(k) && k != AnzLupe && k != AnzMund)
				k = -1;
			if (k != knopf) {
				knopf = k;
				AnimationBis((unsigned long)SDL_GetTicks() + 32);
			}
		}
	}
	if (ev->type == SDL_EVENT_MOUSE_MOTION) {
		/* Ueber welcher Kachel des offenen Fensters die Maus steht:
		   ein Wechsel ist ein neues Bild, damit der Knopf darunter
		   hervorgehoben wird -- nur beim Wechsel, wie bei einer
		   Weltkachel (Pitfall 16). */
		int fx = -1, fy = -1;
		float wx, wy;
		if (l.fensterOffen && *x >= l.fensterZiel.x && *y >= l.fensterZiel.y
		 && *x < l.fensterZiel.x + l.fensterZiel.w
		 && *y < l.fensterZiel.y + l.fensterZiel.h
		 && LayoutFensterNachAlt(&l, *x, *y, &wx, &wy)) {
			fx = (int)(wx / KachelKante);
			fy = (int)(wy / KachelKante);
		}
		if (fx != FensterMausX || fy != FensterMausY) {
			FensterMausX = fx; FensterMausY = fy;
			AnimationBis((unsigned long)SDL_GetTicks() + 32);
		}
	}
	if (LayoutFensterNachAlt(&l, *x, *y, &ax, &ay)) {
		*x = ax * (float)cs;
		*y = ay * (float)cs;
	} else if (ev->type != SDL_EVENT_MOUSE_WHEEL
	        && MausWeltDa[ev->type == SDL_EVENT_MOUSE_MOTION ? 1 : 0]) {
		/* Auf der Welt, jenseits des alten Schirms: ein Punkt, den
		   WaitInput noch als Klick zaehlt (ausserhalb des Schirms
		   verwirft es ihn), auf der Rahmenecke, wo er nichts Altes
		   trifft. Was er meint, sagt MausWeltKlick. */
		*x = 0.5f * (float)cs;
		*y = 0.5f * (float)cs;
	} else
		*x = *y = 1.0e6f;
}

static SDL_Surface *AltschirmLesen(void);

/* Braucht der alte Schirm in diesem Bild die Welt? Nur wo er beschrieben
 * wird -- im Editor --, und dort nur, wer ihn liest (CaptureFrame) oder
 * zeigt. Sonst zeichnet die Kachelebene die Welt nur ins Fenster (L5) --
 * vorher zweimal je Bild, und die Dialogvergleiche, die Bild um Bild
 * zusammensetzen, liefen an die Grenze ihrer Wache. */
static int AltschirmBrauchtWelt(int lesen)
{
	return AltschirmBeschreiben
	    && (lesen || !SceneRenderEnabled || !WorldIsVisible());
}

static int ComposeFrame(int altLesen)
{
	unsigned cs;
	int lw, lh;

	if (!renderer || !texture || !ScreenMFDBAdr) return 0;
	cs = GetColorScale();
	lw = (int)(640 * cs);
	lh = (int)(400 * cs);


	/* Alles in einem Zug in ein Ziel voller Aufloesung, und dieses eine
	   Bild dann herunterrechnen.
	 *
	 * Vorher wurde die Mono-Flaeche als ein Bild abgetastet und jedes
	 * Kachel-Viereck einzeln -- zwei Abtastgitter, die bei einer
	 * nicht-ganzzahligen Skalierung (1920x1200 in ein 1280x800-Fenster)
	 * an rund 20 % der Pixel je Kachel andere Quelltexel treffen. Die
	 * Abweichung war proportional zur Zahl der gezeichneten Vierecke:
	 * 235 Pixel bei einem, 90.590 bei 530. Mit einem gemeinsamen Ziel
	 * gibt es nur noch eine Abtastung, und sie trifft beide Ebenen
	 * gleich. */
	if (SzeneZiel && SzeneZielScale != cs) {
		SDL_DestroyTexture(SzeneZiel);
		SzeneZiel = NULL;
	}
	if (!SzeneZiel) {
		SzeneZiel = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
					      SDL_TEXTUREACCESS_TARGET, lw, lh);
		if (SzeneZiel) {
			SDL_SetTextureScaleMode(SzeneZiel, SDL_SCALEMODE_NEAREST);
			SzeneZielScale = cs;
		}
	}

	/* Den alten Schirm braucht nur, wer ihn liest (CaptureFrame) oder
	 * ganz zeigt -- ohne Welt und ohne eigenes Vollbild. Im Spiel kommen
	 * Welt, Anzeige und Fenster je aus ihrem Modell; das Zusammensetzen
	 * kostete trotzdem jedes Bild zwei Durchgaenge ueber 640*cs x 400*cs
	 * (Lew Palm, 2026-10-17, am Handy). Was hochzuladen waere, bleibt
	 * schmutzig, bis ihn wieder jemand braucht. */
	if (SzeneZiel && !altLesen && (WorldIsVisible() || VollbildZeichnen)) {
		SceneBildBeginn();
		InsFensterLegen(cs);
		return 1;
	}

	/* Die Flaeche nur hochladen, wenn sie sich geaendert hat.
	 *
	 * Sie ist bei Farbe 1920x1200 mal vier Byte -- gut neun Megabyte je
	 * Bild. Solange nur die Kachelebene sich bewegt (Gleiten, Flackern),
	 * steht darunter dasselbe Bild, und der Upload waere reine Last.
	 * Das war der Grund, warum ein Klick sich nach dem Einbau des
	 * Flackerns traege anfuehlte. */
	if (SchirmSchmutzig) {
		SDL_UpdateTexture(texture, NULL,
				  ScreenMFDBAdr->pixels,
				  ScreenMFDBAdr->pitch);
		SchirmSchmutzig = 0;
	}

	if (SzeneZiel && SDL_SetRenderTarget(renderer, SzeneZiel)) {
		SDL_SetRenderLogicalPresentation(renderer, lw, lh,
						 SDL_LOGICAL_PRESENTATION_DISABLED);
		SDL_RenderClear(renderer);
		SDL_RenderTexture(renderer, texture, NULL, NULL);
		AltschirmZusammengesetzt++;
		SceneBildBeginn();
		if (AltschirmBrauchtWelt(altLesen)) {
			SceneRenderWorld(renderer, cs);
			EditorKachelnWiederherstellen(renderer, cs);
		}
		FensterWiederherstellen(renderer, cs);
		SDL_SetRenderTarget(renderer, NULL);
		LeistungAbschnitt("altschirm");
		InsFensterLegen(cs);
		return 1;
	}

	/* Kein Renderziel zu bekommen: dann eben wie bisher. */
	SDL_SetRenderLogicalPresentation(renderer, lw, lh,
					 SDL_LOGICAL_PRESENTATION_LETTERBOX);
	SDL_RenderClear(renderer);
	SDL_RenderTexture(renderer, texture, NULL, NULL);
	SceneBildBeginn();
	SceneRenderWorld(renderer, cs);
	EditorKachelnWiederherstellen(renderer, cs);
	FensterWiederherstellen(renderer, cs);
	return 1;
}

/* Der einzige Ort im Programm, der ein Bild vorzeigt.
 *
 * Alles, was der Spieler je zu sehen bekommt, geht hier durch: RedrawWindow
 * fuer den schmutzigen Bereich -- der Weg, den das laufende Spiel bei jedem
 * WaitInput nimmt -- und PresentFrame fuer das ganze Bild. Genau eine
 * Stelle, weil der eine Aufruf beim Herausloesen von RedrawWindow aus
 * WaitInput verlorenging und das Fenster daraufhin leer blieb. */
#ifdef __EMSCRIPTEN__
/* Die Messanzeige der Seite (?messen=1, web/shell.html): wie lange ein
   Bild gedauert hat, und der Zugzaehler, damit sie Zuege je Sekunde
   zeigen kann. Mit ?messen=2 wartet sie auf die GPU (glFinish), dann ist
   die Zeit die ganze -- sonst nur die der CPU, WebGL zeichnet spaeter. */
EM_JS(int, LeistungWartetAufGpu, (void), {
	return Module.leistung && Module.leistung.gpu ? 1 : 0;
});
/* Ein Fehler in der Anzeige darf das Spiel nicht anhalten: eine
   Ausnahme hier liesse das WebAssembly stehen. */
EM_JS(int, LeistungAktiv, (void), {
	return Module.leistung ? 1 : 0;
});
EM_JS(void, LeistungBild, (double ms, unsigned zug, const char *teile), {
	try { if (Module.leistung) Module.leistung.bild(ms, zug, UTF8ToString(teile)); }
	catch (e) { console.warn('Messanzeige: ' + e); Module.leistung = null; }
});
/* Nach dem Vorzeigen die Kontrolle an den Browser, damit er das Bild
   zeigt und Eingaben annimmt. SDL tut das mit emscripten_sleep(0), also
   setTimeout(0) -- und das klemmt der Browser verschachtelt auf 4 ms je
   Bild (gemessen 2026-10-17: ein fester Boden in "praesent"). Eine
   Nachricht ueber einen MessageChannel kommt ohne Klemme zurueck. */
EM_ASYNC_JS(void, BrowserNachgeben, (void), {
	await new Promise(function (weiter) {
		var k = new MessageChannel();
		k.port1.onmessage = function () { weiter(); };
		k.port2.postMessage(0);
	});
});
EM_JS(void, LeistungGpuAbwarten, (void), {
	try { GLctx.finish(); }
	catch (e) { console.warn('Messanzeige: ' + e); if (Module.leistung) Module.leistung.gpu = false; }
});
#endif

#ifdef __EMSCRIPTEN__
/* Die Abschnitte des laufenden Bildes, "name ms;" je Abschnitt; mit
   ?messen=2 wartet jeder auf die GPU, dann ist seine Zeit die ganze. */
static int LeistungMisst, LeistungGpu;
static Uint64 AbschnittSeit;
static char AbschnittText[256];
#endif

void LeistungAbschnitt(const char *name)
{
#ifdef __EMSCRIPTEN__
	Uint64 jetzt;
	size_t n = strlen(AbschnittText);
	if (!LeistungMisst) return;
	if (LeistungGpu) LeistungGpuAbwarten();
	jetzt = SDL_GetTicksNS();
	SDL_snprintf(AbschnittText + n, sizeof AbschnittText - n, "%s %.2f;",
		     name, (double)(jetzt - AbschnittSeit) / 1e6);
	AbschnittSeit = jetzt;
#else
	(void)name;
#endif
}

static void ShowFrame(void)
{
	Uint64 t0 = SDL_GetTicksNS();
	float ms;
#ifdef __EMSCRIPTEN__
	LeistungMisst = LeistungAktiv();
	LeistungGpu = LeistungMisst && LeistungWartetAufGpu();
	AbschnittSeit = t0;
	AbschnittText[0] = 0;
#endif
	if (!ComposeFrame(0)) return;
#ifdef __EMSCRIPTEN__
	/* SDL sammelt die Befehle und gibt sie erst hier an WebGL; danach
	   bleibt in "praesent" nur das Abgeben an den Browser. */
	if (LeistungMisst) {
		SDL_FlushRenderer(renderer);
		LeistungAbschnitt("flush");
	}
#endif
#ifdef __EMSCRIPTEN__
	SDL_SetHint(SDL_HINT_EMSCRIPTEN_ASYNCIFY, "0");
	SDL_RenderPresent(renderer);
	SDL_SetHint(SDL_HINT_EMSCRIPTEN_ASYNCIFY, "1");
	if (FramesPresented < 3) WebBildPruefenJS((unsigned)FramesPresented);
	{
		/* Wo die Eingabezeile steht, nur wenn es sich aendert. */
		static int gesagt = -1;
		static float ort[4];
		int gilt = BildschirmTastaturAn && EingabeZeileGilt;
		if (gilt != gesagt || (gilt && memcmp(ort, EingabeZeileOrt, sizeof ort))) {
			gesagt = gilt;
			memcpy(ort, EingabeZeileOrt, sizeof ort);
			EingabeZeileJS(gilt, ort[0], ort[1], ort[2], ort[3]);
		}
	}
	WebErstesBild();
	BrowserNachgeben();
#else
	SDL_RenderPresent(renderer);
#endif
	FramesPresented++;
	LeistungAbschnitt("praesent");
	ms = (float)(SDL_GetTicksNS() - t0) / 1e6f;
	BildKostetMs = BildKostetMs > 0.0f ? BildKostetMs * 0.8f + ms * 0.2f : ms;
#ifdef __EMSCRIPTEN__
	if (LeistungMisst) LeistungBild((double)ms, Spieler.Moves, AbschnittText);
#endif
}

void PresentFrame(void)
{
	SDL_Rect ganz;
	ganz.x = 0; ganz.y = 0; ganz.w = 640; ganz.h = 400;
	DrawFrameRect(ganz);
	ShowFrame();
}

void (*WeltUeberlagerung)(struct SDL_Renderer *r, const LayoutTyp *l);
void (*VollbildZeichnen)(struct SDL_Renderer *r, float w, float h);

/* Siehe System.h. */
static int TasteVon(SDL_Keycode k)
{
	switch (k) {
	case SDLK_RETURN: case SDLK_KP_ENTER: return '\r';
	case SDLK_ESCAPE: return 27;
	case SDLK_AC_BACK: return ZurueckTaste;
	case SDLK_KP_PLUS:  return '+';
	case SDLK_KP_MINUS: return '-';
	case SDLK_UP:    return '8';
	case SDLK_DOWN:  return '2';
	case SDLK_LEFT:  return '4';
	case SDLK_RIGHT: return '6';
	/* Wie der Ziffernblock, dessen Tasten sie dort sind: wer eine
	   Liste blaettert, nimmt sie (die Spielwahl). */
	case SDLK_PAGEUP:   return '9';
	case SDLK_PAGEDOWN: return '3';
	case SDLK_HOME:     return '7';
	case SDLK_END:      return '1';
	default: break;
	}
	if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return '1' + (int)(k - SDLK_KP_1);
	if (k == SDLK_KP_0) return '0';
	if (k > 0 && k < 128) return (int)k;
	return 0;
}

/*
 * Carried across the several MultiEvent calls that make up one
 * WaitInput: the last mouse position and key, the buttons held, and the
 * start of the running timed wait.  WaitInput clears .expiration before
 * its loop so each wait times itself; see the comment there.  At file
 * scope because Eingabe() keeps the buttons too.
 */
typedef struct {
	unsigned x, y;
} Point;

static struct {
	Point mLoc;
	unsigned mButtons;
	SDL_Keymod keyState;
	SDL_Keycode keySym;
	SDL_Keymod keyMod;
	uint64_t expiration;
} Save;

void Eingabe(EingabeTyp *e)
{
	EingabeBis(e, 0);
}

void EingabeBis(EingabeTyp *e, unsigned long long bis)
{
	SDL_Event ev;
	Uint64 frist = WaitInputTestLimitMs
		? SDL_GetTicks() + (Uint64)WaitInputTestLimitMs : 0;
	if (bis && (!frist || bis < frist)) frist = bis;
	unsigned cs = GetColorScale();
	if (!cs) cs = 1;
	if (VollbildZeichnen || WeltUeberlagerung)
		cs = 1;                 /* Fensterpixel, wie sie kommen */
	memset(e, 0, sizeof *e);
	if (PuppetMode) {
		int r = PuppetEingabe(e);
		if (r == 0) ExitWorkstation(0);
		if (r == 1) return;
		/* 2: echte Eingabe, genommen wie ohne Puppe */
	}
	for (;;) {
		int da;
		/* Ein Bild erst, wenn nichts mehr ansteht: beim Ziehen kommen
		   Bewegungen schneller, als sich Bilder lohnen. */
		if (SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT,
		                   SDL_EVENT_FIRST, SDL_EVENT_LAST) <= 0)
			PresentFrame();
		/* Gleitet etwas (die Rolle der Spielwahl), kommt im Takt ein
		   neues Bild; sonst wird bis zum naechsten Ereignis geschlafen. */
		if (frist || AnimationLaeuft()) {
			Uint64 jetzt = SDL_GetTicks(), bis = frist;
			if (frist && jetzt >= frist) { e->Art = EingabeEnde; return; }
			if (AnimationLaeuft() && (!bis || jetzt + AnimBildMs < bis))
				bis = jetzt + AnimBildMs;
			da = SDL_WaitEventTimeout(&ev, (Sint32)(bis - jetzt));
		} else
			da = SDL_WaitEvent(&ev);
		if (!da) continue;
		if (renderer) {
			SDL_ConvertEventToRenderCoordinates(renderer, &ev);
			MausInAltKoordinaten(&ev);
		}
		switch (ev.type) {
		case SDL_EVENT_KEY_DOWN:
			TastePfeil = PfeilBit(ev.key.key) != 0;
			e->Taste = TastePfeil ? PfeilRichtung(&ev.key)
			                      : TasteVon(ev.key.key);
			if (!e->Taste) continue;     /* Umschalt, Strg, ... */
			e->Art = EingabeTaste;
			return;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
			/* Den Knopfzustand fuehren, wie MultiEvent es tut: wer
			   hier das Loslassen nimmt, nimmt es WaitInput weg, und
			   das hielt den Knopf danach fuer gedrueckt -- nach der
			   Karte, der Spielwahl, dem Rucksack wiederholte es den
			   letzten Klick alle 200 ms (Lew Palm, 2026-10-13). */
			if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
				Save.mButtons |= (1u << ev.button.button);
			else
				Save.mButtons &= ~(1u << ev.button.button);
			if (ev.button.button == SDL_BUTTON_LEFT)
				e->Knopf = EingabeLinks;
			else if (ev.button.button == SDL_BUTTON_RIGHT)
				e->Knopf = EingabeRechts;
			else
				continue;
			e->Art = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN
			       ? EingabeDruck : EingabeLos;
			e->x = (int)(ev.button.x / (float)cs);
			e->y = (int)(ev.button.y / (float)cs);
			return;
		case SDL_EVENT_MOUSE_MOTION:
			e->Art = EingabeBewegung;
			e->x = (int)(ev.motion.x / (float)cs);
			e->y = (int)(ev.motion.y / (float)cs);
			return;
		case SDL_EVENT_MOUSE_WHEEL:
			if (ev.wheel.y == 0.0f) continue;
			e->Art = EingabeRad;
			e->Rad = ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
			       ? -ev.wheel.y : ev.wheel.y;
			e->x = (int)(ev.wheel.mouse_x / (float)cs);
			e->y = (int)(ev.wheel.mouse_y / (float)cs);
			return;
		case SDL_EVENT_QUIT:
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			ExitWorkstation(0);
			return;
		default:
			continue;
		}
	}
}

/* Dasselbe Bild, aber zurueckgelesen statt vorgezeigt.
 *
 * Nach SDL_RenderPresent ist der Puffer nicht mehr verlaesslich zu lesen,
 * also wird hier neu gezeichnet und *nicht* vorgezeigt. Der Aufrufer gibt
 * die Oberflaeche frei. */
/* Das Fenster, wie die Wartschleife es im Animationstakt herstellt: nur
 * zusammensetzen, *nicht* neu zeichnen.
 *
 * Genau das tut ShowFrame() waehrend einer Animation -- der Takt ruft
 * kein DrawFrameRect, weil sich dort nur die Kachelebene bewegt und die
 * Mono-Flaeche darunter dieselbe bleibt. Das ist ein anderer Weg als
 * CaptureFenster, und bis dieser Helfer einen Benutzer bekam, hat ihn
 * kein Test je angesehen -- die Familie von Pitfall 33. Seit L5 liest er
 * das Fenster, nicht den alten Schirm: der zeigt die Welt nicht mehr. */
SDL_Surface *CaptureTaktFrame(void)
{
	if (!ComposeFrame(0)) return NULL;
	return SDL_RenderReadPixels(renderer, NULL);
}

/* Was im alten Schirm steht, nicht was im Fenster steht.
 *
 * Waehrend des Umzugs (PLAN-UI, Schritt 7) ist der alte Schirm die Quelle
 * fuer das Fenster, und die Tests, die die Welt, das Licht oder die
 * Anzeige an ihrer Stelle im alten Schirm messen, messen ihn. Was der
 * Spieler sieht, liefert CaptureFenster. */
static SDL_Surface *AltschirmLesen(void)
{
	SDL_Surface *s;
	if (!SzeneZiel) return SDL_RenderReadPixels(renderer, NULL);
	SDL_SetRenderTarget(renderer, SzeneZiel);
	s = SDL_RenderReadPixels(renderer, NULL);
	SDL_SetRenderTarget(renderer, NULL);
	return s;
}

SDL_Surface *CaptureFrame(void)
{
	SDL_Rect ganz;
	ganz.x = 0; ganz.y = 0; ganz.w = 640; ganz.h = 400;
	DrawFrameRect(ganz);
	if (!ComposeFrame(1)) return NULL;
	return AltschirmLesen();
}

/* Das Fenster, so wie es vorgezeigt wird. */
SDL_Surface *CaptureFenster(void)
{
	SDL_Rect ganz;
	ganz.x = 0; ganz.y = 0; ganz.w = 640; ganz.h = 400;
	DrawFrameRect(ganz);
	if (!ComposeFrame(0)) return NULL;
	return SDL_RenderReadPixels(renderer, NULL);
}

void (*WaitInputBeobachter)(void);

static int MitKlick;

void WaitInputMitKlick(unsigned *x, unsigned *y, BITSET *b, char *ch, int WarteZeit)
{
	MitKlick = 1;
	WaitInput(x, y, b, ch, WarteZeit);
	MitKlick = 0;
}

#define keyboard EVT_KEYBOARD
#define mouseButton EVT_MOUSE_BUTTON
#define message (EVT_WINDOW | EVT_QUIT)
#define timer EVT_TIMER
#define msBut1 (1<<SDL_BUTTON_LEFT)
#define msBut2 (1<<SDL_BUTTON_RIGHT)
typedef unsigned EventSet;

/* Malen *und* vorzeigen. Das Vorzeigen ist der Teil, der hier
   einmal gefehlt hat. */
static void RedrawWindow(SDL_Rect frame) { DrawFrameRect(frame); ShowFrame(); }
void FensterNeuZeichnen(void) { RedrawWindow(work); }

static void SetSlider(void)
{
	/* Slider functionality was for GEM windowing -- no-op */
}

/* Nur am Desktop: im Browser schaltet die Seite (VollbildSchaltenJS). */
#ifndef __EMSCRIPTEN__
static void VollBild(void)
{
	if (type == 0) { /* Fenster wieder normal */
		SDL_SetWindowFullscreen(window, false);
		SDL_SetWindowSize(window, save.w, save.h);
		type = 1;
	} else {
		{
			int ww, wh;
			SDL_GetWindowSize(window, &ww, &wh);
			save.w = ww;
			save.h = wh;
		}
		type = 0;
		SDL_SetWindowFullscreen(window, true);
		XOff = 0; YOff = 0;
	}
	RedrawWindow(work);
}
#endif

#ifdef __EMSCRIPTEN__
EM_JS(int, VollbildAnJS, (void), {
	return document.fullscreenElement ? 1 : 0;
});
EM_JS(void, VollbildSchaltenJS, (int an), {
	try {
		var p = an ? document.documentElement.requestFullscreen({ navigationUI: 'hide' })
		           : (document.fullscreenElement ? document.exitFullscreen() : null);
		if (p && p.catch) p.catch(function (e) { console.warn('Vollbild: ' + e); });
	} catch (e) {
		console.warn('Vollbild: ' + e);
	}
});
#endif

int VollbildAn(void)
{
#ifdef __EMSCRIPTEN__
	return VollbildAnJS();
#else
	return type == 0;
#endif
}

void VollbildSchalten(int an)
{
	if ((VollbildAn() != 0) == (an != 0)) return;
#ifdef __EMSCRIPTEN__
	VollbildSchaltenJS(an);
#else
	VollBild();
#endif
}

static void Ende(void)
{
	ExitWorkstation(0);
}

static void Correct(int *ref_x, int *ref_y, int *ref_w, int *ref_h)
{
#define x (*ref_x)
#define y (*ref_y)
#define w (*ref_w)
#define h (*ref_h)
	w = Min(w, 640);
	h = Min(h, 400);
	x = Min(x, 640-w); x = Max(0, x); /* XOff */
	y = Min(y, 400-h); y = Max(0, y); /* YOff */
#undef x
#undef y
#undef w
#undef h
}

/* Wo der letzte Klick lag, ins Fenster gerechnet: ok, wenn er im
   Arbeitsbereich lag, dann Ort (xx, yy) und Tasten (b). */
static void Button(Point mLoc, unsigned mButtons, int *ref_ok,
                   unsigned *ref_x, unsigned *ref_y, BITSET *ref_b)
{
#define ok (*ref_ok)
#define xx (*ref_x)
#define yy (*ref_y)
#define b (*ref_b)
	unsigned cscale = GetColorScale();
	unsigned mx = mLoc.x / cscale;
	unsigned my = mLoc.y / cscale;
	ok = mx >= (unsigned)work.x && my >= (unsigned)work.y
		&& mx < (unsigned)(work.x + work.w)
		&& my < (unsigned)(work.y + work.h);
	if (ok) {
		xx = mx - work.x + XOff;
		yy = my - work.y + YOff;
		if (msBut1 & mButtons) b |= (1<<0);
		if (msBut2 & mButtons) b |= (1<<1);
	}
#undef ok
#undef xx
#undef yy
#undef b
}

/* Die zuletzt gedrueckte Taste (keySym, keyMod) als Zeichen ch; ok,
   wenn es eines ist. Waehrend einer Wartezeit mit Uhr (WarteZeit, flags)
   zaehlen die Richtungstasten nicht. */
static void Keyboard(SDL_Keycode keySym, SDL_Keymod keyMod, int WarteZeit,
                     EventSet flags, char *ref_ch, int *ref_ok)
{
#define ch (*ref_ch)
#define ok (*ref_ok)
	int Redraw;
	SDL_Keycode sym = keySym;
	Redraw = FALSE;
	/* Die Pfeile kommen schon als Richtungsziffer (PfeilRichtung). Bis
	   2026-10-26 schoben sie hier den Ausschnitt eines Fensters, das
	   kleiner als der alte Schirm war -- das gibt es nicht mehr, und im
	   Spiel taten sie nichts. */
	switch (sym) {
	case SDLK_KP_ENTER : sym = '\r'; break;
	/* Zoomen ohne Rad (Lew Palm, 2026-10-26): Strg und Plus, Minus, 0
	   wie im Browser. Ohne eigene Plustaste ist Plus Umschalt und =, und
	   SDL meldet = . */
	case SDLK_PLUS : case SDLK_EQUALS : case SDLK_KP_PLUS :
		if (keyMod & SDL_KMOD_CTRL) {
			ZoomUm(ZoomTastenSchritt); Redraw = TRUE; sym = '\0';
		}
		break;
	case SDLK_MINUS : case SDLK_KP_MINUS :
		if (keyMod & SDL_KMOD_CTRL) {
			ZoomUm(1.0f / ZoomTastenSchritt); Redraw = TRUE; sym = '\0';
		}
		break;
	case SDLK_0 : case SDLK_KP_0 :
		if (keyMod & SDL_KMOD_CTRL) {
			LayoutZoomSetzen(1.0f); BildGeaendert();
			Redraw = TRUE; sym = '\0';
		} else
			sym = '0';
		break;
	/* Umlauts: SDL 3 no longer has SDLK_WORLD_*; handle via text input */
	case SDLK_KP_1 : sym = '1'; break;
	case SDLK_KP_2 : sym = '2'; break;
	case SDLK_KP_3 : sym = '3'; break;
	case SDLK_KP_4 : sym = '4'; break;
	case SDLK_KP_5 : sym = '5'; break;
	case SDLK_KP_6 : sym = '6'; break;
	case SDLK_KP_7 : sym = '7'; break;
	case SDLK_KP_8 : sym = '8'; break;
	case SDLK_KP_9 : sym = '9'; break;
	/* Der Stilschalter (PLAN-UI Schritt 6).
	 *
	 * F1, weil es die einzige freie Taste ist: 1-9 waehlen in
	 * HandleScreen das N-te Exit-Objekt, m und f gehoeren der
	 * Charaktererschaffung, k und r der Karte und dem Rucksack.
	 * F1 bis F10 kommen im ganzen Eingabepfad nicht vor.
	 *
	 * Umgeschaltet wird die Darstellung, nicht die logische
	 * Aufloesung: Kachel-Renderer, Ersatzbilder und Schrift
	 * gemeinsam (GrafikUmschalten), und im Original steht jedes
	 * Pixel Kirchners als Block da. Im Spiel tut o dasselbe. */
	case SDLK_F1  : GrafikUmschalten();
			Redraw = TRUE; sym = '\0'; break;
	case SDLK_AC_BACK: sym = ZurueckTaste; break; /* siehe System.h */
	case SDLK_F5  : sym = 0x15; break; /* quicksave → DoGame KeyBoard */
	case SDLK_F9  : sym = 0x19; break; /* quickload → DoGame KeyBoard */
	case SDLK_F10 : UpdateScaleMode(
			    GetScaleMode() == HASCS_SCALE_NEAREST
			    ? HASCS_SCALE_LINEAR
			    : HASCS_SCALE_NEAREST);
			Redraw = TRUE; sym = '\0'; break;
	case SDLK_F11 : VollbildSchalten(!VollbildAn()); sym = '\0'; break;

	case SDLK_Q : if (keyMod & SDL_KMOD_CTRL) { /* Control Q */
			Ende();  sym = '\0';
		}
		break;
	case SDLK_F : if ((keyMod & SDL_KMOD_CTRL) && (keyMod & SDL_KMOD_ALT))
			sym = 0x06;   /* die Flags im DebugMode; F ist der Fernkampf */
		else if (keyMod & SDL_KMOD_CTRL) { /* Control F */
			VollbildSchalten(!VollbildAn()); sym = '\0';
		}
		break;
	/* Ohne F-Tasten (am uConsole nur mit Fn, Lew Palm 2026-10-26):
	   Strg+S und Strg+O wie F5 und F9, Strg+T die Testtaste "versetzen",
	   die T fuer die Tuer frei macht. */
	case SDLK_S : if (keyMod & SDL_KMOD_CTRL) sym = 0x15; break;
	case SDLK_O : if (keyMod & SDL_KMOD_CTRL) sym = 0x19; break;
	case SDLK_T : if (keyMod & SDL_KMOD_CTRL) sym = 0x14; break;
	case SDLK_L : if (keyMod & SDL_KMOD_CTRL) { /* Control L */
			/* Im Original FreeCache(0), "Speicher
			   freigeben". Die Taste kommt aber hier an,
			   in WaitInput, also auch mitten in einem
			   Dialog, dessen Programm im Cache liegt, oder
			   unter einem Bild, auf das PicMFDBAdr zeigt.
			   Der ST las freigegebenen Speicher weiter,
			   bis ihn jemand neu vergab; hier ist das ein
			   Use-after-free. Verworfen wird deshalb nur
			   die Gueltigkeit: alles wird neu gelesen,
			   freigegeben wird nichts, und die LRU raeumt
			   die alten Eintraege zu ihrer Zeit. */
			CacheNewGeneration(); sym = '\0';
		}
		break;
	case SDLK_R : if (keyMod & SDL_KMOD_CTRL) { /* Control R */
			Redraw = TRUE; sym = '\0';
		}
		break;
	default:
		break;
	}
	if (Redraw) {
		Correct(&XOff, &YOff, &work.w, &work.h);
		RedrawWindow(work);
		SetSlider();
	}
	/* `ch` ist ein Byte und bleibt es -- daran haengen die
	   Tastenabfragen im ganzen Baum. Fuer ein Zeichen jenseits von
	   ASCII steht der Codepoint daneben in WaitInputCodepoint, und
	   die beiden Stellen, die Text einsammeln, nehmen den. */
	WaitInputCodepoint = 0;
	if (sym < 128) {
		ch = (char)sym;
	} else {
		unsigned char a = AtariByteFor(sym);
		/* Ohne Atari-Entsprechung bleibt das Zeichen, was es ist:
		   bis 2026-10-31 galt ein Codepoint unter 256 dann als
		   Atari-Byte -- eine Kruecke fuer Tests, die Atari-Bytes
		   schickten --, und Ù kam als fremdes Zeichen an. Eine
		   Sondertaste (Scancode-Bit) ist kein Zeichen. */
		if (a) {
			ch = (char)a;
			WaitInputCodepoint = AtariCodepoint(a);
		} else if (!(sym & SDLK_SCANCODE_MASK) && sym < 0x110000) {
			ch = (char)FremdesZeichen;
			WaitInputCodepoint = (unsigned)sym;
		} else
			ch = '\0';
	}
	if (ch >= '1' && ch <= '9' && WarteZeit >= 0 && timer & flags)
		ch = '\0'; /* Richtungstasten löschen */
	ok = ch != '\0';
#undef ch
#undef ok
}

static void Message(const SDL_Event *msg)
{
	switch (msg->type) {
	case SDL_EVENT_WINDOW_RESIZED :
	case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED :
		/* Im Browser kommt ein Zoom als neue Groesse, am Desktop ein
		   anderer Schirm als neue Skalierung: beides kann den Punkt
		   aendern. */
		MassVomSystem();
		/* FALLTHROUGH */
	case SDL_EVENT_WINDOW_EXPOSED :
		RedrawWindow(work);
		break;
	case SDL_EVENT_WINDOW_FOCUS_GAINED :
		break;
	case SDL_EVENT_QUIT :
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED :
		Ende();
		break;
	}
}

static int Inside(Point *p, SDL_Rect *r)
{
	return p->x >= (unsigned)r->x
		&& p->y >= (unsigned)r->y
		&& p->x < (unsigned)(r->x + r->w)
		&& p->y < (unsigned)(r->y + r->h);
}

static int Motion(unsigned flags,
	unsigned mm1flags, SDL_Rect *rect1,
	unsigned mm2flags, SDL_Rect *rect2,
	Point *oldmLoc,
	Point *newmLoc)
{
	return flags & EVT_MOUSE_MOTION
		&& ((mm1flags & EVT_MOUSE_MOTION
			&& Inside(oldmLoc, rect1)
			   != Inside(newmLoc, rect1))
		 || (mm2flags & EVT_MOUSE_MOTION
			&& Inside(oldmLoc, rect2)
			   != Inside(newmLoc, rect2)));
}

static void MultiEvent(EventSet flags, unsigned mouse, unsigned buttons,
	unsigned state, unsigned mm1flags, SDL_Rect *rect1,
	unsigned mm2flags, SDL_Rect *rect2,
	SDL_Event *msg, unsigned long time,
	Point *mLoc, unsigned *mButtons,
	SDL_Keymod *keyState, SDL_Keycode *keySym, SDL_Keymod *keyMod,
	unsigned *doneClicks,
	EventSet *events)
{
	EventCategory buttonevent = EVT_MOUSE_BUTTON;
	int independ;

	if (ResetMouseButtons) {
		ResetMouseButtons = 0;
		Save.mButtons = 0;
	}

	independ = mouse & 0x100;
	mouse &= ~independ;
	*events = 0;
	*doneClicks = independ
		? (Save.mButtons & buttons) != (state & buttons)
		: (Save.mButtons & buttons) == (state & buttons);

	if (flags & timer && !Save.expiration)
		Save.expiration = SDL_GetTicks();

	do {
		/* Sleep until something happens rather than polling.
		   This used to be SDL_PumpEvents + a non-blocking
		   SDL_PeepEvents and, on an empty queue, SDL_Delay(10)
		   before going round again — a hundred wakeups a second
		   while the player did nothing.

		   The deadline is measured against Save.expiration, a
		   fixed point, and recomputed on every pass. It must not
		   be restarted here: the loop below discards events it
		   does not care about (modifier keys, motion that crosses
		   no rectangle, ASCII text input), and a stream of those
		   would otherwise push the timer back indefinitely.

		   *doneClicks changes inside the loop, so how long we may
		   sleep is not loop-invariant either. */
		Sint32 waitms;
		if (flags & EVT_MOUSE_BUTTON && *doneClicks >= mouse)
			waitms = 0;  /* nothing left to wait for */
		else if (flags & timer) {
			Uint64 now = SDL_GetTicks();
			Uint64 deadline = Save.expiration + time;
			waitms = (now >= deadline)
			       ? 0 : (Sint32)(deadline - now);
		} else
			waitms = -1; /* only an event ends this wait */

		/* Laeuft eine Animation, darf nicht laenger als ein
		   Bild geschlafen werden -- und vor dem Schlafen wird
		   gezeigt, was sich inzwischen geaendert hat. Endet
		   die Frist, faellt das von selbst wieder weg.

		   Die Wartefrist oben bleibt davon unberuehrt: sie
		   wird weiter vom festen Startpunkt aus gerechnet,
		   nicht hier neu gestartet (Pitfall 16). */
		{
			/* Kein Takt, solange ein Test seine Wartezeit
			   begrenzt.
			 *
			 * WaitInputTestLimitMs bindet eine einzelne
			 * Wartezeit auf wenige Millisekunden, damit
			 * ein Dialog, den niemand beantwortet, nicht
			 * ewig steht. Der Animationstakt greift in
			 * dieselbe Rechnung: er kappt die Schlafdauer
			 * und laesst die Schleife oefter laufen.
			 * Zusammen ergab das eine andere Zahl
			 * gelieferter Tastendruecke -- und der
			 * Differenzlauf beider HASCS-III-Executoren
			 * meldete daraufhin einen abweichenden
			 * Dialog: einmal 18 Ausgabezeilen, einmal
			 * 200. Ein Test, der seine Wartezeit bindet,
			 * animiert nicht. */
			Sint32 takt = WaitInputTestLimitMs
			            ? 0 : AnimTaktMs();
			if (takt) {
				/* Hoechstens ein Bild je Takt -- und
				   das ist der Punkt.
				 *
				 * Diese Schleife laeuft nicht nur,
				 * wenn die Zeit abgelaufen ist: sie
				 * laeuft bei *jedem* Ereignis weiter,
				 * das sie nicht interessiert, und
				 * eine Mausbewegung erzeugt davon
				 * hunderte je Sekunde. Wer hier ohne
				 * Uhr vorzeigt, baut in genau dem
				 * Moment hunderte Vollbilder, in dem
				 * der Spieler auf einen Knopf zielt
				 * -- und alles fuehlt sich traege an,
				 * egal wohin er klickt.
				 *
				 * Nur vorzeigen, nicht neu aufbauen:
				 * was sich im Takt bewegt, liegt in
				 * der Kachelebene, und die zeichnet
				 * ComposeFrame ohnehin neu. */
				Uint64 jetzt = SDL_GetTicks();
				if (jetzt - LetztesTaktBild
				    >= (Uint64)takt) {
					LetztesTaktBild = jetzt;
					if (TaktBildNoetig()) ShowFrame();
				}
				if (waitms < 0 || waitms > takt)
					waitms = takt;
			}
		}

		WaitInputWakeups++;
		if (waitms < 0 ? SDL_WaitEvent(msg)
			       : SDL_WaitEventTimeout(msg, waitms))
		{
			Point oldmLoc;
			WaitInputEvents++;
			SDL_ConvertEventToRenderCoordinates(renderer, msg);
			MausInAltKoordinaten(msg);
			switch (msg->type) {
			case SDL_EVENT_KEY_DOWN:
				if (msg->key.key == SDLK_RSHIFT
				 || msg->key.key == SDLK_LSHIFT
				 || msg->key.key == SDLK_RCTRL
				 || msg->key.key == SDLK_LCTRL
				 || msg->key.key == SDLK_RALT
				 || msg->key.key == SDLK_LALT
				 || msg->key.key == SDLK_LGUI
				 || msg->key.key == SDLK_RGUI)
					continue;
				Save.keyState = msg->key.mod;
				Save.keySym = msg->key.key;
				Save.keyMod = msg->key.mod;
				/* Ein Pfeil laeuft wie der Ziffernblock,
				   zwei quer zueinander schraeg. */
				TastePfeil = PfeilBit(msg->key.key) != 0;
				TasteUmschalt = (msg->key.mod & SDL_KMOD_SHIFT) != 0;
				TasteZiffernblock = msg->key.key >= SDLK_KP_1
				                 && msg->key.key <= SDLK_KP_9;
				if (TastePfeil)
					Save.keySym = (SDL_Keycode)
						PfeilRichtung(&msg->key);
				if (~flags & EVT_KEYBOARD)
					continue;

				*events |= EVT_KEYBOARD;
				break;
			case SDL_EVENT_TEXT_INPUT: {
				/* Kommt heute nie: SDL3 liefert
				 * Texteingabe erst nach
				 * SDL_StartTextInput, und das ruft der
				 * Baum nirgends auf. Ein Umlaut kommt als
				 * KEY_DOWN mit seinem Codepoint (siehe
				 * Keyboard()). Wer die Texteingabe
				 * einschaltet, muss die druckbaren
				 * Zeichen dort abstellen -- sonst kommt
				 * jeder Umlaut doppelt.
				 * Convert UTF-8 text to Atari ST encoding.
				 * Skip ASCII chars — KEY_DOWN handles those. */
				unsigned len;
				unsigned cp = utf8_decode(msg->text.text, &len);
				if (cp < 128)
					continue;   /* ASCII kommt ueber KEY_DOWN */
				/* Der Codepoint, nicht das Atari-Byte: die
				   Engine traegt UTF-8, und ein Eingabefeld
				   ist keine Ausnahme. Umgerechnet wird erst
				   dort, wo ein Byte gebraucht wird. */
				Save.keySym = cp;
				Save.keyMod = 0;
				TastePfeil = 0;
				if (~flags & EVT_KEYBOARD)
					continue;
				*events |= EVT_KEYBOARD;
				break;
			}
			case SDL_EVENT_MOUSE_BUTTON_UP:
				buttonevent = EVT_MOUSE_BUTTON;
				Save.mButtons
					&= ~(1<<msg->button.button);
				goto CountClicks;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
				buttonevent = EVT_MOUSE_BUTTON;
				Save.mButtons
					|= (1<<msg->button.button);
			CountClicks:
				*doneClicks += independ
					? (Save.mButtons & buttons)
					   != (state & buttons)
					: (Save.mButtons & buttons)
					   == (state & buttons);
				Save.mLoc.x = (unsigned)msg->button.x;
				Save.mLoc.y = (unsigned)msg->button.y;

				goto TestMotion;
			case SDL_EVENT_MOUSE_MOTION:
				Save.mLoc.x = (unsigned)msg->motion.x;
				Save.mLoc.y = (unsigned)msg->motion.y;
				/* Die Kachel unter der Maus hervorheben
				   -- hier, vor dem Zweig darunter, der
				   eine Bewegung verwirft, die keinen
				   Bereich kreuzt. Und nur bei einem
				   *Kachelwechsel* ein Bild anfordern:
				   eine Bewegung erzeugt hunderte
				   Ereignisse je Sekunde, ein
				   Kachelwechsel ein paar. Wer auf
				   jedes Ereignis ein Vollbild baut,
				   macht das Zielen traege
				   (Pitfall 16). */
				if (MausWeltDa[1]
				    ? SceneMausSicht((int)MausWeltV[1][0],
				                     (int)MausWeltV[1][1])
				    : SceneMausPixel(Save.mLoc.x,
				                     Save.mLoc.y))
					AnimationBis(
					    (unsigned long)
					    SDL_GetTicks() + 32);
			TestMotion:
				oldmLoc = Save.mLoc;
				if (!Motion(flags,
						mm1flags, rect1,
						mm2flags, rect2,
						&oldmLoc, &Save.mLoc))
					continue;

				*events |= EVT_MOUSE_MOTION;
				break;
			case SDL_EVENT_MOUSE_WHEEL: {
				/* Das Rad zaehlt Zeilen fuer den, der
				 * scrollt (RadWecktWarten: das Fenster
				 * eines Dialogs, DialogViewport) und weckt
				 * nur ihn. Bis 2026-10-17 weckte es jedes
				 * Warten als Return -- und ein Wischen am
				 * Handy (die Seite macht es zum Rad)
				 * schaltete einen Dialog weiter. Es wird
				 * aufsummiert: ein Finger schickt Bruchteile
				 * eines Schritts. */
				extern int ScrollUpRequested;
				extern int ScrollDownRequested;
				static float radSumme;
				/* Das Rad zoomt die Welt (Lew Palm,
				   2026-10-19; bis dahin nur mit Strg),
				   wie zwei Finger im Browser: eine Rastung
				   ein Zehntel. Nicht, wo es blaettert (ein
				   Dialog, RadWecktWarten), und nicht, wenn
				   ein Finger zeigt: die Seite macht aus
				   einem Wischen Radschritte. Mit Strg
				   immer. */
				if ((SDL_GetModState() & SDL_KMOD_CTRL)
				 || (!RadWecktWarten && MausZeigt)) {
					if (msg->wheel.y != 0.0f) {
						ZoomUm(powf(1.1f, msg->wheel.y));
						RedrawWindow(work);
					}
					continue;
				}
				if (!RadWecktWarten) { radSumme = 0.0f; continue; }
				radSumme += msg->wheel.y;
				if (radSumme >= 1.0f) {
					ScrollUpRequested += (int)radSumme;
					radSumme -= (float)(int)radSumme;
				} else if (radSumme <= -1.0f) {
					ScrollDownRequested += (int)(-radSumme);
					radSumme += (float)(int)(-radSumme);
				} else {
					continue;
				}
				Save.keySym = SDLK_RETURN;
				Save.keyMod = 0;
				if (~flags & EVT_KEYBOARD)
					continue;
				*events |= EVT_KEYBOARD;
				break;
			}
			case SDL_EVENT_WINDOW_RESIZED:
			case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
			case SDL_EVENT_WINDOW_EXPOSED:
			case SDL_EVENT_WINDOW_FOCUS_GAINED:
			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			case SDL_EVENT_QUIT: {
				EventCategory cat = CategorizeEvent(msg->type);
				if (~flags & cat)
					continue;
				*events |= cat;
				break;
			}
			default:
				/* FALLTHROUGH */
			case SDL_EVENT_KEY_UP:
				continue;
			}
		} else {
			/* The wait ended without an event: the deadline
			   passed, or waiting failed. Either way there is
			   nothing to dispatch. */
			if (flags & timer
			 && SDL_GetTicks() >= Save.expiration + time)
			{
				Save.expiration = 0;
				*events |= EVT_TIMER;
			} else if (!(flags & EVT_MOUSE_BUTTON)
			    || *doneClicks < mouse)
			{
				continue;
			}
		}

		break;
	} while (!(flags & EVT_MOUSE_BUTTON)
	    || *doneClicks < mouse);

	*mLoc = Save.mLoc;
	*mButtons = Save.mButtons;
	*keyState = Save.keyState;
	*keySym = Save.keySym;
	*keyMod = Save.keyMod;

	if (*doneClicks >= mouse)
		*events |= buttonevent & flags;

	return;
}

char WaitInputNachgereicht;

void WaitInput(unsigned *ref_x, unsigned *ref_y, BITSET *ref_b, char *ref_ch, int WarteZeit)
{
	Uint64 testDeadline;
	if (WaitInputBeobachter) WaitInputBeobachter();
#define xx (*ref_x)
#define yy (*ref_y)
#define ch (*ref_ch)
#define b (*ref_b)

	EventSet flags, events;
	unsigned mouse;
	SDL_Event msg;
	SDL_Rect rect;
	Point mLoc;
	unsigned mButtons;
	SDL_Keymod keyState;
	SDL_Keycode keySym;
	SDL_Keymod keyMod;
	unsigned doneClicks;
	int ok;
	unsigned long time;




	ok = FALSE; b = 0; ch = '\0';
	/* Was die letzte Taste war, sagt nur sie: ein Klick oder Puppets
	   Befehl danach traegt keine Pfeile. */
	TastePfeil = TasteUmschalt = TasteZiffernblock = 0;
	if (NewXMin < 40) { /* Teilbereich aktualisieren */
		rect.x = (int)NewXMin * 16 - XOff + work.x;
		rect.y = (int)NewYMin * 16 - YOff + work.y;
		rect.w = ((int)(NewXMax - NewXMin) + 1) * 16;
		rect.h = ((int)(NewYMax - NewYMin) + 1) * 16;
		if (!WaitInputOhneBild) RedrawWindow(rect);
		NewXMin = 40; NewYMin = 25; NewXMax = 0; NewYMax = 0;
	}
	if (WaitInputNachgereicht) {
		ch = WaitInputNachgereicht;
		WaitInputNachgereicht = '\0';
		return;
	}
	if (PuppetMode) {
		int r = PuppetWaitInput(&xx, &yy, &b, &ch, WarteZeit);
		if (r == 0) ExitWorkstation(0);
		if (r == 1) return;
		/* 2: echte Eingabe -- eine Taste der Bildschirmtastatur, ein
		   Finger --, genommen wie ohne Puppe. */
	}
	mouse = 1; /* zuerst auf loslassen warten */
	/*
	 * A new wait starts its own clock.  MultiEvent clears .expiration
	 * only when the timer fires, but this loop also ends on a key or a
	 * click -- and then the old start time would survive and the next
	 * timed wait would measure its deadline from it, finishing early or
	 * at once.  The original restarts its timer per EventMultiple call
	 * (HASCS_II.205/HASCSSYS.MOD:824); the static only exists so the
	 * MultiEvent calls within one WaitInput share one deadline.
	 */
	Save.expiration = 0;
	testDeadline = WaitInputTestLimitMs
		? SDL_GetTicks() + (Uint64)WaitInputTestLimitMs : 0;
	if (WarteZeit < 0) {
		time = mousetime; /* Wartezeit bis losgelassen */
		flags = keyboard | mouseButton | message | timer;
	} else {
		time = ABS(WarteZeit);
		flags = keyboard | message | timer | (MitKlick ? mouseButton : 0);
	}
	do {
		MultiEvent(flags, mouse, msBut1|msBut2, 0,
			EVT_MOUSE_MOTION, &rect, EVT_MOUSE_MOTION, &rect,
			&msg, time,
			&mLoc, &mButtons,
			&keyState, &keySym, &keyMod, &doneClicks,
			&events);
		if (message & events) Message(&msg);
		if (mouseButton & events) {
			if (mouse == 1) { /* Maus losgelassen */
				losgelassen = TRUE;
				mouse = 257; /* auf Klick warten */
				mousetime = 1;
			} else { /* Maus gedrückt */
				Button(mLoc, mButtons, &ok, ref_x, ref_y, ref_b);
				if (losgelassen)
					mousetime = 1000;
				else
					mousetime = 200; /* ~5 tiles/sec held-button repeat */
				losgelassen = FALSE;
			}
		}
		if (keyboard & events) Keyboard(keySym, keyMod, WarteZeit, flags, ref_ch, &ok);
		if (timer & events) {
			mouse = 257; /* auf gedrückte Maus warten */
			ok = WarteZeit >= 0;
			flags = keyboard | mouseButton | message;
		}
		if (testDeadline) {
			if (SDL_GetTicks() >= testDeadline) {
				/* Nobody is going to type anything. Report
				   the empty answer InputString stops on. */
				ch = '\015';
				ok = TRUE;
			} else {
				/* The loop drops the timer flag once it has
				   fired, and then waits for an event that is
				   never coming. Keep waking it -- and no
				   later than the deadline, or a limit of 5 ms
				   would still cost whatever the loop's own
				   timer happened to be. */
				Uint64 left = testDeadline - SDL_GetTicks();
				flags |= timer;
				if (time == 0 || (Uint64)time > left)
					time = (int)(left ? left : 1);
			}
		}
	} while (!ok);

#undef xx
#undef yy
#undef ch
#undef b
}


/**
 * Wartet auf einen Tastendruck. Zeichnet auch den Fensterinhalt neu.
 */
/* Ein Dialog wartet auf eine Taste (#WAIT 0, V2-Aktion 46, ein voller
   Bildstreifen): in einem Gespraech steht dann "Weiter" (Lew Palm,
   2026-10-24) -- ohne fliessendes Fenster zeigt LayoutWeiterKnopf
   keinen. */
void WaitKey(void)
{
	unsigned x, y; BITSET s; char ch;
	int vorher = WeiterDa;
	WeiterAnbieten(1);
	WaitInput(&x, &y, &s, &ch, -1);
	WeiterAnbieten(vorher);
}

/**
 * Wartet t Einheiten und zeichnet vorher den Fensterinhalt neu. Die
 * (von Alexander gedachten) Einheiten von t sind mit unbekannt! Ich
 * übergebe das mal einfach so an usleep.
 */
void WaitTime(unsigned t)
{
	unsigned mx, my; BITSET mb; char mch;
	WaitInput(&mx, &my, &mb, &mch, t); /* Redraw! */
}


unsigned long GetTime()
{
	return time(NULL);
}

#define RandomCard(x, n) (Rand \
		= ((uint32_t)(Rand * 3141592621UL) + 1) % 0xFFFFFFUL) % n + x

#define Randomize(n) (Rand = n == 0 ? time(NULL) : n)

unsigned Zufall(unsigned n)
{
	if (n == 0) return 0;
	return RandomCard(1,n);
}

void SetzeZufall(unsigned long n)
{
	Randomize(n);
}

/**
 * Behandelt fatale und nichtfatale Fehler. Gibt eine Meldung aus und
 * lässt, je nach Mode, den User eine Entscheidung über Fortführung,
 * Abbruch oder Programmabbruch treffen. So ist es zumindest
 * gedacht. Momentan sind keine Userentscheidungen möglich, bei
 * schwerwiegenden Fehlern wird immer das Programm beendet. HASCS
 * denkt, dass der User immer auf den ersten Button geklickt hat.
 *
 * Mode == -1 bedeutet einen fatalen Fehler (alles Ende)
 * Mode == 0 bedeutet schwerwiegender Fehler, aber die Frage nach dem
 *           Programmabbruch ist dem User überlassen. Momentan wird aber
 *           immer abgebrochen (außer ShowError ist FALSE).
 * Mode == 1 gibt nur eine Meldung aus und das Programm geht weiter
 * Mode == 2 fragt den User nach Abbruch oder Weiter. Momentan "klickt"
 *           er immer auf Abbruch.
 * Mode == 3 gibt nur eine Meldung aus und das Programm geht weiter
 *
 */
jmp_buf ErrorJmpBuf;
int ErrorJmpActive = 0;
unsigned ErrorAufrufe = 0;

void MeldungsFenster(const char *titel, const char *text)
{
    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, titel, text, window))
        fprintf(stderr, "MeldungsFenster: %s\n", SDL_GetError());
}

void Error(char *fehlermeldung, int Mode) {
    /*
     * Mode decides what kind of thing this is. Kirchner's Error shows an
     * alert whose buttons depend on it and leaves the program only for a
     * Mode of 0 or less -- "[ ENDE ]" and "[ ENDE | WEITER ]". Mode 1, 2 and
     * 3 are "[ WEITER ]", "[ ABBRUCH | WEITER ]" and "[ ABBRUCH ]": the
     * player reads them and plays on
     * (vendor/SOURCE/HASCSIII/011195/HASCSSYS.I).
     *
     * This called ExitWorkstation(1) for all of them, so every dialog error
     * -- DialogFehler is Mode 3 -- ended the game.
     *
     * Where the original asks the player, this takes the ENDE branch: there
     * is nobody to ask, and a Mode <= 0 error is a file or memory failure
     * the engine cannot carry on past anyway.
     */
    /* The original suppresses the ALERT here; stderr is not the player's
       screen, and a headless run that says nothing about a failure is how a
       problem reaches a user. So the line is written either way, and only
       the alert -- which is to say the ending -- is suppressed. */
    ErrorAufrufe++;
    fprintf(stderr, "Error(mode=%d%s): %s\n", Mode,
            (Mode >= 0 && !ShowError) ? ", suppressed" : "", fehlermeldung);

    if (Mode >= 0 && !ShowError)
        return;                 /* keine Fehlermeldung */

    if (Mode > 0)
        return;                 /* an alert, not an ending */

    if (ErrorJmpActive) {
        /* Test hook: longjmp back so the test can verify Error was called */
        longjmp(ErrorJmpBuf, 1);
    }

    ExitWorkstation(1);
}

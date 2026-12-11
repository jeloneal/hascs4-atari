/* Teile der Anzeige und des Systems, die der Prüfstand nicht braucht. Was der Atari später wirklich kann, zieht von hier in eigene Dateien um. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <SDL3/SDL.h>
#include "compat.h"
#include "Graphics.h"
#include "System.h"
#include "Global.h"
#include "Layout.h"
#include "SceneRender.h"
#include "Anzeige.h"
#include "Karte.h"
#include "Magic.h"
#include "GameScanner.h"
#include "Spielwahl.h"
#include "Puppet.h"
#include "Sound.h"
#include "Font.h"
#include "plattform.h"

/* ---- System */
char *Name, *Command, *ActPath;
size_t CommandSize;
unsigned NewXMin = RasterBreite, NewYMin = RasterHoehe, NewXMax = 0, NewYMax = 0;
int SpielstaendeFluechtig, MausZeigt = 1, RadWecktWarten, BildschirmTastaturAn;

void InitWorkstation(char *WinName)
{
	static char cwd[DateiPfadLaenge], cmd[PfadLaenge];
	(void)WinName;
	Name = "HASCS4"; Command = cmd; CommandSize = sizeof cmd;
	if (!getcwd(cwd, sizeof cwd - 1)) strcpy(cwd, ".");
	strcat(cwd, "/");
	ActPath = cwd;
	InitGraphics();
	InitSound();
}
void ExitWorkstation(int result) { ProbeEnde(result); }
void MeldungsFenster(const char *titel, const char *text) { fprintf(stderr, "%s: %s\n", titel, text); }
int LoadAndRun(char *Prg, char *Arg) { (void)Prg; (void)Arg; return -1; }
void SpielstaendeHolen(void) {}
void SpielstaendeBewahren(void) {}
int SpielDatenHolen(const char *pfad, const char *name) { (void)pfad; (void)name; return 1; }
void WebSchritt(const char *was) { (void)was; }
void WischenAnbieten(const WischZiel *ziel) { (void)ziel; }
void BildschirmTastatur(int an) { BildschirmTastaturAn = an; }
int VollbildAn(void) { return 1; }
void VollbildSchalten(int an) { (void)an; }
int StartImVollbild(int f, int p, const char *g) { (void)f; (void)p; (void)g; return 1; }
void ZoomUm(float faktor) { (void)faktor; }
void GrafikUmschalten(void) {}
void UpgradeToColorResolution(unsigned scale) { (void)scale; }
int SelectFile(char *msg, char *path, char *file, size_t groesse) { (void)msg; (void)path; (void)file; (void)groesse; return 0; }
int DateiAnbieten(const char *name, const void *d, size_t l, char *ort, size_t n) { (void)name; (void)d; (void)l; (void)ort; (void)n; return 0; }
void *DateiHolen(size_t *laenge) { *laenge = 0; return NULL; }
void ZurueckAnbieten(int an) { (void)an; }
int ZurueckKreuzSichtbar(void) { return 0; }
void WeiterAnbieten(int art) { (void)art; }
void AnimationBis(unsigned long ticks) { (void)ticks; }
void AnimationFlackert(int an) { (void)an; }

/* Das Fenster ist auf dem Atari der Bildschirm: 640x400, wie in System.c ohne Renderer. */
void LayoutJetzt(LayoutTyp *l)
{
	unsigned x1, y1, x2, y2;
	int modus = WorldIsVisible() ? LayoutSpielansicht : LayoutAltschirm;
	LayoutBerechnen(l, 640, 400, MaxSichtmal2 + 1, modus);
	LayoutKontextUebernehmen(l);
	if (modus == LayoutSpielansicht && FensterOffen(&x1, &y1, &x2, &y2))
		LayoutFenster(l, x1, y1, x2, y2, 1);   /* jedes Fenster wird aus seiner Leinwand gesetzt */
}

/* ---- Bilder in Dialogen: ein Bit je Punkt, wie im Original */
static struct { unsigned w, h, pitch; unsigned char *punkte; } Bild;
void SetPicture(unsigned width, unsigned height, void *Picture)
{
	Bild.w = width; Bild.h = height; Bild.pitch = (width + 15) / 16 * 2; Bild.punkte = Picture;
}
const unsigned char *BildPunkte(unsigned *w, unsigned *h, unsigned *pitch)
{
	if (!Bild.punkte) return NULL;
	*w = Bild.w; *h = Bild.h; *pitch = Bild.pitch;
	return Bild.punkte;
}
void SetBuffer(unsigned w, unsigned h, void *b) { (void)w; (void)h; (void)b; }
void Copy(int direction, int sx, int sy, int width, int height, int dx, int dy)
{
	if (direction == 4) {
		if (Bild.punkte) LeinwandKopieren(Bild.punkte, Bild.pitch, sx, sy, width, height, dx, dy);
	} else
		LeinwandKopieren(NULL, 0, sx, sy, width, height, dx, dy);
	BildGeaendert();
}

/* ---- Schrift: keine TrueType-Schrift, GlyphFor nimmt den Zeichensatz des Spiels */
int FontLoad(const char *pfad, int punkte) { (void)pfad; (void)punkte; return 0; }
void FontFree(void) {}
int FontAktiv(void) { return 0; }
const char *FontPfad(void) { return ""; }
const unsigned char *FontGlyph(unsigned cp) { (void)cp; return NULL; }

/* ---- Darstellung der Welt: noch keine */
int SceneRenderEnabled = 0;
SceneEditorTyp SceneEditor;
unsigned long SceneUhr(void) { return (unsigned long)SDL_GetTicks(); }
void SceneKameraSchiebt(int dx, int dy, unsigned dauer) { (void)dx; (void)dy; (void)dauer; }
void SceneKameraStill(void) {}
int AnzeigeTitel, TitelbildDa, TitelbildVorspannAktiv;
unsigned char TitelbildPunkte[32000];
unsigned long TitelbildStand;
/* Die Karte (Taste K) wie in HASCS III: Kirchners Fassung aus Magic.c, in ein Fenster, mit Pfeilen und Ziffern verschiebbar */
void KarteZeigen(void) { unsigned x, y; (void)Vision(44, 1, &x, &y); RestoreScreen(); }
void KarteQuadratZeigen(int x0, int y0, unsigned n) { (void)x0; (void)y0; (void)n; }
int PuppetMode;
unsigned PuppetTimeout;
void PuppetInit(const char *dir) { (void)dir; }

/* ---- Ton: engine/Sound.c (ohne SDL) lädt, plattform/ton.c spielt */

/* ---- zlib: nur die Prüfsumme, aus der mitgelieferten miniz */
#include "miniz/miniz.h"
unsigned long crc32(unsigned long crc, const unsigned char *p, unsigned n) { return mz_crc32(crc, p, n); }

#ifdef __MINT__
/* ---- fehlt in der mathematischen Bibliothek der MiNT-Werkzeuge */
#include <math.h>
float floorf(float x) { return (float)floor(x); }
float ceilf(float x) { return (float)ceil(x); }
#endif

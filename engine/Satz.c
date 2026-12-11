/* Satz -- proportionale Schrift in Fensterpixeln (siehe Satz.h) */
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "compat.h"
#include "Charset.h"
#include "Satz.h"

unsigned long SatzGesetzt;

static const char *const Datei[SatzSchnitte] = {
	"EBGaramond12-Regular.ttf",
	"EBGaramondSC12-Regular.ttf",
	"HASCS4Ziffern-Regular.otf",   /* Linux Libertine, beschnitten */
	"EBGaramond12-Italic.ttf",
};

static char Pfad[SatzSchnitte][1024];
static int Bereit;
static int TTFOffen;

/* Je Schnitt und ganzzahliger Groesse eine geoeffnete Schrift; die Anzeige
   braucht eine Handvoll Groessen, ein Fenster, das seine Groesse aendert,
   neue -- die aeltesten gehen. */
#define SchriftenMax 24
static struct {
	int schnitt, groesse;
	TTF_Font *f;
	unsigned long benutzt;
} Schriften[SchriftenMax];

/* Gesetzte Texte, je Renderer, Schnitt, Groesse und Wortlaut. */
#define TexteMax 512
#define TextLaenge 160
static struct {
	SDL_Renderer *r;
	int schnitt, groesse;
	char text[TextLaenge];
	SDL_Texture *t;
	int w, h;
	unsigned long benutzt;
} Texte[TexteMax];

static unsigned long Uhr;

/* Gemessene Breiten, nach Schnitt, Groesse und Text: die Anzeige und ein
   offenes Fenster messen jedes Bild dieselben Texte, und HarfBuzz je
   Messung kostete am Handy merklich (2026-10-17). SatzFrei vergisst sie. */
#define BreitenMax 4096
#define BreitenText 96
static struct { int schnitt, groesse; float w; char text[BreitenText]; } Breiten[BreitenMax];
unsigned long SatzGemessen;


static int Groesse(float hoehe)
{
	int g = (int)(hoehe + 0.5f);
	return g < 4 ? 4 : g;
}

static TTF_Font *Schrift(SatzSchnitt s, float hoehe)
{
	int g = Groesse(hoehe), i, alt = 0;
	if (!Bereit || s < 0 || s >= SatzSchnitte) return NULL;
	Uhr++;
	for (i = 0; i < SchriftenMax; i++)
		if (Schriften[i].f && Schriften[i].schnitt == (int)s
		 && Schriften[i].groesse == g) {
			Schriften[i].benutzt = Uhr;
			return Schriften[i].f;
		}
	for (i = 0; i < SchriftenMax; i++) {
		if (!Schriften[i].f) { alt = i; break; }
		if (Schriften[i].benutzt < Schriften[alt].benutzt) alt = i;
	}
	if (Schriften[alt].f) {
		/* Was mit dieser Schrift gesetzt ist, bleibt gueltig: es ist
		   schon eine Textur. */
		TTF_CloseFont(Schriften[alt].f);
	}
	Schriften[alt].f = TTF_OpenFont(Pfad[s], (float)g);
	Schriften[alt].schnitt = (int)s;
	Schriften[alt].groesse = g;
	Schriften[alt].benutzt = Uhr;
	return Schriften[alt].f;
}

int SatzLaden(const char *verzeichnis)
{
	int s;
	char neu[SatzSchnitte][1024];
	for (s = 0; s < SatzSchnitte; s++)
		if (snprintf(neu[s], sizeof neu[s], "%s/%s", verzeichnis, Datei[s])
		    >= (int)sizeof neu[s])
			return 0;
	if (Bereit && memcmp(neu, Pfad, sizeof Pfad) == 0) return 1;
	SatzFrei();
	if (!TTFOffen) {
		if (!TTF_Init()) return 0;
		TTFOffen = 1;
	}
	for (s = 0; s < SatzSchnitte; s++) {
		TTF_Font *probe = TTF_OpenFont(neu[s], 12.0f);
		if (!probe) {
			fprintf(stderr, "Satz: %s fehlt (%s)\n", neu[s], SDL_GetError());
			return 0;
		}
		TTF_CloseFont(probe);
	}
	memcpy(Pfad, neu, sizeof Pfad);
	Bereit = 1;
	return 1;
}

int SatzBereit(void) { return Bereit; }

void SatzFrei(void)
{
	int i;
	for (i = 0; i < TexteMax; i++)
		if (Texte[i].t) SDL_DestroyTexture(Texte[i].t);
	memset(Texte, 0, sizeof Texte);
	for (i = 0; i < SchriftenMax; i++)
		if (Schriften[i].f) TTF_CloseFont(Schriften[i].f);
	memset(Schriften, 0, sizeof Schriften);
	memset(Breiten, 0, sizeof Breiten);
	Bereit = 0;
}

int SatzHatAlle(SatzSchnitt s, const char *text)
{
	TTF_Font *f = Schrift(s, 16.0f);
	size_t len;
	if (!f || !text) return 0;
	while (*text) {
		unsigned cp = Utf8Codepoint(text, &len);
		if (len == 0) return 0;
		if (!TTF_FontHasGlyph(f, cp)) return 0;
		text += len;
	}
	return 1;
}

float SatzBreite(SatzSchnitt s, float hoehe, const char *text)
{
	TTF_Font *f;
	int w = 0, h = 0, g = Groesse(hoehe);
	size_t l;
	Uint32 i = 2166136261u;
	const unsigned char *p;
	if (!Bereit || !text || !*text) return 0.0f;
	l = strlen(text);
	if (l < BreitenText) {
		for (p = (const unsigned char *)text; *p; p++) i = (i ^ *p) * 16777619u;
		i = (i ^ (Uint32)s * 31u ^ (Uint32)g * 1009u) % BreitenMax;
		if (Breiten[i].groesse == g && Breiten[i].schnitt == (int)s
		 && strcmp(Breiten[i].text, text) == 0)
			return Breiten[i].w;
	}
	f = Schrift(s, hoehe);
	if (!f) return 0.0f;
	if (!TTF_GetStringSize(f, text, 0, &w, &h)) return 0.0f;
	SatzGemessen++;
	if (l < BreitenText) {
		Breiten[i].schnitt = (int)s;
		Breiten[i].groesse = g;
		Breiten[i].w = (float)w;
		memcpy(Breiten[i].text, text, l + 1);
	}
	return (float)w;
}

float SatzZiffernfeld(float hoehe)
{
	char z[2] = { 0, 0 };
	float max = 0.0f, w;
	for (z[0] = '0'; z[0] <= '9'; z[0]++) {
		w = SatzBreite(SatzZiffern, hoehe, z);
		if (w > max) max = w;
	}
	return max;
}

float SatzZahlBreite(float hoehe, unsigned long n)
{
	char s[32];
	snprintf(s, sizeof s, "%lu", n);
	return (float)strlen(s) * SatzZiffernfeld(hoehe);
}

void SatzKuerzen(SatzSchnitt s, float hoehe, const char *text, float max,
                 char *aus, size_t groesse)
{
	size_t n;
	if (!groesse) return;
	snprintf(aus, groesse, "%s", text ? text : "");
	if (SatzBreite(s, hoehe, aus) <= max) return;
	for (n = Utf8Length(text); n > 0; n--) {
		char k[256];
		size_t l;
		Utf8CopyChars(k, sizeof k - 1, text, n - 1);
		l = strlen(k);
		/* Kein Punkt hinter einem Leerzeichen. */
		while (l > 0 && k[l - 1] == ' ') k[--l] = '\0';
		k[l] = '.'; k[l + 1] = '\0';
		if (SatzBreite(s, hoehe, k) <= max || n == 1) {
			snprintf(aus, groesse, "%s", k);
			return;
		}
	}
}

/* Ein gesetzter Text, aus dem Speicher oder neu. `weg` sagt, ob der
   Aufrufer die Textur nach dem Zeichnen zerstoeren muss (zu lang zum
   Behalten). */
static SDL_Texture *Gesetzt(SDL_Renderer *r, SatzSchnitt s, float hoehe,
                            const char *text, int *w, int *h, int *weg)
{
	TTF_Font *f = Schrift(s, hoehe);
	int g = Groesse(hoehe), i, alt = 0;
	SDL_Color weiss = { 255, 255, 255, 255 };
	SDL_Surface *fl;
	SDL_Texture *t;
	*weg = 0;
	if (!f || !text || !*text) return NULL;
	Uhr++;
	if (strlen(text) < TextLaenge) {
		for (i = 0; i < TexteMax; i++)
			if (Texte[i].t && Texte[i].r == r && Texte[i].schnitt == (int)s
			 && Texte[i].groesse == g && strcmp(Texte[i].text, text) == 0) {
				Texte[i].benutzt = Uhr;
				*w = Texte[i].w; *h = Texte[i].h;
				return Texte[i].t;
			}
	}
	fl = TTF_RenderText_Blended(f, text, 0, weiss);
	if (!fl) return NULL;
	t = SDL_CreateTextureFromSurface(r, fl);
	*w = fl->w; *h = fl->h;
	SDL_DestroySurface(fl);
	if (!t) return NULL;
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
	SatzGesetzt++;
	if (strlen(text) >= TextLaenge) { *weg = 1; return t; }
	for (i = 0; i < TexteMax; i++) {
		if (!Texte[i].t) { alt = i; break; }
		if (Texte[i].benutzt < Texte[alt].benutzt) alt = i;
	}
	if (Texte[alt].t) SDL_DestroyTexture(Texte[alt].t);
	Texte[alt].r = r;
	Texte[alt].schnitt = (int)s;
	Texte[alt].groesse = g;
	snprintf(Texte[alt].text, TextLaenge, "%s", text);
	Texte[alt].t = t;
	Texte[alt].w = *w; Texte[alt].h = *h;
	Texte[alt].benutzt = Uhr;
	return t;
}

float SatzGrundlinie(float oben, float zeile, float hoehe)
{
	/* Die Versalhoehe ist bei beiden Schriften rund zwei Drittel der
	   Schriftgroesse; mittig steht, was zwischen Grundlinie und
	   Versalhoehe liegt. */
	return oben + zeile / 2.0f + hoehe * 0.33f;
}

float SatzSetzen(SDL_Renderer *r, SatzSchnitt s, float hoehe,
                 float x, float grundlinie, const char *text,
                 unsigned char rot, unsigned char gruen, unsigned char blau,
                 unsigned char alpha)
{
	int w = 0, h = 0, weg;
	TTF_Font *f = Schrift(s, hoehe);
	SDL_Texture *t;
	SDL_FRect d;
	if (!r || !f) return 0.0f;
	t = Gesetzt(r, s, hoehe, text, &w, &h, &weg);
	if (!t) return 0.0f;
	d.x = SDL_roundf(x);
	d.y = SDL_roundf(grundlinie - (float)TTF_GetFontAscent(f));
	d.w = (float)w;
	d.h = (float)h;
	SDL_SetTextureColorMod(t, rot, gruen, blau);
	SDL_SetTextureAlphaMod(t, alpha);
	SDL_RenderTexture(r, t, NULL, &d);
	if (weg) SDL_DestroyTexture(t);
	return (float)w;
}

void SatzZahl(SDL_Renderer *r, float hoehe, float rechts, float grundlinie,
              unsigned long n, unsigned char rot, unsigned char gruen,
              unsigned char blau, unsigned char alpha)
{
	char s[32], z[2] = { 0, 0 };
	float feld = SatzZiffernfeld(hoehe), x;
	size_t i, l;
	snprintf(s, sizeof s, "%lu", n);
	l = strlen(s);
	x = rechts - (float)l * feld;
	for (i = 0; i < l; i++) {
		z[0] = s[i];
		SatzSetzen(r, SatzZiffern, hoehe,
		           x + (feld - SatzBreite(SatzZiffern, hoehe, z)) / 2.0f,
		           grundlinie, z, rot, gruen, blau, alpha);
		x += feld;
	}
}

/* Die Anzeige als eigene Ebene. Siehe Anzeige.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <SDL3/SDL.h>
#include "compat.h"
#include "Anzeige.h"
#include "GameScanner.h"   /* ActiveGameTitle */
#include "Charset.h"
#include "Font.h"
#include "Global.h"
#include "Graphics.h"
#include "Output.h"
#include "SceneRender.h"
#include "Screen.h"
#include "Satz.h"
#include "Zeilensatz.h"
#include "System.h"
#include "Formular.h"
#include <limits.h>

/* Bis wann (SceneUhr) die Anzeige, wie sie zuletzt gesetzt wurde, gilt:
   was beim Setzen von der Uhr abhaengt, sagt hier, wann es sich aendert. */
static unsigned long AnzeigeGiltBis = ULONG_MAX;
static void AnzeigeGiltHoechstensBis(unsigned long t)
{
	if (t < AnzeigeGiltBis) AnzeigeGiltBis = t;
}
/* Gesetzt wird in den Speicher: dann fragt die Symbolreihe die Maus nicht
   selbst -- AnzeigeSetzen hat es vorher getan, im Fenster. */
static int AnzeigeImSpeicher;

unsigned long AnzeigeBilder;
unsigned long AnzeigeLernenGezeigt;
unsigned long AnzeigeWahlGezeigt;
unsigned long FliessBilderGesetzt;
unsigned long FliessBlockZeilenGesetzt;
unsigned long WeiterBilder;
float FliessBildBreite;

/* Zwei Paletten. Kirchners Grafik (F1, o) zeigt auch die Anzeige wie das
 * Original: weisses Papier, schwarze Tinte. Die neue ist dasselbe in
 * warm -- ein Papierton statt Weiss, damit die Anzeige neben einer
 * dunklen Welt nicht blendet, und die Beschriftungen leiser als die
 * Werte, damit das Auge die Zahlen findet. Gewaehlt, nicht gemessen; das
 * Feintuning hat Lew Palm auf spaeter gelegt. */
typedef struct { Uint8 r, g, b; } Farbe;
typedef struct {
	Farbe papier, tinte, leise, kopf, kopfText, kopfLeise, linie;
	Uint8 linieAlpha;
	Farbe markierung;   /* der Grund einer gewaehlten Zeile */
} Palette;

static const Palette PaletteNeu = {
	{ 234, 227, 210 }, {  40,  33,  28 }, { 118, 104,  90 },
	{  40,  33,  28 }, { 234, 227, 210 }, { 168, 154, 134 },
	{  40,  33,  28 }, 80,
	{ 214, 201, 176 }
};
static const Palette PaletteAlt = {
	{ 255, 255, 255 }, {   0,   0,   0 }, {   0,   0,   0 },
	{   0,   0,   0 }, { 255, 255, 255 }, { 255, 255, 255 },
	{   0,   0,   0 }, 255,
	{ 255, 255, 255 }
};

static void Umriss(SDL_Renderer *r, LayoutRect q, float d, Farbe f);
static void FokusRahmen(SDL_Renderer *r, LayoutRect q, float u);
static void Flaeche(SDL_Renderer *r, LayoutRect q, Farbe f, Uint8 a)
{
	SDL_FRect d = { q.x, q.y, q.w, q.h };
	SDL_SetRenderDrawBlendMode(r, a == 255 ? SDL_BLENDMODE_NONE
	                                       : SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, f.r, f.g, f.b, a);
	SDL_RenderFillRect(r, &d);
}

/* ---- Schrift ------------------------------------------------------------
 *
 * Die Anzeige setzt in Zellen wie der alte Schirm -- eine Zelle halb so
 * breit wie hoch --, aber in der Groesse, die sie wirklich hat. Ein
 * Zeichen kommt aus der TrueType-Schrift in der naechstgroesseren ganzen
 * Skala und wird auf die Zelle heruntergerechnet; unter Kirchners Grafik
 * und fuer ein Zeichen, das die Schrift nicht kennt, aus GlyphFor, also
 * dem Satz des Spiels, Pixel fuer Pixel. Behalten werden die Zeichen als
 * Texturen, weiss mit Deckung im Alphakanal, und eingefaerbt wird beim
 * Zeichnen. */
#define GlyphBis 0x180

/* Je Skala ein Satz, weil Anzeige und offenes Fenster im selben Bild in
   verschiedenen Groessen setzen koennen. */
static struct {
	SDL_Renderer *r;
	int           neu;
	SDL_Texture  *t[9][GlyphBis];
	unsigned char da[9][GlyphBis];   /* 0 unbekannt, 1 da, 2 leer */
} Glyphen;

static void GlyphenLeeren(void)
{
	unsigned k, i;
	for (k = 0; k < 9; k++)
		for (i = 0; i < GlyphBis; i++)
			if (Glyphen.t[k][i]) SDL_DestroyTexture(Glyphen.t[k][i]);
	memset(&Glyphen, 0, sizeof Glyphen);
}

static SDL_Texture *GlyphBauen(SDL_Renderer *r, unsigned cp, unsigned skala,
                               int neu)
{
	static Uint32 px[8 * 8 * 16 * 8];
	const unsigned char *g = NULL;
	unsigned gw = 8, gh = 16, i, tinte = 0;
	SDL_Texture *t;

	if (neu) g = FontGlyphHiRes(cp, skala, &gw, &gh);
	if (g) {
		for (i = 0; i < gw * gh; i++) {
			px[i] = 0x00FFFFFFu | ((Uint32)g[i] << 24);
			tinte |= g[i];
		}
	} else {
		const unsigned char *b = GlyphFor(cp);
		gw = 8; gh = 16;
		for (i = 0; i < gw * gh; i++) {
			unsigned on = (b[i / 8] >> (7 - i % 8)) & 1;
			px[i] = on ? 0xFFFFFFFFu : 0x00FFFFFFu;
			tinte |= on;
		}
	}
	if (!tinte) return NULL;
	t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
	                      SDL_TEXTUREACCESS_STATIC, (int)gw, (int)gh);
	if (!t) return NULL;
	SDL_UpdateTexture(t, NULL, px, (int)(gw * sizeof(Uint32)));
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	SDL_SetTextureScaleMode(t, g ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
	return t;
}

static SDL_Texture *Glyph(SDL_Renderer *r, unsigned cp, unsigned skala,
                          int *wegwerfen)
{
	int neu = NeueGrafik && FontAktiv();
	*wegwerfen = 0;
	if (Glyphen.r != r || Glyphen.neu != neu) {
		GlyphenLeeren();
		Glyphen.r = r; Glyphen.neu = neu;
	}
	if (cp >= GlyphBis || skala > 8) {
		*wegwerfen = 1;
		return GlyphBauen(r, cp, skala, neu);
	}
	if (!Glyphen.da[skala][cp]) {
		Glyphen.t[skala][cp] = GlyphBauen(r, cp, skala, neu);
		Glyphen.da[skala][cp] = Glyphen.t[skala][cp] ? 1 : 2;
	}
	return Glyphen.t[skala][cp];
}

/* Die Zellhoehe der Anzeige in diesem Bild. */
static float Zelle;

/* Setzt dieses Bild proportional (Satz.h)? Unter der neuen Grafik, wenn
   die mitgelieferten Schriften da sind; unter Kirchners (F1) und ohne
   sie wie bisher in Zellen. Die Spalten bleiben dieselben -- gemessen
   ueber alle 27 Spiele, siehe Stand() --, nur steht darin jetzt eine
   Beschriftung in Garamond und eine Zahl rechtsbuendig mit festen
   Ziffernfeldern. */
static int Satzweise;
static float TextHoehe(void) { return Zelle * 0.86f; }

static float Grundlinie(LayoutRect zeile, float hoehe)
{
	return SatzGrundlinie(zeile.y, zeile.h, hoehe);
}

static unsigned SkalaFuer(float zh)
{
	unsigned s = (unsigned)(zh / 16.0f + 0.999f);
	return s < 1 ? 1 : s > 8 ? 8 : s;
}

/* Ein Zeichen in eine Zelle von zh/2 mal zh Pixeln, mit Deckkraft
   `alpha`. Die Zeichen sind geteilt, also wird die Deckkraft danach
   zurueckgesetzt. */
static void ZeichenInAlpha(SDL_Renderer *r, unsigned cp, float x, float y,
                           float zh, Farbe f, unsigned char alpha)
{
	int weg;
	SDL_Texture *t;
	SDL_FRect d;
	if (cp == 0 || cp == ' ' || alpha == 0) return;
	t = Glyph(r, cp, SkalaFuer(zh), &weg);
	if (!t) return;
	d.x = x; d.y = y; d.w = zh / 2.0f; d.h = zh;
	SDL_SetTextureColorMod(t, f.r, f.g, f.b);
	SDL_SetTextureAlphaMod(t, alpha);
	SDL_RenderTexture(r, t, NULL, &d);
	SDL_SetTextureAlphaMod(t, 255);
	if (weg) SDL_DestroyTexture(t);
}

static void ZeichenIn(SDL_Renderer *r, unsigned cp, float x, float y,
                      float zh, Farbe f)
{
	ZeichenInAlpha(r, cp, x, y, zh, f, 255);
}

static void ZeichenSetzen(SDL_Renderer *r, unsigned cp, float x, float y,
                          Farbe f)
{
	ZeichenIn(r, cp, x, y, Zelle, f);
}

/* Ein Text ab Zelle `spalte` einer Zeile, hoechstens `max` Zeichen. */
static void TextIn(SDL_Renderer *r, LayoutRect zeile, float spalte,
                   const char *s, unsigned max, Farbe f)
{
	float x = zeile.x + spalte * Zelle / 2.0f;
	float y = zeile.y + (zeile.h - Zelle) / 2.0f;
	unsigned n = 0;
	while (*s && n < max) {
		size_t len;
		unsigned cp = Utf8Codepoint(s, &len);
		ZeichenSetzen(r, cp, x, y, f);
		x += Zelle / 2.0f;
		s += len;
		n++;
	}
}

unsigned SchriftSetzenAlpha(SDL_Renderer *r, float x, float y, float zh,
                            const char *s, unsigned max,
                            unsigned char rot, unsigned char gruen,
                            unsigned char blau, unsigned char alpha)
{
	Farbe f = { rot, gruen, blau };
	unsigned n = 0;
	if (!r || !s || zh <= 0.0f) return 0;
	while (*s && n < max) {
		size_t len;
		unsigned cp = Utf8Codepoint(s, &len);
		ZeichenInAlpha(r, cp, x, y, zh, f, alpha);
		x += zh / 2.0f;
		s += len;
		n++;
	}
	return n;
}

unsigned SchriftSetzen(SDL_Renderer *r, float x, float y, float zh,
                       const char *s, unsigned max,
                       unsigned char rot, unsigned char gruen,
                       unsigned char blau)
{
	return SchriftSetzenAlpha(r, x, y, zh, s, max, rot, gruen, blau, 255);
}

static void TextMittig(SDL_Renderer *r, LayoutRect zeile, const char *s, Farbe f)
{
	unsigned platz;
	if (Satzweise) {
		char k[256];
		float h = TextHoehe(), w;
		SatzKuerzen(SatzText, h, s, zeile.w, k, sizeof k);
		w = SatzBreite(SatzText, h, k);
		SatzSetzen(r, SatzText, h, zeile.x + (zeile.w - w) / 2.0f,
		           Grundlinie(zeile, h), k, f.r, f.g, f.b, 255);
		return;
	}
	platz = (unsigned)(zeile.w / (Zelle / 2.0f));
	size_t n = Utf8Length(s);
	if (n > platz) n = platz;
	TextIn(r, zeile, ((zeile.w / (Zelle / 2.0f)) - (float)n) / 2.0f, s,
	       (unsigned)n, f);
}

/* Eine Beschriftung aus der Texttabelle des Spiels, gekuerzt
   (LabelKuerzen), in die Zellen ab `spalte`. */
static void Beschriftung(SDL_Renderer *r, LayoutRect zeile, float spalte,
                         const char *nummer, unsigned breite, Farbe f)
{
	char a[256], k[256];
	TextNachschlagen(nummer, a, sizeof a);
	if (Satzweise) {
		/* Eine Beschriftung, die ihre Luecke selbst traegt (" Grad",
		   " von", siehe Stand), bekommt sie als ganze Zelle -- ein
		   Garamond-Leerzeichen ist ein Viertel davon, und der Wert
		   davor stuende fast am Wort. */
		const char *b = a;
		float h = TextHoehe(), luecke = 0.0f;
		while (*b == ' ') { b++; luecke += 1.0f; }
		if (luecke > (float)breite) luecke = (float)breite;
		SatzKuerzen(SatzText, h, b, ((float)breite - luecke) * Zelle / 2.0f,
		            k, sizeof k);
		SatzSetzen(r, SatzText, h, zeile.x + (spalte + luecke) * Zelle / 2.0f,
		           Grundlinie(zeile, h), k, f.r, f.g, f.b, 255);
		return;
	}
	LabelKuerzen(a, breite, k, sizeof k);
	TextIn(r, zeile, spalte, k, breite, f);
}

/* Eine Zahl rechtsbuendig in `breite` Zellen ab `spalte`, wie PrintCard. */
static void Zahl(SDL_Renderer *r, LayoutRect zeile, float spalte,
                 unsigned long n, unsigned breite, Farbe f)
{
	char s[32];
	if (Satzweise) {
		float h = TextHoehe();
		SatzZahl(r, h, zeile.x + (spalte + (float)breite) * Zelle / 2.0f,
		         Grundlinie(zeile, h), n, f.r, f.g, f.b, 255);
		return;
	}
	snprintf(s, sizeof s, "%*lu", (int)breite, n);
	TextIn(r, zeile, spalte, s, (unsigned)strlen(s), f);
}

/* Beschriftung und Wert als Paar. In Zellen steht jedes in seinem
   Feld; im Satz darf die Beschriftung bis kurz vor die Zahl reichen --
   die steht rechtsbuendig, und links von ihr ist Platz. "TP" ist in
   Garamond breiter als zwei halbe Zellen. */
static void Paar(SDL_Renderer *r, const Palette *p, LayoutRect zeile,
                 float lsp, const char *nummer, unsigned lbreite,
                 float wsp, unsigned long wert, unsigned wbreite)
{
	if (Satzweise) {
		float h = TextHoehe();
		float rechts = zeile.x + (wsp + (float)wbreite) * Zelle / 2.0f;
		float bis = rechts - SatzZahlBreite(h, wert) - Zelle * 0.35f;
		float frei = bis - (zeile.x + lsp * Zelle / 2.0f);
		unsigned breite = frei > 0.0f ? (unsigned)(frei / (Zelle / 2.0f)) : 0;
		if (breite < lbreite) breite = lbreite;
		Beschriftung(r, zeile, lsp, nummer, breite, p->leise);
	} else
		Beschriftung(r, zeile, lsp, nummer, lbreite, p->leise);
	Zahl(r, zeile, wsp, wert, wbreite, p->tinte);
}

static LayoutRect Zeile(LayoutRect block, unsigned i, unsigned von)
{
	LayoutRect z = block;
	z.h = block.h / (float)von;
	z.y = block.y + z.h * (float)i;
	return z;
}

/* ---- Bilder ------------------------------------------------------------ */

/* Ein Kachelbild aus Bank 0..3. Ein Ersatzbild hat seinen Alphakanal; ein
   Mono-Bild hat weisses Papier, und das wird multipliziert statt
   gedeckt -- so verschwindet das Papier auf dem Papierton der Anzeige,
   und die Tinte bleibt. */
static void Bild(SDL_Renderer *r, int bank, unsigned index, LayoutRect q)
{
	int farbig = 0;
	SDL_FRect quelle;
	SDL_Texture *t = SceneBankTextur(r, bank, index, &farbig, &quelle);
	SDL_FRect d;
	/* Auf ganze Pixel: die Symbole sind aus vier Kachelbildern
	   zusammengesetzt, und zwischen zwei Rechtecken mit gebrochenen
	   Kanten blieb eine Fuge, durch die das Papier schien -- ein feines
	   Kreuz in jedem Symbol. */
	d.x = SDL_floorf(q.x + 0.5f);
	d.y = SDL_floorf(q.y + 0.5f);
	d.w = SDL_floorf(q.x + q.w + 0.5f) - d.x;
	d.h = SDL_floorf(q.y + q.h + 0.5f) - d.y;
	if (!t) return;
	if (farbig) {
		SDL_RenderTexture(r, t, &quelle, &d);
		return;
	}
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_MUL);
	SDL_RenderTexture(r, t, &quelle, &d);
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
}

static void GegenstandBild(SDL_Renderer *r, const GegenstandTyp *g, LayoutRect q)
{
	int bank;
	unsigned index;
	SceneNumberToBank(GegenSpriteNummer(g), &bank, &index);
	Bild(r, bank, index, q);
}

/* ---- Die Teile --------------------------------------------------------- */

/* Eine feine Linie mitten in der Luft zwischen zwei Teilen -- was im
   alten Schirm ein Balken aus Kacheln war. */
static void Linie(SDL_Renderer *r, const Palette *p, LayoutRect oben,
                  LayoutRect unten, LayoutRect breite)
{
	LayoutRect q;
	float dicke = Zelle * 0.06f < 1.0f ? 1.0f : Zelle * 0.06f;
	q.x = breite.x;
	q.w = breite.w;
	q.y = (oben.y + oben.h + unten.y) / 2.0f - dicke / 2.0f;
	q.h = dicke;
	Flaeche(r, q, p->linie, p->linieAlpha);
}

static const Farbe BalkenTP = { 190, 40, 30 }, BalkenNahrung = { 140, 92, 42 },
                   BalkenGrund = { 120, 104, 88 };

/* Ein duenner Balken am Fuss einer Zeile, von Zelle `von` bis `bis`. */
static void Balken(SDL_Renderer *r, LayoutRect zeile, float von, float bis,
                   float anteil, Farbe f, Uint8 a)
{
	LayoutRect q;
	float d = Zelle * 0.09f < 2.0f ? 2.0f : Zelle * 0.09f;
	if (anteil < 0.0f) anteil = 0.0f;
	if (anteil > 1.0f) anteil = 1.0f;
	q.x = zeile.x + von * Zelle / 2.0f;
	q.w = (bis - von) * Zelle / 2.0f;
	q.y = zeile.y + zeile.h - d - Zelle * 0.04f;
	q.h = d;
	Flaeche(r, q, BalkenGrund, 60);
	q.w *= anteil;
	if (q.w > 0.0f) Flaeche(r, q, f, a);
}

static void Werte(SDL_Renderer *r, const Palette *p, LayoutRect b)
{
	/* Die Spalten der alten Anzeige, in Zellen: Beschriftung bis zehn
	   Zeichen, der Wert zweistellig dahinter, zwei Spalten -- je elf
	   Zellen, von denen eine die Luecke vor dem Wert ist. Die
	   Beschriftung kommt aus der Texttabelle des *Spiels* und ist fuer
	   dessen eigenes Layout geschrieben, also wird sie gekuerzt statt
	   gehofft: Das Taschentuch nennt einen Basiswert "Fingerfertigkeit".
	   (Bis L5, Schritt 7, stand das bei PrintCharakter, das dieselben
	   Spalten in den alten Schirm schrieb.) */
	static const char *nr[6] = { "#10#", "#11#", "#12#", "#13#", "#14#", "#15#" };
	const unsigned wert[6] = { Spieler.St, Spieler.Ge, Spieler.Ko,
	                           Spieler.In, Spieler.Zt, Spieler.Ch };
	unsigned i;
	for (i = 0; i < 6; i++) {
		LayoutRect z = Zeile(b, i / 2, 3);
		float sp = i % 2 ? 14.0f : 0.0f;
		/* Charisma nur, wo das Spiel es hat -- siehe Rules.HasCharisma. */
		if (i == 5 && !Rules.HasCharisma) continue;
		Paar(r, p, z, sp, nr[i], 10, sp + 11.0f, wert[i], 2);
	}
}

static void Stand(SDL_Renderer *r, const Palette *p, LayoutRect b)
{
	/* Sechs Angaben auf zwei Zeilen, alle positioniert und alle
	 * gekuerzt -- und die Spalten sind gerechnet, nicht geraten.
	 *
	 * HASCS III zeichnet diesen Block selbst so: Beschriftung bei 68, der
	 * Wert fliessend dahinter (HASCSIII/250295/HASCSGLO.I). HASCS II hatte
	 * ein ganz anderes Layout -- alles ab Spalte 60 und *ein* Eintrag je
	 * Zeile (HASCS_II.204/HASCSGLO.MOD, Zeilen 11 bis 15) --, und daher
	 * stammt die Polsterung in "#404#". Der Port zeichnete HASCS-II-
	 * Beschriftungen in HASCS-III-Geometrie, und fliessend heisst: eine
	 * Beschriftung, die eine Spalte zu lang ist, klebt an ihrem Wert.
	 * Gemessen waren das 22 von 27 Spielen bei der Nahrung und alle 27
	 * beim Gold, sobald der Betrag fuenfstellig wird.
	 *
	 * Die Breiten kommen aus einer Messung ueber alle 27 Spiele:
	 * #400# hoechstens 2 ("EP"), #401# 5 (" Grad"), #402# 2, #403# 4
	 * (" von"), #404# 8 ("Proviant"), #405# 11 ("Silberlinge").
	 *
	 * **#401# und #403# tragen ihre Luecke selbst** (" Grad", " von"),
	 * #404# und #405# nicht. Der erste Anlauf hat das uebersehen und eine
	 * Kollision gegen eine andere getauscht: auf dem Schirm stand dann
	 * "Grad 0Nahrung" und "6Silber.", also der *Wert* an der naechsten
	 * Beschriftung statt die Beschriftung an ihrem Wert. Vor #404# und
	 * #405# steht deshalb eine Spalte Luft.
	 *
	 * Damit rechnet die erste Zeile so: 2 + Luecke + 6 + 5 + 2 + Luecke
	 * + 7 + Luecke + 3 = 28 Zellen. "Nahrung" (7) passt ungekuerzt,
	 * "Proviant" (8) wird zu "Provia.".
	 *
	 * In der zweiten ist das Trefferpunktefeld von 5 auf 4 Stellen
	 * verengt -- TPMax ist dreistellig, mehr als 999 Trefferpunkte kann
	 * also ohnehin kein Spiel darstellen --, und das schafft der
	 * Goldbeschriftung 7 Spalten: "Gold" und "Kreuzer" passen,
	 * "Silberlinge" wird zu "Silber.".
	 *
	 * Die uebrigen Feldbreiten folgen HASCSGLO.I: 6 fuer EP, 2 fuer Grad,
	 * 3 fuer TPMax, 3 fuer Nahrung, 5 fuer Gold. (Bis L5, Schritt 7,
	 * stand das bei PrintCharakter, das dieselben Spalten in den alten
	 * Schirm schrieb.) */
	LayoutRect z = Zeile(b, 0, 2);
	Paar(r, p, z,  0.0f, "#400#", 2,  3.0f, Spieler.EP, 6);
	Paar(r, p, z,  9.0f, "#401#", 5, 14.0f, Spieler.Grad, 2);
	/* Gesparte Aufstiege, klein und leise hinter dem Grad (Lew Palm,
	   2026-10-15): nur in einem Spiel mit Lehrmeister (Rules.Stufe.Frage)
	   und nur, wenn einer gespart ist. Unter F1 ist dafuer kein Platz,
	   wie fuer die Balken. */
	if (Satzweise && Rules.Stufe.Frage && Spieler.Lernen > 0) {
		/* Vor der Zahl, an das Wort "Grad" gehaengt: hinter ihr beginnt
		   in derselben Zelle die Nahrung. */
		char t[16];
		float h = TextHoehe() * 0.55f;
		float rechts = z.x + 16.0f * Zelle / 2.0f;
		float zahl = rechts - SatzZahlBreite(TextHoehe(), Spieler.Grad);
		snprintf(t, sizeof t, "+%u", Spieler.Lernen);
		SatzSetzen(r, SatzZiffern, h,
		           zahl - SatzBreite(SatzZiffern, h, t) - Zelle * 0.18f,
		           Grundlinie(z, TextHoehe()) - TextHoehe() * 0.38f, t,
		           p->leise.r, p->leise.g, p->leise.b, 255);
		AnzeigeLernenGezeigt++;
	}
	Paar(r, p, z, 17.0f, "#404#", 7, 25.0f, Spieler.Nahrung, 3);
	z = Zeile(b, 1, 2);
	Paar(r, p, z,  0.0f, "#402#", 2,  3.0f, Spieler.TP, 4);
	Paar(r, p, z,  7.0f, "#403#", 4, 11.0f, Spieler.TPMax, 3);
	Paar(r, p, z, 15.0f, "#405#", 7, 23.0f, Spieler.Gold, 5);
	if (Satzweise) {
		/* Ein Balken unter TP und Nahrung (Lew Palm, 2026-10-12): die
		   Laenge liest man aus dem Augenwinkel, die Zahl nicht. Die TP
		   von TPMax, rot, unter einem Viertel pulsierend; die Nahrung
		   hat kein Maximum, also bis 100 -- so viel gibt HASCS I zum
		   Start --, braun, unter 10 rot: ohne Nahrung gehen
		   Trefferpunkte ab. */
		unsigned long t = SceneUhr();
		float tp = Spieler.TPMax ? (float)Spieler.TP / (float)Spieler.TPMax : 0.0f;
		float na = (float)Spieler.Nahrung / 100.0f;
		Uint8 a = 255;
		if (Spieler.TP * 4 < Spieler.TPMax) {
			a = (Uint8)(150.0f + 105.0f * (0.5f + 0.5f * SDL_sinf((float)t * 0.007f)));
			AnimationBis(t + 100);
			AnzeigeGiltHoechstensBis(t);
		}
		Balken(r, Zeile(b, 1, 2), 0.0f, 14.0f, tp, BalkenTP, a);
		Balken(r, Zeile(b, 0, 2), 17.0f, 28.0f, na,
		       Spieler.Nahrung < 10 ? BalkenTP : BalkenNahrung, 255);
	}
}

static void Ausruestung(SDL_Renderer *r, const Palette *p, LayoutRect z,
                        unsigned symbol, const GegenstandTyp *g)
{
	LayoutRect q = z;
	char text[256];
	unsigned platz;
	q.w = q.h;
	Bild(r, 2, symbol, q);
	if (g->KennNummer == 0) return;
	q.x = z.x + z.h * 1.25f;
	GegenstandBild(r, g, q);
	GegenstandText(g, text, sizeof text);
	z.x += z.h * 2.6f;
	z.w -= z.h * 2.6f;
	if (Satzweise) {
		char k[256];
		float h = TextHoehe();
		SatzKuerzen(SatzText, h, text, z.w, k, sizeof k);
		SatzSetzen(r, SatzText, h, z.x, Grundlinie(z, h), k,
		           p->tinte.r, p->tinte.g, p->tinte.b, 255);
		return;
	}
	platz = (unsigned)(z.w / (Zelle / 2.0f));
	TextIn(r, z, 0.0f, text, platz, p->tinte);
}

/* Die Symbole von HASCS IV (sprites/symbole/, gezeichnet 2026-10-12):
   eigene Bilder statt der 2 x 2 Zeichen aus dem Satz des Spiels, im Stil
   der neu gezeichneten Welt -- ein Lagerfeuer zum Ausruhen, ein Rucksack
   fuer das Inventar (Lew Palm). Unter Kirchners Grafik seine. */
enum { SymLupe = AnzMenueFelder, SymHand, SymMund, SymFalle, SymbolZahl };
static const char *const SymbolName[SymbolZahl] = {
	"leiter_hoch", "leiter_runter", "reiten", "rucksack",
	"karte", "ausruhen", "system",
	/* 2026-10-23: die Lupe der kurzen Leiste, und was neben dem Helden
	   von Hand geht -- etwas untersuchen. */
	"lupe", "untersuchen",
	/* 2026-10-24: der Mund, ansprechen. */
	"mund",
	/* 2026-11-16: das Warnzeichen einer gefundenen Falle, in der Welt
	   (SceneRender.c, FallenZeichnen; Lews Entwurf vom 2026-10-26). */
	"falle"
};
static const char *const KnopfName[AnzMenueFelder] = {
	"Leiter hinauf (<)", "Leiter hinunter (>)", "Auf- und absteigen (B)",
	"Rucksack (R)", "Karte (K)", "Ausruhen (E)", "Systemmen\xc3\xbc (Esc)"
};
static SDL_Texture *Symbol[SymbolZahl];
static SDL_Renderer *SymbolRenderer;
static int SymboleVersucht;

const char *AnzeigeKnopfName(int teil)
{
	int i = teil - AnzMenue;
	if (LayoutIstKontext(teil)) {
		/* Ein Knopf neben dem Helden sagt, was er hier tut. */
		const LayoutTyp *l = LayoutAktuell();
		unsigned k = (unsigned)(teil - AnzKontext);
		if (k >= l->kontextZahl) return NULL;
		switch (l->kontextFeld[k]) {
		case 0: return "Leiter hinauf (<)";
		case 1: return "Leiter hinunter (>)";
		case KontextUntersuchen: return "Untersuchen (U)";
			default: return NULL;
		}
	}
	if (teil == AnzLupe) return "Lupe: ansehen (L)";
	if (teil == AnzMund) return "Mund: ansprechen (A)";
	if (i == 2 && SReitet & Spieler.Status) return "Absteigen (B)";
	return i >= 0 && i < AnzMenueFelder ? KnopfName[i] : NULL;
}

int AnzeigeUeber = -1;
unsigned long KontextAufleuchten;
static unsigned long UeberSeit;

static int SymboleLaden(SDL_Renderer *r)
{
	unsigned i;
	if (SymbolRenderer != r) {
		for (i = 0; i < SymbolZahl; i++)
			if (Symbol[i]) SDL_DestroyTexture(Symbol[i]);
		memset(Symbol, 0, sizeof Symbol);
		SymbolRenderer = r;
		SymboleVersucht = 0;
	}
	if (!SymboleVersucht) {
		SymboleVersucht = 1;
		for (i = 0; i < SymbolZahl; i++) {
			char pfad[256];
			unsigned w, h;
			uint8_t *px;
			SDL_Surface *s;
			snprintf(pfad, sizeof pfad, "sprites/symbole/%s.png", SymbolName[i]);
			px = PngLesen(pfad, &w, &h);
			if (!px) continue;
			/* Pixelkunst in jeder Groesse: erst mit dem naechsten
			   Nachbarn aufs Vierfache, dann linear auf das Ziel --
			   scharfe Kanten, und keine Pixel ungleicher Breite, wie
			   sie ein krummer Massstab mit dem naechsten Nachbarn gaebe. */
			{
				unsigned f = 4, x, y;
				uint8_t *gross = malloc((size_t)w * h * f * f * 4);
				if (gross) {
					for (y = 0; y < h * f; y++)
						for (x = 0; x < w * f; x++)
							memcpy(gross + ((size_t)y * w * f + x) * 4,
							       px + ((size_t)(y / f) * w + x / f) * 4, 4);
					s = SDL_CreateSurfaceFrom((int)(w * f), (int)(h * f),
					                          SDL_PIXELFORMAT_RGBA32, gross,
					                          (int)(w * f * 4));
					if (s) {
						Symbol[i] = SDL_CreateTextureFromSurface(r, s);
						SDL_DestroySurface(s);
						if (Symbol[i]) {
							SDL_SetTextureBlendMode(Symbol[i], SDL_BLENDMODE_BLEND);
							SDL_SetTextureScaleMode(Symbol[i], SDL_SCALEMODE_LINEAR);
						}
					}
					free(gross);
				}
			}
			free(px);
		}
	}
	for (i = 0; i < SymbolZahl; i++)
		if (!Symbol[i]) return 0;
	return 1;
}

SDL_Texture *AnzeigeFallenSymbol(SDL_Renderer *r)
{
	(void)SymboleLaden(r);
	return Symbol[SymFalle];
}

/* Das Bild eines Knopfes neben dem Helden: ein Feld der Symbolreihe, oder
   was er an einem Feld daneben tut. */
static SDL_Texture *KontextSymbol(int feld)
{
	if (feld >= 0 && feld < AnzMenueFelder) return Symbol[feld];
	if (feld == KontextUntersuchen) return Symbol[SymHand];
	return NULL;
}

/* Ob die Symbolreihe kurz ist (LayoutLeisteKurzFrage): unter der neuen
   Grafik, wenn ihre Symbole da sind -- sonst zeichnet sie Kirchners
   sieben Felder. */
/* Die Schrift der Anzeige, einmal versucht -- vom Zeichnen und von der
   Frage nach der Leiste, je nachdem, was zuerst kommt. */
static void SatzVersuchen(void)
{
	static int versucht;
	if (!versucht) { versucht = 1; SatzLaden("schrift"); }
}

static int LeisteKurz(void)
{
	unsigned i;
	/* Gefragt wird schon vor dem ersten Bild (Layout, Treffer): dann
	   werden Schrift und Symbole hier geladen, nicht erst beim
	   Zeichnen. Bis 2026-10-31 hiess "noch nicht gezeichnet" lange
	   Leiste, und das erste Bild eines Laufs zeigte Kirchners sieben
	   Felder, wo danach sechs andere standen. */
	if (!NeueGrafik) return 0;
	SatzVersuchen();
	if (!SatzBereit()) return 0;
	if (!SymboleVersucht && GetRenderer()) SymboleLaden(GetRenderer());
	if (!SymboleVersucht) return 0;
	for (i = 0; i < SymbolZahl; i++)
		if (!Symbol[i]) return 0;
	return 1;
}

/* Ein Knopf: Papier etwas dunkler als die Anzeige, ein feiner Rand in
   Tinte, das Symbol mittig. Ohne Symbol (t NULL) bleibt die Mitte frei,
   und *mitte sagt, wo sie ist -- dort steht beim Absteigen das Reittier. */
static void KnopfMitte(SDL_Renderer *r, const Palette *p, LayoutRect f,
                       SDL_Texture *t, int ueber, LayoutRect *mitte)
{
	LayoutRect q = f, rand;
	float d = Zelle * 0.07f < 1.0f ? 1.0f : Zelle * 0.07f, kante, k;
	Farbe grund = { (Uint8)(p->papier.r - 14), (Uint8)(p->papier.g - 14),
	                (Uint8)(p->papier.b - 16) };
	q.x += d; q.w -= 2.0f * d;
	Flaeche(r, q, ueber ? p->papier : grund, 255);
	rand = q; rand.h = d; Flaeche(r, rand, p->tinte, 200);
	rand.y = q.y + q.h - d; Flaeche(r, rand, p->tinte, 200);
	rand = q; rand.w = d; Flaeche(r, rand, p->tinte, 200);
	rand.x = q.x + q.w - d; Flaeche(r, rand, p->tinte, 200);
	kante = (q.w < q.h ? q.w : q.h) * 0.86f;
	k = SDL_floorf(kante);
	{
		SDL_FRect z;
		z.w = z.h = k;
		z.x = SDL_floorf(q.x + (q.w - k) / 2.0f + 0.5f);
		z.y = SDL_floorf(q.y + (q.h - k) / 2.0f + 0.5f);
		if (t) SDL_RenderTexture(r, t, NULL, &z);
		if (mitte) { mitte->x = z.x; mitte->y = z.y; mitte->w = z.w; mitte->h = z.h; }
	}
}

static void Knopf(SDL_Renderer *r, const Palette *p, LayoutRect f,
                  SDL_Texture *t, int ueber)
{
	KnopfMitte(r, p, f, t, ueber, NULL);
}

/* Der Name des Knopfs unter der Maus, nach einer halben Sekunde, ueber
   der Symbolreihe. */
static void Tooltip(SDL_Renderer *r, const Palette *p, const LayoutTyp *l,
                    int kontext)
{
	LayoutRect f, k;
	const char *name;
	float h = TextHoehe() * 0.85f, w, pad = Zelle * 0.3f;
	unsigned long jetzt = SceneUhr();
	LayoutRect grenze = kontext ? l->welt : l->anzeige;
	if (AnzeigeUeber < 0 || LayoutIstKontext(AnzeigeUeber) != kontext
	 || !(name = AnzeigeKnopfName(AnzeigeUeber)))
		return;
	if (jetzt < UeberSeit + 500) {
		AnimationBis(UeberSeit + 500);
		AnzeigeGiltHoechstensBis(UeberSeit + 500);
		return;
	}
	f = LayoutAnzeigeTeil(l, AnzeigeUeber);
	w = SatzBreite(SatzText, h, name);
	k.w = w + 2.0f * pad;
	k.h = Zelle * 1.1f;
	k.x = f.x + f.w / 2.0f - k.w / 2.0f;
	if (k.x + k.w > grenze.x + grenze.w) k.x = grenze.x + grenze.w - k.w;
	if (k.x < grenze.x) k.x = grenze.x;
	k.y = f.y - k.h - Zelle * 0.15f;
	Flaeche(r, k, p->tinte, 235);
	SatzSetzen(r, SatzText, h, k.x + pad, Grundlinie(k, h), name,
	           p->papier.r, p->papier.g, p->papier.b, 255);
}

/* Welcher Knopf der Symbolreihe unter der Maus steht, in den Koordinaten
   des Layouts -- und seit wann. */
static void UeberBestimmen(SDL_Renderer *r, const LayoutTyp *l)
{
	float mx, my, wx, wy;
	int ueber = -1;
	SDL_GetMouseState(&wx, &wy);
	if (MausZeigt && SDL_RenderCoordinatesFromWindow(r, wx, wy, &mx, &my)) {
		int t = LayoutAnzeigeBei(l, mx, my);
		if ((t >= AnzMenue && t < AnzMenue + AnzMenueFelder)
		 || LayoutIstKontext(t) || t == AnzLupe || t == AnzMund)
			ueber = t;
	}
	if (ueber != AnzeigeUeber) { AnzeigeUeber = ueber; UeberSeit = SceneUhr(); }
}

/* Ein Werkzeug der kurzen Leiste: gewaehlt warm umrandet, wie ein
   Kontextknopf, der erscheint. */
static void Werkzeug(SDL_Renderer *r, const Palette *p, LayoutRect f,
                     SDL_Texture *bild, int an, int ueber)
{
	if (f.w <= 0.0f) return;
	if (an) {
		LayoutRect hof = f;
		float rand = f.w * 0.12f;
		Farbe warm = { 255, 214, 120 };
		hof.x -= rand; hof.y -= rand;
		hof.w += 2 * rand; hof.h += 2 * rand;
		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
		Flaeche(r, hof, warm, 230);
	}
	Knopf(r, p, f, bild, an || ueber);
}

static void Symbolreihe(SDL_Renderer *r, const LayoutTyp *l)
{
	unsigned i, sx, sy;
	if (Satzweise && SymboleLaden(r)) {
		const Palette *p = &PaletteNeu;
		if (!AnzeigeImSpeicher) UeberBestimmen(r, l);
		for (i = 0; i < AnzMenueFelder; i++) {
			LayoutRect f = LayoutAnzeigeTeil(l, AnzMenue + (int)i), m;
			if (f.w <= 0.0f) continue;   /* die kurze Leiste zeigt nicht alle */
			if (i == 2 && l->leisteReiten) {
				/* Absteigen zeigt das Reittier: im Boot ein Boot. */
				KnopfMitte(r, p, f, NULL, AnzeigeUeber == AnzMenue + (int)i, &m);
				Bild(r, 1, Spieler.ReitTier.Typ, m);
				continue;
			}
			Knopf(r, p, f, Symbol[i], AnzeigeUeber == AnzMenue + (int)i);
		}
		/* Lupe und Mund; gewaehlt stehen sie hervorgehoben, bis der
		   naechste Klick auf die Welt sie nimmt. */
		Werkzeug(r, p, LayoutAnzeigeTeil(l, AnzLupe), Symbol[SymLupe],
		         l->lupeAn, AnzeigeUeber == AnzLupe);
		Werkzeug(r, p, LayoutAnzeigeTeil(l, AnzMund), Symbol[SymMund],
		         l->mundAn, AnzeigeUeber == AnzMund);
		Tooltip(r, p, l, 0);
		return;
	}
	for (i = 0; i < AnzMenueFelder; i++) {
		LayoutRect f = LayoutAnzeigeTeil(l, AnzMenue + (int)i);
		for (sy = 0; sy < MenueFeldHoehe; sy++)
			for (sx = 0; sx < MenueFeldBreite; sx++) {
				LayoutRect q;
				q.w = f.w / MenueFeldBreite;
				q.h = f.h / MenueFeldHoehe;
				q.x = f.x + q.w * (float)sx;
				q.y = f.y + q.h * (float)sy;
				/* Dieselben Bilder wie die Symbolreihe des Originals. */
				Bild(r, 3, 128 + 4 * i + MenueFeldBreite * sy + sx, q);
			}
	}
}

/* Die Meldungen, aus ihrem Modell (PLAN-UI L5): die Zeilen des
   Textfensters samt dem, was gerade getippt wird (MeldungsZeile). Bis
   2026-10-11 kamen sie aus der Textebene des alten Schirms, weil das Echo
   einer Eingabe an der Liste vorbeiging -- und wo ein Fenster im alten
   Schirm darueber lag, standen dessen Zeichen dort, also doch aus der
   Liste. Jetzt immer.

   Die Zeilen sind fest und unten buendig (LayoutMeldungsZeile): die acht
   des Textfensters ganz unten, darueber, wo Platz ist, was aus ihm
   herausgefallen ist (MeldungVerlaufZeile). */
/* Leer ist auch eine Zeile aus Leerzeichen: das Titelbanner hat solche. */
static int Leer(const char *s)
{
	while (*s == ' ') s++;
	return *s == '\0';
}

unsigned MeldungenZusammenfassen(const char *const *zeilen, unsigned n,
                                 AnzeigeMeldung *aus, unsigned max)
{
	unsigned i, m = 0;
	for (i = 0; i < n && m < max + 1; i++) {
		if (m > 0 && !Leer(zeilen[i]) && strcmp(aus[m - 1].text, zeilen[i]) == 0) {
			aus[m - 1].anzahl++;
			continue;
		}
		if (m == max) break;
		aus[m].text = zeilen[i];
		aus[m].anzahl = 1;
		m++;
	}
	return m;
}

/* Die Meldungen, kleiner als die Werte (Lew Palm, 2026-10-12), damit der
   Rueckblick Platz hat; die neueste voll, aeltere blasser, und gleiche
   hintereinander einmal mit ihrer Zahl. */
#define MeldungenRoh 160
/* Die Meldungen werden zweimal durchlaufen, wenn sie auf einem Zettel
   in der Welt stehen (Layout meldungenInWelt): erst gemessen -- wie weit
   rechts und wie weit oben Text steht, und ob es derselbe ist wie zuletzt
   --, dann der Zettel darunter gezeichnet und der Text darauf gesetzt.
   Alles, was eine Meldung setzt, geht darum durch MSatz oder MSchrift. */
static struct {
	int messen;              /* 1: nur messen */
	float rechts, oben;      /* was gesetzt wuerde */
	Uint32 hash;             /* woran eine neue Meldung zu erkennen ist */
	float deckung;           /* 0..1, mit der gesetzt wird */
	float zettel;            /* > 0: so breit ist der Zettel innen */
} MLauf = { 0, 0.0f, 0.0f, 0u, 1.0f, 0.0f };

/* Wo eine mittige Meldung beginnt, die w breit ist, in der Zeile z: in
   der Anzeige mitten in der Zeile, auf dem Zettel mitten auf dem Zettel
   -- und beim Messen links, denn wie breit er wird, ist erst die Frage. */
static float MMitte(LayoutRect z, float w)
{
	if (MLauf.messen) return z.x;
	if (MLauf.zettel > 0.0f) return z.x + (MLauf.zettel - w) / 2.0f;
	return z.x + (z.w - w) / 2.0f;
}

static void MMerken(LayoutRect zeile, float rechts, const char *text)
{
	const unsigned char *c = (const unsigned char *)text;
	if (rechts > MLauf.rechts) MLauf.rechts = rechts;
	if (zeile.y < MLauf.oben) MLauf.oben = zeile.y;
	MLauf.hash = MLauf.hash * 33u + (Uint32)zeile.y;
	while (*c) MLauf.hash = MLauf.hash * 33u + *c++;
}

static float MSatz(SDL_Renderer *r, const Palette *p, LayoutRect zeile,
                   float h, float x, const char *text, Uint8 alpha)
{
	if (MLauf.messen) {
		float w = SatzBreite(SatzText, h, text);
		MMerken(zeile, x + w, text);
		return w;
	}
	return SatzSetzen(r, SatzText, h, x, Grundlinie(zeile, h), text,
	                  p->tinte.r, p->tinte.g, p->tinte.b,
	                  (Uint8)((float)alpha * MLauf.deckung + 0.5f));
}

/* Dasselbe in Zellen (Kirchners Grafik): eine Zelle ist zh/2 breit. */
static void MSchrift(SDL_Renderer *r, const Palette *p, LayoutRect zeile,
                     float x, float y, float zh, const char *text,
                     unsigned max)
{
	if (MLauf.messen) {
		unsigned n = Utf8Length(text);
		const char *e = text + strlen(text);
		while (e > text && e[-1] == ' ') { e--; n--; }
		if (n > max) n = max;
		if (n) MMerken(zeile, x + (float)n * zh / 2.0f, text);
		return;
	}
	SchriftSetzenAlpha(r, x, y, zh, text, max, p->tinte.r, p->tinte.g,
	                   p->tinte.b, (Uint8)(255.0f * MLauf.deckung + 0.5f));
}

/* Eine Meldungszeile, gegliedert wie eine Fensterzeile (Zeilensatz.h):
   das Textfenster ist `sp` Zellen breit, und wer darin mit Leerzeichen
   zentriert oder eingerueckt hat -- das Copyright beim Start --, stuende
   proportional schief. Eine zentrierte Zeile steht mittig, ein Stueck an
   seiner Spalte; `nachsatz` (die Zahl gleicher Meldungen) gehoert hinter
   das letzte. */
static void MeldungSetzen(SDL_Renderer *r, const Palette *p, LayoutRect z,
                          float h, const char *text, const char *nachsatz,
                          unsigned sp, Uint8 alpha)
{
	unsigned cp[256], n = 0, anzahl, i;
	ZeilenStueck st[8];
	ZeilenArt art;
	const char *s = text;
	float zelle, ende = z.x;
	while (*s && n < 256) {
		size_t l;
		cp[n++] = Utf8Codepoint(s, &l);
		s += l;
	}
	while (n < sp && n < 256) cp[n++] = ' ';
	art = n ? ZeileGliedern(cp, NULL, n, st, 8, &anzahl) : ZeileProsa;
	if (!n || art == ZeileFest || anzahl == 0) {
		char t[300], kurz[300];
		snprintf(t, sizeof t, "%s%s", text, nachsatz);
		SatzKuerzen(SatzText, h, t, z.w, kurz, sizeof kurz);
		MSatz(r, p, z, h, z.x, kurz, alpha);
		return;
	}
	zelle = z.w / (float)(sp > 0 ? sp : n);
	for (i = 0; i < anzahl; i++) {
		char t[300], kurz[300];
		float x, w;
		snprintf(t, sizeof t, "%s%s", st[i].text,
		         i + 1 == anzahl ? nachsatz : "");
		w = SatzBreite(SatzText, h, t);
		x = art == ZeileMittig ? MMitte(z, w)
		                       : z.x + (float)st[i].von * zelle;
		if (x < ende) x = ende;
		if (x < z.x) x = z.x;
		SatzKuerzen(SatzText, h, t, z.x + z.w - x, kurz, sizeof kurz);
		w = MSatz(r, p, z, h, x, kurz, alpha);
		ende = x + w + SatzBreite(SatzText, h, " ");
	}
}

/* Eine Meldung nach Breite umbrechen: Wort fuer Wort, so viele, wie in
   `breite` passen; ein Wort, das allein nicht passt, wird gekuerzt.
   Liefert die Zahl der Zeilen, hoechstens `max`. */
static unsigned MeldungUmbrechen(const char *text, float h, float breite,
                                 char zeilen[][300], unsigned max)
{
	unsigned n = 0;
	const char *s = text;
	while (*s == ' ') s++;
	while (*s && n < max) {
		char probe[300];
		size_t lang = 0, gut = 0;
		const char *weiter = s;
		probe[0] = '\0';
		for (;;) {
			const char *w = weiter;
			size_t l0 = lang;
			while (*w == ' ') w++;
			if (!*w) { weiter = w; break; }
			if (lang > 0 && lang + 1 < sizeof probe) probe[lang++] = ' ';
			while (*w && *w != ' ' && lang + 1 < sizeof probe) probe[lang++] = *w++;
			probe[lang] = '\0';
			if (SatzBreite(SatzText, h, probe) > breite && gut > 0) {
				lang = l0; probe[lang] = '\0';
				break;
			}
			gut = lang;
			weiter = w;
			if (!*w) break;
		}
		if (gut == 0) break;
		probe[gut] = '\0';
		SatzKuerzen(SatzText, h, probe, breite, zeilen[n], sizeof zeilen[n]);
		n++;
		s = weiter;
		while (*s == ' ') s++;
	}
	return n;
}

static void MeldungenGesetzt(SDL_Renderer *r, const Palette *p,
                             const LayoutTyp *l)
{
	static char fenster[16][256];
	static char verbunden[MeldungenRoh][600];
	const char *roh[MeldungenRoh], *meldung[MeldungenRoh];
	unsigned char fort[MeldungenRoh], mit[MeldungenRoh], mittig[MeldungenRoh];
	AnzeigeMeldung zeige[64];
	unsigned tx, ty, sp, ze, k, n, m = 0, j, nm = 0, platz = 0;
	float h, breite;
	TextFensterLage(&tx, &ty, &sp, &ze);
	n = LayoutMeldungsZeilen(l);
	if (n > 64) n = 64;
	if (ze > 16) ze = 16;
	for (k = 0; k < ze; k++) {
		MeldungsZeile(ze - 1 - k, fenster[k], sizeof fenster[k]);
		fort[m] = (unsigned char)MeldungsZeileFortsetzung(ze - 1 - k);
		mit[m] = (unsigned char)MeldungsZeileMittig(ze - 1 - k);
		roh[m++] = fenster[k];
	}
	for (j = 0; j < MeldungVerlaufAnzahl() && m < MeldungenRoh; j++) {
		fort[m] = (unsigned char)MeldungVerlaufFortsetzung(j);
		mit[m] = (unsigned char)MeldungVerlaufMittig(j);
		roh[m++] = MeldungVerlaufZeile(j);
	}
	/* Zusammensetzen, was Print an Kirchners 28 Zeichen umgebrochen hat:
	   die Zeilen stehen neueste zuerst, und eine Fortsetzung gehoert
	   hinter die naechstaeltere (Lew Palm, 2026-10-13). */
	for (k = 0; k < m && nm < MeldungenRoh; ) {
		unsigned e = k;
		while (e + 1 < m && fort[e]) e++;
		mittig[nm] = mit[e];   /* die erste Zeile der Meldung sagt es */
		if (e == k) meldung[nm++] = roh[k];
		else {
			char *v = verbunden[nm];
			v[0] = '\0';
			for (j = e + 1; j-- > k; )
				ConcatN(v, sizeof verbunden[0], v, (char *)roh[j]);
			meldung[nm++] = v;
		}
		k = e + 1;
	}
	m = MeldungenZusammenfassen(meldung, nm, zeige, n);
	h = LayoutAnzeigeZeile(l) * MeldungSchriftU;
	breite = LayoutMeldungsZeile(l, 0).w;
	for (k = 0; k < m && platz < n; k++) {
		char t[700], zeilen[8][300];
		Uint8 a = k == 0 ? 255 : (Uint8)(k < 8 ? 235 - 12 * k : 130);
		int zusammen = zeige[k].text >= verbunden[0]
		            && zeige[k].text < verbunden[MeldungenRoh - 1] + sizeof verbunden[0];
		unsigned z, nz, i;
		int mitte = 0;
		if (Leer(zeige[k].text)) { platz++; continue; }
		for (i = 0; i < nm; i++)
			if (meldung[i] == zeige[k].text) { mitte = mittig[i]; break; }
		if (zeige[k].anzahl > 1)
			snprintf(t, sizeof t, "%s (\xc3\x97%u)", zeige[k].text, zeige[k].anzahl);
		else
			snprintf(t, sizeof t, "%s", zeige[k].text);
		/* Eine Zeile, die passt, steht wie bisher: zentriert,
		   eingerueckt, in Spalten (MeldungSetzen). */
		/* Eine mittige Meldung steht in der Mitte der Zeile, ohne die
		   Polsterung, die Kirchners 28 Zellen brauchten. */
		if (mitte) {
			char *ohne = t;
			while (*ohne == ' ') ohne++;
			nz = MeldungUmbrechen(ohne, h, breite, zeilen, 8);
			for (z = 0; z < nz; z++) {
				unsigned wo = platz + (nz - 1 - z);
				LayoutRect q;
				float w;
				if (wo >= n) continue;
				q = LayoutMeldungsZeile(l, wo);
				w = SatzBreite(SatzText, h, zeilen[z]);
				MSatz(r, p, q, h, MMitte(q, w), zeilen[z], a);
			}
			platz += nz ? nz : 1;
			continue;
		}
		if (!zusammen && SatzBreite(SatzText, h, t) <= breite) {
			MeldungSetzen(r, p, LayoutMeldungsZeile(l, platz), h, zeige[k].text,
			              t + strlen(zeige[k].text), sp, a);
			platz++;
			continue;
		}
		nz = MeldungUmbrechen(t, h, breite, zeilen, 8);
		for (z = 0; z < nz; z++) {
			unsigned wo = platz + (nz - 1 - z);   /* die erste oben */
			LayoutRect q;
			if (wo >= n) continue;
			q = LayoutMeldungsZeile(l, wo);
			MSatz(r, p, q, h, q.x, zeilen[z], a);
		}
		platz += nz ? nz : 1;
	}
}

/* Ein Stueck einer mittigen Meldung (OutputMittig) unter F1, ohne seine
   Polsterung in die Mitte der Zeile gesetzt -- der ganzen, nicht nur der
   28 Zellen, die Kirchners Textfenster hatte, sonst stuende es links von
   der Mitte des Panels. Print hat es an Kirchners Breite umgebrochen;
   jedes Stueck steht fuer sich mittig. Eine Zelle ist zh/2 breit. */
static void ZellenMittigSetzen(SDL_Renderer *r, const Palette *p,
                               LayoutRect z, float y, float zh,
                               const char *zeile)
{
	char t[256];
	const char *a = zeile;
	size_t e;
	unsigned len;
	while (*a == ' ') a++;
	snprintf(t, sizeof t, "%s", a);
	e = strlen(t);
	while (e > 0 && t[e - 1] == ' ') t[--e] = '\0';
	len = Utf8Length(t);
	MSchrift(r, p, z, MMitte(z, (float)len * zh / 2.0f), y, zh, t, len);
}

static void Meldungen(SDL_Renderer *r, const Palette *p, const LayoutTyp *l)
{
	unsigned tx, ty, sp, ze, k, n;
	if (Satzweise) { MeldungenGesetzt(r, p, l); return; }
	TextFensterLage(&tx, &ty, &sp, &ze);
	n = LayoutMeldungsZeilen(l);
	for (k = 0; k < n; k++) {
		LayoutRect z = LayoutMeldungsZeile(l, k);
		char zeile[256];
		float zh = LayoutAnzeigeZeile(l) * MeldungSchriftU;
		float y = z.y + (z.h - zh) / 2.0f;
		if (k >= ze) {
			const char *v = MeldungVerlaufZeile(k - ze);
			if (!*v) continue;
			if (MeldungVerlaufMittig(k - ze))
				ZellenMittigSetzen(r, p, z, y, zh, v);
			else
				MSchrift(r, p, z, z.x, y, zh, v, sp);
			continue;
		}
		MeldungsZeile(ze - 1 - k, zeile, sizeof zeile);
		if (MeldungsZeileMittig(ze - 1 - k)) {
			ZellenMittigSetzen(r, p, z, y, zh, zeile);
			continue;
		}
		MSchrift(r, p, z, z.x, y, zh, zeile, sp + 1);
	}
}

/* ---- Der Zettel der Meldungen in der Welt ----------------------------
 *
 * Im Hochformat stehen die Meldungen unten links auf der Welt (Lew Palm,
 * 2026-10-16: "Stil C"): ein Zettel im Papier der Anzeige, so gross wie
 * das, was gerade dasteht, mit feiner Kante und weichem Schatten. Zehn
 * Sekunden nach der letzten neuen Meldung blendet er aus, und mit der
 * naechsten ist er wieder da. Unter Kirchners Grafik (F1) ist er weisses
 * Papier mit schwarzer Kante, eckig und ohne Schatten. */
#define ZettelStehtMs 10000ul
#define ZettelGehtMs   1200ul

unsigned long ZettelBilder;       /* gezeichnete Zettel, fuer Tests */
unsigned ZettelDeckungZuletzt;    /* 0..255, die Deckung des letzten */

/* Eine Flaeche mit runden Ecken (Halbmesser rad), als Faecher. */
static void RundFlaeche(SDL_Renderer *r, LayoutRect q, float rad, Farbe f,
                        float a)
{
	SDL_Vertex v[1 + 4 * 9];
	int idx[3 * 4 * 9], n = 0, k = 0, e, i;
	SDL_FColor c = { f.r / 255.0f, f.g / 255.0f, f.b / 255.0f, a };
	if (rad > q.w / 2.0f) rad = q.w / 2.0f;
	if (rad > q.h / 2.0f) rad = q.h / 2.0f;
	v[n].position.x = q.x + q.w / 2.0f; v[n].position.y = q.y + q.h / 2.0f;
	v[n].color = c; v[n].tex_coord.x = v[n].tex_coord.y = 0.0f; n++;
	for (e = 0; e < 4; e++) {          /* rechts unten, links unten, ... */
		float cx = e == 0 || e == 3 ? q.x + q.w - rad : q.x + rad;
		float cy = e < 2 ? q.y + q.h - rad : q.y + rad;
		for (i = 0; i < 9; i++) {
			/* Viertelkreis e, von e*90 Grad an. */
			float w = (float)e * 1.5707963f + (float)i / 8.0f * 1.5707963f;
			v[n].position.x = cx + SDL_cosf(w) * rad;
			v[n].position.y = cy + SDL_sinf(w) * rad;
			v[n].color = c; v[n].tex_coord.x = v[n].tex_coord.y = 0.0f;
			n++;
		}
	}
	for (i = 1; i < n; i++) {
		idx[k++] = 0; idx[k++] = i; idx[k++] = i + 1 < n ? i + 1 : 1;
	}
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_RenderGeometry(r, NULL, v, n, idx, k);
}

/* Der Zettel: Schatten, Papier, Kante. */
static void ZettelZeichnen(SDL_Renderer *r, const Palette *p, LayoutRect q,
                           float u, float deckung)
{
	float rad = NeueGrafik ? u * 0.22f : 0.0f;
	float d = u * 0.05f < 1.0f ? 1.0f : u * 0.05f;
	LayoutRect innen;
	if (NeueGrafik) {
		int i, n = 6;
		for (i = n; i >= 1; i--) {      /* weich, nach rechts unten */
			LayoutRect s = q;
			float g = u * 0.035f * (float)i;
			s.x += u * 0.12f - g; s.y += u * 0.18f - g;
			s.w += 2.0f * g;      s.h += 2.0f * g;
			RundFlaeche(r, s, rad + g, (Farbe){ 0, 0, 0 },
			            deckung * (0.025f + 0.012f * (float)(n - i)));
		}
	}
	RundFlaeche(r, q, rad, NeueGrafik ? p->linie : p->tinte,
	            deckung * (NeueGrafik ? 0.85f : 1.0f));
	innen = q;
	innen.x += d; innen.y += d; innen.w -= 2.0f * d; innen.h -= 2.0f * d;
	RundFlaeche(r, innen, rad > d ? rad - d : 0.0f, p->papier,
	            deckung * (NeueGrafik ? 0.93f : 1.0f));
}

static void Meldungen(SDL_Renderer *r, const Palette *p, const LayoutTyp *l);

/* Die Meldungen auf dem Zettel: messen, Zettel, setzen. */
static void MeldungenAufZettel(SDL_Renderer *r, const Palette *p,
                               const LayoutTyp *l)
{
	static Uint32 hashZuletzt;
	static unsigned long seit;
	static int gesehen;
	LayoutRect m = LayoutAnzeigeTeil(l, AnzMeldungen), q;
	float u = LayoutAnzeigeZeile(l), pol = 0.4f * u, deckung;
	unsigned long jetzt = SceneUhr(), alter;

	MLauf.messen = 1;
	MLauf.rechts = m.x + ZettelSchattenLU * u;
	MLauf.oben = m.y + m.h;
	MLauf.hash = 5381u;
	Meldungen(r, p, l);
	MLauf.messen = 0;
	if (MLauf.hash != hashZuletzt || !gesehen || jetzt < seit) {
		/* Etwas Neues steht da (oder die Uhr eines Tests sprang
		   zurueck): die zehn Sekunden beginnen. */
		Uint64 t = SDL_GetTicks();
		hashZuletzt = MLauf.hash;
		seit = jetzt;
		gesehen = 1;
		AnimationMeldungen((unsigned long)(t + ZettelStehtMs),
		                   (unsigned long)(t + ZettelStehtMs + ZettelGehtMs));
	}
	ZettelDeckungZuletzt = 0;
	if (MLauf.rechts <= m.x + ZettelSchattenLU * u) return;   /* nichts steht da */
	alter = jetzt - seit;
	/* Bis zum Verblassen steht er still, waehrenddessen nicht. */
	AnzeigeGiltHoechstensBis(alter < ZettelStehtMs ? seit + ZettelStehtMs : jetzt);
	deckung = alter < ZettelStehtMs ? 1.0f
	        : alter < ZettelStehtMs + ZettelGehtMs
	        ? 1.0f - (float)(alter - ZettelStehtMs) / (float)ZettelGehtMs
	        : 0.0f;
	/* Sanft, nicht linear: erst langsam, dann schneller weg. */
	deckung = deckung * deckung * (3.0f - 2.0f * deckung);
	if (deckung <= 0.0f) return;
	/* Das Papier: um den Text sein Polster, innerhalb des Platzes ohne
	   den Raum fuer den Schatten (Layout.h). */
	{
		float sl = ZettelSchattenLU * u, sr = ZettelSchattenRU * u;
		q.x = m.x + sl;
		q.y = MLauf.oben - pol;
		q.w = MLauf.rechts + pol - q.x;
		q.h = m.y + m.h - sr - q.y;
		if (q.x + q.w > m.x + m.w - sr) q.w = m.x + m.w - sr - q.x;
	}
	ZettelZeichnen(r, p, q, u, deckung);
	MLauf.deckung = deckung;
	MLauf.zettel = q.w - 2.0f * pol;
	Meldungen(r, p, l);
	MLauf.zettel = 0.0f;
	MLauf.deckung = 1.0f;
	ZettelBilder++;
	ZettelDeckungZuletzt = (unsigned)(deckung * 255.0f + 0.5f);
}

/* Wo die Meldungen stehen, sagt das Layout. */
static void MeldungenZeigen(SDL_Renderer *r, const Palette *p,
                            const LayoutTyp *l)
{
	if (l->meldungenInWelt && AnzeigeTitel) {
		LayoutTyp k = *l;
		k.meldungenUnterKopf = 1;
		Meldungen(r, p, &k);
	} else if (l->meldungenInWelt) MeldungenAufZettel(r, p, l);
	else Meldungen(r, p, l);
}

int AnzeigeTitel;
unsigned char TitelbildPunkte[32000];
int TitelbildDa;
unsigned long TitelbildStand;
int TitelbildVorspannAktiv;

/* Der Kopf: oben der Ort, darunter der Held -- im Satz der Ort gross in
   Kapitaelchen und der Name leiser (Lew Palm, 2026-10-12: der Ort ist,
   was sich aendert; den Namen kennt man). Kapitaelchen machen aus dem
   klein geschriebenen "eritra" eines Spiels eine Ueberschrift, ohne den
   Text des Autors zu aendern. Vor dem Spiel steht oben "HASCS IV" und
   darunter der Titel, gross: `ort` sagt, welche Zeile die wichtige ist. */
static void Kopf(SDL_Renderer *r, const Palette *p, LayoutRect oben,
                 LayoutRect unten, const char *a, const char *b, int ort)
{
	if (!Satzweise) {
		TextMittig(r, oben, a, p->kopfLeise);
		TextMittig(r, unten, b, p->kopfText);
		return;
	}
	{
		LayoutRect gross = ort ? oben : unten, klein = ort ? unten : oben;
		const char *g = ort ? a : b, *k = ort ? b : a;
		float hg = gross.h * 0.70f, hk = klein.h * 0.50f, w;
		char kurz[256], versal[256];
		/* In Versalien: Kapitaelchen setzen einen Kleinbuchstaben klein,
		   und "eritra" stuende kleiner als der Name darunter. Nur zum
		   Anzeigen -- der Text des Spiels bleibt. */
		{
			const char *s = g;
			size_t o = 0;
			while (*s && o + 5 < sizeof versal) {
				size_t len;
				unsigned cp = Utf8Codepoint(s, &len);
				o += Utf8Aus(CapCodepoint(cp), versal + o, sizeof versal - o);
				s += len ? len : 1;
			}
			versal[o] = '\0';
			g = versal;
		}
		SatzKuerzen(SatzTitel, hg, g, gross.w * 0.94f, kurz, sizeof kurz);
		w = SatzBreite(SatzTitel, hg, kurz);
		SatzSetzen(r, SatzTitel, hg, gross.x + (gross.w - w) / 2.0f,
		           Grundlinie(gross, hg), kurz,
		           p->kopfText.r, p->kopfText.g, p->kopfText.b, 255);
		SatzKuerzen(SatzText, hk, k, klein.w * 0.94f, kurz, sizeof kurz);
		w = SatzBreite(SatzText, hk, kurz);
		SatzSetzen(r, SatzText, hk, klein.x + (klein.w - w) / 2.0f,
		           Grundlinie(klein, hk), kurz,
		           p->kopfLeise.r, p->kopfLeise.g, p->kopfLeise.b, 255);
	}
}

void AnzeigeZeichnen(SDL_Renderer *r, const LayoutTyp *l)
{
	const Palette *p = NeueGrafik ? &PaletteNeu : &PaletteAlt;
	LayoutRect saeule, kopf, leiste, t[AnzTeile];
	int i;

	Zelle = LayoutAnzeigeZeile(l);
	if (!r || Zelle <= 0.0f) return;
	SatzVersuchen();
	Satzweise = NeueGrafik && SatzBereit();
	for (i = 0; i < AnzTeile; i++) t[i] = LayoutAnzeigeTeil(l, i);
	AnzeigeBilder++;

	saeule = l->banner;
	saeule.h = l->anzeige.y + l->anzeige.h - l->banner.y;
	Flaeche(r, saeule, p->papier, 255);

	/* Der Kopf: Levelname und Held, auf Tinte wie die Balken des
	   Originals. */
	kopf = t[AnzLevelname];
	kopf.x = saeule.x; kopf.w = saeule.w;
	kopf.h = t[AnzName].y + t[AnzName].h - kopf.y;
	Flaeche(r, kopf, p->kopf, 255);
	if (AnzeigeTitel) {
		/* Noch kein Held: der Titel des Spiels, und die Meldungen --
		   dort steht das Copyright. Keine Werte, keine Ausruestung,
		   keine Symbolreihe, deren Felder noch nichts tun koennen. */
		Kopf(r, p, t[AnzLevelname], t[AnzName], "HASCS IV", ActiveGameTitle, 0);
		MeldungenZeigen(r, p, l);
		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
		return;
	}
	Kopf(r, p, t[AnzLevelname], t[AnzName], LevelName, Spieler.Name, 1);

	Werte(r, p, t[AnzWerte]);
	Linie(r, p, t[AnzWerte], t[AnzStand], t[AnzWerte]);
	Stand(r, p, t[AnzStand]);
	/* In zwei Spalten steht die Ausruestung neben den Werten, nicht unter
	   dem Stand: dort gehoert keine Linie dazwischen, und die unter der
	   Symbolreihe geht ueber die ganze Breite. */
	if (!l->zweispaltig)
		Linie(r, p, t[AnzStand], t[AnzHandRechts], t[AnzWerte]);
	if (WahlTeil() >= AnzHandRechts && WahlTeil() <= AnzRing) {
		/* Was gerade zielt oder abgelegt wird, steht hervorgehoben
		   (Lew Palm, 2026-10-24: "Dieser Zielmodus muss irgendwie
		   optisch erkennbar sein") -- warm wie die gewaehlte Lupe,
		   unter Kirchners Grafik umrandet. */
		LayoutRect z = t[WahlTeil()];
		Farbe warm = { 255, 214, 120 };
		float d = z.h * 0.08f < 1.0f ? 1.0f : z.h * 0.08f;
		if (NeueGrafik) Flaeche(r, z, warm, 230);
		Umriss(r, z, d, NeueGrafik ? p->linie : p->tinte);
		AnzeigeWahlGezeigt++;
	}
	Ausruestung(r, p, t[AnzHandRechts], 43, &Spieler.rechteHand);
	Ausruestung(r, p, t[AnzHandLinks],  44, &Spieler.linkeHand);
	Ausruestung(r, p, t[AnzRuestung],   41, &Spieler.Ruestung);
	Ausruestung(r, p, t[AnzRing],       42, &Spieler.Ring);
	/* Bis zum ersten Knopf, der steht: in der kurzen Leiste hat das
	   erste Feld kein Rechteck, und die Linie lag auf halber Hoehe der
	   Anzeige, quer am Handy doppelt unter den Werten (2026-10-25). */
	leiste = t[AnzMenue];
	for (i = AnzMenue; leiste.h <= 0.0f && i < AnzMenue + AnzMenueFelder; i++)
		leiste = t[i];
	Linie(r, p, t[AnzRing], leiste, l->zweispaltig ? t[AnzRing] : t[AnzWerte]);
	Symbolreihe(r, l);
	/* Die Linie ueber den Meldungen -- wenn sie in der Anzeige stehen.
	   Auch sie misst vom ersten Knopf, der steht: von t[AnzMenue] aus lag
	   sie in der kurzen Leiste mitten in der TP-Zeile und strich TP und
	   Gold durch (Lew Palm, 2026-11-17). */
	if (!l->meldungenInWelt)
		Linie(r, p, leiste, t[AnzMeldungen],
		      l->zweispaltig ? t[AnzMeldungen] : t[AnzWerte]);
	MeldungenZeigen(r, p, l);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

/* ---- Der Speicher der Anzeige -------------------------------------------
 *
 * Die Anzeige wird durchsichtig in eine Textur so gross wie das Fenster
 * gesetzt -- Papier deckend, Schrift darauf gemischt, der Zettel mit
 * seinem Schatten ueber dem Nichts -- und das Ergebnis ist damit
 * vormultipliziert: so kommt es ueber die Welt. Auf dem Papier ist das
 * genau dasselbe Bild wie direkt gesetzt; wo der Zettel ueber der Welt
 * liegt, rundet es anders, um hoechstens 2. */
int AnzeigeSpeicherAn = 1;
unsigned long AnzeigeSpeicherNeu, AnzeigeSpeicherTreffer, AnzeigeSpeicherAbweichungen;
static SDL_Texture *ASpeicher, *ASpeicherProbe;
static SDL_Renderer *ASpeicherR;
static int ASpeicherW, ASpeicherH, ASpeicherGueltig;
static LayoutTyp ASpeicherL;
static unsigned long ASpeicherStand;
static int ASpeicherGrafik, ASpeicherTitel, ASpeicherUeber;

static SDL_Texture *AnzeigeZiel(SDL_Renderer *r, SDL_Texture *t, int w, int h)
{
	if (t) {
		float tw, th;
		if (SDL_GetTextureSize(t, &tw, &th) && (int)tw == w && (int)th == h)
			return t;
		SDL_DestroyTexture(t);
	}
	t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
	if (!t) return NULL;
	SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
	return t;
}

static void InZielSetzen(SDL_Renderer *r, SDL_Texture *t, const LayoutTyp *l)
{
	SDL_SetRenderTarget(r, t);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
	SDL_RenderClear(r);
	AnzeigeImSpeicher = 1;
	AnzeigeZeichnen(r, l);
	AnzeigeImSpeicher = 0;
	SDL_SetRenderTarget(r, NULL);
}

/* Was von der Textur ins Fenster kommt: Kopf, Anzeige und der Platz der
   Meldungen (der Zettel liegt in der Welt). */
static SDL_FRect AnzeigeHuelle(const LayoutTyp *l)
{
	LayoutRect t[3];
	float x1, y1, x2, y2;
	int i, n = 2;
	SDL_FRect f;
	t[0] = l->banner; t[1] = l->anzeige;
	if (l->meldungenInWelt) t[n++] = LayoutAnzeigeTeil(l, AnzMeldungen);
	x1 = t[0].x; y1 = t[0].y; x2 = t[0].x + t[0].w; y2 = t[0].y + t[0].h;
	for (i = 1; i < n; i++) {
		if (t[i].w <= 0.0f || t[i].h <= 0.0f) continue;
		if (t[i].x < x1) x1 = t[i].x;
		if (t[i].y < y1) y1 = t[i].y;
		if (t[i].x + t[i].w > x2) x2 = t[i].x + t[i].w;
		if (t[i].y + t[i].h > y2) y2 = t[i].y + t[i].h;
	}
	f.x = SDL_floorf(x1); f.y = SDL_floorf(y1);
	f.w = SDL_ceilf(x2) - f.x; f.h = SDL_ceilf(y2) - f.y;
	if (f.x < 0.0f) { f.w += f.x; f.x = 0.0f; }
	if (f.y < 0.0f) { f.h += f.y; f.y = 0.0f; }
	if (f.x + f.w > l->fensterW) f.w = l->fensterW - f.x;
	if (f.y + f.h > l->fensterH) f.h = l->fensterH - f.y;
	return f;
}

/* Frisch gesetzt gegen den Speicher, in der Huelle. */
static void AnzeigePruefen(SDL_Renderer *r, const LayoutTyp *l, SDL_FRect f, int w, int h)
{
	SDL_Rect q;
	SDL_Surface *a, *b;
	unsigned long anders = 0;
	unsigned long giltBis = AnzeigeGiltBis;
	ASpeicherProbe = AnzeigeZiel(r, ASpeicherProbe, w, h);
	if (!ASpeicherProbe) return;
	InZielSetzen(r, ASpeicherProbe, l);
	AnzeigeGiltBis = giltBis;
	q.x = (int)f.x; q.y = (int)f.y; q.w = (int)f.w; q.h = (int)f.h;
	SDL_SetRenderTarget(r, ASpeicher);
	a = SDL_RenderReadPixels(r, &q);
	SDL_SetRenderTarget(r, ASpeicherProbe);
	b = SDL_RenderReadPixels(r, &q);
	SDL_SetRenderTarget(r, NULL);
	if (a && b && a->w == b->w && a->h == b->h && a->format == b->format
	 && SDL_BYTESPERPIXEL(a->format) == 4) {
		int x, y;
		for (y = 0; y < a->h; y++) {
			const Uint8 *pa = (const Uint8 *)a->pixels + (size_t)y * a->pitch;
			const Uint8 *pb = (const Uint8 *)b->pixels + (size_t)y * b->pitch;
			for (x = 0; x < a->w * 4; x++)
				if (abs((int)pa[x] - (int)pb[x]) > 2) { anders++; break; }
		}
	}
	if (anders) {
		AnzeigeSpeicherAbweichungen++;
		fprintf(stderr, "FEHLER: Anzeigespeicher weicht ab (%lu Zeilen anders)\n", anders);
	}
	SDL_DestroySurface(a);
	SDL_DestroySurface(b);
}

/* ---- Das Titelbild -----------------------------------------------------
 *
 * Vor der ersten Titelmaske steht in der Welt das Titelbild des Spiels,
 * wenn es eins hat (Lew Palm, 2026-10-19; TitelbildVorspann, Start.c --
 * hinter der Maske verdeckte die es fast ganz): der Schirm, den das
 * Original vor dem Intro zeigte, umgefaerbt auf Papier und Tinte der
 * Anzeige (unter F1 schwarz auf weiss). So gross, wie es in die Welt
 * passt -- ganzzahlig vergroessert, damit Kirchners gerasterte Flaechen
 * kein Moire werfen, wo das hoechstens ein Fuenftel der Groesse kostet;
 * sonst geglaettet --, und um es herum die Farbe seines Randes. */
static SDL_Texture *TitelTex;
static SDL_Renderer *TitelR;
static unsigned long TitelTexStand;
static int TitelTexGrafik = -1;
static int TitelRandTinte;
unsigned long TitelbildGezeigt;

static int TitelPunkt(unsigned x, unsigned y)
{
	return (TitelbildPunkte[y * 80 + x / 8] >> (7 - x % 8)) & 1;
}

static void TitelbildZeichnen(SDL_Renderer *r, const LayoutTyp *l)
{
	const Palette *p = NeueGrafik ? &PaletteNeu : &PaletteAlt;
	float s;
	LayoutRect z;
	SDL_FRect d;
	if (!TitelbildVorspannAktiv || !TitelbildDa || !r || l->modus != LayoutSpielansicht
	 || l->welt.w < 1.0f || l->welt.h < 1.0f)
		return;
	if (!TitelTex || TitelR != r || TitelTexStand != TitelbildStand
	 || TitelTexGrafik != NeueGrafik) {
		SDL_Surface *o = SDL_CreateSurface(640, 400, SDL_PIXELFORMAT_RGBA32);
		unsigned x, y, rand = 0, randTinte = 0;
		if (!o) return;
		for (y = 0; y < 400; y++) {
			Uint8 *zeile = (Uint8 *)o->pixels + (size_t)y * o->pitch;
			for (x = 0; x < 640; x++) {
				const Farbe *f = TitelPunkt(x, y) ? &p->tinte : &p->papier;
				zeile[4 * x] = f->r; zeile[4 * x + 1] = f->g;
				zeile[4 * x + 2] = f->b; zeile[4 * x + 3] = 255;
				if (x == 0 || y == 0 || x == 639 || y == 399) {
					rand++;
					randTinte += (unsigned)TitelPunkt(x, y);
				}
			}
		}
		if (TitelTex) SDL_DestroyTexture(TitelTex);
		TitelTex = SDL_CreateTextureFromSurface(r, o);
		SDL_DestroySurface(o);
		if (!TitelTex) return;
		TitelR = r;
		TitelTexStand = TitelbildStand;
		TitelTexGrafik = NeueGrafik;
		TitelRandTinte = randTinte * 2 > rand;
	}
	s = l->welt.w / 640.0f < l->welt.h / 400.0f ? l->welt.w / 640.0f : l->welt.h / 400.0f;
	/* Ganzzahlig, wo das nicht viel verschenkt; sonst geglaettet in die
	   volle Groesse -- 1,67 auf 1 abgerundet stand das Bild in 16:9
	   klein in der Mitte. */
	{
		float ganz = SDL_floorf(s);
		int scharf = ganz >= 1.0f && ganz >= 0.8f * s;
		if (scharf) s = ganz;
		SDL_SetTextureScaleMode(TitelTex, scharf ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
	}
	Flaeche(r, l->welt, TitelRandTinte ? p->tinte : p->papier, 255);
	z.w = SDL_floorf(640.0f * s);
	z.h = SDL_floorf(400.0f * s);
	z.x = SDL_floorf(l->welt.x + (l->welt.w - z.w) / 2.0f);
	z.y = SDL_floorf(l->welt.y + (l->welt.h - z.h) / 2.0f);
	d.x = z.x; d.y = z.y; d.w = z.w; d.h = z.h;
	SDL_RenderTexture(r, TitelTex, NULL, &d);
	TitelbildGezeigt++;
}

/* Die Knoepfe des Kontextmenues, neben dem Helden ueber der Welt -- nicht
   aus dem Speicher der Anzeige, der nur ihre Huelle traegt. Ein Schatten
   hebt sie von der Welt ab. Nicht, waehrend ein Fenster offen ist oder
   die Karte die Welt deckt. */
/* Ein Knopf, der neu erscheint, leuchtet kurz auf (Lew Palm, 2026-10-21:
   er erschien, und er sah ihn nicht): ein warmer Schein um ihn, der in
   KontextLeuchtMs vergeht, an der Uhr der Szene. */
#define KontextLeuchtMs 600

static void KontextZeichnen(SDL_Renderer *r, const LayoutTyp *l)
{
	const Palette *p = &PaletteNeu;
	static unsigned vorher = 0;
	static int vorherFeld[LayoutKontextMax];
	static unsigned long seit;
	unsigned i;
	float leuchten = 0.0f;
	if (!r || !l->leisteKurz || l->kontextZahl == 0 || l->fensterOffen
	 || WeltUeberlagerung || AnzeigeTitel || !SymboleLaden(r)) {
		vorher = 0;
		return;
	}
	Zelle = LayoutAnzeigeZeile(l);
	if (Zelle <= 0.0f) return;
	if (l->kontextZahl != vorher
	 || memcmp(vorherFeld, l->kontextFeld, sizeof vorherFeld) != 0) {
		vorher = l->kontextZahl;
		memcpy(vorherFeld, l->kontextFeld, sizeof vorherFeld);
		seit = SceneUhr();
		KontextAufleuchten++;
	}
	if (SceneUhr() < seit + KontextLeuchtMs) {
		leuchten = 1.0f - (float)(SceneUhr() - seit) / (float)KontextLeuchtMs;
		AnimationBis(seit + KontextLeuchtMs);
	}
	for (i = 0; i < l->kontextZahl; i++) {
		LayoutRect f = LayoutAnzeigeTeil(l, AnzKontext + (int)i), sch;
		int feld = l->kontextFeld[i];
		if (f.w <= 0.0f || !KontextSymbol(feld)) continue;
		sch = f;
		sch.x += f.w * 0.06f; sch.y += f.w * 0.08f;
		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
		if (leuchten > 0.0f) {
			LayoutRect hof = f;
			float rand = f.w * (0.15f + 0.25f * (1.0f - leuchten));
			Farbe warm = { 255, 214, 120 };
			hof.x -= rand; hof.y -= rand; hof.w += 2 * rand; hof.h += 2 * rand;
			Flaeche(r, hof, warm, (Uint8)(200.0f * leuchten));
		}
		Flaeche(r, sch, p->tinte, 90);
		Knopf(r, p, f, KontextSymbol(feld), AnzeigeUeber == AnzKontext + (int)i);
	}
	Tooltip(r, p, l, 1);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

void AnzeigeSetzen(SDL_Renderer *r, const LayoutTyp *l)
{
	static int pruefen = -1;
	int w = 0, h = 0;
	SDL_FRect f;
	LayoutLeisteKurzFrage = LeisteKurz;
	if (r && NeueGrafik) SymboleLaden(r);
	TitelbildZeichnen(r, l);
	if (pruefen < 0) {
		const char *e = getenv("HASCS_WELTSPEICHER_PRUEFEN");
		pruefen = e && *e && *e != '0';
	}
	if (!AnzeigeSpeicherAn || !r || SDL_GetRenderTarget(r)
	 || !SDL_GetRenderOutputSize(r, &w, &h) || w <= 0 || h <= 0) {
		AnzeigeZeichnen(r, l);
		KontextZeichnen(r, l);
		return;
	}
	if (NeueGrafik) UeberBestimmen(r, l);
	if (!ASpeicherGueltig || !ASpeicher || ASpeicherR != r
	 || ASpeicherW != w || ASpeicherH != h || ASpeicherStand != BildStand
	 || memcmp(&ASpeicherL, l, sizeof *l) != 0
	 || ASpeicherGrafik != NeueGrafik || ASpeicherTitel != AnzeigeTitel
	 || ASpeicherUeber != AnzeigeUeber || SceneUhr() >= AnzeigeGiltBis) {
		ASpeicher = AnzeigeZiel(r, ASpeicher, w, h);
		if (!ASpeicher) {
			ASpeicherGueltig = 0;
			AnzeigeZeichnen(r, l);
			KontextZeichnen(r, l);
			return;
		}
		AnzeigeGiltBis = ULONG_MAX;
		InZielSetzen(r, ASpeicher, l);
		ASpeicherR = r; ASpeicherW = w; ASpeicherH = h;
		ASpeicherStand = BildStand;
		ASpeicherL = *l;
		ASpeicherGrafik = NeueGrafik;
		ASpeicherTitel = AnzeigeTitel;
		ASpeicherUeber = AnzeigeUeber;
		ASpeicherGueltig = 1;
		AnzeigeSpeicherNeu++;
		f = AnzeigeHuelle(l);
	} else {
		AnzeigeSpeicherTreffer++;
		f = AnzeigeHuelle(l);
		if (pruefen) AnzeigePruefen(r, l, f, w, h);
	}
	/* Nur, was die Textur hat: mit der Bildschirmtastatur ist das Layout
	   hoeher als die Leinwand (LayoutSeiteMessen), und ein Ausschnitt
	   ueber ihren Rand zog SDL die Anzeige auf das Dreifache. */
	if (f.x + f.w > (float)w) f.w = (float)w - f.x;
	if (f.y + f.h > (float)h) f.h = (float)h - f.y;
	if (f.w > 0.0f && f.h > 0.0f) SDL_RenderTexture(r, ASpeicher, &f, &f);
	KontextZeichnen(r, l);
}

/* ---- Ein offenes Fenster ----------------------------------------------
 *
 * Ein Dialog, eine Inschrift, eine Meldungstafel: ReserveScreen hat einen
 * Rahmen aus Kachelbildern gezogen, hineingeschrieben wird in Zeichen.
 * Das Fenster hat dafuer seine eigene Leinwand (Graphics.h) -- welches
 * Bild auf welcher Kachel steht, welches Zeichen in welcher Zelle, welche
 * Zelle umgedreht ist, und die Punkte --, und daraus wird es hier neu
 * gesetzt, in der Groesse, die das Layout ihm gibt. Eine Kachelzeile ist
 * eine Textzeile in Anzeigegroesse, wo immer es steht. Bis 2026-10-11
 * kam all das aus dem alten Schirm an der Stelle des Fensters.
 *
 * Was weder Bild noch Zeichen ist -- ein #PICTURE, eine Linie, ein
 * Muster -- kommt aus den Punkten der Leinwand. So geht nichts verloren,
 * was ein Dialog malt, auch wenn er es an allem vorbei malt. */

static SDL_FRect Ganz(LayoutRect q)
{
	SDL_FRect d;
	d.x = SDL_floorf(q.x + 0.5f);
	d.y = SDL_floorf(q.y + 0.5f);
	d.w = SDL_floorf(q.x + q.w + 0.5f) - d.x;
	d.h = SDL_floorf(q.y + q.h + 0.5f) - d.y;
	return d;
}

static void Fuellen(SDL_Renderer *r, LayoutRect q, Farbe f)
{
	SDL_FRect d = Ganz(q);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, f.r, f.g, f.b, 255);
	SDL_RenderFillRect(r, &d);
}

/* Eine Zeichenzelle (lx,ly) der Leinwand: das Zeichen in voller
   Aufloesung, umgedreht, wo die Zelle es sagt. 0, wenn hier kein Zeichen
   steht. */
static int TextZelle(SDL_Renderer *r, const Palette *p, const LeinwandTyp *L,
                     unsigned lx, unsigned ly, LayoutRect c)
{
	unsigned i, cp;
	if (lx >= LeinwandZellenX(L) || ly >= LeinwandZellenY(L)) return 0;
	i = lx * LeinwandZellenY(L) + ly;
	cp = L->text[i];
	if (cp == 0 || cp == ' ') return 0;
	/* Papier liegt schon darunter: das Pixelbild traegt eine Textzelle
	   ohne ihr Zeichen (FensterBild), aber mit einer Linie durch sie. */
	if (L->umgedreht[i]) {
		Fuellen(r, c, p->tinte);
		ZeichenIn(r, cp, c.x, c.y, c.h, p->papier);
	} else
		ZeichenIn(r, cp, c.x, c.y, c.h, p->tinte);
	return 1;
}

/* Was weder Zeichen noch Kachelbild ist -- ein #PICTURE, eine Linie, ein
 * umgekehrter Balken aus Leerzeichen --, aus den Pixeln des alten Schirms,
 * aber in den Farben des Fensters: Tinte ist Tinte, gleich in welcher
 * Zelle. Zuerst kamen solche Zellen schwarz auf weiss aus dem alten
 * Schirm, nur die ganz dunklen und ganz hellen in den Toenen der Anzeige,
 * und ein Bild war fleckig (Gaia, 2026-10-08). Eine Textur fuer das ganze
 * Fenster, deckend; Zeichen und Kachelbilder kommen darueber. Sie war
 * erst dort durchsichtig, wo die darueber kommen -- aber das Fenster wird
 * als ein Rechteck gerundet und die Kacheln einzeln, und wo die beiden
 * Rundungen um ein Pixel auseinanderliefen, schien die Welt als feine
 * Linie durch. */
static SDL_Texture *FensterBildTextur;
static SDL_Renderer *FensterBildRenderer;
static int FensterBildB, FensterBildH;

static SDL_Texture *FensterBild(SDL_Renderer *r, const Palette *p,
                                const LeinwandTyp *L, unsigned tx0,
                                unsigned ty0, unsigned tw, unsigned th)
{
	int w = (int)(tw * KachelKante), h = (int)(th * KachelKante);
	Uint32 tinte = 0xFF000000u | ((Uint32)p->tinte.r << 16)
	             | ((Uint32)p->tinte.g << 8) | p->tinte.b;
	Uint32 papier = 0xFF000000u | ((Uint32)p->papier.r << 16)
	              | ((Uint32)p->papier.g << 8) | p->papier.b;
	void *pix;
	int pitch, y;
	if (FensterBildTextur && (FensterBildRenderer != r || FensterBildB != w
	                          || FensterBildH != h)) {
		SDL_DestroyTexture(FensterBildTextur);
		FensterBildTextur = NULL;
	}
	if (!FensterBildTextur) {
		FensterBildTextur = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
		                                      SDL_TEXTUREACCESS_STREAMING, w, h);
		if (!FensterBildTextur) return NULL;
		SDL_SetTextureScaleMode(FensterBildTextur, SDL_SCALEMODE_NEAREST);
		SDL_SetTextureBlendMode(FensterBildTextur, SDL_BLENDMODE_BLEND);
		FensterBildRenderer = r; FensterBildB = w; FensterBildH = h;
	}
	if (!SDL_LockTexture(FensterBildTextur, NULL, &pix, &pitch)) return NULL;
	for (y = 0; y < h; y++) {
		Uint32 *zeile = (Uint32 *)((Uint8 *)pix + (size_t)y * pitch);
		unsigned sy = ty0 * KachelKante + (unsigned)y;
		int x, zelle = -1;
		const unsigned char *glyphe = NULL;
		for (x = 0; x < w; x++) {
			unsigned sx = tx0 * KachelKante + (unsigned)x;
			int lx = (int)sx - (int)(L->ox * KachelKante);
			int ly = (int)sy - (int)(L->oy * KachelKante);
			int tinteHier = lx >= 0 && ly >= 0
			        && LeinwandPunkt(L, (unsigned)lx, (unsigned)ly);
			/* Was eine Textzelle an Tinte traegt und nicht ihr Zeichen
			   ist -- eine Linie, die durch sie laeuft --, bleibt; das
			   Zeichen selbst setzt jemand anders neu. */
			if (tinteHier) {
				unsigned cx = (unsigned)lx / ZeichenBreite;
				unsigned cy = (unsigned)ly / ZeichenHoehe;
				if ((int)cx != zelle) {
					unsigned i = cx * LeinwandZellenY(L) + cy;
					zelle = (int)cx;
					glyphe = cx < LeinwandZellenX(L) && cy < LeinwandZellenY(L)
					      && L->text[i] && !L->umgedreht[i]
					       ? GlyphFor(L->text[i]) : NULL;
				}
				if (glyphe && glyphe[(unsigned)ly % ZeichenHoehe]
				              & (0x80u >> ((unsigned)lx % ZeichenBreite)))
					tinteHier = 0;
			}
			zeile[x] = tinteHier ? tinte : papier;
		}
	}
	SDL_UnlockTexture(FensterBildTextur);
	return FensterBildTextur;
}

/* Die Umrandungen eines Menues aus Screen.c, aus dem Modell und nicht aus
 * den Pixeln: OutlineBar zieht seine Linien durch die Zellen, und eine
 * Zeichenzelle wird mit ihrem Grund neu gesetzt -- die Linie darin waere
 * weg. Dieselben Punkte wie OutlineBar und DOutlineBar (Graphics.c), eine
 * Linie einen Punkt dick, in Fensterpixeln. */
static void Strich(SDL_Renderer *r, const Palette *p, LayoutRect q,
                   LayoutRect z, float m, float x, float y, float w, float h)
{
	LayoutRect s;
	s.x = z.x + (x - q.x) * m;
	s.y = z.y + (y - q.y) * m;
	s.w = w * m;
	s.h = h * m;
	if (s.w < 1.0f) s.w = 1.0f;
	if (s.h < 1.0f) s.h = 1.0f;
	Fuellen(r, s, p->tinte);
}

static void Umrandungen(SDL_Renderer *r, const Palette *p, LayoutRect q,
                        LayoutRect z, float m)
{
	int i;
	for (i = 1; i <= DScreen.n; i++) {
		const ObjectType *o = &DScreen.Obj[i];
		float x1, y1, b, h;
		if (!(Outlined & o->Flags) || o->w == 0 || o->h == 0) continue;
		x1 = (float)((DScreen.x + o->x) * KachelKante);
		y1 = (float)((DScreen.y + o->y) * KachelKante);
		b = (float)(o->w * KachelKante);
		h = (float)(o->h * KachelKante);
		Strich(r, p, q, z, m, x1, y1, b, 1.0f);
		Strich(r, p, q, z, m, x1, y1 + h - 1.0f, b, 1.0f);
		Strich(r, p, q, z, m, x1, y1, 1.0f, h);
		Strich(r, p, q, z, m, x1 + b - 1.0f, y1, 1.0f, h);
		if (Exit & o->Flags) {           /* DOutlineBar: noch einmal aussen */
			Strich(r, p, q, z, m, x1, y1 - 1.0f, b, 1.0f);
			Strich(r, p, q, z, m, x1, y1 + h, b, 1.0f);
			Strich(r, p, q, z, m, x1 - 1.0f, y1, 1.0f, h);
			Strich(r, p, q, z, m, x1 + b, y1, 1.0f, h);
		}
	}
}

/* ---- Ein Fenster im Satz (Entwurf "Kirchner", Lew Palm, 2026-10-12) --
 *
 * Unter der neuen Grafik und mit den mitgelieferten Schriften wird ein
 * Fenster nicht mehr Zelle fuer Zelle gesetzt, sondern wie ein Blatt:
 *
 *  - Kirchners Rahmen (Systembilder 25 bis 32: eine Linie aussen, ein
 *    geknuepftes Band, eine doppelte Linie innen) wird neu gezogen, scharf
 *    in jeder Groesse -- aussen eine Linie, ein Zickzackband, innen eine
 *    kraeftigere Linie, in den Ecken eine Raute --, und das Fenster wirft
 *    einen weichen Schatten auf die Welt.
 *  - Was in den Zellen steht, setzt Zeilensatz.c proportional in
 *    Garamond, Zeile fuer Zeile, mit den Regeln, die dort stehen; was im
 *    Rahmen steht (der Titel eines Menues), in den Kapitaelchen.
 *  - Ein Menue aus Screen.c kommt aus seinem Modell: Knoepfe mit
 *    Kapitaelchen und der Taste, die sie waehlt, Schalter mit ihrem
 *    Zustand, ein Eingabefeld als Feld. Kirchners Grossschrift waren
 *    Kachelbilder.
 *
 * Bilder, Muster und alles andere bleiben, was sie waren. Unter
 * Kirchners Grafik (F1) gilt der Zellenweg darunter unveraendert. */

static int RahmenKachel(TileInfo t)
{
	return t.bank == 2 && t.index >= 25 && t.index <= 32;
}

/* Systembild 0 ist das leere Papier, mit dem ReserveScreen das Innere
   fuellt -- kein Bild. */
static int LeereKachel(TileInfo t)
{
	return t.bank == 2 && t.index == 0;
}

typedef struct {
	float x, y;          /* linke obere Ecke der Leinwand, Fensterpixel */
	float k;             /* Kachelkante */
	float zb;            /* Zellbreite (die Hoehe ist k) */
	unsigned zx, zy;     /* Zellen waagerecht und senkrecht */
	/* Wo eine Spalte des Innern steht: Garamond ist schmaler als
	   Kirchners Zellen, und ein Fenster voller Prosa stuende sonst mit
	   einem leeren Drittel rechts da. Die Spalten werden deshalb um
	   `dicht` verdichtet und der Block mittig gestellt -- mit einem
	   festen Mass aus einer Probezeile, nicht aus dem, was gerade im
	   Fenster steht: ein Dialog schreibt Zeile um Zeile, und der Block
	   wanderte sonst mit jeder. 1 heisst: Zelle bleibt Zelle. */
	float dicht, innenX;
	unsigned innenVon, innenZellen;
} Blatt;

/* x der Spalte `c` (Zellen der Leinwand) im Innern. */
static float SpalteX(const Blatt *b, unsigned c)
{
	float frei = (float)b->innenZellen * b->zb * (1.0f - b->dicht);
	return b->innenX + frei / 2.0f
	     + ((float)c - (float)b->innenVon) * b->zb * b->dicht;
}

static LayoutRect Zellen(const Blatt *b, unsigned cx, unsigned cy,
                         unsigned breite)
{
	LayoutRect c;
	c.x = b->x + (float)cx * b->zb;
	c.y = b->y + (float)cy * b->k;
	c.w = (float)breite * b->zb;
	c.h = b->k;
	return c;
}

static void FlaecheAlpha(SDL_Renderer *r, LayoutRect q, Uint8 rot,
                         Uint8 gruen, Uint8 blau, Uint8 a)
{
	SDL_FRect d = { q.x, q.y, q.w, q.h };
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, rot, gruen, blau, a);
	SDL_RenderFillRect(r, &d);
}

/* Eine Linie beliebiger Richtung als Viereck. */
static void Strecke(SDL_Renderer *r, float x1, float y1, float x2, float y2,
                    float dicke, Farbe f)
{
	SDL_Vertex v[4];
	int idx[6] = { 0, 1, 2, 2, 1, 3 }, i;
	float dx = x2 - x1, dy = y2 - y1, l = SDL_sqrtf(dx * dx + dy * dy);
	float nx, ny;
	if (l <= 0.0f) return;
	nx = -dy / l * dicke / 2.0f;
	ny = dx / l * dicke / 2.0f;
	v[0].position.x = x1 + nx; v[0].position.y = y1 + ny;
	v[1].position.x = x1 - nx; v[1].position.y = y1 - ny;
	v[2].position.x = x2 + nx; v[2].position.y = y2 + ny;
	v[3].position.x = x2 - nx; v[3].position.y = y2 - ny;
	for (i = 0; i < 4; i++) {
		v[i].color.r = f.r / 255.0f; v[i].color.g = f.g / 255.0f;
		v[i].color.b = f.b / 255.0f; v[i].color.a = 1.0f;
		v[i].tex_coord.x = v[i].tex_coord.y = 0.0f;
	}
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_RenderGeometry(r, NULL, v, 4, idx, 6);
}

/* Eine Raute um (x,y) mit Halbmesser `h`, voll oder als Umriss. */
static void Raute(SDL_Renderer *r, float x, float y, float h, int voll,
                  float dicke, Farbe f, Farbe grund)
{
	SDL_Vertex v[4];
	int idx[6] = { 0, 1, 2, 0, 2, 3 }, i, k;
	for (k = 0; k < (voll ? 1 : 2); k++) {
		float rh = k == 0 ? h : h - dicke * 1.2f;
		Farbe c = k == 0 ? f : grund;
		if (rh <= 0.0f) break;
		v[0].position.x = x;      v[0].position.y = y - rh;
		v[1].position.x = x + rh; v[1].position.y = y;
		v[2].position.x = x;      v[2].position.y = y + rh;
		v[3].position.x = x - rh; v[3].position.y = y;
		for (i = 0; i < 4; i++) {
			v[i].color.r = c.r / 255.0f; v[i].color.g = c.g / 255.0f;
			v[i].color.b = c.b / 255.0f; v[i].color.a = 1.0f;
			v[i].tex_coord.x = v[i].tex_coord.y = 0.0f;
		}
		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
		SDL_RenderGeometry(r, NULL, v, 4, idx, 6);
	}
}

/* Ein Zickzack von (a) nach (b) entlang einer Achse, zwischen zwei
   Abstaenden quer dazu. waagerecht: x laeuft, y pendelt. */
static void Zickzack(SDL_Renderer *r, int waagerecht, float von, float bis,
                     float quer1, float quer2, float periode, float dicke,
                     Farbe f)
{
	float l = bis - von, schritt, a, b;
	unsigned n, i;
	if (l <= 0.0f || periode <= 0.0f) return;
	n = (unsigned)(l / periode + 0.5f);
	if (n < 1) n = 1;
	schritt = l / (float)(2 * n);
	for (i = 0; i < 2 * n; i++) {
		a = von + schritt * (float)i;
		b = a + schritt;
		if (waagerecht)
			Strecke(r, a, (i % 2) ? quer2 : quer1, b, (i % 2) ? quer1 : quer2,
			        dicke, f);
		else
			Strecke(r, (i % 2) ? quer2 : quer1, a, (i % 2) ? quer1 : quer2, b,
			        dicke, f);
	}
}

/* Der Rahmen um das Rechteck `R` (die Leinwand), Kachelkante `k`. */
static void RahmenZiehen(SDL_Renderer *r, const Palette *p, LayoutRect R,
                         float k)
{
	float d1 = k / 16.0f, d2 = k * 1.6f / 16.0f;
	float a0 = k * 1.0f / 16.0f;                 /* aussen */
	float b0 = k * 3.2f / 16.0f, b1 = k * 7.4f / 16.0f;   /* Band */
	float c0 = k * 9.0f / 16.0f;                 /* innen */
	float x1 = R.x, y1 = R.y, x2 = R.x + R.w, y2 = R.y + R.h;
	Farbe f = p->tinte;
	LayoutRect s;
	if (d1 < 1.0f) d1 = 1.0f;
	if (d2 < 1.5f) d2 = 1.5f;
	/* Aussen und innen je vier Balken. */
	s.x = x1 + a0; s.y = y1 + a0; s.w = R.w - 2 * a0; s.h = d1; Fuellen(r, s, f);
	s.y = y2 - a0 - d1; Fuellen(r, s, f);
	s.x = x1 + a0; s.y = y1 + a0; s.w = d1; s.h = R.h - 2 * a0; Fuellen(r, s, f);
	s.x = x2 - a0 - d1; Fuellen(r, s, f);
	s.x = x1 + c0; s.y = y1 + c0; s.w = R.w - 2 * c0; s.h = d2; Fuellen(r, s, f);
	s.y = y2 - c0 - d2; Fuellen(r, s, f);
	s.x = x1 + c0; s.y = y1 + c0; s.w = d2; s.h = R.h - 2 * c0; Fuellen(r, s, f);
	s.x = x2 - c0 - d2; Fuellen(r, s, f);
	/* Das Band zwischen den Ecken, vier Zacken je Kachel. */
	Zickzack(r, 1, x1 + b1 + d1, x2 - b1 - d1, y1 + b0, y1 + b1, k / 4.0f, d1, f);
	Zickzack(r, 1, x1 + b1 + d1, x2 - b1 - d1, y2 - b0, y2 - b1, k / 4.0f, d1, f);
	Zickzack(r, 0, y1 + b1 + d1, y2 - b1 - d1, x1 + b0, x1 + b1, k / 4.0f, d1, f);
	Zickzack(r, 0, y1 + b1 + d1, y2 - b1 - d1, x2 - b0, x2 - b1, k / 4.0f, d1, f);
	/* Und in jeder Ecke eine Raute. */
	{
		float m = (b0 + b1) / 2.0f, h = (b1 - b0) / 2.0f;
		Raute(r, x1 + m, y1 + m, h, 1, d1, f, p->papier);
		Raute(r, x2 - m, y1 + m, h, 1, d1, f, p->papier);
		Raute(r, x1 + m, y2 - m, h, 1, d1, f, p->papier);
		Raute(r, x2 - m, y2 - m, h, 1, d1, f, p->papier);
	}
}

/* Ein weicher Schatten nach rechts unten. */
static void Schatten(SDL_Renderer *r, LayoutRect R, float k)
{
	int i, n = 10;
	float s = k * 0.07f;
	for (i = n; i >= 1; i--) {
		LayoutRect q;
		q.x = R.x + k * 0.12f - s * (float)i;
		q.y = R.y + k * 0.22f - s * (float)i;
		q.w = R.w + 2.0f * s * (float)i;
		q.h = R.h + 2.0f * s * (float)i;
		FlaecheAlpha(r, q, 0, 0, 0, (Uint8)(10 + 4 * (n - i)));
	}
}

/* Kirchners Grossschrift (TextMode 1, Output.c) setzt Buchstaben als
   Systembilder: A bis Z ab 80, Ae Oe Ue 106 bis 108, Leerzeichen 0. */
static unsigned GrossBuchstabe(TileInfo t)
{
	if (t.bank != 2) return 0;
	if (t.index >= 80 && t.index <= 105) return 'A' + (unsigned)(t.index - 80);
	if (t.index == 106) return 0x00C4;
	if (t.index == 107) return 0x00D6;
	if (t.index == 108) return 0x00DC;
	return 0;
}

/* Eine Ueberschrift in Grossschrift ("RUCKSACK") wird in Kapitaelchen
   gesetzt, ab der ersten Kachel, die sie belegte. Erst ab zwei
   Buchstaben: ein einzelnes Bild aus diesem Bereich muss kein Buchstabe
   sein. */
static void GrossschriftSetzen(SDL_Renderer *r, const Palette *p,
                               const LeinwandTyp *L, const Blatt *b)
{
	unsigned tx, ty;
	for (ty = 1; ty + 1 < L->h; ty++) {
		tx = 1;
		while (tx + 1 < L->b) {
			unsigned von = tx, bis, n = 0, zeichen = 0;
			char text[128];
			size_t lang = 0;
			if (!GrossBuchstabe(L->kachel[tx * L->h + ty])) { tx++; continue; }
			bis = tx;
			while (tx + 1 < L->b) {
				TileInfo t = L->kachel[tx * L->h + ty];
				unsigned c = GrossBuchstabe(t);
				if (c) {
					lang += Utf8Aus(c, text + lang, sizeof text - lang);
					zeichen++; bis = tx + 1; tx++;
					continue;
				}
				/* Ein Leerzeichen, wenn danach weiter Buchstaben kommen. */
				if (LeereKachel(t) && tx + 2 < L->b
				 && GrossBuchstabe(L->kachel[(tx + 1) * L->h + ty])) {
					lang += Utf8Aus(' ', text + lang, sizeof text - lang);
					tx++;
					continue;
				}
				break;
			}
			n = bis - von;
			if (zeichen >= 2) {
				LayoutRect q;
				float h = b->k * 0.95f;
				q.x = b->x + (float)von * b->k; q.y = b->y + (float)ty * b->k;
				q.w = (float)n * b->k; q.h = b->k;
				Fuellen(r, q, p->papier);
				/* Wo die erste Kachel beginnt, nicht mittig ueber
				   allen: Kapitaelchen sind schmaler als Kirchners
				   Buchstabenkacheln, und mittig stand der Heldenname
				   der Charaktermaske eingerueckt gegen die Zeilen
				   darunter (Rat der Weisen, 2026-10-13). */
				SatzSetzen(r, SatzTitel, h, q.x,
				           SatzGrundlinie(q.y, q.h, h), text,
				           p->tinte.r, p->tinte.g, p->tinte.b, 255);
			}
		}
	}
}

static unsigned ZelleZeichen(const LeinwandTyp *L, unsigned cx, unsigned cy)
{
	TileInfo t = L->kachel[(cx / ZeichenJeKachelX) * L->h + cy / ZeichenJeKachelY];
	if (LeereKachel(t)) return 0;
	if (t.bank >= 0) return ZeilensatzBild;
	return L->text[cx * LeinwandZellenY(L) + cy];
}

/* Fuehrungspunkte von `von` bis `bis`, rechts an `bis` ausgerichtet. */
static void Fuehrung(SDL_Renderer *r, float h, float von, float bis,
                     float grundlinie, Farbe f)
{
	float abstand = h * 0.32f, x;
	float punkt = SatzBreite(SatzText, h, ".");
	if (bis - von < 2.0f * abstand) return;
	for (x = bis - abstand - punkt; x >= von + abstand; x -= abstand)
		SatzSetzen(r, SatzText, h, x, grundlinie, ".", f.r, f.g, f.b, 255);
}

static int Zahlartig(const char *s);

/* Die Zellzeile `cy` von Zelle `von` bis vor `bis`. Ein Stueck, das nur
   eine Zahl ist (ein Wert neben seiner Beschriftung), steht in den
   Ziffern der Anzeige: Garamonds Mediaevalziffern haengen unter die
   Zeile, und eine 1 liest sich als I. */
static void ZeileSetzen(SDL_Renderer *r, const Palette *p, const LeinwandTyp *L,
                        const Blatt *b, unsigned cy, unsigned von,
                        unsigned bis, int titel)
{
	unsigned cp[256], i, n = bis - von, anzahl;
	unsigned char inv[256];
	ZeilenStueck st[32];
	ZeilenArt art;
	SatzSchnitt s0 = titel ? SatzTitel : SatzText;
	float h0 = b->k * (titel ? 0.72f : 0.80f), ende = 0.0f;
	LayoutRect z = Zellen(b, von, cy, n);
	if (n == 0 || n > 256) return;
	for (i = 0; i < n; i++) {
		cp[i] = ZelleZeichen(L, von + i, cy);
		inv[i] = cp[i] != ZeilensatzBild
		      && L->umgedreht[(von + i) * LeinwandZellenY(L) + cy];
		if (titel && cp[i] == 0) cp[i] = ZeilensatzBild;   /* Rahmen */
	}
	art = ZeileGliedern(cp, inv, n, st, 32, &anzahl);
	if (art == ZeileFest) {
		for (i = 0; i < n; i++) {
			LayoutRect c = Zellen(b, von + i, cy, 1);
			if (cp[i] == ZeilensatzBild || cp[i] == 0 || cp[i] == ' ') continue;
			ZeichenIn(r, cp[i], c.x, c.y, c.h, inv[i] ? p->papier : p->tinte);
		}
		return;
	}
	for (i = 0; i < anzahl; i++) {
		const ZeilenStueck *t = &st[i];
		LayoutRect a = Zellen(b, von + t->von, cy, t->laenge);
		SatzSchnitt s = !titel && Zahlartig(t->text) ? SatzZiffern : s0;
		float h = h0, w = SatzBreite(s, h, t->text), x, platz, gl;
		Farbe f = t->umgedreht ? p->papier : p->tinte;
		if (!titel) a.x = SpalteX(b, von + t->von);
		/* Bis zum naechsten Stueck, oder bis an den Rand. */
		platz = t->bis < n
		      ? SpalteX(b, von + t->bis) - b->zb * 0.5f - a.x
		      : z.x + z.w - a.x;
		if (w > platz && platz > 0.0f) {
			h = h0 * platz / w;
			if (h < h0 * 0.6f) h = h0 * 0.6f;
			w = SatzBreite(s, h, t->text);
		}
		if (art == ZeileMittig)
			x = z.x + (z.w - w) / 2.0f;
		else if (titel)
			x = a.x + (a.w - w) / 2.0f;
		else
			x = a.x;
		gl = SatzGrundlinie(a.y, a.h, h);
		if (t->fuehrer)
			Fuehrung(r, h0, ende, x, SatzGrundlinie(a.y, a.h, h0), p->tinte);
		SatzSetzen(r, s, h, x, gl, t->text, f.r, f.g, f.b, 255);
		ende = x + w;
	}
}

/* ---- Menues aus Screen.c, aus ihrem Modell ---- */

static int Spaltig(const char *s);

static int VomModell(const ObjectType *o)
{
	char t[256];
	if (o->w == 0 || o->h == 0 || (SpriteFill & o->Flags)) return 0;
	if ((Exit | Selectable | Editable | BigText) & o->Flags) return 1;
	TextNachschlagen(o->Text, t, sizeof t);
	return Spaltig(t);
}

static LayoutRect ObjektRect(const Blatt *b, const LeinwandTyp *L,
                             const ObjectType *o)
{
	LayoutRect q;
	q.x = b->x + ((float)(DScreen.x + o->x) - (float)L->ox) * b->k;
	q.y = b->y + ((float)(DScreen.y + o->y) - (float)L->oy) * b->k;
	q.w = (float)o->w * b->k;
	q.h = (float)o->h * b->k;
	return q;
}

static void Umriss(SDL_Renderer *r, LayoutRect q, float d, Farbe f)
{
	LayoutRect s = q;
	s.h = d; Fuellen(r, s, f);
	s.y = q.y + q.h - d; Fuellen(r, s, f);
	s = q; s.w = d; Fuellen(r, s, f);
	s.x = q.x + q.w - d; Fuellen(r, s, f);
}

/* Der Fokus der Tastatur (HandleScreen): ein warmer Rahmen um sein Ziel,
   im Ton der gewaehlten Lupe. Getoent wie unter der Maus reichte nicht --
   ein Schalter, der an ist, ist schon getoent (2026-10-27). */
static void FokusRahmen(SDL_Renderer *r, LayoutRect q, float u)
{
	Farbe warm = { 196, 120, 24 };
	float d = u * 0.10f < 2.0f ? 2.0f : u * 0.10f;
	Umriss(r, q, d, warm);
}

/* Eine Zeile, die Spalten mit Leerzeichen baut (die Liste der
   Spielstaende, ihr Kopf): ab zwei Leerzeichen beginnt eine Spalte. Die
   erste steht links an der Zelle, in der sie beginnt, jede weitere
   rechts an der, in der sie endet -- wie eine Tabelle Namen und Zahlen
   setzt; Kopf und Werte enden in derselben Zelle (Disk.c). Zahlen kommen
   aus den Ziffern der Anzeige. `x0` ist die erste Zelle der Zeile. */
static int Spaltig(const char *s)
{
	while (*s == ' ') s++;
	{
		const char *z = strstr(s, "  ");
		while (z && z[strspn(z, " ")] == '\0') z = NULL;
		return z != NULL;
	}
}

static int Zahlartig(const char *s)
{
	int ziffer = 0;
	for (; *s; s++) {
		if (*s >= '0' && *s <= '9') ziffer = 1;
		else if (!strchr("/+-.:%", *s)) return 0;
	}
	return ziffer;
}

static void SpaltenSetzen(SDL_Renderer *r, const Blatt *b, float x0, float gl,
                          float h, const char *text, Farbe f)
{
	unsigned cp[128], n = 0, i = 0;
	const char *s = text;
	while (*s && n < 128) {
		size_t l;
		cp[n++] = Utf8Codepoint(s, &l);
		s += l;
	}
	int erste = 1;
	while (i < n) {
		unsigned von, ende, k;
		char stueck[256];
		size_t lang = 0;
		SatzSchnitt sch;
		float w;
		while (i < n && cp[i] == ' ') i++;
		if (i >= n) break;
		von = i;
		/* Bis vor zwei Leerzeichen oder das Ende. */
		while (i < n && !(cp[i] == ' ' && (i + 1 >= n || cp[i + 1] == ' '))) i++;
		ende = i;
		for (k = von; k < ende; k++)
			lang += Utf8Aus(cp[k], stueck + lang, sizeof stueck - lang);
		stueck[lang] = '\0';
		sch = Zahlartig(stueck) ? SatzZiffern : SatzText;
		w = SatzBreite(sch, h, stueck);
		SatzSetzen(r, sch, h,
		           erste ? x0 + (float)von * b->zb
		                 : x0 + (float)ende * b->zb - w,
		           gl, stueck, f.r, f.g, f.b, 255);
		erste = 0;
	}
}

static void ObjektZeichnen(SDL_Renderer *r, const Palette *p, const Blatt *b,
                           const LeinwandTyp *L, unsigned i, unsigned taste)
{
	const ObjectType *o = &DScreen.Obj[i];
	LayoutRect q = ObjektRect(b, L, o), k;
	float d = b->k / 16.0f, h = b->k * 0.72f, w, gl;
	int knopf = ((Exit | Selectable) & o->Flags) != 0;
	int dunkel = (Exit & o->Flags) && (Inverted & o->Flags);
	char roh[256], *text = roh;
	Farbe f;
	if (d < 1.0f) d = 1.0f;
	TextNachschlagen(o->Text, roh, sizeof roh);
	/* Kirchners Beschriftungen zentrieren sich mit Leerzeichen
	   ("    Neues Spiel"); gesetzt wird ohne sie. */
	while (*text == ' ') text++;
	{
		size_t l = strlen(text);
		while (l > 0 && text[l - 1] == ' ') text[--l] = '\0';
	}
	/* Eine Ueberschrift ohne Text gibt es nicht -- das Titelbild legt
	   die Zeilen in Grossschrift und in normaler Schrift uebereinander,
	   und ein Spiel fuellt nur eine davon. */
	if (!knopf && !(Editable & o->Flags) && !text[0]) return;
	/* Grossschrift reicht so weit wie ihr Text, auch ueber das Objekt
	   hinaus (Das Grab von Manuleos: 21 Zeichen in 20 Kacheln). */
	if ((BigText & o->Flags) && !(Editable & o->Flags)) {
		float lang = (float)(o->x + Utf8Length(roh)) * b->k;
		float rand = (float)(L->b - 1 - (DScreen.x - L->ox)) * b->k;
		if (lang > rand) lang = rand;
		if (lang - (float)o->x * b->k > q.w) q.w = lang - (float)o->x * b->k;
	}
	k = q;
	if (knopf || (Editable & o->Flags) || (Outlined & o->Flags)) {
		k.x += b->k * 0.06f; k.w -= b->k * 0.12f;
		k.y += b->k * 0.04f; k.h -= b->k * 0.08f;
	}
	{
		/* DOutlineBar zieht seine zweite Linie einen Punkt ausserhalb
		   des Objekts; sie steht in den Punkten der Leinwand. */
		LayoutRect a = q;
		float e = b->k / 16.0f + 1.0f;   /* und ein Pixel fuer die Rundung */
		a.x -= e; a.y -= e; a.w += 2.0f * e; a.h += 2.0f * e;
		Fuellen(r, a, p->papier);
	}
	if (dunkel) Fuellen(r, k, p->tinte);
	else if (knopf) {
		/* Der Knopf unter der Maus: getoent, wie die gewaehlte Zeile
		   des Rucksacks. */
		unsigned mx, my;
		if (FensterMausKachel(&mx, &my)
		 && mx >= DScreen.x + o->x && mx < DScreen.x + o->x + o->w
		 && my >= DScreen.y + o->y && my < DScreen.y + o->y + (o->h ? o->h : 1))
			Fuellen(r, k, p->markierung);
	}
	if (Outlined & o->Flags)
		Umriss(r, k, d, p->tinte);
	if (knopf && ScreenFokus() == i) FokusRahmen(r, k, b->k);
	f = dunkel ? p->papier : p->tinte;
	gl = SatzGrundlinie(k.y, k.h, h);

	if (Editable & o->Flags) {
		float x = k.x + b->k * 0.3f;
		char ein[200];
		if (text[0]) {
			SatzSetzen(r, SatzText, b->k * 0.80f, x, gl, text,
			           f.r, f.g, f.b, 255);
			x += SatzBreite(SatzText, b->k * 0.80f, text) + b->k * 0.3f;
		}
		snprintf(ein, sizeof ein, "%s", o->Input);
		w = SatzSetzen(r, SatzText, b->k * 0.80f, x, gl, ein,
		               f.r, f.g, f.b, 255);
		if (Edited & o->Flags) {
			LayoutRect c;
			c.x = x + w + b->k * 0.06f; c.w = d * 1.5f;
			c.y = k.y + k.h * 0.18f; c.h = k.h * 0.64f;
			Fuellen(r, c, p->tinte);
		}
		return;
	}
	if (Spaltig(roh)) {
		float hs = b->k * 0.80f;
		SpaltenSetzen(r, b, q.x + b->k * 0.25f, SatzGrundlinie(k.y, k.h, hs),
		              hs, roh, f);
		/* Die Ziffer steht vor der Zeile, nicht in ihrer ersten Spalte. */
		if (taste) {
			char z[12];
			float hz = b->k * 0.55f;
			snprintf(z, sizeof z, "%u", taste);
			SatzSetzen(r, SatzZiffern, hz,
			           q.x - b->k * 0.25f - SatzBreite(SatzZiffern, hz, z),
			           SatzGrundlinie(k.y, k.h, hz), z,
			           p->leise.r, p->leise.g, p->leise.b, 255);
		}
		return;
	}
	{
		const char *t = text;
		/* Eine Ueberschrift in Grossschrift, die ihre Breite fuellt,
		   ist ein Titel: groesser und mittig. */
		int titel = !knopf && (BigText & o->Flags)
		         && Utf8Length(text) + 2 >= o->w;
		if (titel) { h = b->k * 0.95f; gl = SatzGrundlinie(k.y, k.h, h); }
		w = SatzBreite(SatzTitel, h, t);
		if (w > k.w - b->k * 1.4f && w > 0.0f) {
			h = h * (k.w - b->k * 1.4f) / w;
			if (h < b->k * 0.45f) h = b->k * 0.45f;
			w = SatzBreite(SatzTitel, h, t);
			gl = SatzGrundlinie(k.y, k.h, h);
		}
		SatzSetzen(r, SatzTitel, h,
		           (knopf || titel || (Centered & o->Flags))
		               ? k.x + (k.w - w) / 2.0f
		                                            : k.x,
		           gl, t, f.r, f.g, f.b, 255);
	}
	if (taste) {
		char z[12];
		float hz = b->k * 0.55f;
		snprintf(z, sizeof z, "%u", taste);
		SatzSetzen(r, SatzZiffern, hz, k.x + b->k * 0.35f,
		           SatzGrundlinie(k.y, k.h, hz), z,
		           dunkel ? p->papier.r : p->leise.r,
		           dunkel ? p->papier.g : p->leise.g,
		           dunkel ? p->papier.b : p->leise.b, 255);
	}
	if (Selectable & o->Flags) {
		/* Der Zustand als Wort, wie im Entwurf: "Sound ... an". */
		const char *z = (Inverted & o->Flags) ? "an" : "aus";
		float hz = b->k * 0.62f;
		float wz = SatzBreite(SatzText, hz, z);
		SatzSetzen(r, SatzText, hz, k.x + k.w - b->k * 0.35f - wz,
		           SatzGrundlinie(k.y, k.h, hz), z,
		           p->leise.r, p->leise.g, p->leise.b, 255);
	}
}

static void MenueZeichnen(SDL_Renderer *r, const Palette *p, const Blatt *b,
                          const LeinwandTyp *L)
{
	int i, eingabe = 0;
	unsigned taste = 0;
	for (i = 1; i <= DScreen.n; i++)
		if (Editable & DScreen.Obj[i].Flags) eingabe = 1;
	for (i = 1; i <= DScreen.n; i++) {
		const ObjectType *o = &DScreen.Obj[i];
		unsigned t = 0;
		if (Exit & o->Flags) {
			taste++;
			if (!eingabe && taste <= 9) t = taste;
		}
		if (VomModell(o)) ObjektZeichnen(r, p, b, L, (unsigned)i, t);
	}
}

/* Die Umrandungen dessen, was nicht aus dem Modell kommt. */
static void UmrandungenSatz(SDL_Renderer *r, const Palette *p, const Blatt *b,
                            const LeinwandTyp *L)
{
	int i;
	for (i = 1; i <= DScreen.n; i++) {
		const ObjectType *o = &DScreen.Obj[i];
		if (!(Outlined & o->Flags) || VomModell(o) || o->w == 0 || o->h == 0)
			continue;
		Umriss(r, ObjektRect(b, L, o), b->k / 16.0f < 1.0f ? 1.0f : b->k / 16.0f,
		       p->tinte);
	}
}

unsigned long FensterGesetzt;

static void FensterSetzen(SDL_Renderer *r, const Palette *p,
                          const LeinwandTyp *L, const LayoutTyp *l,
                          LayoutRect q, LayoutRect z, float m)
{
	Blatt b;
	LayoutRect R;
	unsigned tx, ty, cx, cy;
	SDL_Texture *bild;
	b.k = KachelKante * m;
	b.zb = b.k / ZeichenJeKachelX;
	b.x = z.x + ((float)(L->ox * KachelKante) - q.x) * m;
	b.y = z.y + ((float)(L->oy * KachelKante) - q.y) * m;
	b.zx = LeinwandZellenX(L);
	b.zy = LeinwandZellenY(L);
	R.x = b.x; R.y = b.y; R.w = (float)L->b * b.k; R.h = (float)L->h * b.k;
	FensterGesetzt++;
	b.innenVon = ZeichenJeKachelX;
	b.innenZellen = b.zx > 2 * ZeichenJeKachelX ? b.zx - 2 * ZeichenJeKachelX : 0;
	b.innenX = b.x + b.zb * (float)b.innenVon;
	b.dicht = 1.0f;
	if (!DScreenActive) {
		/* Ein Fenster mit Bildern in Kacheln (der Rucksack, ein
		   Haendler) bleibt in Zellen: Bild und Name stehen dort
		   nebeneinander. */
		int bilder = 0;
		for (tx = 1; tx + 1 < L->b && !bilder; tx++)
			for (ty = 1; ty + 1 < L->h; ty++)
				if (L->kachel[tx * L->h + ty].bank >= 0
				 && !LeereKachel(L->kachel[tx * L->h + ty])) { bilder = 1; break; }
		if (!bilder) {
			static const char probe[] =
			    "Vor vielen Jahren in einem Land namens ERITRA lebte ein";
			float w = SatzBreite(SatzText, b.k * 0.80f, probe);
			float d = w / ((float)Utf8Length(probe) * b.zb);
			if (d > 0.5f && d < 1.0f) b.dicht = d;
		}
	}

	{
		/* Der Schatten faellt auf die Welt, nicht auf die Anzeige. */
		SDL_Rect clip;
		clip.x = (int)SDL_floorf(l->welt.x + 0.5f);
		clip.y = (int)SDL_floorf(l->welt.y + 0.5f);
		clip.w = (int)SDL_floorf(l->welt.x + l->welt.w + 0.5f) - clip.x;
		clip.h = (int)SDL_floorf(l->welt.y + l->welt.h + 0.5f) - clip.y;
		SDL_SetRenderClipRect(r, &clip);
		Schatten(r, R, b.k);
		SDL_SetRenderClipRect(r, NULL);
	}
	bild = FensterBild(r, p, L, L->ox, L->oy, L->b, L->h);
	if (bild) {
		SDL_FRect d = Ganz(R);
		SDL_RenderTexture(r, bild, NULL, &d);
	}
	/* Der Rahmenring wird Papier, und darauf der neue Rahmen. Einen
	   Pixel ueber jede Kachel hinaus: die Pixelebene wird als Ganzes
	   skaliert und die Kacheln einzeln gerundet, und wo beide Rundungen
	   auseinanderlaufen, stand sonst eine Spalte von Kirchners Rahmen
	   neben dem neuen. */
	for (tx = 0; tx < L->b; tx++)
		for (ty = 0; ty < L->h; ty++) {
			LayoutRect k;
			if (tx != 0 && ty != 0 && tx != L->b - 1 && ty != L->h - 1) continue;
			k.x = b.x + (float)tx * b.k - 1.0f; k.y = b.y + (float)ty * b.k - 1.0f;
			k.w = k.h = b.k + 2.0f;
			Fuellen(r, k, p->papier);
		}
	RahmenZiehen(r, p, R, b.k);
	/* Die gewaehlte Zeile bekommt ihren Grund, bevor ihre Bilder und
	   ihr Text darauf kommen. */
	if (L->marke) {
		LayoutRect k;
		k.x = b.x + (float)L->markeX1 * b.k;
		k.y = b.y + (float)L->markeY * b.k;
		k.w = (float)(L->markeX2 - L->markeX1 + 1) * b.k;
		k.h = b.k;
		Fuellen(r, k, p->markierung);
	}
	/* Was im Ring steht und nicht Rahmen ist: ein Bild, oder Zellen mit
	   Zeichen (ein Titel) -- die bekommen ihr Papier zurueck. */
	for (tx = 0; tx < L->b; tx++)
		for (ty = 0; ty < L->h; ty++) {
			TileInfo t = L->kachel[tx * L->h + ty];
			LayoutRect k;
			int ring = tx == 0 || ty == 0 || tx == L->b - 1 || ty == L->h - 1;
			k.x = b.x + (float)tx * b.k; k.y = b.y + (float)ty * b.k;
			k.w = k.h = b.k;
			if (t.bank >= 0) {
				int markiert = L->marke && ty == L->markeY
				            && tx >= L->markeX1 && tx <= L->markeX2;
				if (ring && RahmenKachel(t)) continue;
				Fuellen(r, k, markiert ? p->markierung : p->papier);
				if (!LeereKachel(t) || !markiert)
					Bild(r, t.bank, (unsigned)t.index, k);
				continue;
			}
			for (cx = tx * ZeichenJeKachelX; cx < (tx + 1) * ZeichenJeKachelX; cx++)
				for (cy = ty * ZeichenJeKachelY; cy < (ty + 1) * ZeichenJeKachelY; cy++) {
					unsigned i = cx * b.zy + cy, c = L->text[i];
					if (c == 0) continue;
					/* Im Ring war das der Rahmen darunter; innen liegt
					   unter einer Textzelle schon Papier, ohne ihr
					   Zeichen und mit jeder Linie, die durch sie laeuft
					   (FensterBild). */
					if (ring && !(L->umgedreht[i] && c != ' '))
						Fuellen(r, Zellen(&b, cx, cy, 1), p->papier);
					else if (L->umgedreht[i] && c != ' ')
						Fuellen(r, Zellen(&b, cx, cy, 1), p->tinte);
				}
		}
	GrossschriftSetzen(r, p, L, &b);
	/* Die Zeilen: im Rahmen der Titel, darin der Text. */
	for (cy = 0; cy < b.zy; cy++) {
		int ring = cy < ZeichenJeKachelY || cy >= b.zy - ZeichenJeKachelY;
		if (ring)
			ZeileSetzen(r, p, L, &b, cy, ZeichenJeKachelX,
			            b.zx - ZeichenJeKachelX, 1);
		else
			ZeileSetzen(r, p, L, &b, cy, ZeichenJeKachelX,
			            b.zx - ZeichenJeKachelX, 0);
	}
	if (DScreenActive) {
		UmrandungenSatz(r, p, &b, L);
		MenueZeichnen(r, p, &b, L);
	}
}

unsigned long FensterBilder;
unsigned long FensterOhneLeinwand;

/* Fliesstext (Lew Palm, 2026-10-16): ein Dialogfenster aus Prosa wird
 * nicht in seinen Zellen gesetzt, sondern in Absaetze gefasst
 * (FliessAbsaetze, Zeilensatz.c) und auf die Breite umbrochen, die das
 * Layout ihm gibt (FliessenLegen, Layout.c) -- in der Schrift einer Zeile
 * der Anzeige. Ein Fenster mit Bildern, Spalten, Fuehrung, einer festen
 * Zeile, einer Markierung oder einem Menue bleibt in Zellen. Gegliedert
 * wird neu, wenn sich die Zellen aendern; gezaehlt wird je Breite einmal. */
/* Jede Zeile des Protokolls kann ein Absatz sein und eine Leerzeile davor:
   ein langes Gespraech fiel mit 512 in die Zellen zurueck (Agent, Dialog 47). */
#define FliessAbsaetzeMax (2 * (DIALOG_HISTORY_MAX + 1) + 2)
static FliessAbsatz FliessA[FliessAbsaetzeMax];
static int FliessN = -1;
static Uint64 FliessInhalt;
/* Der Grund zum gemerkten FliessN (FliessGrund), fuer den Treffer im Merker. */
static FliessGrundTyp FliessNGrund;
static unsigned FliessNGrundZeile;
static struct { Uint64 inhalt; float zeile, breite; unsigned n; } FliessGezaehlt[4];
static unsigned FliessGezaehltNaechste;

/* Steht im Inneren Tinte, die kein Zeichen ist -- eine Linie, ein
   #PICTURE, ein Knopfrahmen? Dieselbe Unterscheidung wie FensterBild. Ein
   solches Fenster fliesst nicht: neu umbrochen verloere es die Linie. */
static int FremdeTinte(const LeinwandTyp *L)
{
	unsigned lx, ly, zy = LeinwandZellenY(L);
	for (ly = KachelKante; ly + KachelKante < L->h * KachelKante; ly++)
		for (lx = KachelKante; lx + KachelKante < L->b * KachelKante; lx++) {
			unsigned cx, cy, i;
			const unsigned char *g;
			TileInfo t;
			if (!LeinwandPunkt(L, lx, ly)) continue;
			cx = lx / ZeichenBreite; cy = ly / ZeichenHoehe;
			t = L->kachel[(lx / KachelKante) * L->h + ly / KachelKante];
			if (t.bank >= 0 && !LeereKachel(t)) return 1;
			i = cx * zy + cy;
			g = L->text[i] && !L->umgedreht[i] ? GlyphFor(L->text[i]) : NULL;
			if (g && g[ly % ZeichenHoehe] & (0x80u >> (lx % ZeichenBreite)))
				continue;
			return 1;
		}
	return 0;
}

/* Steht im Fenster eine umgedrehte Zelle mit Zeichen (#INVERT, eine
   Markierung des Autors)? Das Protokoll kennt sie nicht. */
static int UmgedrehteZelle(const LeinwandTyp *L)
{
	unsigned zx = LeinwandZellenX(L), zy = LeinwandZellenY(L), cx, cy;
	for (cx = ZeichenJeKachelX; cx + ZeichenJeKachelX < zx; cx++)
		for (cy = ZeichenJeKachelY; cy + ZeichenJeKachelY < zy; cy++)
			if (L->umgedreht[cx * zy + cy] && L->text[cx * zy + cy]
			 && L->text[cx * zy + cy] != ' ')
				return 1;
	return 0;
}

/* Die Absaetze eines Gespraechs: das ganze Protokoll (Output.h), nicht
   die Zellen, die gerade im Fenster stehen (Lew Palm, 2026-10-22). Bis
   dahin wurde das Fenster bei jedem Scrollschritt aus den sichtbaren 17
   Zeilen Kirchners neu gegliedert -- ein Absatz, dessen Anfang
   hinausgeschoben war, begann mitten im Satz, und das Fenster wuchs und
   schrumpfte. Ein Bild im Protokoll laesst das Fenster in Zellen. */
static int GespraechLesen(const LeinwandTyp *L)
{
	static unsigned zellen[256 * (DIALOG_HISTORY_MAX + 1)];
	static unsigned char breiten[DIALOG_HISTORY_MAX + 1], arten[DIALOG_HISTORY_MAX + 1];
	const char *ein = GespraechEingabe();
	unsigned zeilen = DialogHistoryCount, spanne = 0, i, x;
	int bilder = 0;
	Uint64 hash = 14695981039346656037ULL;
	if (zeilen > DIALOG_HISTORY_MAX) zeilen = DIALOG_HISTORY_MAX;
	for (i = 0; i < zeilen; i++) {
		unsigned b = DialogHistorySpalten[i] ? DialogHistorySpalten[i] : GespraechSpalten;
		/* Ein Bild steht als Block im Fluss (2026-10-24) -- nur eines,
		   dessen Punkte nicht gemerkt werden konnten, laesst die Zellen. */
		if (DialogHistoryIsPic[i]) {
			if (!DialogHistoryBild[i]) {
				FliessGrund = FliessGrundBildOhnePunkte;
				FliessGrundZeile = i;
				return -1;
			}
			bilder = 1;
			continue;
		}
		if (b > spanne) spanne = b;
	}
	if (GespraechSpalten > spanne) spanne = GespraechSpalten;
	if (spanne == 0) spanne = 60;
	if (spanne < 61) spanne = 61;        /* eine Zeile hat hoechstens 60 */
	if (spanne > 256) spanne = 256;
	for (i = 0; i <= zeilen; i++) {
		const char *t;
		unsigned *z = zellen + (size_t)i * spanne;
		if (i == zeilen && !ein) break;
		t = i < zeilen ? DialogHistory[i] : ein;
		breiten[i] = (unsigned char)(i < zeilen && DialogHistorySpalten[i]
		                             ? DialogHistorySpalten[i] : GespraechSpalten);
		arten[i] = (unsigned char)(i == zeilen ? FliessEingabe
		                           : DialogHistoryIsPic[i] ? FliessBildZeile
		                           : DialogHistoryAntwort[i] ? FliessAntwort : FliessZeileText);
		for (x = 0; x < spanne; x++) z[x] = ' ';
		if (arten[i] == FliessBildZeile) z[0] = DialogHistoryBild[i];
		else for (x = 0; *t && x < spanne; x++) {
			size_t l;
			z[x] = Utf8Codepoint(t, &l);
			t += l ? l : 1;
		}
		if (arten[i] == FliessAntwort || arten[i] == FliessEingabe)
			for (; x < spanne; x++) z[x] = 0;
		for (x = 0; x < spanne; x++)
			hash = (hash ^ (z[x] * 4u + arten[i])) * 1099511628211ULL;
		hash = (hash ^ breiten[i]) * 1099511628211ULL;
	}
	if (ein) zeilen++;
	hash = (hash ^ zeilen) * 1099511628211ULL;
	hash = (hash ^ GespraechNummer) * 1099511628211ULL;
	if (FliessN != -2 && hash == FliessInhalt) {
		FliessGrund = FliessNGrund;
		FliessGrundZeile = FliessNGrundZeile;
		return FliessN;
	}
	FliessInhalt = hash;
	FliessN = FliessAbsaetzeZeilen(zellen, spanne, zeilen, breiten, arten,
	                               FliessA, FliessAbsaetzeMax);
	/* Ein Bild im Fenster ist fremde Tinte -- es steht im Protokoll. */
	if (FliessN > FliessAbsaetzeMax) { FliessN = -1; FliessGrund = FliessGrundZuViel; }
	else if (FliessN > 0 && UmgedrehteZelle(L)) { FliessN = -1; FliessGrund = FliessGrundUmgedreht; }
	else if (FliessN > 0 && !bilder && FremdeTinte(L)) { FliessN = -1; FliessGrund = FliessGrundFremdeTinte; }
	FliessNGrund = FliessGrund;
	FliessNGrundZeile = FliessGrundZeile;
	return FliessN;
}

/* Die Absaetze des offenen Fensters, oder -1, wenn es nicht fliesst. */
static int FliessLesen(const LeinwandTyp *L)
{
	static unsigned zellen[256 * 64];
	static unsigned char um[256 * 64];
	unsigned zx, zy, b, h, x, y;
	Uint64 hash = 1469598103934665603ULL;
	if (!L) return -1;
	if (L->marke) { FliessGrund = FliessGrundMarke; return -1; }
	if (GespraechImFenster() && (DialogHistoryCount > 0 || GespraechEingabe()))
		return GespraechLesen(L);
	zx = LeinwandZellenX(L); zy = LeinwandZellenY(L);
	if (zx <= 2 * ZeichenJeKachelX || zy <= 2 * ZeichenJeKachelY) return -1;
	b = zx - 2 * ZeichenJeKachelX; h = zy - 2 * ZeichenJeKachelY;
	if (b > 256 || h > 64) return -1;
	for (y = 0; y < h; y++)
		for (x = 0; x < b; x++) {
			unsigned cx = ZeichenJeKachelX + x, cy = ZeichenJeKachelY + y;
			unsigned c = ZelleZeichen(L, cx, cy);
			unsigned char u = L->umgedreht[cx * zy + cy];
			zellen[y * b + x] = c ? c : ' ';
			um[y * b + x] = u;
			hash = (hash ^ (c * 2u + u)) * 1099511628211ULL;
		}
	hash = (hash ^ b) * 1099511628211ULL;
	/* Und die Pixel: eine Linie kann ohne neues Zeichen dazukommen. */
	for (y = 0; y < L->h * KachelKante; y++)
		for (x = 0; x < L->b; x++)
			hash = (hash ^ L->pix[(size_t)y * L->b + x]) * 1099511628211ULL;
	if (FliessN != -2 && hash == FliessInhalt) {
		FliessGrund = FliessNGrund;
		FliessGrundZeile = FliessNGrundZeile;
		return FliessN;
	}
	FliessInhalt = hash;
	FliessN = FliessAbsaetze(zellen, um, b, h, FliessA, FliessAbsaetzeMax);
	if (FliessN > FliessAbsaetzeMax) { FliessN = -1; FliessGrund = FliessGrundZuViel; }
	else if (FliessN > 0 && FremdeTinte(L)) { FliessN = -1; FliessGrund = FliessGrundFremdeTinte; }
	FliessNGrund = FliessGrund;
	FliessNGrundZeile = FliessGrundZeile;
	return FliessN;
}

typedef void (*FliessZeileFn)(void *ctx, const char *text, int art,
                              unsigned nr);

/* Wie viele Bytes vom Anfang des Wortes `p` (Laenge wl) in `breite`
   passen -- mindestens ein Zeichen, damit es weitergeht. */
static size_t FliessPasst(SatzSchnitt sch, float h, float breite, const char *p, size_t wl)
{
	char probe[FliessAbsatzLaenge];
	size_t gut = 0, i = 0;
	while (i < wl) {
		size_t l;
		(void)Utf8Codepoint(p + i, &l);
		if (l == 0) l = 1;
		if (i + l >= sizeof probe) break;
		memcpy(probe, p, i + l);
		probe[i + l] = '\0';
		if (gut > 0 && SatzBreite(sch, h, probe) > breite) break;
		i += l;
		gut = i;
	}
	return gut;
}

/* Wie weit eine Antwort des Spielers eingerueckt steht, bei Schrift der
   Hoehe h. */
#define AntwortEinzug(h) ((h) * 1.2f)

/* Die erste Zeile des ersten Absatzes, der mit Zeile `quelle` des
   Protokolls oder spaeter beginnt (FliessZeileAb). */
static unsigned FliessSuchQuelle, FliessGefunden;

/* Wie gross ein Bild im Fluss steht (Lew Palm, 2026-10-24: "die Grafik
   muss sich vom Skalieren her dem Fenster und der Schrift anpassen"): so
   gross wie bei Kirchner neben seiner Schrift -- eine Zeile von 16
   Punkten ist eine Zeile `k` --, aber nie breiter als die Zeile. Ganzzahlig
   vergroessert, wo das hoechstens ein Fuenftel kostet, wie das Titelbild;
   sonst geglaettet. */
static float FliessBildMass(const DialogBildTyp *b, float k, float breite, int *scharf)
{
	float s = k / 16.0f, ganz;
	if ((float)b->w * s > breite) s = breite / (float)b->w;
	ganz = SDL_floorf(s);
	*scharf = ganz >= 1.0f && ganz >= 0.8f * s;
	return *scharf ? ganz : s;
}

/* Die Lage des Blocks, dessen Zeile FliessUmbrechen gerade an fn gibt
   (FliessArtBlock). */
static FliessBlockLage FliessBlockJetzt;
static const FliessAbsatz *FliessBlockZeile;

const FliessBlockLage *AnzeigeFliessBlock(void)
{
	return &FliessBlockJetzt;
}

static unsigned Zeichenzahl(const char *t)
{
	unsigned n = 0;
	while (*t) {
		size_t l;
		(void)Utf8Codepoint(t, &l);
		t += l ? l : 1;
		n++;
	}
	return n;
}

/* Das Raster eines Blocks, der bei Absatz `i` beginnt: so breit wie seine
   Zeilen von der linkesten bis zur rechtesten Zelle. Eine Zelle ist halb
   so breit wie eine Zeile hoch, wie bei Kirchner (8 x 16), aber nie so
   breit, dass der Block ueber die Zeile hinausginge -- dann wird sie
   schmaler und die Schrift mit ihr. Stand der Block in der Mitte seines
   Fensters, steht er in der Mitte der Zeile, sonst behaelt er seine
   Einrueckung, soweit sie passt. */
static void FliessBlockLegen(int i, float h, float breite)
{
	unsigned nr = FliessA[i].block, von = UINT_MAX, bis = 0, quelle = 0;
	float k = h / 0.80f, natur = k / 2.0f, zelle;
	int j;
	for (j = i; j < FliessN; j++) {
		const FliessAbsatz *a = &FliessA[j];
		unsigned e;
		if (a->leer) continue;
		if (a->block != nr) break;
		e = a->von + Zeichenzahl(a->text);
		if (a->von < von) von = a->von;
		if (e > bis) bis = e;
		if (a->spalten > quelle) quelle = a->spalten;
	}
	if (von == UINT_MAX || bis <= von) { von = 0; bis = 1; }
	zelle = natur;
	if ((float)(bis - von) * zelle > breite) zelle = breite / (float)(bis - von);
	FliessBlockJetzt.zelle = zelle;
	FliessBlockJetzt.schrift = h;
	FliessBlockJetzt.von = von;
	FliessBlockJetzt.spalten = bis - von;
	{
		float w = (float)(bis - von) * zelle, rest = breite - w;
		unsigned links = von, rechts = quelle > bis ? quelle - bis : 0;
		if (links >= 2 && rechts >= 2 && (links > rechts ? links - rechts : rechts - links) <= 2)
			FliessBlockJetzt.x = rest / 2.0f;
		else {
			float ein = (float)von * zelle;
			FliessBlockJetzt.x = ein < rest ? ein : rest;
		}
		if (FliessBlockJetzt.x < 0.0f) FliessBlockJetzt.x = 0.0f;
	}
}

/* Die Stuecke einer Zeile eines Blocks, nach Zeilen (BlockZeileLegen),
   und die der Zeile, die fn gerade bekommt. */
#define BlockStueckeMax 128
static struct { FliessBlockStueck s; unsigned zeile; char text[ZeilenStueckLaenge]; } BlockLeg[BlockStueckeMax];
static unsigned BlockLegN;
static FliessBlockStueck BlockJetzt[BlockStueckeMax];
static unsigned BlockJetztN;

const FliessBlockStueck *AnzeigeFliessBlockStuecke(unsigned *n)
{
	*n = BlockJetztN;
	return BlockJetzt;
}

static int Zahlartig(const char *s);

static void BlockAblegen(const char *text, size_t laenge, float x, float w, float h,
                         unsigned zeile, int ziffern, int umgedreht, int fuehrer,
                         float fuehrerVon)
{
	FliessBlockStueck *q;
	if (BlockLegN >= BlockStueckeMax) return;
	q = &BlockLeg[BlockLegN].s;
	memset(q, 0, sizeof *q);
	if (laenge >= sizeof BlockLeg[0].text) laenge = sizeof BlockLeg[0].text - 1;
	memcpy(BlockLeg[BlockLegN].text, text, laenge);
	BlockLeg[BlockLegN].text[laenge] = '\0';
	q->x = x; q->w = w; q->h = h;
	q->ziffern = ziffern; q->umgedreht = umgedreht;
	q->fuehrer = fuehrer; q->fuehrerVon = fuehrerVon;
	BlockLeg[BlockLegN].zeile = zeile;
	BlockLegN++;
}

/* Legt eine Zeile eines Blocks (Absatz a) in seinem Raster
   (FliessBlockJetzt) auf `breite` Pixel, Schrift der Hoehe h, Zeilen der
   Hoehe k: nach BlockLeg, x ab Textanfang. Die Zahl der Zeilen, die sie
   braucht. Ein Bild aus Zeichen bleibt eine Zeile in festen Zellen. Sonst
   steht jedes Stueck an seiner Spalte, was hinter Fuehrungspunkten steht,
   endet, wo es beim Autor endete; passt eines nicht mehr neben das vorige
   -- auch nicht auf 85 % verkleinert --, beginnt es eine neue Zeile, ein
   Preis dort rechtsbuendig; und ein Stueck, das allein breiter ist als die
   Zeile, wird an Wortgrenzen umbrochen. */
static unsigned BlockZeileLegen(const FliessAbsatz *a, float h, float k, float breite)
{
	const FliessBlockLage *B = &FliessBlockJetzt;
	unsigned cp[256], i, n = 0, anzahl, zeile = 0;
	unsigned char inv[256];
	ZeilenStueck st[32];
	ZeilenArt art;
	const char *p = a->text;
	float L = (float)B->spalten * B->zelle, R = breite - B->x, ende = 0.0f;
	float punkt = h * 0.32f;
	int belegt = 0;
	BlockLegN = 0;
	while (*p && n < 256) {
		size_t l;
		cp[n] = Utf8Codepoint(p, &l);
		inv[n] = n < 8 * sizeof a->umgedreht && (a->umgedreht[n / 8] >> (n % 8)) & 1;
		p += l ? l : 1;
		n++;
	}
	if (n == 0) return 1;
	if (L > R) L = R;
#define SpalteX(c) (((float)(B->zeileVon + (c)) - (float)B->von) * B->zelle)
	art = ZeileGliedern(cp, inv, n, st, 32, &anzahl);
	if (art == ZeileFest) {
		float zh = 2.0f * B->zelle < k ? 2.0f * B->zelle : k;
		BlockAblegen(a->text, strlen(a->text), B->x + SpalteX(0), (float)n * B->zelle,
		             zh, 0, 0, 0, 0, 0.0f);
		BlockLeg[BlockLegN - 1].s.fest = 1;
		return 1;
	}
	for (i = 0; i < anzahl; i++) {
		const ZeilenStueck *t = &st[i];
		int zif = Zahlartig(t->text);
		SatzSchnitt sch = zif ? SatzZiffern : SatzText;
		float w = SatzBreite(sch, h, t->text), x, hh = h, luecke;
		int rechts = t->fuehrer || (i > 0 && i + 1 == anzahl);
		if (art == ZeileMittig) x = (L - w) / 2.0f;
		else {
			x = SpalteX(t->von);
			if (t->fuehrer) {
				float rx = SpalteX(t->von + t->laenge);
				if (rx - w > x) x = rx - w;
			}
		}
		if (x < 0.0f) x = 0.0f;
		luecke = t->fuehrer ? 3.0f * punkt : 0.35f * h;
		if (belegt && x < ende + luecke) x = ende + luecke;
		/* Was rechts steht, rueckt erst nach links, soweit Platz ist. */
		if (x + w > R && rechts) {
			float min = belegt ? ende + luecke : 0.0f;
			x = R - w < min ? min : R - w;
		}
		/* Dann verkleinert, bis es passt -- die Schrift kennt nur ganze
		   Pixel, also wird gemessen, nicht gerechnet. */
		while (x + w > R && hh * 0.97f >= h * FliessBlockMindestens) {
			hh *= 0.97f;
			w = SatzBreite(sch, hh, t->text);
			if (rechts && x + w > R) {
				float min = belegt ? ende + luecke : 0.0f;
				x = R - w < min ? min : R - w;
			}
		}
		if (x + w > R && belegt) {
			/* in die naechste Zeile, in voller Schrift */
			zeile++;
			ende = 0.0f;
			belegt = 0;
			hh = h;
			w = SatzBreite(sch, h, t->text);
			x = rechts ? (L < R ? L : R) - w : SpalteX(t->von);
			if (x + w > R) x = R - w;
			if (x < 0.0f) x = 0.0f;
			while (x + w > R && hh * 0.97f >= h * FliessBlockMindestens) {
				hh *= 0.97f;
				w = SatzBreite(sch, hh, t->text);
				if (x + w > R) x = R - w < 0.0f ? 0.0f : R - w;
			}
		}
		if (x + w > R + 0.5f) {
			/* allein zu breit: an Wortgrenzen umbrechen, ab x */
			const char *q = t->text;
			char z[ZeilenStueckLaenge];
			size_t zl = 0;
			z[0] = '\0';
			if (x + 4.0f * h > R) x = 0.0f;
			if (belegt && x < ende + luecke) { zeile++; belegt = 0; }
			while (*q) {
				const char *e = strchr(q, ' ');
				size_t wl = e ? (size_t)(e - q) : strlen(q);
				char probe[2 * ZeilenStueckLaenge];
				snprintf(probe, sizeof probe, "%s%s%.*s", z, zl ? " " : "", (int)wl, q);
				if (zl && x + SatzBreite(sch, h, probe) > R) {
					BlockAblegen(z, zl, B->x + x, SatzBreite(sch, h, z), h, zeile, zif,
					             t->umgedreht, 0, 0.0f);
					zeile++;
					zl = 0; z[0] = '\0';
					continue;
				}
				if (!zl && x + SatzBreite(sch, h, probe) > R) {
					/* ein Wort breiter als die Zeile: nach Zeichen */
					size_t g = 0, ii = 0;
					while (ii < wl) {
						size_t l;
						char pr[ZeilenStueckLaenge];
						(void)Utf8Codepoint(q + ii, &l);
						if (l == 0) l = 1;
						if (ii + l >= sizeof pr) break;
						memcpy(pr, q, ii + l); pr[ii + l] = '\0';
						if (g > 0 && x + SatzBreite(sch, h, pr) > R) break;
						ii += l; g = ii;
					}
					BlockAblegen(q, g, B->x + x, SatzBreite(sch, h, (snprintf(probe, sizeof probe, "%.*s", (int)g, q), probe)),
					             h, zeile, zif, t->umgedreht, 0, 0.0f);
					zeile++;
					q += g;
					continue;
				}
				zl = strlen(probe);
				if (zl >= sizeof z) zl = sizeof z - 1;
				memcpy(z, probe, zl); z[zl] = '\0';
				q += wl;
				while (*q == ' ') q++;
			}
			if (zl) {
				float zw = SatzBreite(sch, h, z);
				BlockAblegen(z, zl, B->x + x, zw, h, zeile, zif, t->umgedreht, 0, 0.0f);
				ende = x + zw;
				belegt = 1;
			}
			continue;
		}
		BlockAblegen(t->text, strlen(t->text), B->x + x, w, hh, zeile, zif,
		             t->umgedreht, t->fuehrer, B->x + (belegt ? ende : 0.0f));
		ende = x + w;
		belegt = 1;
	}
#undef SpalteX
	return zeile + 1;
}

/* Die Stuecke der Zeile j der gelegten Blockzeile nach BlockJetzt, und
   ihr Text hintereinander nach `aus`. */
static void BlockZeileWaehlen(unsigned j, char *aus, size_t max)
{
	unsigned i;
	size_t l = 0;
	BlockJetztN = 0;
	aus[0] = '\0';
	for (i = 0; i < BlockLegN; i++) {
		if (BlockLeg[i].zeile != j) continue;
		BlockJetzt[BlockJetztN] = BlockLeg[i].s;
		BlockJetzt[BlockJetztN].text = BlockLeg[i].text;
		BlockJetztN++;
		if (l && l + 1 < max) aus[l++] = ' ';
		{
			size_t tl = strlen(BlockLeg[i].text);
			if (l + tl >= max) tl = max - l - 1;
			memcpy(aus + l, BlockLeg[i].text, tl);
			l += tl;
			aus[l] = '\0';
		}
	}
}

/* Das Bild, das FliessUmbrechen gerade an fn gibt (FliessArtBild). */
static unsigned FliessBildJetzt;

/* Umbricht die Absaetze auf `breite` Pixel in Schrift der Hoehe `h` und
   gibt jede Zeile an fn (oder zaehlt nur), mit ihrer Art (FliessArt*).
   Ein Wort, das allein breiter ist als die Zeile, wird nach Zeichen
   getrennt -- es liefe sonst ueber den Rahmen. Eine Antwort des Spielers
   steht kursiv in »…«, eingerueckt, und wird auf die eingerueckte Breite
   umbrochen. Die Zahl der Zeilen. */
static unsigned FliessUmbrechen(float h, float breite, FliessZeileFn fn, void *ctx)
{
	unsigned nr = 0, blockVorher = 0;
	int i;
	FliessGefunden = UINT_MAX;
	for (i = 0; i < FliessN; i++) {
		const FliessAbsatz *a = &FliessA[i];
		char zeile[FliessAbsatzLaenge], probe[2 * FliessAbsatzLaenge + 2];
		char gesagt[FliessAbsatzLaenge + 16];
		const char *p = a->text;
		int art = a->mittig ? FliessArtMittig : FliessArtText;
		SatzSchnitt sch = SatzText;
		float bb = breite;
		unsigned erste = nr;
		if (FliessGefunden == UINT_MAX && a->quelle >= FliessSuchQuelle)
			FliessGefunden = nr;
		if (a->antwort) {
			/* Hoechstens das Feld: so passt es immer, mit Zeichen und
			   Cursor (gesagt ist um sie groesser). */
			snprintf(gesagt, sizeof gesagt, "\xC2\xBB%.*s%s\xC2\xAB",
			         (int)strnlen(a->text, sizeof a->text), a->text,
			         a->antwort == FliessEingabe ? "_" : "");
			p = gesagt;
			art = FliessArtAntwort;
			sch = SatzKursiv;
			bb = breite - AntwortEinzug(h);
		}
		if (a->bild) {
			const DialogBildTyp *b = a->bild <= DialogBilderZahl ? &DialogBilder[a->bild - 1] : NULL;
			int scharf;
			float k = h / 0.80f, hoch;
			if (!b) continue;
			hoch = (float)b->h * FliessBildMass(b, k, breite, &scharf);
			FliessBildJetzt = a->bild;
			if (fn) fn(ctx, "", FliessArtBild, nr);
			nr += (unsigned)SDL_ceilf(hoch / k - 0.01f);
			continue;
		}
		if (a->leer) { if (fn) fn(ctx, "", FliessArtText, nr); nr++; continue; }
		if (a->block) {
			/* Eine Zeile eines Blocks: eine Zeile, nie umbrochen. */
			unsigned zn, j;
			if (a->block != blockVorher) FliessBlockLegen(i, h, breite);
			blockVorher = a->block;
			FliessBlockJetzt.zeileVon = a->von;
			FliessBlockZeile = a;
			zn = BlockZeileLegen(a, h, h / 0.80f, breite);
			for (j = 0; j < zn; j++) {
				if (fn) {
					BlockZeileWaehlen(j, zeile, sizeof zeile);
					fn(ctx, zeile, FliessArtBlock, nr);
				}
				nr++;
			}
			continue;
		}
		if (a->linie) {
			if (fn) fn(ctx, a->text, a->linie == 1 ? FliessArtLinie : FliessArtLinieMittig, nr);
			nr++;
			continue;
		}
		zeile[0] = '\0';
		while (*p) {
			const char *e = strchr(p, ' ');
			size_t wl = e ? (size_t)(e - p) : strlen(p);
			if (zeile[0]) snprintf(probe, sizeof probe, "%s %.*s", zeile, (int)wl, p);
			else snprintf(probe, sizeof probe, "%.*s", (int)wl, p);
			if (zeile[0] && SatzBreite(sch, h, probe) > bb) {
				if (fn) fn(ctx, zeile, art, nr);
				nr++;
				zeile[0] = '\0';
				continue;               /* das Wort beginnt die neue Zeile */
			}
			if (!zeile[0] && SatzBreite(sch, h, probe) > bb) {
				size_t g = FliessPasst(sch, h, bb, p, wl);
				snprintf(zeile, sizeof zeile, "%.*s", (int)g, p);
				if (fn) fn(ctx, zeile, art, nr);
				nr++;
				zeile[0] = '\0';
				p += g;
				continue;
			}
			{
				size_t pl = strlen(probe);
				if (pl >= sizeof zeile) pl = sizeof zeile - 1;
				memcpy(zeile, probe, pl);
				zeile[pl] = '\0';
			}
			p += wl;
			while (*p == ' ') p++;
		}
		if (zeile[0] || nr == erste) {
			if (fn) fn(ctx, zeile, art, nr);
			nr++;
		}
	}
	return nr;
}

static unsigned FliessZeilenZaehlen(float zeile, float breite)
{
	const LeinwandTyp *L = FensterLeinwand();
	unsigned i, n;
	if (!L || DScreenActive || !NeueGrafik || !SatzBereit()) return 0;
	if (FliessLesen(L) <= 0) return 0;
	for (i = 0; i < 4; i++)
		if (FliessGezaehlt[i].inhalt == FliessInhalt
		 && FliessGezaehlt[i].zeile == zeile && FliessGezaehlt[i].breite == breite)
			return FliessGezaehlt[i].n;
	n = FliessUmbrechen(zeile * 0.80f, breite, NULL, NULL);
	i = FliessGezaehltNaechste++ % 4;
	FliessGezaehlt[i].inhalt = FliessInhalt;
	FliessGezaehlt[i].zeile = zeile;
	FliessGezaehlt[i].breite = breite;
	FliessGezaehlt[i].n = n;
	return n;
}

static unsigned FliessZeileAbZaehlen(float zeile, float breite, unsigned quelle)
{
	const LeinwandTyp *L = FensterLeinwand();
	unsigned n;
	if (!L || DScreenActive || !NeueGrafik || !SatzBereit()) return 0;
	if (FliessLesen(L) <= 0) return 0;
	FliessSuchQuelle = quelle;
	n = FliessUmbrechen(zeile * 0.80f, breite, NULL, NULL);
	FliessSuchQuelle = 0;
	return FliessGefunden == UINT_MAX ? n : FliessGefunden;
}

static unsigned long FensterGespraechNummer(void)
{
	return GespraechImFenster() ? GespraechNummer : 0;
}

unsigned AnzeigeFliessSatz(float zeile, float breite,
                           void (*fn)(void *ctx, const char *text, int art,
                                      unsigned nr), void *ctx)
{
	if (FliessLesen(FensterLeinwand()) <= 0) return 0;
	return FliessUmbrechen(zeile * 0.80f, breite, fn, ctx);
}

static int FormularWirdGesetzt(void)
{
	return NeueGrafik && SatzBereit();
}

static float FormularTextBreite(int titel, float hoehe, const char *text)
{
	return SatzBreite(titel ? SatzTitel : SatzText, hoehe, text);
}

static float GespraechKopfBreite(float zeile);
static int WortImGesetzten(char *aus, unsigned groesse);

__attribute__((constructor)) static void FliessAnmelden(void)
{
	FensterFliessZeilen = FliessZeilenZaehlen;
	FensterFliessZeileAb = FliessZeileAbZaehlen;
	FensterGespraech = FensterGespraechNummer;
	GespraechWortBei = WortImGesetzten;
	LayoutUhr = SceneUhr;
	LayoutLeisteKurzFrage = LeisteKurz;
	FensterKopfBreite = GespraechKopfBreite;
	FensterFormularGesetzt = FormularWirdGesetzt;
	FormTextBreite = FormularTextBreite;
}

typedef struct {
	SDL_Renderer *r;
	const Palette *p;
	LayoutRect R;
	float k, h;
	float rand, einzug;     /* Rahmen oben, Einzug links und rechts */
	float oben;             /* die Zeile oben im Fenster, mit Bruchteil */
	float textOben, textUnten;
} FliessSatz;

/* Was im Gespraech zuletzt wo gesetzt wurde -- fuer ein angetipptes
   Wort (GespraechWortBei). */
#define GesetztMax 256
static struct {
	float x, y, k, h;
	SatzSchnitt sch;
	char text[FliessAbsatzLaenge];
} Gesetzt[GesetztMax];
static unsigned GesetztN;
static unsigned long GesetztFenster;

static void ZeileMerken(float x, float y, float k, float h, SatzSchnitt sch, const char *t)
{
	if (GesetztN >= GesetztMax) return;
	Gesetzt[GesetztN].x = x; Gesetzt[GesetztN].y = y;
	Gesetzt[GesetztN].k = k; Gesetzt[GesetztN].h = h;
	Gesetzt[GesetztN].sch = sch;
	snprintf(Gesetzt[GesetztN].text, sizeof Gesetzt[GesetztN].text, "%s", t);
	GesetztN++;
}

/* Wie GetWord (Dialog.c): ein Wort sind die Zeichen ab '0' um die Stelle
   herum, die der Klick trifft. */
static int WortImGesetzten(char *aus, unsigned groesse)
{
	float fx, fy;
	unsigned i;
	if (!MausFensterPunkt(&fx, &fy) || GesetztFenster != FensterGeoeffnet) return 0;
	for (i = 0; i < GesetztN; i++) {
		const char *t = Gesetzt[i].text, *p = t, *a, *e;
		char probe[FliessAbsatzLaenge];
		if (fy < Gesetzt[i].y || fy >= Gesetzt[i].y + Gesetzt[i].k) continue;
		/* das Zeichen unter dem Punkt */
		while (*p) {
			size_t l;
			(void)Utf8Codepoint(p, &l);
			if (l == 0) l = 1;
			snprintf(probe, sizeof probe, "%.*s", (int)(p - t + l), t);
			if (Gesetzt[i].x + SatzBreite(Gesetzt[i].sch, Gesetzt[i].h, probe) > fx) break;
			p += l;
		}
		if (!*p || (unsigned char)*p < '0') return 0;
		a = p;
		while (a > t) {
			const char *q = a - 1;
			while (q > t && ((unsigned char)*q & 0xC0) == 0x80) q--;
			if ((unsigned char)*q < '0') break;
			a = q;
		}
		e = p;
		while (*e && (unsigned char)*e >= '0') e++;
		/* » « der Antwort gehoeren nicht zum Wort */
		if ((unsigned char)a[0] == 0xC2 && (unsigned char)a[1] == 0xBB) a += 2;
		if (e - a >= 2 && (unsigned char)e[-2] == 0xC2 && (unsigned char)e[-1] == 0xAB) e -= 2;
		if (e <= a || (unsigned)(e - a) >= groesse) return 0;
		memcpy(aus, a, (size_t)(e - a));
		aus[e - a] = '\0';
		return 1;
	}
	return 0;
}

/* Ein Bild des Gespraechs als Textur, umgefaerbt auf Papier und Tinte des
   Fensters -- einmal je Bild, Gespraech und Grafik. */
static struct {
	SDL_Texture *tex;
	SDL_Renderer *r;
	unsigned long gespraech;
	int grafik;
} FlBild[DialogBilderMax];

static SDL_Texture *FliessBildTextur(SDL_Renderer *r, const Palette *p, unsigned nr)
{
	const DialogBildTyp *b = &DialogBilder[nr - 1];
	SDL_Surface *o;
	unsigned x, y;
	if (FlBild[nr - 1].tex && FlBild[nr - 1].r == r
	 && FlBild[nr - 1].gespraech == GespraechNummer && FlBild[nr - 1].grafik == NeueGrafik)
		return FlBild[nr - 1].tex;
	if (FlBild[nr - 1].tex) SDL_DestroyTexture(FlBild[nr - 1].tex);
	FlBild[nr - 1].tex = NULL;
	o = SDL_CreateSurface((int)b->w, (int)b->h, SDL_PIXELFORMAT_RGBA32);
	if (!o) return NULL;
	for (y = 0; y < b->h; y++) {
		Uint8 *z = (Uint8 *)o->pixels + (size_t)y * o->pitch;
		const unsigned char *q = b->punkte + (size_t)y * b->zeile;
		for (x = 0; x < b->w; x++) {
			const Farbe *f = (q[x / 8] >> (7 - x % 8)) & 1 ? &p->tinte : &p->papier;
			z[4 * x] = f->r; z[4 * x + 1] = f->g; z[4 * x + 2] = f->b; z[4 * x + 3] = 255;
		}
	}
	FlBild[nr - 1].tex = SDL_CreateTextureFromSurface(r, o);
	SDL_DestroySurface(o);
	FlBild[nr - 1].r = r;
	FlBild[nr - 1].gespraech = GespraechNummer;
	FlBild[nr - 1].grafik = NeueGrafik;
	return FlBild[nr - 1].tex;
}

/* Eine Zeile eines Blocks: die Stuecke, die BlockZeileLegen fuer sie
   gelegt hat (BlockJetzt) -- ein Bild aus Zeichen Zelle fuer Zelle, sonst
   jedes Stueck mit seinen Fuehrungspunkten, eine Zahl in den Ziffern der
   Anzeige, Umgedrehtes hell auf dunklem Grund. */
static void BlockZeileSetzen(FliessSatz *s, float y)
{
	const FliessBlockLage *B = &FliessBlockJetzt;
	const FliessAbsatz *a = FliessBlockZeile;
	float links = s->R.x + s->einzug;
	unsigned i;
	if (!a || BlockJetztN == 0) return;
	FliessBlockZeilenGesetzt++;
	for (i = 0; i < BlockJetztN; i++) {
		const FliessBlockStueck *q = &BlockJetzt[i];
		if (q->fest) {
			const char *p = q->text;
			unsigned c = 0;
			float zy = y + (s->k - q->h) / 2.0f;
			while (*p) {
				size_t l;
				unsigned cp = Utf8Codepoint(p, &l);
				int um = c < 8 * sizeof a->umgedreht && (a->umgedreht[c / 8] >> (c % 8)) & 1;
				float x = links + q->x + (float)c * B->zelle;
				if (um) {
					LayoutRect r;
					r.x = x; r.y = y; r.w = B->zelle + 0.5f; r.h = s->k;
					Fuellen(s->r, r, s->p->tinte);
				}
				ZeichenIn(s->r, cp, x, zy, q->h, um ? s->p->papier : s->p->tinte);
				p += l ? l : 1;
				c++;
			}
			continue;
		}
		{
			SatzSchnitt sch = q->ziffern ? SatzZiffern : SatzText;
			Farbe f = q->umgedreht ? s->p->papier : s->p->tinte;
			if (q->umgedreht) {
				LayoutRect r;
				r.x = links + q->x - 0.15f * q->h; r.y = y;
				r.w = q->w + 0.30f * q->h; r.h = s->k;
				Fuellen(s->r, r, s->p->tinte);
			}
			if (q->fuehrer)
				Fuehrung(s->r, B->schrift, links + q->fuehrerVon, links + q->x,
				         SatzGrundlinie(y, s->k, B->schrift), s->p->tinte);
			SatzSetzen(s->r, sch, q->h, links + q->x, SatzGrundlinie(y, s->k, q->h),
			           q->text, f.r, f.g, f.b, 255);
			ZeileMerken(links + q->x, y, s->k, q->h, sch, q->text);
		}
	}
}

static void FliessZeileSetzen(void *ctx, const char *text, int art, unsigned nr)
{
	FliessSatz *s = (FliessSatz *)ctx;
	float y, x, breite = s->R.w - 2.0f * s->einzug;
	char linie[FliessAbsatzLaenge];
	if (art == FliessArtBlock) {
		y = s->R.y + s->rand + s->k * ((float)nr - s->oben);
		if (y + s->k <= s->textOben || y >= s->textUnten) return;
		(void)text;
		BlockZeileSetzen(s, y);
		return;
	}
	if (art == FliessArtBild) {
		unsigned b = FliessBildJetzt;
		SDL_Texture *t;
		SDL_FRect d;
		int scharf;
		float m;
		if (b == 0 || b > DialogBilderZahl) return;
		m = FliessBildMass(&DialogBilder[b - 1], s->k, breite, &scharf);
		d.w = SDL_floorf((float)DialogBilder[b - 1].w * m);
		d.h = SDL_floorf((float)DialogBilder[b - 1].h * m);
		d.x = SDL_floorf(s->R.x + (s->R.w - d.w) / 2.0f);
		d.y = SDL_floorf(s->R.y + s->rand + s->k * ((float)nr - s->oben));
		if (d.y + d.h <= s->textOben || d.y >= s->textUnten) return;
		t = FliessBildTextur(s->r, s->p, b);
		if (!t) return;
		SDL_SetTextureScaleMode(t, scharf ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
		SDL_RenderTexture(s->r, t, NULL, &d);
		FliessBilderGesetzt++;
		FliessBildBreite = d.w;
		return;
	}
	if (!text[0]) return;
	y = s->R.y + s->rand + s->k * ((float)nr - s->oben);
	if (y + s->k <= s->textOben || y >= s->textUnten) return;
	x = s->R.x + s->einzug;
	if (art == FliessArtLinie || art == FliessArtLinieMittig) {
		/* Schmuck: so viele Zeichen, wie in die Zeile passen (mittig
		   hoechstens so viele wie beim Autor), jeder Lauf anteilig. */
		unsigned n, eigen = 0;
		float zb;
		const char *q = text;
		while (*q) {
			size_t zl;
			(void)Utf8Codepoint(q, &zl);
			if (zl == 0) break;
			q += zl;
			eigen++;
		}
		if (eigen == 0) return;
		zb = SatzBreite(SatzText, s->h, text) / (float)eigen;
		if (zb <= 0.0f) return;
		n = (unsigned)(breite / zb);
		if (art == FliessArtLinieMittig && eigen < n) n = eigen;
		(void)SchmuckDehnen(text, n, linie, sizeof linie);
		text = linie;
		x = s->R.x + (s->R.w - SatzBreite(SatzText, s->h, text)) / 2.0f;
	} else if (art == FliessArtMittig)
		x = s->R.x + (s->R.w - SatzBreite(SatzText, s->h, text)) / 2.0f;
	else if (art == FliessArtAntwort) {
		SatzSetzen(s->r, SatzKursiv, s->h, x + AntwortEinzug(s->h),
		           SatzGrundlinie(y, s->k, s->h), text,
		           s->p->tinte.r, s->p->tinte.g, s->p->tinte.b, 255);
		ZeileMerken(x + AntwortEinzug(s->h), y, s->k, s->h, SatzKursiv, text);
		return;
	}
	SatzSetzen(s->r, SatzText, s->h, x, SatzGrundlinie(y, s->k, s->h), text,
	           s->p->tinte.r, s->p->tinte.g, s->p->tinte.b, 255);
	if (art == FliessArtText || art == FliessArtMittig)
		ZeileMerken(x, y, s->k, s->h, SatzText, text);
}

/* Die Titelzeile eines Gespraechs: Bild und Name des Partners, darunter
   ein feiner Strich (Lew Palm, 2026-10-17). Die Masse, in Teilen der
   Kopfhoehe und der Zeile, gelten fuers Setzen und fuers Messen. */
#define KopfSchrift 0.52f   /* Hoehe des Namens */
#define KopfBild    0.86f   /* Kante des Bildes */
#define KopfLuecke  0.35f   /* zwischen Bild und Name, in Zeilen */

static float GespraechKopfBreite(float zeile)
{
	float kopf = zeile * LayoutKopfZeilen, w = 0.0f;
	if (!SatzBereit()) return 0.0f;
	if (GespraechBild >= 0) w = kopf * KopfBild + KopfLuecke * zeile;
	return w + SatzBreite(SatzTitel, kopf * KopfSchrift, GespraechName);
}

static void GespraechKopfSetzen(SDL_Renderer *r, const Palette *p, const FliessSatz *s,
                                float kopf)
{
	LayoutRect k, b, strich;
	float hn = kopf * KopfSchrift, x, nb;
	k.x = s->R.x + s->einzug;
	k.y = s->R.y + s->rand - kopf;
	k.w = s->R.w - 2.0f * s->einzug;
	k.h = kopf;
	x = k.x;
	if (GespraechBild >= 0) {
		int bank;
		unsigned index;
		b.w = b.h = kopf * KopfBild;
		b.x = k.x;
		b.y = k.y + (kopf - b.h) / 2.0f;
		SceneNumberToBank((unsigned)GespraechBild, &bank, &index);
		Bild(r, bank, index, b);
		x = b.x + b.w + KopfLuecke * s->k;
	}
	/* Breiter als das Fenster es zulaesst (am Rand der Welt): kleiner. */
	nb = SatzBreite(SatzTitel, hn, GespraechName);
	if (nb > k.x + k.w - x && nb > 0.0f) hn *= (k.x + k.w - x) / nb;
	SatzSetzen(r, SatzTitel, hn, x, SatzGrundlinie(k.y, kopf, hn), GespraechName,
	           p->tinte.r, p->tinte.g, p->tinte.b, 255);
	strich.x = k.x;
	strich.w = k.w;
	strich.h = kopf * 0.03f < 1.0f ? 1.0f : kopf * 0.03f;
	strich.y = k.y + kopf - strich.h;
	Fuellen(r, strich, p->leise);
}

static void ListenKante(SDL_Renderer *r, const Palette *p, LayoutRect q, int unten, float u);

/* Die Zeilen, in ihrem Ausschnitt: was ueber den Rand gescrollt ist,
   wird an ihm abgeschnitten, nicht zeilenweise weggelassen -- es gleitet
   in Pixeln. Gleitet es, kommt das naechste Bild bald. */
float EingabeZeileOrt[4];
int EingabeZeileGilt;

static void FliessTextSetzen(SDL_Renderer *r, const LayoutTyp *l, FliessSatz *s)
{
	SDL_Rect clip;
	float unten = l->fensterRahmen + l->fensterFuss;
	s->textOben = s->R.y + s->rand;
	s->textUnten = s->R.y + s->R.h - unten;
	GesetztN = 0;
	GesetztFenster = FensterGeoeffnet;
	clip.x = (int)SDL_floorf(s->R.x + 0.5f);
	clip.y = (int)SDL_floorf(s->textOben + 0.5f);
	clip.w = (int)SDL_floorf(s->R.x + s->R.w + 0.5f) - clip.x;
	clip.h = (int)SDL_floorf(s->textUnten + 0.5f) - clip.y;
	SDL_SetRenderClipRect(r, &clip);
	FliessUmbrechen(s->h, s->R.w - 2.0f * s->einzug, FliessZeileSetzen, s);
	SDL_SetRenderClipRect(r, NULL);
	/* Die Eingabe ist der letzte Absatz: steht das Ende im Bild, ist
	   die unterste Textzeile ihre. */
	EingabeZeileGilt = GespraechEingabe() != NULL
		&& l->fensterOben + l->fensterSeite >= (float)l->fensterZeilen - 0.01f;
	if (EingabeZeileGilt) {
		EingabeZeileOrt[0] = s->R.x;
		EingabeZeileOrt[1] = s->textUnten - s->k;
		EingabeZeileOrt[2] = s->R.w;
		EingabeZeileOrt[3] = s->k;
	}
	/* Wo der Text weitergeht, ein weicher Schatten an der Kante -- wie
	   in der Liste des Rucksacks. */
	{
		LayoutRect q;
		q.x = s->R.x + s->einzug * 0.5f;
		q.w = s->R.w - s->einzug;
		q.y = s->textOben;
		q.h = s->textUnten - s->textOben;
		if (l->fensterOben > 0.01f) ListenKante(r, s->p, q, 0, s->k);
		if (l->fensterOben + l->fensterSeite < (float)l->fensterZeilen - 0.01f)
			ListenKante(r, s->p, q, 1, s->k);
	}
	if (l->fensterGleitet) {
		AnimationBis(SceneUhr() + 40);
		AnzeigeGiltHoechstensBis(SceneUhr());
	}
}

static void FormTaste(SDL_Renderer *r, const Palette *p, LayoutRect q, float u, int ueber);
static void FormMitte(SDL_Renderer *r, SatzSchnitt s, float h, LayoutRect z,
                      const char *t, Farbe f);

/* Der Knopf "Weiter" (Lew Palm, 2026-10-24), wenn das Gespraech wartet:
   wie ein Knopf eines Formulars, in Kapitaelchen. Auf der letzten Seite
   "Fertig" -- solange noch Text unter dem Rand steht, blaettert er. */
static void WeiterSetzen(SDL_Renderer *r, const Palette *p, const LayoutTyp *l)
{
	LayoutRect k;
	int ende;
	const char *t;
	if (!WeiterAngeboten() || !LayoutWeiterKnopf(l, &k)) return;
	ende = WeiterAngeboten() == 2 && LayoutGespraechAmEnde();
	t = TexteEnglisch ? (ende ? "Done" : "Next") : (ende ? "Fertig" : "Weiter");
	FormTaste(r, p, k, l->fensterZeile, 0);
	FormMitte(r, SatzTitel, l->fensterZeile * 0.62f, k, t, p->tinte);
	WeiterBilder++;
}

/* Ein Fenster aus Fliesstext: Schatten, Papier, Kirchners Rahmen, der
   Titel aus der oberen Rahmenzeile -- oder der Gespraechspartner --, und
   die umbrochenen Zeilen. */
static void FliessFensterSetzen(SDL_Renderer *r, const Palette *p,
                                const LeinwandTyp *L, const LayoutTyp *l)
{
	FliessSatz s;
	char titel[256];
	size_t tl = 0;
	unsigned cx, cy;
	s.r = r; s.p = p; s.R = l->fensterZiel; s.k = l->fensterZeile;
	s.h = s.k * 0.80f; s.oben = l->fensterOben;
	/* Der Einzug ist der, mit dem FliessenLegen umbrochen hat. */
	s.rand = l->fensterRahmen + l->fensterKopf;
	s.einzug = s.k;
	FensterGesetzt++;
	if (l->fensterKnapp) {
		/* Die knappe Leiste ueber der Tastatur (Lew Palm, 2026-10-26):
		   Papier ueber die ganze Breite, unten eine feine Linie zur
		   Tastatur, kein Rahmen, kein Titel; rechts steht das Kreuz. */
		LayoutRect linie = s.R;
		Fuellen(r, s.R, p->papier);
		linie.h = s.k * 0.04f < 1.0f ? 1.0f : s.k * 0.04f;
		linie.y = s.R.y + s.R.h - linie.h;
		Fuellen(r, linie, p->tinte);
		s.R.w -= l->fensterRechtsFrei;
		FliessTextSetzen(r, l, &s);
		return;
	}
	{
		SDL_Rect clip;
		clip.x = (int)SDL_floorf(l->welt.x + 0.5f);
		clip.y = (int)SDL_floorf(l->welt.y + 0.5f);
		clip.w = (int)SDL_floorf(l->welt.x + l->welt.w + 0.5f) - clip.x;
		clip.h = (int)SDL_floorf(l->welt.y + l->welt.h + 0.5f) - clip.y;
		SDL_SetRenderClipRect(r, &clip);
		Schatten(r, s.R, s.k);
		SDL_SetRenderClipRect(r, NULL);
	}
	Fuellen(r, s.R, p->papier);
	RahmenZiehen(r, p, s.R, s.k);
	WeiterSetzen(r, p, l);
	if (l->fensterKopf > 0.0f) {
		GespraechKopfSetzen(r, p, &s, l->fensterKopf);
		FliessTextSetzen(r, l, &s);
		return;
	}
	/* Der Titel: was in der oberen Rahmenzeile an Zeichen steht. */
	for (cy = 0; cy < ZeichenJeKachelY && cy < LeinwandZellenY(L); cy++)
		for (cx = 0; cx < LeinwandZellenX(L); cx++) {
			unsigned c = L->text[cx * LeinwandZellenY(L) + cy];
			TileInfo t = L->kachel[(cx / ZeichenJeKachelX) * L->h + cy / ZeichenJeKachelY];
			char u[8];
			size_t ul;
			if (t.bank >= 0 && !LeereKachel(t)) c = ' ';
			if (!c) c = ' ';
			if (c == ' ' && (tl == 0 || titel[tl - 1] == ' ')) continue;
			ul = Utf8Aus(c, u, sizeof u);
			if (tl + ul < sizeof titel - 1) { memcpy(titel + tl, u, ul); tl += ul; }
		}
	while (tl > 0 && titel[tl - 1] == ' ') tl--;
	titel[tl] = '\0';
	if (tl) {
		float hz = s.k * 0.72f, w = SatzBreite(SatzTitel, hz, titel);
		LayoutRect t;
		t.w = w + s.k * 0.8f; t.h = s.k;
		t.x = s.R.x + (s.R.w - t.w) / 2.0f; t.y = s.R.y;
		Fuellen(r, t, p->papier);
		SatzSetzen(r, SatzTitel, hz, t.x + s.k * 0.4f, SatzGrundlinie(t.y, t.h, hz),
		           titel, p->tinte.r, p->tinte.g, p->tinte.b, 255);
	}
	FliessTextSetzen(r, l, &s);
}


/* ---- Ein Formular (Formular.h) -------------------------------------- */

unsigned long FormularBilder;

static void FormText(SDL_Renderer *r, SatzSchnitt s, float h, LayoutRect z,
                   float x, const char *t, Farbe f)
{
	SatzSetzen(r, s, h, x, SatzGrundlinie(z.y, z.h, h), t, f.r, f.g, f.b, 255);
}

static void FormMitte(SDL_Renderer *r, SatzSchnitt s, float h, LayoutRect z,
                      const char *t, Farbe f)
{
	float w = SatzBreite(s, h, t);
	FormText(r, s, h, z, z.x + (z.w - w) / 2.0f, t, f);
}

/* Ein Knopf des Formulars: Papier etwas dunkler, ein Rand in Tinte. */
static void FormTaste(SDL_Renderer *r, const Palette *p, LayoutRect q, float u, int ueber)
{
	float d = u * 0.06f < 1.0f ? 1.0f : u * 0.06f;
	Farbe grund = { (Uint8)(p->papier.r - 14), (Uint8)(p->papier.g - 14),
	                (Uint8)(p->papier.b - 16) };
	LayoutRect k = q, b;
	k.x += 0.12f * u; k.y += 0.12f * u; k.w -= 0.24f * u; k.h -= 0.24f * u;
	Fuellen(r, k, ueber ? p->markierung : grund);
	b = k; b.h = d; Fuellen(r, b, p->tinte);
	b.y = k.y + k.h - d; Fuellen(r, b, p->tinte);
	b = k; b.w = d; Fuellen(r, b, p->tinte);
	b.x = k.x + k.w - d; Fuellen(r, b, p->tinte);
}

/* Plus oder Minus als Balken: auf jedem Schirm gleich scharf. */
static void Zeichen(SDL_Renderer *r, const Palette *p, LayoutRect q, float u, int plus)
{
	float l = (q.w < q.h ? q.w : q.h) * 0.36f, d = u * 0.13f;
	float cx = q.x + q.w / 2.0f, cy = q.y + q.h / 2.0f;
	LayoutRect b;
	if (d < 2.0f) d = 2.0f;
	b.x = cx - l / 2.0f; b.y = cy - d / 2.0f; b.w = l; b.h = d; Fuellen(r, b, p->tinte);
	if (plus) { b.x = cx - d / 2.0f; b.y = cy - l / 2.0f; b.w = d; b.h = l; Fuellen(r, b, p->tinte); }
}

/* Was rechts in einer Zeile steht: ein Wert, oder mehrere Spalten, durch
   drei Leerzeichen getrennt (die Spielstaende) -- jede rechtsbuendig in
   einem festen Raster vom rechten Rand, damit Kopf und Zeilen
   uebereinander stehen. */
static void FormRechts(SDL_Renderer *r, float h, LayoutRect z, float rechts,
                       float u, const char *t, Farbe f)
{
	char teil[FormTextLaenge];
	const char *a = t, *q;
	int n = 0, k = 0;
	for (q = t; (q = strstr(q, "   ")) != NULL; ) { n++; while (*q == ' ') q++; }
	while (*a) {
		size_t l;
		float x;
		while (*a == ' ') a++;
		q = strstr(a, "   ");
		l = q ? (size_t)(q - a) : strlen(a);
		if (!l) break;
		snprintf(teil, sizeof teil, "%.*s", (int)l, a);
		x = rechts - (float)(n - k) * 3.2f * u - SatzBreite(SatzText, h, teil);
		FormText(r, SatzText, h, z, x, teil, f);
		a += l;
		k++;
	}
}

/* Ein Text, gekuerzt auf eine Breite: Zeichen fuer Zeichen weg, bis er
   mit einer Ellipse passt. */
static void TextKuerzen(const char *t, float breite, float h, char *aus, size_t n)
{
	size_t l;
	snprintf(aus, n, "%s", t);
	if (SatzBreite(SatzText, h, aus) <= breite) return;
	l = strlen(aus);
	while (l > 0) {
		do l--; while (l > 0 && ((unsigned char)aus[l] & 0xC0) == 0x80);
		if (l + 4 > n) continue;
		memcpy(aus + l, "\xe2\x80\xa6", 4);
		if (SatzBreite(SatzText, h, aus) <= breite) return;
	}
	aus[0] = '\0';
}

/* Ein Schatten an der Kante einer Liste, die dort weitergeht: ein
   weicher Verlauf von der Kante nach innen. */
static void ListenKante(SDL_Renderer *r, const Palette *p, LayoutRect q, int unten, float u)
{
	KanteSchattieren(r, q, unten, 0.7f * u, p->tinte.r, p->tinte.g, p->tinte.b);
}

void KanteSchattieren(SDL_Renderer *r, LayoutRect q, int unten, float h,
                      unsigned char rot, unsigned char gruen, unsigned char blau)
{
	float kante = unten ? q.y + q.h : q.y, innen = unten ? kante - h : kante + h;
	SDL_FColor voll = { rot / 255.0f, gruen / 255.0f, blau / 255.0f, 0.28f };
	SDL_FColor leer = voll;
	SDL_Vertex v[4];
	static const int ecken[6] = { 0, 1, 2, 1, 3, 2 };
	leer.a = 0.0f;
	memset(v, 0, sizeof v);
	v[0].position.x = q.x;       v[0].position.y = kante;  v[0].color = voll;
	v[1].position.x = q.x + q.w; v[1].position.y = kante;  v[1].color = voll;
	v[2].position.x = q.x;       v[2].position.y = innen;  v[2].color = leer;
	v[3].position.x = q.x + q.w; v[3].position.y = innen;  v[3].color = leer;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_RenderGeometry(r, NULL, v, 4, ecken, 6);
}

/* Der Schnitt fuer die Taste an einem Knopf: Ziffern in den Ziffern der
   Anzeige, alles andere in der Textschrift. */
SatzSchnitt MarkenSchnitt(const char *marke)
{
	const char *c;
	for (c = marke; *c; c++)
		if (*c < '0' || *c > '9') return SatzText;
	return SatzZiffern;
}

static void FormularSetzen(SDL_Renderer *r, const Palette *p, const LayoutTyp *l)
{
	const FormularTyp *f = FormularJetzt();
	FormMasse m = FormularMasse(l);
	FormPlatz pl[FormMax];
	LayoutRect R = l->fensterZiel;
	unsigned mx = 0, my = 0, fokus, fx = 0, fy = 0;
	int maus, i, k;
	if (!f) return;
	FormularLegen(f, m, pl);
	FormularBilder++;
	maus = FensterMausKachel(&mx, &my);
	/* Der Knopf im Fokus der Tastatur (HandleScreen) traegt einen
	   warmen Rahmen; ein Ziel nennt die Kachel seines Objekts. */
	fokus = ScreenFokus();
	if (fokus) {
		fx = DScreen.x + DScreen.Obj[fokus].x;
		fy = DScreen.y + DScreen.Obj[fokus].y;
	}
	if (l->fensterVoll)
		Schatten(r, R, m.u);          /* ueber die ganze Seite */
	else {
		SDL_Rect clip;
		clip.x = (int)SDL_floorf(l->welt.x + 0.5f);
		clip.y = (int)SDL_floorf(l->welt.y + 0.5f);
		clip.w = (int)SDL_floorf(l->welt.x + l->welt.w + 0.5f) - clip.x;
		clip.h = (int)SDL_floorf(l->welt.y + l->welt.h + 0.5f) - clip.y;
		SDL_SetRenderClipRect(r, &clip);
		Schatten(r, R, m.u);
		SDL_SetRenderClipRect(r, NULL);
	}
	Fuellen(r, R, p->papier);
	RahmenZiehen(r, p, R, m.u * 1.1f);
	for (i = 0; i < f->n && i < FormMax; i++) {
		const FormElement *e = &f->e[i];
		FormPlatz q = pl[i];
		int ueber[2] = { 0, 0 };
		q.zeile.x += R.x; q.zeile.y += R.y;
		for (k = 0; k < 2; k++) {
			q.ziel[k].x += R.x; q.ziel[k].y += R.y;
			ueber[k] = maus && k < e->ziele && e->ziel[k].ax == mx && e->ziel[k].ay == my;
		}
		q.bild.x += R.x; q.bild.y += R.y;
		switch (e->art) {
		case FormKopf:
			FormText(r, SatzTitel, q.schrift, q.zeile, q.zeile.x, e->text, p->tinte);
			break;
		case FormInfo:
			FormText(r, SatzText, q.schrift, q.zeile, q.zeile.x, e->text, p->tinte);
			FormText(r, SatzZiffern, q.schrift, q.zeile,
			       q.zeile.x + q.zeile.w - SatzBreite(SatzZiffern, q.schrift, e->text2),
			       e->text2, p->tinte);
			break;
		case FormFrage:
			FormText(r, SatzText, q.schrift, q.zeile, q.zeile.x, e->text, p->leise);
			break;
		case FormWert: {
			LayoutRect w;
			if (e->gewaehlt) Fuellen(r, q.zeile, p->markierung);
			FormText(r, SatzText, q.schrift, q.zeile, q.zeile.x + 0.2f * m.u, e->text, p->tinte);
			FormTaste(r, p, q.ziel[0], m.u, ueber[0]);
			Zeichen(r, p, q.ziel[0], m.u, 0);
			FormTaste(r, p, q.ziel[1], m.u, ueber[1]);
			Zeichen(r, p, q.ziel[1], m.u, 1);
			w = q.zeile;
			w.x = q.ziel[0].x + q.ziel[0].w;
			w.w = q.ziel[1].x - w.x;
			FormMitte(r, SatzZiffern, q.schrift * 1.1f, w, e->text2, p->tinte);
			break;
		}
		case FormWahl: {
			float x = q.zeile.x + 0.3f * m.u;
			char kurz[FormTextLaenge + 4];
			if (q.zeile.w <= 0.5f) break;               /* weggescrollt */
			if (e->gewaehlt || ueber[0]) Fuellen(r, q.zeile, p->markierung);
			if (e->bild >= 0) {
				int bank;
				unsigned index;
				SceneNumberToBank((unsigned)e->bild, &bank, &index);
				Bild(r, bank, index, q.bild);
				x = q.bild.x + q.bild.w + 0.5f * m.u;
			}
			/* Nie ueber die Zelle hinaus: was nicht passt, endet mit
			   einer Ellipse (das Detail nennt den ganzen Namen). */
			TextKuerzen(e->text, q.zeile.x + q.zeile.w - 0.3f * m.u - x, q.schrift,
			            kurz, sizeof kurz);
			FormText(r, SatzText, q.schrift, q.zeile, x, kurz, p->tinte);
			if (e->text2[0])
				FormRechts(r, q.schrift, q.zeile, q.zeile.x + q.zeile.w - 0.3f * m.u,
				           m.u, e->text2, p->leise);
			break;
		}
		case FormPaar:
			for (k = 0; k < 2; k++) {
				if (e->gewaehlt == k || ueber[k]) Fuellen(r, q.ziel[k], p->markierung);
				FormMitte(r, SatzText, q.schrift, q.ziel[k], k ? e->text2 : e->text, p->tinte);
			}
			break;
		case FormKnopf:
			FormTaste(r, p, q.ziel[0], m.u, ueber[0]);
			FormMitte(r, SatzTitel, q.schrift, q.ziel[0], e->text, p->tinte);
			/* Die Ziffer, die ihn waehlt -- wer eine Tastatur hat. */
			if (e->marke[0] && !LayoutFinger())
				FormText(r, MarkenSchnitt(e->marke), q.schrift * 0.8f, q.ziel[0],
				         q.ziel[0].x + 0.5f * m.u, e->marke, p->leise);
			break;
		case FormKnoepfe:
			for (k = 0; k < 2; k++) {
				const char *mk = k ? e->marke2 : e->marke;
				FormTaste(r, p, q.ziel[k], m.u, ueber[k]);
				FormMitte(r, SatzTitel, q.schrift, q.ziel[k], k ? e->text2 : e->text, p->tinte);
				/* Die Taste, wie die Ziffer am Knopf (FormKnopf) --
				   ein Buchstabe in der Textschrift: SatzZiffern hat
				   nur Ziffern. */
				if (mk[0] && !LayoutFinger())
					FormText(r, MarkenSchnitt(mk), q.schrift * 0.8f, q.ziel[k],
					         q.ziel[k].x + 0.5f * m.u, mk, p->leise);
			}
			break;
		case FormFeld: {
			LayoutRect kopf = q.zeile, feld = q.ziel[0], b;
			float d = m.u * 0.06f < 1.0f ? 1.0f : m.u * 0.06f;
			char mitStrich[FormTextLaenge + 4];
			kopf.h = 1.0f * m.u;
			FormText(r, SatzText, q.schrift * 0.92f, kopf, kopf.x, e->text, p->leise);
			Fuellen(r, feld, (Farbe){ (Uint8)(p->papier.r + (255 - p->papier.r) / 2),
			                          (Uint8)(p->papier.g + (255 - p->papier.g) / 2),
			                          (Uint8)(p->papier.b + (255 - p->papier.b) / 2) });
			b = feld; b.h = d; Fuellen(r, b, p->tinte);
			b.y = feld.y + feld.h - d; Fuellen(r, b, p->tinte);
			b = feld; b.w = d; Fuellen(r, b, p->tinte);
			b.x = feld.x + feld.w - d; Fuellen(r, b, p->tinte);
			snprintf(mitStrich, sizeof mitStrich, "%s%s", e->text2, e->gewaehlt ? "|" : "");
			FormText(r, SatzText, q.schrift * 1.1f, feld, feld.x + 0.4f * m.u, mitStrich, p->tinte);
			break;
		}
		case FormZeile: {
			float x = q.zeile.x;
			if (e->bild >= 0) {
				int bank;
				unsigned index;
				SceneNumberToBank((unsigned)e->bild, &bank, &index);
				Bild(r, bank, index, q.bild);
				x = q.bild.x + q.bild.w + 0.4f * m.u;
			}
			if (e->mittig && e->bild < 0) {
				float w = SatzBreite(SatzText, q.schrift, e->text);
				if (w < q.zeile.w) x = q.zeile.x + (q.zeile.w - w) / 2.0f;
			}
			FormText(r, SatzText, q.schrift, q.zeile, x, e->text, p->tinte);
			if (e->text2[0])
				FormRechts(r, q.schrift, q.zeile, q.zeile.x + q.zeile.w - 0.3f * m.u,
				           m.u, e->text2, p->tinte);
			break;
		}
		default:
			break;
		}
		if (fokus && e->art != FormFeld)
			for (k = 0; k < e->ziele && k < 2; k++)
				if (e->ziel[k].ax == fx && e->ziel[k].ay == fy && q.ziel[k].w > 0.5f)
					FokusRahmen(r, q.ziel[k], m.u);
	}
	{
		LayoutRect li;
		int mo, mu;
		if (FormularListe(f, m, &li, &mo, &mu)) {
			li.x += R.x; li.y += R.y;
			if (mo) ListenKante(r, p, li, 0, m.u);
			if (mu) ListenKante(r, p, li, 1, m.u);
		}
	}
}

/* Das Kreuz eines Fensters am Handy (LayoutZurueckKnopf): ein Knopf aus
   Papier mit Tintenrand oben rechts, ueber dem Rahmen -- kleiner als sein
   Tippziel, das so gross ist, wie ein Finger es braucht. */
unsigned long KreuzBilder;
static void KreuzZeichnen(SDL_Renderer *r, const LayoutTyp *l)
{
	const Palette *p = NeueGrafik ? &PaletteNeu : &PaletteAlt;
	LayoutRect k, q;
	float d, m, cx, cy;
	if (!ZurueckAngeboten() || !LayoutZurueckKnopf(l, &k)) return;
	d = k.w * 0.62f;
	cx = k.x + k.w - d * 0.5f - k.w * 0.08f;
	cy = k.y + d * 0.5f + k.w * 0.08f;
	q.x = cx - d / 2.0f; q.y = cy - d / 2.0f; q.w = q.h = d;
	RundFlaeche(r, q, d / 2.0f, p->tinte, 1.0f);
	q.x += d * 0.07f; q.y += d * 0.07f; q.w = q.h = d * 0.86f;
	RundFlaeche(r, q, q.w / 2.0f, p->papier, 1.0f);
	m = d * 0.2f;
	Strecke(r, cx - m, cy - m, cx + m, cy + m, d * 0.1f, p->tinte);
	Strecke(r, cx - m, cy + m, cx + m, cy - m, d * 0.1f, p->tinte);
	KreuzBilder++;
}

static void FensterInhalt(SDL_Renderer *r, const LayoutTyp *l);
void FensterZeichnen(SDL_Renderer *r, const LayoutTyp *l)
{
	FensterInhalt(r, l);
	if (r && l->fensterOffen) KreuzZeichnen(r, l);
}

static void FensterInhalt(SDL_Renderer *r, const LayoutTyp *l)
{
	const Palette *p = NeueGrafik ? &PaletteNeu : &PaletteAlt;
	const LeinwandTyp *L = FensterLeinwand();
	LayoutRect q = l->fensterQuelle, z = l->fensterZiel;
	unsigned tx0, ty0, tx1, ty1, tx, ty;
	SDL_Texture *bild;
	float m;
	if (!r || !l->fensterOffen || q.w <= 0.0f) return;
	/* Ein Fenster ohne Leinwand hat nichts zu zeigen -- gezaehlt, weil
	   es das nicht geben darf. */
	if (!L) { FensterOhneLeinwand++; return; }
	m = z.w / q.w;                       /* Pixel je Punkt */
	if (NeueGrafik && SatzBereit() && l->fensterFormular) {
		FensterBilder++;
		FormularSetzen(r, &PaletteNeu, l);
		return;
	}
	if (NeueGrafik && SatzBereit()) {
		FensterBilder++;
		if (l->fensterFliess && FliessLesen(L) > 0)
			FliessFensterSetzen(r, p, L, l);
		else
			FensterSetzen(r, p, L, l, q, z, m);
		return;
	}
	tx0 = (unsigned)(q.x / KachelKante);
	ty0 = (unsigned)(q.y / KachelKante);
	tx1 = tx0 + (unsigned)(q.w / KachelKante);
	ty1 = ty0 + (unsigned)(q.h / KachelKante);
	if (tx1 > RasterBreite) tx1 = RasterBreite;
	if (ty1 > RasterHoehe) ty1 = RasterHoehe;
	if (tx1 <= tx0 || ty1 <= ty0) return;
	FensterBilder++;
	bild = FensterBild(r, p, L, tx0, ty0, tx1 - tx0, ty1 - ty0);
	if (bild) {
		LayoutRect b = z;
		SDL_FRect d;
		b.w = (float)((tx1 - tx0) * KachelKante) * m;
		b.h = (float)((ty1 - ty0) * KachelKante) * m;
		d = Ganz(b);
		SDL_RenderTexture(r, bild, NULL, &d);
	}
	for (ty = ty0; ty < ty1; ty++)
		for (tx = tx0; tx < tx1; tx++) {
			LayoutRect k;
			unsigned cx, lx, ly;
			TileInfo t;
			if (tx < L->ox || ty < L->oy) continue;
			lx = tx - L->ox; ly = ty - L->oy;
			if (lx >= L->b || ly >= L->h) continue;
			k.x = z.x + ((float)(tx * KachelKante) - q.x) * m;
			k.y = z.y + ((float)(ty * KachelKante) - q.y) * m;
			k.w = k.h = KachelKante * m;
			t = L->kachel[lx * L->h + ly];
			if (t.bank >= 0) {
				Fuellen(r, k, p->papier);
				Bild(r, t.bank, (unsigned)t.index, k);
				continue;
			}
			for (cx = 0; cx < ZeichenJeKachelX; cx++) {
				LayoutRect c = k;
				c.w = k.w / ZeichenJeKachelX;
				c.x = k.x + c.w * (float)cx;
				TextZelle(r, p, L, lx * ZeichenJeKachelX + cx,
				          ly * ZeichenJeKachelY, c);
			}
		}
	if (DScreenActive) Umrandungen(r, p, q, z, m);
	/* Unter Kirchners Grafik ist die gewaehlte Zeile umrissen, wie er
	   Knoepfe umriss. */
	if (L->marke) {
		float x1 = (float)((L->ox + L->markeX1) * KachelKante);
		float y1 = (float)((L->oy + L->markeY) * KachelKante);
		float bb = (float)((L->markeX2 - L->markeX1 + 1) * KachelKante);
		float hh = (float)KachelKante;
		Strich(r, p, q, z, m, x1, y1, bb, 1.0f);
		Strich(r, p, q, z, m, x1, y1 + hh - 1.0f, bb, 1.0f);
		Strich(r, p, q, z, m, x1, y1, 1.0f, hh);
		Strich(r, p, q, z, m, x1 + bb - 1.0f, y1, 1.0f, hh);
	}
}

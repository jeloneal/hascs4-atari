/* Wo was im Fenster steht. Siehe Layout.h. */
#include <string.h>
#include <math.h>
#include "compat.h"
#include "Graphics.h"
#include "Layout.h"
#include "Formular.h"

/* Im Hochformat bekommt die Welt hoechstens diesen Teil der Hoehe; der
   Rest gehoert der Anzeige darunter. Ein Wert zum Nachstellen, nicht
   abgeleitet -- er ist Geschmack, und Lew Palm hat das Feintuning
   ausdruecklich auf spaeter gelegt. */
#define HochWeltAnteil 0.62f

/* Im Querformat hoechstens dieser Teil der Breite fuer die Anzeige. Ohne
   die Grenze nimmt sie in einem fast quadratischen Fenster mehr Platz als
   die Welt, weil sie ihre Hoehe immer ganz bekommt: bei 1000 x 1000 waren
   es 585 Pixel fuer sie und 415 fuer die Welt. Dann steht sie eben oben
   und reicht nicht bis unten. */
#define QuerAnzeigeAnteil 0.35f

/* Die Masse der Anzeige in ihrer Einheit u (siehe AnzTeilU unten): als
   Saeule 15 u breit und gut 26 u hoch, in zwei Spalten 30 u breit und so
   hoch, wie Kopf, Spalten und vier Meldungszeilen brauchen. */
#define AnzBreiteU 15.0f
#define AnzHoeheU  26.0f
#define AnzRandU    0.35f
#define Anz2BreiteU 30.0f
#define Anz2OberU    9.6f
#define Anz2HoeheU  (Anz2OberU + 4 * 1.2f + AnzRandU)
/* Ohne die Meldungen (im Hochformat stehen sie in der Welt): bis unter
   die Symbolreihe und einen Rand, so viel Luft wie unter dem Kopf --
   mit dem Rand der Seiten stiessen die Knoepfe fast an den Fensterrand. */
#define AnzUntenU   0.7f
#define AnzOhneU    (13.5f + 2.0f + AnzUntenU)
#define Anz2OhneU   (7.0f + 2.0f + AnzUntenU)
/* Der Zettel der Meldungen in der Welt, in u: so viele Zeilen, so breit
   hoechstens, so weit vom Rand der Welt und so viel Papier um die
   Schrift. */
#define ZettelZeilen  4
#define ZettelBreiteU 20.0f
#define ZettelRandU   0.6f
#define ZettelPolsterU 0.4f

/* Wie klein eine Textzeile eines Fensters werden darf, damit es in die
   Welt passt, in Pixeln. Die Anzeige verspricht dieselbe Grenze. */
#define FensterMinZeile 12.0f

/* So viele Weltkacheln traegt der alte Schirm je Richtung: die Spalten
   1 bis vor dem Trenner der Anzeige -- 23, der Radius 11 des Originals. */
#define AltWelt ((unsigned)(PanelTrenner - 1))

/* Eine Zahl Kacheln, ungerade (der Spieler steht in der Mitte), nicht
   unter dem Original und nicht ueber dem, was der Sichtbereich hat. */
static unsigned Ungerade(float n, unsigned hoechstens)
{
	unsigned k = n < 1.0f ? 1u : (unsigned)n;
	unsigned mindestens = hoechstens < AltWelt ? hoechstens : AltWelt;
	if (k % 2 == 0) k--;
	if (k < mindestens) k = mindestens;
	if (k > hoechstens) k = hoechstens;
	if (k % 2 == 0) k--;
	return k;
}

/* Die kleinste ungerade Zahl von Kacheln, die n ueberdeckt (eine Spur
   Toleranz, damit 23,0001 nicht 25 wird), hoechstens `hoechstens`. */
static unsigned Deckend(float n, unsigned hoechstens)
{
	unsigned k = (unsigned)ceilf(n - 0.01f);
	if (k < 1) k = 1;
	if (k % 2 == 0) k++;
	if (k > hoechstens) k = hoechstens;
	if (k % 2 == 0) k--;
	return k;
}

/* Die Welt in ihrer Flaeche (fx, fy, fw, fh): das Raster mittig, die
   Flaeche ganz, solange das Raster sie deckt -- nur wenn der Sichtbereich
   zu klein ist, bleibt neben ihm etwas frei. */
static void WeltEinpassen(LayoutTyp *l, float fx, float fy, float fw, float fh)
{
	float rw = (float)l->weltSpalten * l->kachel;
	float rh = (float)l->weltZeilen * l->kachel;
	l->welt.w = rw < fw ? rw : fw;
	l->welt.h = rh < fh ? rh : fh;
	l->welt.x = fx + (fw - l->welt.w) / 2.0f;
	l->welt.y = fy + (fh - l->welt.h) / 2.0f;
	l->weltRasterX = l->welt.x + (l->welt.w - rw) / 2.0f;
	l->weltRasterY = l->welt.y + (l->welt.h - rh) / 2.0f;
}

/* In der knapperen Richtung so viele Kacheln wie das Original -- oder
   wie der Sichtbereich, wenn der kleiner ist. */
static float Grundzahl(unsigned welt)
{
	return (float)(welt < AltWelt ? welt : AltWelt);
}

void LayoutWeltWunsch(float w, float h, unsigned *spalten, unsigned *zeilen)
{
	LayoutTyp l;
	LayoutBerechnen(&l, w, h, 2 * LayoutSichtMax + 1, LayoutSpielansicht);
	*spalten = l.weltSpalten;
	*zeilen = l.weltZeilen;
}

unsigned LayoutAltVersatz(unsigned weltKacheln)
{
	return weltKacheln > AltWelt ? (weltKacheln - AltWelt) / 2 : 0;
}

LayoutRect LayoutWeltQuelle(unsigned welt)
{
	LayoutRect r;
	/* Sichtkachel (x,y) steht auf Schirmkachel (x+1,y+1); die Spalte und
	   Zeile 0 davor ist der Rahmen, und der faellt weg. */
	r.x = (float)KachelKante;
	r.y = (float)KachelKante;
	r.w = r.h = (float)(welt * KachelKante);
	return r;
}

LayoutRect LayoutAnzeigeQuelle(void)
{
	LayoutRect r;
	r.x = (float)(PanelSpalte * KachelKante);
	r.y = 0.0f;
	r.w = (float)((RasterBreite - PanelSpalte) * KachelKante);
	r.h = (float)(RasterHoehe * KachelKante);
	return r;
}

/* Der Levelname steht im alten Schirm in der obersten Zeile ueber der
   Welt, zwischen den Rahmenecken. */
LayoutRect LayoutBannerQuelle(void)
{
	LayoutRect r;
	r.x = (float)KachelKante;
	r.y = 0.0f;
	r.w = (float)((PanelTrenner - 1) * KachelKante);
	r.h = (float)KachelKante;
	return r;
}

LayoutRect LayoutAltQuelle(void)
{
	LayoutRect r;
	r.x = r.y = 0.0f;
	r.w = (float)(RasterBreite * KachelKante);
	r.h = (float)(RasterHoehe * KachelKante);
	return r;
}

/* Die Anzeige samt Levelname darueber als eine Saeule, in Punkten des
   alten Schirms: so breit wie die Anzeige, der Name auf diese Breite
   gebracht. */
static void Saeule(float *breite, float *hoehe, float *banner)
{
	LayoutRect a = LayoutAnzeigeQuelle(), b = LayoutBannerQuelle();
	*breite = a.w;
	*banner = b.h * a.w / b.w;
	*hoehe = a.h + *banner;
}

static void SaeuleSetzen(LayoutTyp *l, float x, float y, float massstab)
{
	float sb, sh, bh;
	Saeule(&sb, &sh, &bh);
	l->banner.x = x;
	l->banner.y = y;
	l->banner.w = sb * massstab;
	l->banner.h = bh * massstab;
	l->anzeige.x = x;
	l->anzeige.y = y + l->banner.h;
	l->anzeige.w = sb * massstab;
	l->anzeige.h = (sh - bh) * massstab;
}

static float PixelProPunkt;
static int Finger;

void LayoutMassSetzen(float pixelProPunkt, int finger)
{
	PixelProPunkt = pixelProPunkt > 0.0f ? pixelProPunkt : 0.0f;
	Finger = finger;
}

float LayoutPixelProPunkt(void) { return PixelProPunkt; }
int LayoutFinger(void) { return Finger; }

static float Zoom = 1.0f;

void LayoutZoomSetzen(float zoom)
{
	if (!(zoom >= LayoutZoomMin)) zoom = LayoutZoomMin;  /* auch NaN */
	if (zoom > LayoutZoomMax) zoom = LayoutZoomMax;
	Zoom = zoom;
}

float LayoutZoom(void) { return Zoom; }

/* Eine Weltkachel, nicht kleiner als ihr Mindestmass. Die Welt zeigt dann
   weniger Kacheln, als hineinpassten -- der Sichtbereich bleibt, was er
   ist, und das Fenster zeigt seine Mitte. */
static float KachelMindestens(float k)
{
	float m = LayoutKachelPunkte(Finger) * PixelProPunkt;
	float g = LayoutKachelHoechstens * PixelProPunkt;
	if (PixelProPunkt > 0.0f && k > g) k = g;
	return (k < m ? m : k) * Zoom;
}

void LayoutBerechnen(LayoutTyp *l, float w, float h, unsigned welt, int modus)
{
	float sb, sh, bh, s, seite;
	LayoutRect alt = LayoutAltQuelle();
	memset(l, 0, sizeof *l);
	l->modus = modus;
	l->fensterW = w;
	l->fensterH = h;
	l->weltKacheln = welt;

	/* Der alte Schirm als Ganzes, eingepasst und mittig. */
	s = w / alt.w < h / alt.h ? w / alt.w : h / alt.h;
	l->altschirm.w = alt.w * s;
	l->altschirm.h = alt.h * s;
	l->altschirm.x = (w - l->altschirm.w) / 2.0f;
	l->altschirm.y = (h - l->altschirm.h) / 2.0f;

	Saeule(&sb, &sh, &bh);
	l->hoch = h > w;
	if (!l->hoch) {
		/* Die Saeule in voller Hoehe rechts, die Welt im Rest links:
		   in der knapperen Richtung 23 Kacheln, in der anderen so viele,
		   wie hineinpassen (L6). */
		float rest, papier;
		s = h / sh;
		if (sb * s > w * QuerAnzeigeAnteil) s = w * QuerAnzeigeAnteil / sb;
		/* Nicht groesser als ihr Hoechstmass: die Saeule wird schmaler,
		   die Welt breiter, und unten ist Platz fuer mehr Meldungen. */
		if (PixelProPunkt > 0.0f
		 && sb * s / AnzBreiteU > LayoutZeileHoechstens(Finger) * PixelProPunkt)
			s = LayoutZeileHoechstens(Finger) * PixelProPunkt * AnzBreiteU / sb;
		/* Wird die Zeile der Anzeige so kleiner als ihr Mindestmass
		   (ein Handy quer), stehen die Meldungen auf dem Zettel in der
		   Welt wie im Hochformat: dann braucht die Anzeige nur Kopf bis
		   Symbolreihe, und ihre Zeile darf wachsen, bis das die Hoehe
		   fuellt. */
		if (PixelProPunkt > 0.0f) {
			float um = LayoutZeilePunkte(Finger) * PixelProPunkt;
			float u = sb * s / AnzBreiteU < h / AnzHoeheU
			        ? sb * s / AnzBreiteU : h / AnzHoeheU;
			if (u < um) {
				u = um < h / AnzOhneU ? um : h / AnzOhneU;
				l->meldungenInWelt = 1;
				s = u * AnzBreiteU / sb;
			}
		}
		/* Das Papier der Anzeige ist mindestens so breit wie die
		   kurze Leiste mit Absteigen fuer einen Finger: sieben Knoepfe
		   zu 44 Punkten, ein Zehntel Luft dazwischen und 0,25 u Rand
		   (KurzTeilU). Die Saeule steht in seiner Mitte. */
		papier = sb * s;
		if (Finger && PixelProPunkt > 0.0f) {
			float k = LayoutKontextPunkte(1) * PixelProPunkt;
			float leiste = k * ((float)AnzMenueFelder
			                    + 0.1f * (float)(AnzMenueFelder - 1))
			             + 0.5f * (sb * s / AnzBreiteU);
			if (papier < leiste) papier = leiste;
		}
		rest = w - papier;
		seite = rest < h ? rest : h;
		l->kachel = KachelMindestens(seite / Grundzahl(welt));
		l->weltSpalten = Deckend(rest / l->kachel, welt);
		l->weltZeilen = Deckend(h / l->kachel, welt);
		WeltEinpassen(l, 0.0f, 0.0f, rest, h);
		SaeuleSetzen(l, rest, 0.0f, s);
		if (papier > sb * s) {
			l->saeuleW = sb * s;
			l->banner.w = l->anzeige.w = papier;
		}
	} else {
		/* Die Welt oben, die Anzeige darunter -- als Saeule oder in
		   zwei Spalten ueber die ganze Breite, je nachdem, was die
		   groessere Schrift gibt. Die Meldungen stehen auf einem
		   Zettel in der Welt (Lew Palm, 2026-10-16), die Anzeige ist
		   nur so hoch wie ihre Teile, und die Welt bekommt den Rest.

		   Wie gross die Anzeige setzt, bleibt, wie es war: als
		   bekaeme sie den Teil der Hoehe, den die Welt frueher nicht
		   hatte, mit Platz fuer vier Meldungen darin. Sonst wuerde
		   ihre Schrift mit dem gewonnenen Platz groesser, und die
		   Welt gewaenne nichts. */
		float rest, u1, u2, platz, k0;
		unsigned z0;
		/* Die Welt des alten Layouts: hoechstens HochWeltAnteil der
		   Hoehe, in ganzen ungeraden Zeilen. Was darunter blieb, war
		   der Platz der Anzeige. */
		seite = w < h * HochWeltAnteil ? w : h * HochWeltAnteil;
		k0 = seite / Grundzahl(welt);
		z0 = Ungerade(h * HochWeltAnteil / k0, welt);
		rest = h - (float)z0 * k0;
		s = rest / sh < w / sb ? rest / sh : w / sb;
		u1 = (sb * s) / AnzBreiteU < rest / AnzHoeheU
		   ? (sb * s) / AnzBreiteU : rest / AnzHoeheU;
		u2 = w / Anz2BreiteU < rest / Anz2HoeheU
		   ? w / Anz2BreiteU : rest / Anz2HoeheU;
		/* Mindestens so gross, wie ein Punkt verlangt, oder so breit,
		   wie das Fenster die Anzeige laesst. Geben beide Formen dann
		   dieselbe Schrift, nehmen die zwei Spalten weniger Hoehe. */
		if (PixelProPunkt > 0.0f) {
			float um = LayoutZeilePunkte(Finger) * PixelProPunkt;
			float ug = LayoutZeileHoechstens(Finger) * PixelProPunkt;
			if (u1 < um) u1 = um < w / AnzBreiteU ? um : w / AnzBreiteU;
			if (u2 < um) u2 = um < w / Anz2BreiteU ? um : w / Anz2BreiteU;
			if (u1 > ug) u1 = ug;
			if (u2 > ug) u2 = ug;
			l->zweispaltig = u2 >= u1;
		} else
			l->zweispaltig = u2 > u1;
		l->meldungenInWelt = 1;
		platz = h - (l->zweispaltig ? u2 * Anz2OhneU : u1 * AnzOhneU);
		seite = w < platz ? w : platz;
		l->kachel = KachelMindestens(seite / Grundzahl(welt));
		l->weltSpalten = Deckend(w / l->kachel, welt);
		l->weltZeilen = Deckend(platz / l->kachel, welt);
		/* Das Raster deckt den Platz, die Randzeilen angeschnitten wie
		   im Querformat die Randspalten. Reicht der Sichtbereich nicht
		   (ein Test mit 23 Kacheln), steht die Welt oben und die
		   Anzeige gleich darunter. */
		WeltEinpassen(l, 0.0f, 0.0f, w, platz);
		l->welt.y = 0.0f;
		l->weltRasterY = (l->welt.h - (float)l->weltZeilen * l->kachel) / 2.0f;
		seite = l->welt.h;
		if (l->zweispaltig) {
			l->banner.x = 0.0f;
			l->banner.y = seite;
			l->banner.w = w;
			l->banner.h = 0.0f;
			l->anzeige = l->banner;
		} else {
			/* Die Saeule steht mittig, ihr Papier und ihr Kopf reichen
			   ueber die ganze Breite (Lew Palm, 2026-10-16: "kein
			   schwarzer Rand links und rechts ... Immer volle Breite
			   nutzen"). Die Zeile bleibt u1: AnzSaeule nimmt die
			   kleinere von Breite und Hoehe, und die Hoehe ist fuer u1
			   gemacht. */
			s = u1 * AnzBreiteU / sb;
			SaeuleSetzen(l, 0.0f, seite, s);
			l->banner.w = w;
			l->anzeige.w = w;
		}
	}
	l->weltVonX = (welt - l->weltSpalten) / 2;
	l->weltVonY = (welt - l->weltZeilen) / 2;
	/* Die Anzeige reicht bis an den unteren Rand: seit sie gezeichnet und
	   nicht mehr kopiert wird (L2), muss sie nicht das Seitenverhaeltnis
	   des alten Ausschnitts halten, und was unten uebrig ist, bekommen
	   die Meldungen. */
	l->anzeige.h = h - l->anzeige.y;
}

/* Ein Rechteck der Quelle linear auf eines des Fensters. */
static void Abbilden(LayoutRect q, LayoutRect z, float ax, float ay,
                     float *fx, float *fy)
{
	*fx = z.x + (ax - q.x) * z.w / q.w;
	*fy = z.y + (ay - q.y) * z.h / q.h;
}

static int Drin(LayoutRect r, float x, float y)
{
	return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

/* Wie viele Kacheln je Richtung der alte Schirm von der Welt traegt. */
static unsigned AltZahl(const LayoutTyp *l)
{
	return l->weltKacheln < AltWelt ? l->weltKacheln : AltWelt;
}

/* Wo der Teil der Welt, den der alte Schirm traegt, im Fenster steht --
   die mittleren 23 x 23 des Sichtbereichs. */
LayoutRect LayoutAltWelt(const LayoutTyp *l)
{
	LayoutRect r;
	float k = l->kachel > 0.0f ? l->kachel : l->welt.w / (float)AltZahl(l);
	unsigned v = LayoutAltVersatz(l->weltKacheln);
	r.x = l->weltRasterX + ((float)v - (float)l->weltVonX) * k;
	r.y = l->weltRasterY + ((float)v - (float)l->weltVonY) * k;
	r.w = r.h = (float)AltZahl(l) * k;
	return r;
}

int LayoutWeltBei(const LayoutTyp *l, float fx, float fy,
                  unsigned *vx, unsigned *vy)
{
	int x, y;
	if (l->modus != LayoutSpielansicht || l->kachel <= 0.0f
	 || !Drin(l->welt, fx, fy))
		return 0;
	x = (int)floorf((fx - l->weltRasterX) / l->kachel);
	y = (int)floorf((fy - l->weltRasterY) / l->kachel);
	if (x >= (int)l->weltSpalten) x = (int)l->weltSpalten - 1;
	if (y >= (int)l->weltZeilen) y = (int)l->weltZeilen - 1;
	if (x < 0 || y < 0) return 0;
	*vx = l->weltVonX + (unsigned)x;
	*vy = l->weltVonY + (unsigned)y;
	return 1;
}

unsigned (*FensterFliessZeilen)(float zeile, float breite);
float (*FensterKopfBreite)(float zeile);
int (*FensterFormularGesetzt)(void);

static int TastaturOffen;
/* Ob die Seite geschrumpft ist, seit die Tastatur bestellt wurde: dann
   war sie zu sehen, und eine Seite, die danach wieder ihre volle Hoehe
   hat, heisst, dass der Spieler sie geschlossen hat (Gboard, Pfeil nach
   unten) -- nicht "unbekannt". */
static int TastaturGesehen;
void LayoutTastaturSetzen(int an)
{
	if ((an != 0) != TastaturOffen) TastaturGesehen = 0;
	TastaturOffen = an != 0;
}

/* Die Tastatur schrumpft die Seite, nicht das Spiel (Lew Palm,
   2026-10-25). Am Handy gibt die Seite dem Spiel nur, was ueber der
   Bildschirmtastatur frei ist (web/shell.html, interactive-widget=
   resizes-content) -- quer gut 140 Punkte --, und wer danach legte,
   legte das ganze Spiel winzig. Solange die Tastatur offen ist und die
   Seite gleich breit, aber niedriger ist als zuletzt ohne sie, wird nach
   der alten Groesse gelegt; was darunter liegt, ist verdeckt. Die
   Rueckgabe ist die freie Hoehe von oben (0: nichts geschrumpft). */
static float SeiteW, SeiteH;

float LayoutSeiteMessen(float ow, float oh, float *w, float *h)
{
	*w = ow; *h = oh;
	if (!Finger || !TastaturOffen) {
		SeiteW = ow; SeiteH = oh;
		return 0.0f;
	}
	if (ow != SeiteW || oh >= SeiteH) return 0.0f;
	*h = SeiteH;
	TastaturGesehen = 1;
	return oh;
}

/* Ob die Tastatur ueber dem Spiel liegt, fuer ein Layout mit dieser
   freien Hoehe (LayoutSeiteMessen): bestellt und geschrumpft, oder
   bestellt und noch nie gesehen (dann gilt die obere Haelfte). Bestellt,
   gesehen und die Seite wieder voll: geschlossen. */
static int TastaturLiegt(float tastaturFrei)
{
	if (!Finger || !TastaturOffen) return 0;
	return tastaturFrei > 0.0f || !TastaturGesehen;
}
static int GespraechKopf;
void LayoutGespraechKopf(int an) { GespraechKopf = an != 0; }

unsigned (*FensterFliessZeileAb)(float zeile, float breite, unsigned quelle);
unsigned long (*FensterGespraech)(void);
unsigned LayoutGleitMs = 140;
unsigned long (*LayoutUhr)(void);

/* Was ein Fenster aus Fliesstext behaelt (Lew Palm, 2026-10-22): Breite
   und Schrift, solange es dasselbe Fenster -- oder dasselbe Gespraech --
   auf derselben Seite ist, und die groesste Hoehe, die es schon hatte. */
static struct {
	unsigned long wer;
	int gespraech;
	float w, h, ppp, zeile, breite, hoehe;
	int finger, tastatur, kopf, gueltig;
} Halt;

/* Eine Rolle (Layout.h): Gespraech und Spielwahl scrollen mit ihr. */
float LayoutRolleJetzt(const LayoutRolle *r)
{
	unsigned long t;
	float f;
	if (!LayoutUhr || LayoutGleitMs == 0) return r->ziel;
	t = LayoutUhr() - r->seit;
	if (t >= LayoutGleitMs) return r->ziel;
	f = (float)t / (float)LayoutGleitMs;
	f = 1.0f - (1.0f - f) * (1.0f - f) * (1.0f - f);   /* sanft auslaufen */
	return r->von + (r->ziel - r->von) * f;
}

static float RolleKlemmen(const LayoutRolle *r, float z)
{
	if (z > r->max) z = r->max;
	return z < 0.0f ? 0.0f : z;
}

void LayoutRolleZiel(LayoutRolle *r, float ziel)
{
	r->von = LayoutRolleJetzt(r);
	r->seit = LayoutUhr ? LayoutUhr() : 0;
	r->ziel = RolleKlemmen(r, ziel);
}

void LayoutRolleSchieben(LayoutRolle *r, float um)
{
	r->von = r->ziel = RolleKlemmen(r, LayoutRolleJetzt(r) + um);
	r->seit = LayoutUhr ? LayoutUhr() : 0;
}

int LayoutRolleGleitet(const LayoutRolle *r)
{
	return fabsf(LayoutRolleJetzt(r) - r->ziel) > 0.0001f;
}

void LayoutRolleMax(LayoutRolle *r, float max)
{
	r->max = max > 0.0f ? max : 0.0f;
	r->ziel = RolleKlemmen(r, r->ziel);
	r->von = RolleKlemmen(r, r->von);
}

/* Wo das Gespraech steht: seine Rolle in Zeilen von oben, ob es dem
   Ende folgt, und eine Bitte, ab einer Zeile des Protokolls zu zeigen.
   Was das zuletzt gelegte Fenster mass. */
static struct {
	unsigned long wer;
	LayoutRolle r;
	int folgen, bitte;
	unsigned quelle;
	float seite, jetzt;
} Blick = { .folgen = 1 };

static float BlickJetzt(void)
{
	return LayoutRolleJetzt(&Blick.r);
}

static void BlickZiel(float ziel)
{
	LayoutRolleZiel(&Blick.r, ziel);
	Blick.folgen = Blick.r.ziel >= Blick.r.max - 0.01f;
}

void LayoutGespraechScrollen(float zeilen)
{
	BlickZiel(Blick.r.ziel + zeilen);
}

void LayoutGespraechSchieben(float pixel)
{
	if (Halt.zeile <= 0.0f) return;
	LayoutRolleSchieben(&Blick.r, pixel / Halt.zeile);
	Blick.folgen = Blick.r.ziel >= Blick.r.max - 0.01f;
}

float LayoutGespraechOben(void)
{
	return BlickJetzt();
}

float LayoutGespraechZeile(void)
{
	return Halt.zeile;
}

void LayoutGespraechZeigen(unsigned quelle)
{
	Blick.bitte = 1;
	Blick.quelle = quelle;
}

int LayoutGespraechAmEnde(void)
{
	return Blick.r.ziel >= Blick.r.max - 0.01f;
}

float LayoutGespraechSeite(void)
{
	return Blick.seite;
}

/* Ein Fenster aus Fliesstext (Lew Palm, 2026-10-16, neu gefasst
   2026-10-22: ein Fenster fuer alles, das sich anfuehlt wie eine
   Webseite). Die Schrift ist die einer Zeile der Anzeige, immer -- sie
   schrumpft nicht mehr, um Text hineinzuzwaengen; was nicht passt, wird
   gescrollt. Die Breite ist eine Lesebreite, hoechstens die Welt mit
   einem halben Zeilenrand, mindestens so breit wie Bild und Name des
   Partners. Die Hoehe ist, was der Text braucht, hoechstens die Welt,
   und sie waechst im selben Gespraech nur. Breite und Schrift werden
   beim ersten Legen gewaehlt und gehalten. Der Rahmen ist eine Zeile
   breit. 1, wenn das Fenster fliesst. */
/* Wie viel der Seite ueber der Bildschirmtastatur frei bleibt. */
#define TastaturFrei 0.5f
/* Unter so vielen Zeilen Text, die Kirchners Rahmen und der Kopf ueber
   der Tastatur liessen, wird das Gespraech eine knappe Leiste (Lew Palm,
   2026-10-26: quer am Handy bleiben 56 Punkte, und es zeigte nur seinen
   Kopf). Ihr Rand oben und unten, in Zeilen. */
#define KnappAb 3.0f
#define KnappRand 0.2f
/* Die Lesebreite, in Zeilen der Anzeige: etwa 34 Geviert der Schrift,
   gut 70 Zeichen. */
#define LeseBreite 29.0f

/* Wie hoch der Knopf "Weiter" ist: eine Zeile und ein Zehntel, aber
   mindestens ein Ziel fuer Finger oder Maus (LayoutKontextPunkte). */
static float WeiterHoehe(float zl)
{
	float min = LayoutKontextPunkte(Finger) * LayoutPixelProPunkt();
	return 1.1f * zl > min ? 1.1f * zl : min;
}

static void BlickLegen(unsigned long wer, unsigned n, float seite,
                       float zl, float text);

/* Die knappe Leiste ueber der Tastatur: der ganze Streifen, volle Breite,
   ein duenner Rand statt Kirchners, kein Kopf, kein Fuss, rechts Platz
   fuer das Kreuz. Sie folgt dem Ende -- Frage und Eingabe. Was das
   Fenster haelt (Halt), fasst sie nicht an: geht die Tastatur zu, steht
   es wieder, wie es war. */
static int KnappWar;

static int KnappLegen(LayoutTyp *l, LayoutRect buehne, float zl,
                      unsigned long wer)
{
	float ra = KnappRand * zl, kreuz = 44.0f * LayoutPixelProPunkt();
	float b = buehne.w, h = buehne.h, text, seite;
	unsigned n;
	if (kreuz > h) kreuz = 0.0f;               /* kein Kreuz, kein Platz */
	text = b - 2.0f * zl - kreuz;
	if (text < 4.0f * zl || h < zl + 2.0f * ra) return 0;
	n = FensterFliessZeilen(zl, text);
	if (n == 0) return 0;
	seite = (h - 2.0f * ra) / zl;
	if (seite < 1.0f) seite = 1.0f;
	/* Wer tippt, will Frage und Eingabe sehen: beim Eintritt folgt die
	   Leiste dem Ende, auch wenn das Gespraech vorher bei seinem ersten
	   ungelesenen Absatz stand. Danach scrollt man wie sonst. */
	if (!KnappWar || Blick.wer != wer) {
		Blick.bitte = 0;
		Blick.folgen = 1;
	}
	KnappWar = 1;
	BlickLegen(wer, n, seite, zl, text);
	l->fensterFliess = 1;
	l->fensterVoll = 0;
	l->fensterKnapp = 1;
	l->fensterRechtsFrei = kreuz;
	l->fensterZeile = zl;
	l->fensterRahmen = ra;
	l->fensterKopf = 0.0f;
	l->fensterFuss = 0.0f;
	l->fensterZeilen = n;
	l->fensterAb = (unsigned)Blick.jetzt;
	l->fensterOben = Blick.jetzt;
	l->fensterSeite = seite;
	l->fensterGleitet = Blick.jetzt != Blick.r.ziel;
	l->fensterZiel.x = buehne.x;
	l->fensterZiel.y = buehne.y;
	l->fensterZiel.w = b;
	l->fensterZiel.h = h;
	return 1;
}

/* Wohin ein Fenster aus Fliesstext scrollt: ein neues (ein neues
   Gespraech) beginnt oben und folgt dem Ende; Blick.jetzt ist danach die
   oberste Zeile. */
static void BlickLegen(unsigned long wer, unsigned n, float seite,
                       float zl, float text)
{
	float oben;
	if (Blick.wer != wer) {
		Blick.wer = wer;
		Blick.r.ziel = Blick.r.von = 0.0f;
		Blick.folgen = 1;
	}
	/* Was in Hoehe und Zeile gerechnet ist, rundet: ein Rest unter einem
	   Hundertstel Zeile ist kein Text mehr unter dem Rand. */
	Blick.r.max = (float)n - seite > 0.01f ? (float)n - seite : 0.0f;
	Blick.seite = seite;
	if (Blick.bitte && FensterFliessZeileAb) {
		unsigned ersteNeu = FensterFliessZeileAb(zl, text, Blick.quelle);
		Blick.bitte = 0;
		/* Passt alles Ungelesene, steht es unten; sonst beginnt die
		   Ansicht mit seiner ersten Zeile. */
		if ((float)n - (float)ersteNeu <= seite) BlickZiel(Blick.r.max);
		else BlickZiel((float)ersteNeu);
	} else if (Blick.folgen) {
		if (Blick.r.ziel != Blick.r.max) BlickZiel(Blick.r.max);
	} else if (Blick.r.ziel > Blick.r.max)
		BlickZiel(Blick.r.max);
	oben = BlickJetzt();
	if (oben > Blick.r.max) oben = Blick.r.max;
	if (oben < 0.0f) oben = 0.0f;
	Blick.jetzt = oben;
}

static int FliessenLegen(LayoutTyp *l, LayoutRect q)
{
	float zl = LayoutAnzeigeZeile(l), rand, maxB, maxH, b, h, ra, kopf, fuss, text, seite, oben;
	float ppp = PixelProPunkt > 1.0f ? PixelProPunkt : 1.0f;
	unsigned n, ab;
	int tastatur = TastaturLiegt(l->tastaturFrei), halten;
	unsigned long gesp = FensterGespraech ? FensterGespraech() : 0;
	unsigned long wer = gesp ? gesp : FensterGeoeffnet;
	LayoutRect buehne = l->welt;
	(void)q;
	l->fensterKnapp = 0;
	l->fensterRechtsFrei = 0.0f;
	KnappWar = 0;
	if (zl <= 0.0f) return 0;
	if (tastatur) {
		/* Mit der Bildschirmtastatur (Lew Palm, 2026-10-22: dasselbe
		   Fenster, nicht ein anderes): oben auf der Seite, ueber Welt und
		   Anzeige, hoechstens bis zur Mitte -- darunter liegt die
		   Tastatur. Rahmen, Breite und Schrift bleiben. */
		buehne.x = buehne.y = 0.0f;
		buehne.w = l->fensterW;
		buehne.h = l->tastaturFrei > 0.0f ? l->tastaturFrei
		                                  : l->fensterH * TastaturFrei;
	}
	halten = Halt.gueltig && Halt.wer == wer && Halt.gespraech == (gesp != 0)
	      && Halt.w == l->fensterW && Halt.h == l->fensterH && Halt.ppp == ppp
	      && Halt.finger == Finger && Halt.kopf == GespraechKopf;
	if (halten) zl = Halt.zeile;
	if (tastatur
	 && buehne.h - zl - 2.0f * zl - (GespraechKopf ? LayoutKopfZeilen * zl : 0.0f)
	    < KnappAb * zl)
		return KnappLegen(l, buehne, zl, wer);
	ra = zl;                                   /* der Rahmen */
	rand = zl * 0.5f;                          /* Luft zur Welt */
	maxB = buehne.w - 2.0f * rand;
	maxH = buehne.h - 2.0f * rand;
	if (halten) {
		zl = Halt.zeile;
		b = Halt.breite;
		if (b > maxB) b = maxB;
	} else {
		b = LeseBreite * zl;
		/* Ein Fenster wird so breit, wie Bild und Name des Partners es
		   brauchen (Lew Palm, 2026-10-19: der Name lief in den Rahmen). */
		if (GespraechKopf && FensterKopfBreite) {
			float kb = FensterKopfBreite(zl) + 2.0f * zl;
			if (b < kb) b = kb;
		}
		if (b > maxB) b = maxB;
	}
	if (b < 4.0f * zl) return 0;
	text = b - 2.0f * zl;
	n = FensterFliessZeilen(zl, text);
	if (n == 0) return 0;
	kopf = GespraechKopf ? LayoutKopfZeilen * zl : 0.0f;
	/* Ein Gespraech hat unten immer Platz fuer "Weiter" -- auch, wenn es
	   gerade nicht wartet: sonst sprang die Hoehe, wenn er kam. Nur nicht
	   ueber der Tastatur: wer tippt, wartet nicht auf "Weiter", und quer
	   am Handy blieb neben Kopf und Fuss keine Zeile fuer die Eingabe. */
	fuss = gesp && !tastatur ? WeiterHoehe(zl) + 0.4f * zl : 0.0f;
	h = (float)n * zl + 2.0f * ra + kopf + fuss;
	if (halten && Halt.hoehe > h) h = Halt.hoehe;     /* waechst nur */
	if (h > maxH) h = maxH;
	if (h < 2.0f * ra + kopf + fuss + zl) h = 2.0f * ra + kopf + fuss + zl;
	Halt.gueltig = 1;
	Halt.wer = wer; Halt.gespraech = gesp != 0;
	Halt.w = l->fensterW; Halt.h = l->fensterH; Halt.ppp = ppp;
	Halt.finger = Finger; Halt.kopf = GespraechKopf;
	Halt.zeile = zl;
	if (!halten) Halt.breite = b;
	/* Was die Tastatur kuerzt, bleibt nach ihr nicht kurz. */
	if (!tastatur || !halten) Halt.hoehe = h;

	/* Wohin es scrollt. Ein neues Fenster (ein neues Gespraech) beginnt
	   oben und folgt dem Ende. */
	seite = (h - 2.0f * ra - kopf - fuss) / zl;
	if (seite < 1.0f) seite = 1.0f;
	BlickLegen(wer, n, seite, zl, text);
	oben = Blick.jetzt;
	ab = (unsigned)oben;

	l->fensterFliess = 1;
	l->fensterVoll = 0;
	l->fensterZeile = zl;
	l->fensterRahmen = ra;
	l->fensterKopf = kopf;
	l->fensterFuss = fuss;
	l->fensterZeilen = n;
	l->fensterAb = ab;
	l->fensterOben = oben;
	l->fensterSeite = seite;
	l->fensterGleitet = oben != Blick.r.ziel;
	l->fensterZiel.w = b;
	l->fensterZiel.h = h;
	l->fensterZiel.x = buehne.x + (buehne.w - b) / 2.0f;
	l->fensterZiel.y = tastatur ? buehne.y + rand : buehne.y + (buehne.h - h) / 2.0f;
	return 1;
}

static void FensterLegen(LayoutTyp *l, unsigned x1, unsigned y1,
                         unsigned x2, unsigned y2, int neu)
{
	LayoutRect q, z, wq;
	float f;
	if (l->modus != LayoutSpielansicht || x2 < x1 || y2 < y1) return;
	q.x = (float)(x1 * KachelKante);
	q.y = (float)(y1 * KachelKante);
	q.w = (float)((x2 - x1 + 1) * KachelKante);
	q.h = (float)((y2 - y1 + 1) * KachelKante);
	/* Neu gesetzt (L3): eine Kachelzeile des Fensters ist eine Textzeile
	   der Anzeige, und es steht mittig ueber der Welt (Lew Palm,
	   2026-10-07) -- im Massstab der Welt waere es auf einem grossen
	   Schirm ein riesiger Kasten mit riesiger Schrift neben einer Anzeige
	   in normaler Groesse.
	   Sonst im Massstab der Welt an der Stelle, an der es im alten Schirm
	   lag: dort traegt der alte Schirm das Fenster *in* der Welt, und
	   was es verdeckt, kann nur das Fenster selbst wieder verdecken. */
	wq = LayoutWeltQuelle(AltZahl(l));
	{
		LayoutRect aw = LayoutAltWelt(l);
		float m = neu ? LayoutAnzeigeZeile(l) / (float)KachelKante : 0.0f;
		if (m <= 0.0f) { neu = 0; m = aw.w / wq.w; }  /* Pixel je Punkt */
		z.w = q.w * m;
		z.h = q.h * m;
		z.x = aw.x + (q.x - wq.x) * m;
		z.y = aw.y + (q.y - wq.y) * m;
	}
	f = 1.0f;
	if (neu) {
		/* Neu gesetzt bleibt es in der Welt: ein Dialog ueber die ganze
		   Breite des alten Schirms schnitt sonst die Anzeige an (Das
		   Taschentuch). Kleiner wird dafuer nur bis zu einer lesbaren
		   Zeile; darunter darf es wieder das ganze Fenster nehmen. */
		float g = 1.0f;
		if (z.w > l->welt.w) g = l->welt.w / z.w;
		if (z.h * g > l->welt.h) g = l->welt.h / z.h;
		float minz = FensterMinZeile
		           * (PixelProPunkt > 1.0f ? PixelProPunkt : 1.0f);
		if (q.h / KachelKante > 0.0f
		 && z.h * g / (q.h / KachelKante) < minz)
			g = minz * (q.h / KachelKante) / z.h;
		if (g < 1.0f) f = g;
	}
	z.w *= f; z.h *= f;
	f = 1.0f;
	if (z.w > l->fensterW) f = l->fensterW / z.w;
	if (z.h * f > l->fensterH) f = l->fensterH / z.h;
	z.w *= f; z.h *= f;
	if (neu) {
		z.x = l->welt.x + (l->welt.w - z.w) / 2.0f;
		z.y = l->welt.y + (l->welt.h - z.h) / 2.0f;
	}
	{
		const FormularTyp *f = FormularJetzt();
		if (neu && f && (!FensterFormularGesetzt || FensterFormularGesetzt())
		 && f->x1 == x1 && f->y1 == y1 && f->x2 == x2 && f->y2 == y2) {
			FormMasse fm = FormularMasse(l);
			float fh = FormularLegen(f, fm, NULL);
			l->fensterOffen = 1;
			l->fensterNeu = 1;
			l->fensterFormular = 1;
			l->fensterQuelle = q;
			l->fensterZeile = fm.u;
			l->fensterZiel.w = fm.breite;
			l->fensterZiel.h = fh;
			if (fm.voll) {
				/* Zu gross fuer die Welt in lesbarer Schrift: die
				   ganze Seite (ein voller Rucksack am Handy). */
				l->fensterVoll = 1;
				l->fensterRahmen = fm.u;
				l->fensterZiel.x = (l->fensterW - fm.breite) / 2.0f;
				l->fensterZiel.y = (l->fensterH - fh) / 2.0f;
				if (l->fensterZiel.y < 0.0f) l->fensterZiel.y = 0.0f;
				return;
			}
			l->fensterZiel.x = l->welt.x + (l->welt.w - fm.breite) / 2.0f;
			l->fensterZiel.y = l->welt.y + (l->welt.h - fh) / 2.0f;
			if (l->fensterZiel.y < l->welt.y) l->fensterZiel.y = l->welt.y;
			return;
		}
	}
	if (neu && FensterFliessZeilen && FliessenLegen(l, q)) {
		l->fensterOffen = 1;
		l->fensterNeu = 1;
		l->fensterQuelle = q;
		return;
	}
	if (z.x + z.w > l->fensterW) z.x = l->fensterW - z.w;
	if (z.y + z.h > l->fensterH) z.y = l->fensterH - z.h;
	if (z.x < 0.0f) z.x = 0.0f;
	if (z.y < 0.0f) z.y = 0.0f;
	l->fensterOffen = 1;
	l->fensterNeu = neu;
	l->fensterQuelle = q;
	l->fensterZiel = z;
}

void LayoutFenster(LayoutTyp *l, unsigned x1, unsigned y1,
                   unsigned x2, unsigned y2, int neu)
{
	FensterLegen(l, x1, y1, x2, y2, neu);
	/* Der Rahmen ist eine Zeile breit, ausser wo ein Fenster die ganze
	   Seite hat (FliessenLegen). */
	if (!l->fensterVoll && !l->fensterKnapp) l->fensterRahmen = l->fensterZeile;
}

static int TeilNachAlt(const LayoutTyp *l, int teil, float *ax, float *ay);

int LayoutFensterNachAlt(const LayoutTyp *l, float fx, float fy,
                         float *ax, float *ay)
{
	if (l->modus == LayoutAltschirm) {
		if (!Drin(l->altschirm, fx, fy)) return 0;
		Abbilden(l->altschirm, LayoutAltQuelle(), fx, fy, ax, ay);
		return 1;
	}
	if (l->fensterOffen && l->fensterFormular && Drin(l->fensterZiel, fx, fy)) {
		/* Ein Formular trifft nach Bedeutung: die Kachel, die das
		   Element meint; daneben die Ecke des Fensters, wo nichts ist. */
		FormZiel z;
		if (FormularTreffer(FormularJetzt(), FormularMasse(l),
		                    fx - l->fensterZiel.x, fy - l->fensterZiel.y, &z)) {
			*ax = (float)(z.ax * KachelKante + KachelKante / 2);
			*ay = (float)(z.ay * KachelKante + KachelKante / 2);
		} else {
			*ax = l->fensterQuelle.x + 1.0f;
			*ay = l->fensterQuelle.y + 1.0f;
		}
		return 1;
	}
	if (l->fensterOffen && Drin(l->fensterZiel, fx, fy)) {
		Abbilden(l->fensterZiel, l->fensterQuelle, fx, fy, ax, ay);
		return 1;
	}
	{
		/* Ein Knopf des Kontextmenues liegt ueber der Welt und geht ihr
		   vor. */
		int k = LayoutAnzeigeBei(l, fx, fy);
		if (LayoutIstKontext(k)) return TeilNachAlt(l, k, ax, ay);
	}
	if (Drin(l->welt, fx, fy)) {
		/* Auf der Welt, aber jenseits dessen, was der alte Schirm traegt
		   (L6): dort trifft ein Klick nur nach Bedeutung, ueber
		   LayoutWeltBei. */
		LayoutRect aw = LayoutAltWelt(l);
		if (!Drin(aw, fx, fy)) return 0;
		Abbilden(aw, LayoutWeltQuelle(AltZahl(l)), fx, fy, ax, ay);
		return 1;
	}
	/* Die Anzeige trifft nach Bedeutung: was ein Klick dort meint, sagt
	   der Teil, nicht seine Lage im alten Raster. */
	return TeilNachAlt(l, LayoutAnzeigeBei(l, fx, fy), ax, ay);
}

static int AusAlt(const LayoutTyp *l, float ax, float ay);

int LayoutAltNachFenster(const LayoutTyp *l, float ax, float ay,
                         float *fx, float *fy)
{
	if (l->modus == LayoutAltschirm) {
		if (!Drin(LayoutAltQuelle(), ax, ay)) return 0;
		Abbilden(LayoutAltQuelle(), l->altschirm, ax, ay, fx, fy);
		return 1;
	}
	if (l->fensterOffen && l->fensterFormular && Drin(l->fensterQuelle, ax, ay)) {
		float x, y;
		if (!FormularOrt(FormularJetzt(), FormularMasse(l),
		                 (unsigned)(ax / KachelKante), (unsigned)(ay / KachelKante), &x, &y))
			return 0;
		*fx = l->fensterZiel.x + x;
		*fy = l->fensterZiel.y + y;
		return 1;
	}
	if (l->fensterOffen && Drin(l->fensterQuelle, ax, ay)) {
		Abbilden(l->fensterQuelle, l->fensterZiel, ax, ay, fx, fy);
		return 1;
	}
	if (Drin(LayoutWeltQuelle(AltZahl(l)), ax, ay)) {
		Abbilden(LayoutWeltQuelle(AltZahl(l)), LayoutAltWelt(l), ax, ay, fx, fy);
		return 1;
	}
	{
		LayoutRect t = LayoutAnzeigeTeil(l, AusAlt(l, ax, ay));
		if (t.w <= 0.0f) return 0;
		*fx = t.x + t.w / 2.0f;
		*fy = t.y + t.h / 2.0f;
		return 1;
	}
}

/* Die Anzeige von innen, in Einheiten u: die Saeule ist 15 u breit und
 * gut 26 u hoch, so wie die alte Anzeige 15 Kacheln breit war. Die
 * Reihenfolge ist die alte -- Lew Palm, 2026-10-07: den Aufbau rechts
 * erst einmal behalten --, die Abstaende sind neu: keine Kachelbalken
 * mehr zwischen den Bloecken, sondern Luft, in der eine feine Linie
 * steht. Alles hier ist Geschmack und wartet aufs Feintuning; dass
 * Zeichnen und Treffen dieselben Zahlen lesen, ist es nicht. */

static const float AnzTeilU[AnzTeile][4] = {   /* x, y, w, h in u */
	[AnzLevelname]  = { 0.0f,  0.0f, 15.0f, 1.2f },
	[AnzName]       = { 0.0f,  1.2f, 15.0f, 1.4f },
	[AnzWerte]      = { AnzRandU,  3.0f, 15.0f - 2 * AnzRandU, 3.0f },
	[AnzStand]      = { AnzRandU,  6.5f, 15.0f - 2 * AnzRandU, 2.0f },
	[AnzHandRechts] = { AnzRandU,  9.0f, 15.0f - 2 * AnzRandU, 1.0f },
	[AnzHandLinks]  = { AnzRandU, 10.0f, 15.0f - 2 * AnzRandU, 1.0f },
	[AnzRuestung]   = { AnzRandU, 11.0f, 15.0f - 2 * AnzRandU, 1.0f },
	[AnzRing]       = { AnzRandU, 12.0f, 15.0f - 2 * AnzRandU, 1.0f },
	[AnzMenue + 0]  = { 0.5f + 0 * 2.0f, 13.5f, 2.0f, 2.0f },
	[AnzMenue + 1]  = { 0.5f + 1 * 2.0f, 13.5f, 2.0f, 2.0f },
	[AnzMenue + 2]  = { 0.5f + 2 * 2.0f, 13.5f, 2.0f, 2.0f },
	[AnzMenue + 3]  = { 0.5f + 3 * 2.0f, 13.5f, 2.0f, 2.0f },
	[AnzMenue + 4]  = { 0.5f + 4 * 2.0f, 13.5f, 2.0f, 2.0f },
	[AnzMenue + 5]  = { 0.5f + 5 * 2.0f, 13.5f, 2.0f, 2.0f },
	[AnzMenue + 6]  = { 0.5f + 6 * 2.0f, 13.5f, 2.0f, 2.0f },
	[AnzMeldungen]  = { AnzRandU, 16.0f, 15.0f - 2 * AnzRandU, 9.6f },
};

/* Dieselben Teile in zwei Spalten, fuer ein Fenster im Hochformat, das
   breit genug ist (L2-Feinschliff, 2026-10-08): der Kopf ueber die ganze
   Breite, links Werte und Stand, rechts Ausruestung und Symbolreihe,
   darunter die Meldungen ueber die ganze Breite. 30 u breit; die Hoehe
   ist, was der Kopf und die Spalten brauchen, plus vier Meldungszeilen. */

static const float AnzTeilU2[AnzTeile][4] = {   /* x, y, w, h in u */
	[AnzLevelname]  = { 0.0f,  0.0f, 30.0f, 1.2f },
	[AnzName]       = { 0.0f,  1.2f, 30.0f, 1.4f },
	[AnzWerte]      = { AnzRandU,  3.0f, 15.0f - 2 * AnzRandU, 3.0f },
	[AnzStand]      = { AnzRandU,  6.5f, 15.0f - 2 * AnzRandU, 2.0f },
	[AnzHandRechts] = { 15.0f + AnzRandU, 3.0f, 15.0f - 2 * AnzRandU, 1.0f },
	[AnzHandLinks]  = { 15.0f + AnzRandU, 4.0f, 15.0f - 2 * AnzRandU, 1.0f },
	[AnzRuestung]   = { 15.0f + AnzRandU, 5.0f, 15.0f - 2 * AnzRandU, 1.0f },
	[AnzRing]       = { 15.0f + AnzRandU, 6.0f, 15.0f - 2 * AnzRandU, 1.0f },
	[AnzMenue + 0]  = { 15.5f + 0 * 2.0f, 7.0f, 2.0f, 2.0f },
	[AnzMenue + 1]  = { 15.5f + 1 * 2.0f, 7.0f, 2.0f, 2.0f },
	[AnzMenue + 2]  = { 15.5f + 2 * 2.0f, 7.0f, 2.0f, 2.0f },
	[AnzMenue + 3]  = { 15.5f + 3 * 2.0f, 7.0f, 2.0f, 2.0f },
	[AnzMenue + 4]  = { 15.5f + 4 * 2.0f, 7.0f, 2.0f, 2.0f },
	[AnzMenue + 5]  = { 15.5f + 5 * 2.0f, 7.0f, 2.0f, 2.0f },
	[AnzMenue + 6]  = { 15.5f + 6 * 2.0f, 7.0f, 2.0f, 2.0f },
	[AnzMeldungen]  = { AnzRandU, Anz2OberU, 30.0f - 2 * AnzRandU, 4 * 1.2f },
};

_Static_assert(AnzMenueFelder == MenueFelder,
               "die Symbolreihe hat so viele Felder, wie MenueFeldBei kennt");
_Static_assert(LayoutKontextMax
               == sizeof ((LayoutTyp *)0)->kontextFeld / sizeof (int),
               "so viele Kontextknoepfe, wie das Layout Felder hat");

/* Die kurze Leiste: die vier Knoepfe, die bleiben, und vor dem
   Systemmenue der Mund (Lew Palm, 2026-10-24) und die Lupe (2026-10-23)
   -- sechs auf der Breite, die sieben hatten, 0,25 u Rand und 0,5 u
   Abstand. Die drei anderen haben keinen Platz. Wer reitet, hat vorn
   einen siebten, Absteigen (Feld 2): dann etwas kleiner und dichter.
   Fuer einen Finger ist ein Knopf mindestens 44 Punkte gross, wie in
   den Formularen (2026-10-25): am Handy hatte er 40, beim Reiten 36.
   Dafuer darf die Reihe ueber die Saeule hinaus bis an den Rand des
   Papiers reichen -- hochkant ist es breiter als die Saeule -- und
   wird, wo es noetig ist, dichter; kleiner wird sie erst, wenn auch das
   Papier nicht reicht. Nach oben waechst ein Knopf nur in die Luft
   unter dem Ring, den Rest nach unten. */
static int KurzTeilU(const LayoutTyp *l, int teil, float u, float q[4])
{
	int i = teil - AnzMenue, erstes = l->leisteReiten ? 2 : LayoutKurzWeg;
	int werkzeug = teil == AnzMund ? 0 : teil == AnzLupe ? 1
	             : i == AnzMenueFelder - 1 ? 2 : 0, p, n;
	float s, d, rand, breit, links, rechts, start, oben, luft, smin;
	if (!l->leisteKurz) return 0;
	if (teil == AnzMund || teil == AnzLupe)
		i = AnzMenueFelder - 1;            /* stehen, wo das System stand */
	else if (i < 0 || i >= AnzMenueFelder)
		return 0;
	if (i < erstes) {
		q[0] = q[1] = q[2] = q[3] = 0.0f;
		return 1;
	}
	p = i - erstes + werkzeug;
	n = AnzMenueFelder - erstes + 2;
	s = n <= 6 ? 2.0f : 1.8f;
	d = n <= 5 ? 3.0f : n == 6 ? 2.5f : 2.1f;
	/* Das Papier in u, von der Saeule aus gemessen: sie steht in seiner
	   Mitte; in zwei Spalten bleibt die Reihe rechts von den Werten. */
	breit = l->zweispaltig ? Anz2BreiteU : AnzBreiteU;
	rand = u > 0.0f ? (l->anzeige.w / u - breit) / 2.0f : 0.0f;
	if (rand < 0.0f) rand = 0.0f;
	links = (l->zweispaltig ? 15.0f : -rand) + 0.25f;
	rechts = breit + rand - 0.25f;
	smin = LayoutFinger() && u > 0.0f
	     ? LayoutKontextPunkte(1) * LayoutPixelProPunkt() / u : 0.0f;
	if (s < smin) {
		float g = d - s;
		s = smin;
		if (s + (float)(n - 1) * (s + g) > rechts - links)
			g = ((rechts - links) - (float)n * s) / (float)(n - 1);
		if (g < 0.1f * s - 1e-4f) {
			s = (rechts - links) / ((float)n + 0.1f * (float)(n - 1));
			g = 0.1f * s;
		}
		d = s + g;
	}
	/* Mittig ueber der Saeule, und nicht ueber das Papier hinaus. */
	breit = s + (float)(n - 1) * d;
	start = (l->zweispaltig ? 15.0f : 0.0f)
	      + (15.0f - s - (float)(n - 1) * d) / 2.0f;
	if (start + breit > rechts) start = rechts - breit;
	if (start < links) start = links;
	q[0] = start + (float)p * d;
	oben = l->zweispaltig ? 7.0f : 13.5f;
	luft = l->zweispaltig ? 0.0f : 0.5f;
	q[1] = oben + (2.0f - s) / 2.0f;
	if (s > 2.0f && (s - 2.0f) / 2.0f > luft) q[1] = oben - luft;
	q[2] = q[3] = s;
	return 1;
}

/* Wo der Held steht: die Mitte seiner Kachel. Er steht in der Mitte des
   Sichtbereichs, Sichtkachel (welt - 1) / 2. */
static int HeldMitte(const LayoutTyp *l, float *x, float *y)
{
	float r = (float)(l->weltKacheln / 2);
	if (l->modus != LayoutSpielansicht || l->kachel <= 0.0f
	 || l->weltKacheln == 0)
		return 0;
	*x = l->weltRasterX + (r - (float)l->weltVonX + 0.5f) * l->kachel;
	*y = l->weltRasterY + (r - (float)l->weltVonY + 0.5f) * l->kachel;
	return 1;
}

/* Die Knoepfe des Kontextmenues: untereinander, mittig zur Zeile des
   Helden, dicht rechts an seiner Kachel -- zwei Felder weiter sah man sie
   nicht (Lew Palm, 2026-10-21). Sie decken damit den Nachbarn rechts;
   Kontext ist nur die Leiter, auf der er steht. Wo rechts kein Platz ist,
   links. Mindestens LayoutKontextPunkte gross, sonst fast eine Kachel. */
static LayoutRect KontextTeil(const LayoutTyp *l, unsigned i)
{
	LayoutRect r = { 0.0f, 0.0f, 0.0f, 0.0f };
	float hx, hy, k = l->kachel, s, g, hoch;
	unsigned n = l->kontextZahl;
	/* Nur neben der kurzen Leiste: unter Kirchners Grafik hat die
	   Symbolreihe alle sieben Felder, und neben dem Helden steht nichts. */
	if (!l->leisteKurz || i >= n || n > LayoutKontextMax
	 || !HeldMitte(l, &hx, &hy))
		return r;
	s = k * 0.85f;
	if (s < LayoutKontextPunkte(LayoutFinger()) * LayoutPixelProPunkt())
		s = LayoutKontextPunkte(LayoutFinger()) * LayoutPixelProPunkt();
	g = s * 0.15f;
	hoch = (float)n * s + (float)(n - 1) * g;
	r.w = r.h = s;
	r.x = hx + 0.5f * k + g;
	if (r.x + s > l->welt.x + l->welt.w) r.x = hx - 0.5f * k - g - s;
	r.y = hy - hoch / 2.0f + (float)i * (s + g);
	if (r.y + hoch - (float)i * (s + g) > l->welt.y + l->welt.h)
		r.y = l->welt.y + l->welt.h - hoch + (float)i * (s + g);
	if (r.y - (float)i * (s + g) < l->welt.y)
		r.y = l->welt.y + (float)i * (s + g);
	return r;
}

static unsigned KontextZahl;
static int KontextFelder[LayoutKontextMax];
static int Reitet;

void LayoutReitenSetzen(int reitet) { Reitet = reitet != 0; }
static int Lupe, Mund;
void LayoutLupeSetzen(int an) { Lupe = an != 0; }
void LayoutMundSetzen(int an) { Mund = an != 0; }
int (*LayoutLeisteKurzFrage)(void);

void LayoutKontextSetzen(unsigned n, const int *felder)
{
	unsigned i;
	if (n > LayoutKontextMax) n = LayoutKontextMax;
	KontextZahl = n;
	for (i = 0; i < LayoutKontextMax; i++)
		KontextFelder[i] = i < n ? felder[i] : 0;
}

void LayoutKontextUebernehmen(LayoutTyp *l)
{
	unsigned i;
	l->leisteKurz = LayoutLeisteKurzFrage && LayoutLeisteKurzFrage();
	l->leisteReiten = l->modus == LayoutSpielansicht && Reitet;
	l->lupeAn = l->modus == LayoutSpielansicht && Lupe;
	l->mundAn = l->modus == LayoutSpielansicht && Mund;
	l->kontextZahl = l->modus == LayoutSpielansicht ? KontextZahl : 0;
	for (i = 0; i < LayoutKontextMax; i++)
		l->kontextFeld[i] = i < l->kontextZahl ? KontextFelder[i] : 0;
}

int LayoutIstKontext(int teil)
{
	return teil >= AnzKontext && teil < AnzKontext + LayoutKontextMax;
}

/* Die Saeule: Levelname und Anzeige zusammen, und ihre Einheit. */
static int AnzSaeule(const LayoutTyp *l, float *x, float *y, float *u,
                     float *hoehe)
{
	float w, h;
	if (l->modus != LayoutSpielansicht || l->banner.w <= 0.0f) return 0;
	w = l->anzeige.w;
	h = l->anzeige.y + l->anzeige.h - l->banner.y;
	if (l->zweispaltig) {
		float hu = l->meldungenInWelt ? Anz2OhneU : Anz2HoeheU;
		*u = w / Anz2BreiteU < h / hu ? w / Anz2BreiteU : h / hu;
		*x = l->banner.x + (w - Anz2BreiteU * *u) / 2.0f;
		*y = l->banner.y;
		*hoehe = h;
		return *u > 0.0f;
	}
	{
		float hu = l->meldungenInWelt ? AnzOhneU : AnzHoeheU;
		float sw = l->saeuleW > 0.0f ? l->saeuleW : w;
		*u = sw / AnzBreiteU < h / hu ? sw / AnzBreiteU : h / hu;
	}
	*x = l->banner.x + (w - AnzBreiteU * *u) / 2.0f;
	*y = l->banner.y;
	*hoehe = h;
	return *u > 0.0f;
}

LayoutRect LayoutAnzeigeTeil(const LayoutTyp *l, int teil)
{
	LayoutRect r = { 0.0f, 0.0f, 0.0f, 0.0f };
	float x, y, u, h, kurz[4];
	if (LayoutIstKontext(teil))
		return KontextTeil(l, (unsigned)(teil - AnzKontext));
	if (teil < 0 || teil >= AnzTeile || !AnzSaeule(l, &x, &y, &u, &h))
		return r;
	if (teil == AnzMeldungen && l->meldungenUnterKopf) {
		const float *k = l->zweispaltig ? AnzTeilU2[AnzName] : AnzTeilU[AnzName];
		r.x = x + AnzRandU * u;
		r.w = (l->zweispaltig ? Anz2BreiteU : AnzBreiteU) * u - 2.0f * AnzRandU * u;
		r.y = y + (k[1] + k[3] + 0.6f) * u;
		r.h = y + h - AnzUntenU * u - r.y;
		if (r.h < 0.0f) r.h = 0.0f;
		return r;
	}
	if (teil == AnzMeldungen && l->meldungenInWelt) {
		/* Der Zettel, unten links in der Welt: Platz fuer seine
		   Zeilen und das Papier um sie. */
		float rand = ZettelRandU * u, breit = ZettelBreiteU * u;
		float sl = ZettelSchattenLU * u, sr = ZettelSchattenRU * u;
		r.w = l->welt.w - 2.0f * rand < breit ? l->welt.w - 2.0f * rand : breit;
		r.w += sl + sr;
		r.h = (float)ZettelZeilen * MeldungSchriftU * 1.4f * u
		    + 2.0f * ZettelPolsterU * u + sl + sr;
		/* Das Papier steht `rand` vom Rand der Welt, sein Schatten
		   darf in diesen Rand hinein. */
		r.x = l->welt.x + rand - sl;
		r.y = l->welt.y + l->welt.h - rand + sr - r.h;
		if (r.w < 0.0f) r.w = 0.0f;
		return r;
	}
	{
		const float *q = KurzTeilU(l, teil, u, kurz) ? kurz
		               : l->zweispaltig ? AnzTeilU2[teil] : AnzTeilU[teil];
		if (q[2] <= 0.0f) return r;
		r.x = x + q[0] * u;
		r.y = y + q[1] * u;
		r.w = q[2] * u;
		r.h = q[3] * u;
	}
	/* Die Meldungen nehmen, was die Saeule unten mehr hat. */
	if (teil == AnzMeldungen && y + h - AnzRandU * u > r.y + r.h)
		r.h = y + h - AnzRandU * u - r.y;
	return r;
}

int LayoutZurueckKnopf(const LayoutTyp *l, LayoutRect *r)
{
	float s = 44.0f * LayoutPixelProPunkt();
	LayoutRect z = l->fensterZiel;
	if (!l->fensterOffen || !LayoutFinger() || s <= 0.0f) return 0;
	/* In der knappen Leiste rechts, in der Hoehe mittig: dort ist es
	   frei gehalten (fensterRechtsFrei). */
	if (l->fensterKnapp) {
		if (l->fensterRechtsFrei < s) return 0;
		r->x = z.x + z.w - s;
		r->y = z.y + (z.h - s) / 2.0f;
		r->w = s;
		r->h = s;
		return 1;
	}
	if (z.w < 2.0f * s || z.h < 2.0f * s) return 0;
	r->x = z.x + z.w - s;
	r->y = z.y;
	r->w = s;
	r->h = s;
	return 1;
}

int LayoutWeiterKnopf(const LayoutTyp *l, LayoutRect *r)
{
	LayoutRect z = l->fensterZiel;
	float zl = l->fensterZeile, bh, bw, innen;
	if (!l->fensterOffen || !l->fensterFliess || l->fensterFuss <= 0.0f) return 0;
	bh = WeiterHoehe(zl);
	bw = 5.0f * zl > 2.5f * bh ? 5.0f * zl : 2.5f * bh;
	innen = z.w - 2.0f * l->fensterRahmen;
	if (bw > innen) bw = innen;
	if (bw <= 0.0f) return 0;
	r->x = z.x + z.w - l->fensterRahmen - bw;
	r->y = z.y + z.h - l->fensterRahmen - l->fensterFuss + 0.2f * zl;
	r->w = bw;
	r->h = bh;
	return 1;
}

LayoutRect LayoutKarte(const LayoutTyp *l, LayoutRect *kopf)
{
	LayoutRect w = l->welt, k;
	float zeile;
	if (l->modus == LayoutAltschirm) {
		LayoutRect q = LayoutWeltQuelle(AltZahl(l));
		Abbilden(LayoutAltQuelle(), l->altschirm, q.x, q.y, &w.x, &w.y);
		w.w = q.w * l->altschirm.w / LayoutAltQuelle().w;
		w.h = q.h * l->altschirm.h / LayoutAltQuelle().h;
	}
	/* Eine Weltkachel hoch, aber ohne den Zoom des Spielers: mit zwei
	   Fingern auf das Dreifache gezoomt stand der Levelname sonst in
	   Riesenschrift und abgeschnitten da (2026-10-17). */
	zeile = l->modus == LayoutSpielansicht && l->kachel > 0.0f
	      ? l->kachel / (LayoutZoom() > 0.0f ? LayoutZoom() : 1.0f)
	      : w.h / (float)(l->weltKacheln ? l->weltKacheln : 1);
	k = w;
	k.h = zeile;
	w.y += zeile;
	w.h -= zeile;
	if (kopf) *kopf = k;
	return w;
}

float LayoutAnzeigeZeile(const LayoutTyp *l)
{
	float x, y, u, h;
	return AnzSaeule(l, &x, &y, &u, &h) ? u : 0.0f;
}

/* Eine Meldungszeile: die Schrift der Meldungen ist kleiner als die der
   Werte (MeldungSchriftU, Lew Palm 2026-10-12), und die Zeile zwei
   Fuenftel hoeher als ihre Schrift -- Garamond hat tiefe Unterlaengen,
   und bei einem Drittel reichte das g einer Zeile in die darunter. Fest, nicht aus der Hoehe der Meldungen
   geteilt: das war bis 2026-10-08 so, und ein hohes Fenster zeigte acht
   Zeilen mit Luecken statt mehr Zeilen. */
#define MeldungsZeileU (MeldungSchriftU * 1.4f)

/* Wo die Zeilen der Meldungen stehen: im Hochformat innerhalb des
   Papiers, das der Zettel um sie hat. */
static LayoutRect MeldungsSatz(const LayoutTyp *l)
{
	LayoutRect b = LayoutAnzeigeTeil(l, AnzMeldungen);
	if (l->meldungenInWelt && !l->meldungenUnterKopf && b.w > 0.0f) {
		float u = LayoutAnzeigeZeile(l), p = ZettelPolsterU * u;
		float sl = ZettelSchattenLU * u, sr = ZettelSchattenRU * u;
		b.x += sl + p; b.w -= sl + sr + 2.0f * p;
		b.y += sl + p; b.h -= sl + sr + 2.0f * p;
		if (b.w < 0.0f) b.w = 0.0f;
		if (b.h < 0.0f) b.h = 0.0f;
	}
	return b;
}

unsigned LayoutMeldungsZeilen(const LayoutTyp *l)
{
	LayoutRect b = MeldungsSatz(l);
	float zh = LayoutAnzeigeZeile(l) * MeldungsZeileU;
	if (b.h <= 0.0f || zh <= 0.0f) return 0;
	return (unsigned)(b.h / zh + 0.001f);
}

LayoutRect LayoutMeldungsZeile(const LayoutTyp *l, unsigned i)
{
	LayoutRect b = MeldungsSatz(l), z = b;
	if (i >= LayoutMeldungsZeilen(l)) { z.w = z.h = 0.0f; return z; }
	z.h = LayoutAnzeigeZeile(l) * MeldungsZeileU;
	z.y = b.y + b.h - z.h * (float)(i + 1);
	return z;
}

static int Anklickbar(int teil)
{
	return (teil >= AnzHandRechts && teil < AnzMenue + AnzMenueFelder)
	    || LayoutIstKontext(teil) || teil == AnzLupe || teil == AnzMund;
}

int LayoutAnzeigeBei(const LayoutTyp *l, float fx, float fy)
{
	int t;
	for (t = 0; t < AnzTeile; t++)
		if (Anklickbar(t) && Drin(LayoutAnzeigeTeil(l, t), fx, fy))
			return t;
	return -1;
}

/* Die Mitte der Kachel, auf der der Teil im alten Schirm lag. Ein Knopf
   des Kontextmenues meint das Feld der Symbolreihe, das er ausloest. */
static int TeilNachAlt(const LayoutTyp *l, int teil, float *ax, float *ay)
{
	unsigned tx, ty;
	if (LayoutIstKontext(teil)) {
		unsigned i = (unsigned)(teil - AnzKontext);
		if (i >= l->kontextZahl) return 0;
		teil = AnzMenue + l->kontextFeld[i];
	}
	/* Die Lupe und ein Knopf, der ein Feld neben dem Helden meint, haben
	   keine Kachel im alten Schirm: die Ecke des Rahmens, wo sie nichts
	   Altes treffen -- WaitInput nimmt den Klick, was er meint, sagt
	   MausAnzeigeTeil. */
	if (teil == AnzLupe || teil == AnzMund
	 || teil >= AnzMenue + KontextUntersuchen) {
		*ax = *ay = 0.5f;
		return 1;
	}
	switch (teil) {
	case AnzHandRechts: tx = PanelSpalte; ty = HandRechtsZeile; break;
	case AnzHandLinks:  tx = PanelSpalte; ty = HandLinksZeile;  break;
	case AnzRuestung:   tx = PanelSpalte; ty = RuestungZeile;   break;
	case AnzRing:       tx = PanelSpalte; ty = RingZeile;       break;
	default:
		if (teil < AnzMenue || teil >= AnzMenue + AnzMenueFelder)
			return 0;
		tx = MenueSpalte + (unsigned)(teil - AnzMenue) * MenueFeldBreite;
		ty = MenueZeile;
	}
	*ax = (float)(tx * KachelKante) + KachelKante / 2.0f;
	*ay = (float)(ty * KachelKante) + KachelKante / 2.0f;
	return 1;
}

static LayoutTyp Aktuell;

int LayoutAnzeigeAlt(int teil, float *ax, float *ay)
{
	return TeilNachAlt(&Aktuell, teil, ax, ay);
}

/* Der Teil, den ein Punkt des alten Schirms meint, in diesem Layout: ein
   Feld, das die kurze Leiste nicht zeigt, ist der Kontextknopf, der es
   ausloest -- oder nichts. */
static int AusAlt(const LayoutTyp *l, float ax, float ay)
{
	int t = LayoutAnzeigeAusAlt(ax, ay);
	unsigned i;
	if (!l->leisteKurz || t < AnzMenue || t >= AnzMenue + LayoutKurzWeg
	 || (t == AnzMenue + 2 && l->leisteReiten))
		return t;
	for (i = 0; i < l->kontextZahl; i++)
		if (l->kontextFeld[i] == t - AnzMenue) return AnzKontext + (int)i;
	return -1;
}

int LayoutAnzeigeAusAlt(float ax, float ay)
{
	unsigned tx, ty;
	int m;
	if (ax < 0.0f || ay < 0.0f) return -1;
	tx = (unsigned)(ax / KachelKante);
	ty = (unsigned)(ay / KachelKante);
	if (tx < PanelSpalte || tx >= RasterBreite) return -1;
	m = MenueFeldBei(tx, ty);
	if (m >= 0) return AnzMenue + m;
	if (ty == HandRechtsZeile) return AnzHandRechts;
	if (ty == HandLinksZeile)  return AnzHandLinks;
	if (ty == RuestungZeile)   return AnzRuestung;
	if (ty == RingZeile)       return AnzRing;
	return -1;
}

const LayoutTyp *LayoutAktuell(void) { return &Aktuell; }
void LayoutSetzen(const LayoutTyp *l) { Aktuell = *l; }

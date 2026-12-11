/* Spielwahl -- siehe Spielwahl.h. */

#include "compat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "Spielwahl.h"
#include "GameScanner.h"
#include "Anzeige.h"
#include "Charset.h"
#include "System.h"
#include "Puppet.h"
#include "Global.h"   /* NeueGrafik */
#include "Satz.h"
#include "Image.h"

/* ---- Masse ----------------------------------------------------------- */

void SpielwahlMessen(SpielwahlMasse *m, float w, float h)
{
	float rand, breite, x, ppp, oben, unten;
	memset(m, 0, sizeof *m);
	if (w <= 0.0f || h <= 0.0f) return;
	/* Die Schrift aus der knapperen Richtung: ein Handy hochkant bekommt
	   so viele Zeilen wie eine Zeile Zeichen, ein 4K-Schirm keine
	   Briefmarkenschrift. */
	m->zelle = h / 30.0f;
	if (m->zelle > w / 36.0f) m->zelle = w / 36.0f;
	if (m->zelle > 48.0f) m->zelle = 48.0f;
	/* In Punkten (Lew Palm, 2026-10-17): mit dem Finger nicht kleiner als
	   16 pt -- am Handy waren es 11 --, und ein Eintrag so hoch, wie ein
	   Finger trifft. Ein grosser Schirm darf darueber, nicht darunter. */
	ppp = LayoutPixelProPunkt();
	if (LayoutFinger() && m->zelle < 16.0f * ppp) m->zelle = 16.0f * ppp;
	if (m->zelle < 12.0f) m->zelle = 12.0f;

	rand = m->zelle;
	m->kopf.x = 0.0f; m->kopf.y = 0.0f; m->kopf.w = w;
	m->kopf.h = 3.0f * m->zelle;
	m->fuss.h = 1.6f * m->zelle;
	m->fuss.y = h - m->fuss.h;
	oben = m->kopf.h + 0.6f * m->zelle;
	unten = m->fuss.y - 0.4f * m->zelle;
	if (unten < oben + m->zelle) unten = oben + m->zelle;
	m->zeileH = 2.6f * m->zelle;
	if (LayoutFinger() && m->zeileH < 48.0f * ppp) m->zeileH = 48.0f * ppp;
	m->knopfH = 2.0f * m->zelle;
	if (m->knopfH < (LayoutFinger() ? 44.0f : 24.0f) * ppp)
		m->knopfH = (LayoutFinger() ? 44.0f : 24.0f) * ppp;

	/* Quer stehen Liste und Beschreibung nebeneinander, die Liste
	   hoechstens 64 Zeichen breit, die Beschreibung hoechstens 60 --
	   eine Zeile, die das ganze Breitbild durchlaeuft, liest niemand --,
	   zusammen mittig. Hochkant hat die Liste die Breite, und die
	   Beschreibung ist eine eigene Seite an ihrer Stelle. */
	m->zweispaltig = w > h;
	if (m->zweispaltig) {
		float innen = w - 3.0f * rand, lw, dw;
		lw = innen * 0.5f;
		if (lw > 64.0f * m->zelle / 2.0f) lw = 64.0f * m->zelle / 2.0f;
		dw = innen - lw;
		if (dw > 60.0f * m->zelle / 2.0f) dw = 60.0f * m->zelle / 2.0f;
		x = (w - (lw + rand + dw)) / 2.0f;
		m->liste.x = x; m->liste.w = lw;
		m->detail.x = x + lw + rand; m->detail.w = dw;
		m->fuss.x = x; m->fuss.w = lw + rand + dw;
	} else {
		breite = w - 2.0f * rand;
		if (breite > 64.0f * m->zelle / 2.0f) breite = 64.0f * m->zelle / 2.0f;
		if (breite < m->zelle) breite = m->zelle;
		x = (w - breite) / 2.0f;
		m->liste.x = x; m->liste.w = breite;
		m->detail.x = x; m->detail.w = breite;
		m->fuss.x = x; m->fuss.w = breite;
	}
	m->spalten = (unsigned)(m->liste.w / (m->zelle / 2.0f));
	m->liste.y = m->detail.y = oben;
	m->liste.h = m->detail.h = unten - oben;
	if (m->liste.h < m->zeileH) m->liste.h = m->zeileH;
	m->sichtbar = (unsigned)(m->liste.h / m->zeileH);
	if (m->sichtbar < 1) m->sichtbar = 1;
}

void SpielwahlKnoepfeLegen(const SpielwahlMasse *m, unsigned n,
                           LayoutRect *aus)
{
	float luft = 0.4f * m->zelle, innen = 0.5f * m->zelle;
	unsigned k;
	for (k = 0; k < n; k++) {
		aus[k].x = m->detail.x + innen;
		aus[k].w = m->detail.w - 2.0f * innen;
		aus[k].h = m->knopfH;
		aus[k].y = m->detail.y + m->detail.h - innen
		         - (float)(k + 1) * m->knopfH - (float)k * luft;
	}
}

LayoutRect SpielwahlEintrag(const SpielwahlMasse *m, float oben,
                            unsigned i, unsigned anzahl)
{
	LayoutRect r = { 0, 0, 0, 0 };
	float y;
	if (i >= anzahl || m->zeileH <= 0.0f) return r;
	y = m->liste.y + ((float)i - oben) * m->zeileH;
	/* Ein Hauch Ueberlapp (Rundung) zaehlt nicht. */
	if (y + m->zeileH <= m->liste.y + 0.01f
	 || y >= m->liste.y + m->liste.h - 0.01f)
		return r;
	r.x = m->liste.x; r.w = m->liste.w; r.h = m->zeileH;
	r.y = y;
	return r;
}

float SpielwahlMax(const SpielwahlMasse *m, unsigned anzahl)
{
	float max;
	if (m->zeileH <= 0.0f) return 0.0f;
	max = (float)anzahl - m->liste.h / m->zeileH;
	return max > 0.0f ? max : 0.0f;
}

int SpielwahlBei(const SpielwahlMasse *m, const SpielwahlListe *l,
                 float x, float y)
{
	unsigned i;
	if (y < m->liste.y || y >= m->liste.y + m->liste.h) return -1;
	for (i = l->oben > 0.0f ? (unsigned)l->oben : 0; i < l->anzahl; i++) {
		LayoutRect r = SpielwahlEintrag(m, l->oben, i, l->anzahl);
		if (r.w <= 0.0f) {
			if ((float)i > l->oben) break;
			continue;
		}
		if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
			return (int)i;
	}
	return -1;
}

/* Ob Zeile i gewaehlt werden kann: keine Ueberschrift. */
static int Waehlbar(const SpielwahlListe *l, unsigned i)
{
	return i < l->anzahl && !(l->kopf && l->kopf[i]);
}

/* Die naechste waehlbare Zeile ab i in Richtung r (+1/-1), sonst die in
   der Gegenrichtung; i selbst, wenn es waehlbar ist. */
static unsigned Naechste(const SpielwahlListe *l, unsigned i, int r)
{
	long k;
	if (l->anzahl == 0) return 0;
	if (i >= l->anzahl) i = l->anzahl - 1;
	for (k = (long)i; k >= 0 && k < (long)l->anzahl; k += r)
		if (Waehlbar(l, (unsigned)k)) return (unsigned)k;
	for (k = (long)i; k >= 0 && k < (long)l->anzahl; k -= r)
		if (Waehlbar(l, (unsigned)k)) return (unsigned)k;
	return i;
}

void SpielwahlSichtbarHalten(SpielwahlListe *l, unsigned sichtbar)
{
	if (l->anzahl == 0) { l->markiert = l->erste = 0; return; }
	if (l->markiert >= l->anzahl) l->markiert = l->anzahl - 1;
	l->markiert = Naechste(l, l->markiert, 1);
	if (sichtbar < 1) sichtbar = 1;
	/* Laeuft die Markierung oben hinaus, kommt die Ueberschrift ueber dem
	   ersten Spiel einer Gruppe mit. Nur dann: steht das markierte Spiel
	   schon oben, weil das Rad gerollt hat, holte jedes Bild die
	   Ueberschrift zurueck, und die Liste rollte nicht (Lew Palm,
	   2026-10-20). */
	if (l->markiert < l->erste) {
		l->erste = l->markiert;
		if (l->erste > 0 && !Waehlbar(l, l->erste - 1)) l->erste--;
	}
	if (l->markiert >= l->erste + sichtbar) l->erste = l->markiert + 1 - sichtbar;
	if (l->anzahl > sichtbar && l->erste > l->anzahl - sichtbar)
		l->erste = l->anzahl - sichtbar;
	if (l->anzahl <= sichtbar) l->erste = 0;
}

float SpielwahlHalten(const SpielwahlMasse *m, const SpielwahlListe *l,
                      float ziel)
{
	float seite = m->zeileH > 0.0f ? m->liste.h / m->zeileH : 1.0f;
	float max = SpielwahlMax(m, l->anzahl), z = ziel;
	unsigned i = l->markiert;
	if (i >= l->anzahl) return ziel;
	if ((float)i < z) {
		z = (float)i;
		if (i > 0 && !Waehlbar(l, i - 1)) z -= 1.0f;
	} else if ((float)(i + 1) > z + seite)
		z = (float)(i + 1) - seite;
	if (z > max) z = max;
	return z < 0.0f ? 0.0f : z;
}

void SpielwahlFolgen(const SpielwahlMasse *m, SpielwahlListe *l, float ziel)
{
	float seite = m->zeileH > 0.0f ? m->liste.h / m->zeileH : 1.0f;
	/* Ganz zu sehen sind die Zeilen von ceil(ziel) bis floor(ziel+seite)-1;
	   ein Hundertstel Rundung zaehlt nicht. */
	unsigned erste = (unsigned)SDL_ceilf(ziel - 0.01f);
	unsigned bis = (unsigned)SDL_floorf(ziel + seite + 0.01f);
	if (l->anzahl == 0) return;
	if (bis > l->anzahl) bis = l->anzahl;
	if (bis <= erste) bis = erste + 1;
	l->erste = erste;
	if (l->markiert < erste) l->markiert = Naechste(l, erste, 1);
	else if (l->markiert >= bis) l->markiert = Naechste(l, bis - 1, -1);
}

void SpielwahlRollen(SpielwahlListe *l, unsigned sichtbar, int rasten)
{
	long e = (long)l->erste - rasten;
	long hoechst = l->anzahl > sichtbar ? (long)(l->anzahl - sichtbar) : 0;
	if (e < 0) e = 0;
	if (e > hoechst) e = hoechst;
	l->erste = (unsigned)e;
	/* Die Markierung bleibt sichtbar, sonst rollte die naechste Taste
	   die Liste dorthin zurueck -- und auf einem Spiel. */
	if (l->markiert < l->erste) l->markiert = Naechste(l, l->erste, 1);
	if (l->markiert >= l->erste + sichtbar)
		l->markiert = Naechste(l, l->erste + sichtbar - 1, -1);
}

/* Der Anfangsbuchstabe ohne Umlaut und ohne Gross/klein -- "Über
   Nedimor" steht unter u. */
static int Anfang(const char *s)
{
	size_t len;
	unsigned cp;
	if (!s || !*s) return 0;
	cp = Utf8Codepoint(s, &len);
	switch (cp) {
	case 0xC4: case 0xE4: return 'a';
	case 0xD6: case 0xF6: return 'o';
	case 0xDC: case 0xFC: return 'u';
	}
	if (cp >= 'A' && cp <= 'Z') return (int)(cp - 'A' + 'a');
	return (int)cp;
}

int SpielwahlTaste(SpielwahlListe *l, unsigned sichtbar, int taste,
                   const char *const *titel)
{
	unsigned seite = sichtbar > 1 ? sichtbar - 1 : 1;
	if (l->anzahl == 0)
		return taste == 27 ? SpielwahlAbbruch : SpielwahlWeiter;
	switch (taste) {
	case '\r': case '5': case ' ':
		return SpielwahlGewaehlt;
	case 27:
		return SpielwahlAbbruch;
	case '8':
		if (l->markiert > 0) {
			unsigned v = Naechste(l, l->markiert - 1, -1);
			if (v < l->markiert) l->markiert = v;
		}
		break;
	case '2':
		if (l->markiert + 1 < l->anzahl) {
			unsigned v = Naechste(l, l->markiert + 1, 1);
			if (v > l->markiert) l->markiert = v;
		}
		break;
	case '9':
		l->markiert = Naechste(l, l->markiert > seite ? l->markiert - seite : 0, -1);
		break;
	case '3':
		l->markiert += seite;
		if (l->markiert >= l->anzahl) l->markiert = l->anzahl - 1;
		l->markiert = Naechste(l, l->markiert, 1);
		break;
	case '7':
		l->markiert = Naechste(l, 0, 1);
		break;
	case '1':
		l->markiert = Naechste(l, l->anzahl - 1, -1);
		break;
	default:
		if (titel && ((taste >= 'a' && taste <= 'z')
		           || (taste >= 'A' && taste <= 'Z'))) {
			int b = taste >= 'A' && taste <= 'Z' ? taste - 'A' + 'a' : taste;
			unsigned k;
			for (k = 1; k <= l->anzahl; k++) {
				unsigned i = (l->markiert + k) % l->anzahl;
				if (Waehlbar(l, i) && Anfang(titel[i]) == b) {
					l->markiert = i;
					break;
				}
			}
		}
		break;
	}
	SpielwahlSichtbarHalten(l, sichtbar);
	return SpielwahlWeiter;
}

void SpielwahlKuerzen(const char *s, unsigned spalten, char *aus,
                      unsigned groesse)
{
	size_t n = Utf8Length(s);
	if (groesse == 0) return;
	if (n <= spalten) {
		snprintf(aus, groesse, "%s", s);
		return;
	}
	if (spalten == 0) { aus[0] = '\0'; return; }
	Utf8CopyChars(aus, groesse, s, spalten - 1);
	if (strlen(aus) + 4 <= groesse)
		strcat(aus, "\xe2\x80\xa6");   /* … */
}

/* ---- Reihenfolge ------------------------------------------------------- */

int SpielwahlEditor;

/* Wo HASCS IV im Netz steht; dahinter das Kuerzel eines Spiels
   (games.json) -- dieselbe Adresse, die nginx auf miauhaus aufloest. */
const char SpielwahlAdresse[] = "<HASCS-IV-Seite>/";

static const char *const GruppenKopf[] = {
	"", "Die gro\xc3\x9f" "en Abenteuer", "Weitere Abenteuer", "Fundst\xc3\xbc" "cke",
};

static const GameCatalog *OrdnenKatalog;

static int NachRang(const void *a, const void *b)
{
	const GameEntry *x = &OrdnenKatalog->games[*(const int *)a];
	const GameEntry *y = &OrdnenKatalog->games[*(const int *)b];
	/* Ohne Rang (0) hinter die eingeteilten, dann nach Titel. */
	unsigned rx = x->rang > 0 ? (unsigned)x->rang : 0xFFFFu;
	unsigned ry = y->rang > 0 ? (unsigned)y->rang : 0xFFFFu;
	if (rx != ry) return rx < ry ? -1 : 1;
	return strcmp(x->title, y->title);
}

unsigned SpielwahlOrdnen(const GameCatalog *c, int editor, int *spiel,
                         const char **kopf, unsigned max)
{
	int idx[MAX_GAMES], n, gruppe, i, k;
	unsigned z = 0;
	for (gruppe = SpielGruppeGross; gruppe <= SpielGruppeFund; gruppe++) {
		n = 0;
		for (i = 0; i < c->count; i++) {
			const GameEntry *e = &c->games[i];
			int g = e->gruppe;
			if (e->unter[0]) continue;
			/* Was games.json nicht einteilt, steht bei den weiteren. */
			if (g < SpielGruppeGross || g > SpielGruppeFund)
				g = SpielGruppeWeitere;
			if (g == gruppe) idx[n++] = i;
		}
		if (n == 0) continue;
		OrdnenKatalog = c;
		qsort(idx, (size_t)n, sizeof idx[0], NachRang);
		if (z < max) { spiel[z] = -1; kopf[z] = GruppenKopf[gruppe]; z++; }
		for (k = 0; k < n; k++) {
			if (z < max) { spiel[z] = idx[k]; kopf[z] = NULL; z++; }
			if (!editor) continue;
			/* Im Editor: was unter diesem steht, darunter. */
			for (i = 0; i < c->count; i++)
				if (c->games[i].unter[0]
				 && strcmp(c->games[i].unter, c->games[idx[k]].dir_name) == 0
				 && z < max) {
					spiel[z] = i; kopf[z] = NULL; z++;
				}
		}
	}
	return z;
}

/* ---- Titelbild ---------------------------------------------------------- */

/* Je Verzeichnis einmal gelesen und gemerkt: die Beschreibung wird bei
   jedem Bild gezeichnet. */
#define VorschauMax MAX_GAMES
static struct {
	char pfad[sizeof ((GameEntry *)0)->prg_path];
	unsigned char *bild;       /* NULL: keins */
} Vorschau[VorschauMax];
static unsigned Vorschauen;

int SpielwahlVorschau(const GameEntry *e, const unsigned char **punkte)
{
	unsigned i;
	unsigned char *b;
	if (!e || !e->prg_path[0]) return 0;
	for (i = 0; i < Vorschauen; i++)
		if (strcmp(Vorschau[i].pfad, e->prg_path) == 0) {
			if (punkte) *punkte = Vorschau[i].bild;
			return Vorschau[i].bild != NULL;
		}
	b = malloc(32000);
	if (b && !TitelbildSuchen(e->prg_path, b)) { free(b); b = NULL; }
	if (Vorschauen < VorschauMax) {
		snprintf(Vorschau[Vorschauen].pfad, sizeof Vorschau[Vorschauen].pfad,
		         "%s", e->prg_path);
		Vorschau[Vorschauen++].bild = b;
	}
	if (punkte) *punkte = b;
	return b != NULL;
}

/* ---- Zeichnen ---------------------------------------------------------- */

typedef struct { Uint8 r, g, b; } SwFarbe;

/* Die Farben der Anzeige (Anzeige.c), damit der erste Schirm aussieht wie
   der Rest -- und unter Kirchners Grafik Papier und Tinte. */
static SwFarbe Papier(void)   { SwFarbe f = { 234, 227, 210 }; if (!NeueGrafik) f.r = f.g = f.b = 255; return f; }
static SwFarbe Tinte(void)    { SwFarbe f = {  40,  33,  28 }; if (!NeueGrafik) f.r = f.g = f.b = 0; return f; }
static SwFarbe Leise(void)    { SwFarbe f = { 118, 104,  90 }; if (!NeueGrafik) f.r = f.g = f.b = 0; return f; }
static SwFarbe KopfLeise(void){ SwFarbe f = { 168, 154, 134 }; if (!NeueGrafik) f.r = f.g = f.b = 255; return f; }
static SwFarbe Blatt(void)    { SwFarbe f = { 244, 239, 226 }; if (!NeueGrafik) f.r = f.g = f.b = 255; return f; }

static void Rechteck(SDL_Renderer *r, LayoutRect q, SwFarbe f)
{
	SDL_FRect d = { q.x, q.y, q.w, q.h };
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, f.r, f.g, f.b, 255);
	SDL_RenderFillRect(r, &d);
}

static void Rahmen(SDL_Renderer *r, LayoutRect q, SwFarbe f)
{
	SDL_FRect d = { q.x, q.y, q.w, q.h };
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, f.r, f.g, f.b, 255);
	SDL_RenderRect(r, &d);
}

static void Text(SDL_Renderer *r, float x, float y, float zh, const char *s,
                 unsigned max, SwFarbe f)
{
	SchriftSetzen(r, x, y, zh, s, max, f.r, f.g, f.b);
}

static void TextMitte(SDL_Renderer *r, LayoutRect q, float y, float zh,
                      const char *s, SwFarbe f)
{
	unsigned platz = (unsigned)(q.w / (zh / 2.0f));
	char k[512];
	SpielwahlKuerzen(s, platz, k, sizeof k);
	Text(r, q.x + (q.w - (float)Utf8Length(k) * zh / 2.0f) / 2.0f, y, zh,
	     k, platz, f);
}

/* In der Schrift der Anzeige (Satz.h), wo sie geladen ist und nicht
   Kirchners Grafik gilt: oben an `oben` in einer Zeile der Hoehe `zeile`,
   gekuerzt auf `max` Pixel. Die Breite zurueck. */
static int Gesetzt(void)
{
	/* Die Spielwahl kommt vor jeder Anzeige, die sonst die Schriften
	   holt (AnzeigeZeichnen); ein zweiter Versuch kostet nichts. */
	static int versucht;
	if (!versucht) { versucht = 1; SatzLaden("schrift"); }
	return NeueGrafik && SatzBereit();
}
static float Satz(SDL_Renderer *r, SatzSchnitt sn, float hoehe, float x,
                  float oben, float zeile, const char *s, float max, SwFarbe f)
{
	char k[512];
	SatzKuerzen(sn, hoehe, s, max, k, sizeof k);
	return SatzSetzen(r, sn, hoehe, x, SatzGrundlinie(oben, zeile, hoehe),
	                  k, f.r, f.g, f.b, 255);
}
static void SatzMitte(SDL_Renderer *r, SatzSchnitt sn, float hoehe,
                      LayoutRect q, float oben, float zeile, const char *s,
                      SwFarbe f)
{
	float b = SatzBreite(sn, hoehe, s);
	if (b > q.w) b = q.w;
	Satz(r, sn, hoehe, q.x + (q.w - b) / 2.0f, oben, zeile, s, q.w, f);
}

/* Was gerade gezeigt wird. Ein Schirm in Fensterpixeln wird bei jedem
   Bild neu gezeichnet, also haelt er seinen Zustand selbst. */
#define SwMax 80
#define SwKnopfMax 6
enum { KnopfSpielen, KnopfUnter, KnopfTipps, KnopfZurueck };
typedef struct {
	LayoutRect r;
	int art, wert;          /* Spielen: die Sprache; Unter: das Spiel */
	char text[96];
} SwKnopf;
static struct {
	const char *ueberschrift;
	unsigned anzahl;
	const char *titel[SwMax];    /* NULL bei einer Ueberschrift */
	const char *kopf[SwMax];     /* der Text einer Ueberschrift */
	unsigned char istKopf[SwMax];
	char unter[SwMax][160];      /* Autor und Jahr */
	int spiel[SwMax];            /* Index im Katalog, -1 */
	SpielwahlListe liste;
	SpielwahlMasse masse;
	const GameCatalog *katalog;  /* NULL: die Liste der Sprachen */
	int druck;                   /* Eintrag unter dem gedrueckten Knopf */
	int druckKnopf;              /* Knopf der Beschreibung, gedrueckt */
	int detailOffen;             /* hochkant: die Beschreibung ist auf */
	int tipps;                   /* die Tipps stehen da */
	SwKnopf knopf[SwKnopfMax];
	unsigned knoepfe;
	LayoutRolle rolle;           /* wo die Liste steht, in Zeilen */
	float gemessenH, gemessenZ;  /* Liste und Zeile, als sie stand */
} Sw;

/* Die Rolle nach den Massen dieses Bildes: ihr Ende, und hat sich das
   Fenster geaendert (oder ist die Liste neu), steht die Markierung
   sofort ganz im Bild. */
static void RolleMessen(void)
{
	SpielwahlMasse *m = &Sw.masse;
	LayoutRolleMax(&Sw.rolle, SpielwahlMax(m, Sw.liste.anzahl));
	if (m->liste.h != Sw.gemessenH || m->zeileH != Sw.gemessenZ) {
		Sw.gemessenH = m->liste.h;
		Sw.gemessenZ = m->zeileH;
		Sw.rolle.ziel = Sw.rolle.von = SpielwahlHalten(m, &Sw.liste, Sw.rolle.ziel);
		SpielwahlFolgen(m, &Sw.liste, Sw.rolle.ziel);
	}
	Sw.liste.oben = LayoutRolleJetzt(&Sw.rolle);
}

/* Die Rolle gleitet: die wartende Engine zeigt so lange im Takt
   (EingabeBis). */
static void RolleGleiten(float ziel)
{
	LayoutRolleZiel(&Sw.rolle, ziel);
	SpielwahlFolgen(&Sw.masse, &Sw.liste, Sw.rolle.ziel);
	AnimationBis((unsigned long)SDL_GetTicks() + LayoutGleitMs + 20);
}

/* Eine Taste oder ein Tippen hat die Markierung bewegt: die Rolle holt
   sie ganz ins Bild. */
static void MarkierungHalten(void)
{
	RolleGleiten(SpielwahlHalten(&Sw.masse, &Sw.liste, Sw.rolle.ziel));
}

static int ListeSichtbar(void);

/* Ein Finger schiebt die Liste Pixel fuer Pixel, wie ein Gespraech. */
static void ListeWischen(float pixel)
{
	if (Sw.masse.zeileH <= 0.0f || !ListeSichtbar()) return;
	LayoutRolleSchieben(&Sw.rolle, pixel / Sw.masse.zeileH);
	SpielwahlFolgen(&Sw.masse, &Sw.liste, Sw.rolle.ziel);
	Sw.liste.oben = LayoutRolleJetzt(&Sw.rolle);
}
static float ListeOben(void)  { return LayoutRolleJetzt(&Sw.rolle); }
static float ListeZeile(void) { return Sw.masse.zeileH; }
static const WischZiel ListeWisch = { ListeWischen, ListeOben, ListeZeile };

/* Wie man waehlt, unten. Mit dem Finger keine Tasten, sondern was er
   tun kann. Ob oben und unten mehr kommt, sagten bis 2026-10-17 zwei
   Dreiecke -- die die beschnittenen Schriften nicht haben, also standen
   dort Fragezeichen; dass die Liste weitergeht, zeigt ihr Anschnitt. */
static const char *Hinweis(void)
{
	if (!Sw.katalog)
		return LayoutFinger()
		       ? "Tippen w\xc3\xa4hlt"
		       : "8/2 w\xc3\xa4hlen \xc2\xb7 Return spielen \xc2\xb7 Esc zur\xc3\xbc" "ck";
	return LayoutFinger()
	       ? "Tippen zeigt ein Spiel \xc2\xb7 Wischen rollt"
	       : "8/2 w\xc3\xa4hlen \xc2\xb7 Return spielen \xc2\xb7 Esc beenden";
}

/* Ob die Beschreibung zu sehen ist: quer immer, hochkant als Seite. */
static int DetailSichtbar(void)
{
	return Sw.katalog && (Sw.masse.zweispaltig || Sw.detailOffen);
}
static int ListeSichtbar(void)
{
	return !Sw.katalog || Sw.masse.zweispaltig || !Sw.detailOffen;
}

static const GameEntry *Markiert(void)
{
	int g;
	if (!Sw.katalog || Sw.liste.markiert >= Sw.anzahl) return NULL;
	g = Sw.spiel[Sw.liste.markiert];
	return g >= 0 ? &Sw.katalog->games[g] : NULL;
}

/* Die Knoepfe der Beschreibung fuer das markierte Spiel, von unten nach
   oben: Spielen (je Sprache einer), das Hinweisspiel, die Tipps, hochkant
   der Weg zurueck. */
static void KnoepfeSetzen(void)
{
	const GameEntry *e = Markiert();
	LayoutRect r[SwKnopfMax];
	int i;
	Sw.knoepfe = 0;
	if (!e || !DetailSichtbar()) return;
#define KNOPF(a, w, ...) do { if (Sw.knoepfe < SwKnopfMax) { \
		SwKnopf *k = &Sw.knopf[Sw.knoepfe++]; k->art = (a); k->wert = (w); \
		snprintf(k->text, sizeof k->text, __VA_ARGS__); } } while (0)
	if (e->num_languages > 1)
		for (i = 0; i < e->num_languages; i++)
			KNOPF(KnopfSpielen, i, "Spielen \xe2\x80\x93 %s",
			      e->languages[i].display_name);
	else
		KNOPF(KnopfSpielen, 0, "Spielen");
	for (i = 0; i < Sw.katalog->count; i++)
		if (strcmp(Sw.katalog->games[i].unter, e->dir_name) == 0)
			KNOPF(KnopfUnter, i, "Hinweisspiel starten");
	if (e->tipps[0])
		KNOPF(KnopfTipps, 0, "%s", Sw.tipps ? "Lösungshinweise verbergen" : "Lösungshinweise zeigen");
	if (!Sw.masse.zweispaltig)
		KNOPF(KnopfZurueck, 0, "Zur\xc3\xbc" "ck zur Liste");
#undef KNOPF
	SpielwahlKnoepfeLegen(&Sw.masse, Sw.knoepfe, r);
	for (i = 0; i < (int)Sw.knoepfe; i++) Sw.knopf[i].r = r[i];
}

static int KnopfBei(float x, float y)
{
	unsigned k;
	for (k = 0; k < Sw.knoepfe; k++) {
		LayoutRect r = Sw.knopf[k].r;
		if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
			return (int)k;
	}
	return -1;
}

/* Text in Zeilen der Breite `max` umbrechen und setzen, ab `y`, bis
   `bis`; die naechste freie Hoehe zurueck. Gemessen in der Schrift der
   Anzeige, ohne sie in Zellen. Wo der Platz endet, endet die letzte
   Zeile auf "…". */
static float Absatz(SDL_Renderer *r, int gesetzt, SatzSchnitt sn, float hoehe,
                    float x, float y, float max, float bis, const char *text,
                    SwFarbe f)
{
	char zeile[512], probe[512];
	const char *p = text;
	float zh = hoehe * 1.25f;
	while (*p) {
		const char *wort = p, *ende = NULL;
		size_t n = 0;
		zeile[0] = 0;
		/* So viele Woerter, wie passen. */
		while (*wort) {
			const char *we = wort;
			float b;
			while (*we == ' ') we++;
			while (*we && *we != ' ') we++;
			if ((size_t)(we - p) >= sizeof probe) break;
			memcpy(probe, p, (size_t)(we - p));
			probe[we - p] = 0;
			b = gesetzt ? SatzBreite(sn, hoehe, probe)
			            : (float)Utf8Length(probe) * hoehe / 2.0f;
			if (b > max && ende) break;
			ende = we;
			snprintf(zeile, sizeof zeile, "%s", probe);
			n = (size_t)(we - p);
			wort = we;
			if (b > max) break;    /* ein Wort, laenger als die Zeile */
		}
		if (!ende) break;
		if (y + 2.0f * zh > bis && *ende) {
			/* Die letzte Zeile, die passt: mit Auslassung. */
			char k[540];
			snprintf(k, sizeof k, "%s\xe2\x80\xa6", zeile);
			if (gesetzt) Satz(r, sn, hoehe, x, y, zh, k, max, f);
			else Text(r, x, y, hoehe, k, (unsigned)(max / (hoehe / 2.0f)), f);
			return y + zh;
		}
		if (gesetzt) Satz(r, sn, hoehe, x, y, zh, zeile, max, f);
		else Text(r, x, y, hoehe, zeile, (unsigned)(max / (hoehe / 2.0f)), f);
		y += zh;
		p += n;
		while (*p == ' ') p++;
		(void)wort;
	}
	return y;
}

static void Zeile(SDL_Renderer *r, int gesetzt, SatzSchnitt sn, float hoehe,
                  float x, float y, float max, const char *s, SwFarbe f)
{
	if (gesetzt) Satz(r, sn, hoehe, x, y, hoehe * 1.2f, s, max, f);
	else {
		char k[512];
		unsigned platz = (unsigned)(max / (hoehe / 2.0f));
		SpielwahlKuerzen(s, platz, k, sizeof k);
		Text(r, x, y, hoehe, k, platz, f);
	}
}

/* Das Titelbild als Textur in Papier und Tinte, fuer das Bild, das gerade
   in der Beschreibung steht. */
static SDL_Texture *VorschauTex;
static const unsigned char *VorschauTexBild;
static SDL_Renderer *VorschauTexR;
static int VorschauTexGrafik = -1;
unsigned long SpielwahlVorschauGezeigt;

static SDL_Texture *VorschauTextur(SDL_Renderer *r, const unsigned char *bild)
{
	SDL_Surface *o;
	unsigned x, y;
	SwFarbe papier = Papier(), tinte = Tinte();
	if (VorschauTex && VorschauTexBild == bild && VorschauTexR == r
	 && VorschauTexGrafik == NeueGrafik)
		return VorschauTex;
	o = SDL_CreateSurface(640, 400, SDL_PIXELFORMAT_RGBA32);
	if (!o) return NULL;
	for (y = 0; y < 400; y++) {
		Uint8 *zeile = (Uint8 *)o->pixels + (size_t)y * o->pitch;
		for (x = 0; x < 640; x++) {
			int ink = (bild[y * 80 + x / 8] >> (7 - x % 8)) & 1;
			SwFarbe f = ink ? tinte : papier;
			zeile[4 * x] = f.r; zeile[4 * x + 1] = f.g;
			zeile[4 * x + 2] = f.b; zeile[4 * x + 3] = 255;
		}
	}
	if (VorschauTex) SDL_DestroyTexture(VorschauTex);
	VorschauTex = SDL_CreateTextureFromSurface(r, o);
	SDL_DestroySurface(o);
	if (!VorschauTex) return NULL;
	/* Verkleinert geglaettet: Kirchners Raster werfen sonst Moire. */
	SDL_SetTextureScaleMode(VorschauTex, SDL_SCALEMODE_LINEAR);
	VorschauTexBild = bild;
	VorschauTexR = r;
	VorschauTexGrafik = NeueGrafik;
	return VorschauTex;
}

/* Das Titelbild oben in der Beschreibung, so breit wie sie und hoechstens
   so hoch, dass darunter Platz fuer den Text bleibt. Die neue Oberkante
   zurueck. */
static float VorschauZeichnen(SDL_Renderer *r, const GameEntry *e, float x,
                              float y, float max, float bis)
{
	const unsigned char *bild = NULL;
	SDL_Texture *t;
	SDL_FRect d;
	float h;
	if (!SpielwahlVorschau(e, &bild) || !bild) return y;
	h = max * 400.0f / 640.0f;
	if (h > 0.42f * (bis - y)) h = 0.42f * (bis - y);
	if (h < 4.0f * Sw.masse.zelle) return y;     /* zu klein, kein Bild */
	t = VorschauTextur(r, bild);
	if (!t) return y;
	d.w = SDL_floorf(h * 640.0f / 400.0f); d.h = SDL_floorf(h);
	d.x = SDL_floorf(x + (max - d.w) / 2.0f); d.y = SDL_floorf(y);
	SDL_RenderTexture(r, t, NULL, &d);
	SpielwahlVorschauGezeigt++;
	return y + h + 0.5f * Sw.masse.zelle;
}

/* Die Beschreibung des markierten Spiels: Titel, Autor und Jahr,
   Etiketten, der Kurztext, die Starthilfe oder die Tipps; unten die
   Knoepfe. */
static void DetailZeichnen(SDL_Renderer *r, int gesetzt)
{
	const GameEntry *e = Markiert();
	const SpielwahlMasse *m = &Sw.masse;
	LayoutRect d = m->detail;
	float z = m->zelle, zk = z * 0.8f, innen = z * 0.6f, x, y, max, bis;
	char zeile[256];
	unsigned k;
	if (!e) return;
	Rechteck(r, d, Blatt());
	Rahmen(r, d, KopfLeise());
	x = d.x + innen; max = d.w - 2.0f * innen; y = d.y + innen;
	bis = Sw.knoepfe ? Sw.knopf[Sw.knoepfe - 1].r.y - 0.4f * z : d.y + d.h;
	if (!Sw.tipps) y = VorschauZeichnen(r, e, x, y, max, bis);

	y = Absatz(r, gesetzt, SatzText, z * 1.2f, x, y, max, bis, e->title, Tinte());
	if (e->author[0] || e->year[0]) {
		snprintf(zeile, sizeof zeile, "%s%s%s", e->author,
		         e->author[0] && e->year[0] ? " \xc2\xb7 " : "", e->year);
		Zeile(r, gesetzt, SatzText, zk, x, y, max, zeile, Leise());
		y += zk * 1.3f;
	}
	if (e->etiketten[0]) {
		Zeile(r, gesetzt, SatzTitel, zk * 0.9f, x, y, max, e->etiketten, Leise());
		y += zk * 1.3f;
	}
	/* Die kurze Adresse, zum Weitergeben (2026-10-20). */
	if (e->kuerzel[0]) {
		snprintf(zeile, sizeof zeile, "%s%s", SpielwahlAdresse, e->kuerzel);
		Zeile(r, gesetzt, SatzText, zk * 0.85f, x, y, max, zeile, Leise());
		y += zk * 1.2f;
	}
	y += 0.4f * z;
	if (Sw.tipps && e->tipps[0]) {
		Zeile(r, gesetzt, SatzTitel, zk, x, y, max, "Lösungshinweise der Autoren", Leise());
		y += zk * 1.3f;
		y = Absatz(r, gesetzt, SatzText, zk, x, y, max, bis, e->tipps, Tinte());
	} else {
		y = Absatz(r, gesetzt, SatzText, zk, x, y, max, bis, e->kurztext, Tinte());
		if (e->hinweise[0] && y + 3.0f * zk < bis) {
			y += 0.4f * z;
			Zeile(r, gesetzt, SatzTitel, zk, x, y, max, "Zum Start", Leise());
			y += zk * 1.3f;
			y = Absatz(r, gesetzt, SatzText, zk * 0.92f, x, y, max, bis,
			           e->hinweise, Tinte());
		}
	}
	for (k = 0; k < Sw.knoepfe; k++) {
		const SwKnopf *kn = &Sw.knopf[k];
		/* Gefuellt nur der eine, der am naechsten liegt: Spielen, in der
		   ersten Sprache. */
		int erster = kn->art == KnopfSpielen && kn->wert == 0;
		SwFarbe vorn = erster ? Papier() : Tinte();
		if (erster) Rechteck(r, kn->r, Tinte());
		else Rahmen(r, kn->r, Tinte());
		if (gesetzt)
			SatzMitte(r, SatzTitel, zk, kn->r, kn->r.y, kn->r.h, kn->text, vorn);
		else
			TextMitte(r, kn->r, kn->r.y + (kn->r.h - zk) / 2.0f, zk, kn->text, vorn);
	}
}

static void ListeZeichnen(SDL_Renderer *r, int gesetzt)
{
	SpielwahlMasse *m = &Sw.masse;
	SpielwahlListe *l = &Sw.liste;
	float z = m->zelle, zk = z * 0.78f, block = z * 1.1f + zk * 1.1f;
	float max = SpielwahlMax(m, l->anzahl);
	unsigned i;
	SDL_Rect clip;
	/* Was ueber den Rand der Liste ragt, schneidet sie ab: eine Zeile
	   halb zu sehen sagt, dass es dort weitergeht. */
	clip.x = (int)SDL_floorf(m->liste.x);
	clip.y = (int)SDL_floorf(m->liste.y + 0.5f);
	clip.w = (int)SDL_ceilf(m->liste.w) + 1;
	clip.h = (int)SDL_floorf(m->liste.y + m->liste.h + 0.5f) - clip.y;
	SDL_SetRenderClipRect(r, &clip);
	for (i = l->oben > 0.0f ? (unsigned)l->oben : 0; i < l->anzahl; i++) {
		LayoutRect e = SpielwahlEintrag(m, l->oben, i, l->anzahl);
		int mark = i == l->markiert;
		if (e.w <= 0.0f) {
			if ((float)i > l->oben) break;
			continue;
		}
		SwFarbe vorn = mark ? Papier() : Tinte();
		SwFarbe leise = mark ? KopfLeise() : Leise();
		float innen = z * 0.5f, oben = e.y + (e.h - block) / 2.0f, rechts = 0.0f;
		const GameEntry *g = Sw.katalog && Sw.spiel[i] >= 0
		                     ? &Sw.katalog->games[Sw.spiel[i]] : NULL;
		if (Sw.istKopf[i]) {
			/* Eine Ueberschrift: in Kapitaelchen, unten eine Linie. */
			LayoutRect linie = { e.x, e.y + e.h - 2.0f, e.w, 2.0f };
			Rechteck(r, linie, Leise());
			if (gesetzt)
				Satz(r, SatzTitel, z, e.x + innen, e.y + e.h - z * 1.6f, z * 1.3f,
				     Sw.kopf[i], e.w - 2.0f * innen, Leise());
			else
				Text(r, e.x + innen, e.y + e.h - z * 1.4f, z, Sw.kopf[i],
				     (unsigned)(e.w / (z / 2.0f)), Leise());
			continue;
		}
		if (mark)
			Rechteck(r, e, Tinte());
		else if (i + 1 < l->anzahl && !Sw.istKopf[i + 1]) {
			LayoutRect linie = { e.x + innen, e.y + e.h - 1.0f,
			                     e.w - 2.0f * innen, 1.0f };
			Rechteck(r, linie, KopfLeise());
		}
		if (g && g->unter[0]) innen += z;      /* ein Unterpunkt, eingerueckt */
		if (!Sw.unter[i][0]) oben = e.y + (e.h - z * 1.1f) / 2.0f;
		if (g && g->einstieg) {
			const char *t = "Hier anfangen";
			if (gesetzt) {
				rechts = SatzBreite(SatzTitel, zk, t);
				SatzSetzen(r, SatzTitel, zk, e.x + e.w - innen - rechts,
				           SatzGrundlinie(oben, z * 1.1f, z), t,
				           leise.r, leise.g, leise.b, 255);
			} else {
				rechts = (float)Utf8Length(t) * zk / 2.0f;
				Text(r, e.x + e.w - innen - rechts, oben, zk, t, 20, leise);
			}
			rechts += z * 0.6f;
		}
		if (gesetzt) {
			Satz(r, SatzText, z, e.x + innen, oben, z * 1.1f,
			     Sw.titel[i] ? Sw.titel[i] : "", e.w - 2.0f * innen - rechts, vorn);
			if (Sw.unter[i][0])
				Satz(r, SatzText, zk, e.x + innen, oben + z * 1.1f, zk * 1.1f,
				     Sw.unter[i], e.w - 2.0f * innen, leise);
		} else {
			Zeile(r, 0, SatzText, z, e.x + innen, oben, e.w - 2.0f * innen - rechts,
			      Sw.titel[i] ? Sw.titel[i] : "", vorn);
			if (Sw.unter[i][0])
				Zeile(r, 0, SatzText, zk, e.x + innen, oben + z * 1.2f,
				      e.w - 2.0f * innen, Sw.unter[i], leise);
		}
	}
	SDL_SetRenderClipRect(r, NULL);
	if (max > 0.0f) {
		/* Wo es weitergeht, ein weicher Schatten an der Kante, und am
		   rechten Rand ein schmaler Balken: so lang wie das Sichtbare im
		   Verhaeltnis zum Ganzen, dort, wo es steht. */
		SwFarbe t = Tinte();
		float seite = m->liste.h / m->zeileH, b = SDL_ceilf(m->zelle * 0.18f);
		LayoutRect balken;
		if (b < 3.0f) b = 3.0f;
		if (l->oben > 0.01f)
			KanteSchattieren(r, m->liste, 0, 0.45f * m->zeileH, t.r, t.g, t.b);
		if (l->oben < max - 0.01f)
			KanteSchattieren(r, m->liste, 1, 0.45f * m->zeileH, t.r, t.g, t.b);
		balken.w = b;
		balken.x = m->liste.x + m->liste.w - b;
		balken.h = m->liste.h * seite / (float)l->anzahl;
		if (balken.h < 2.0f * m->zelle) balken.h = 2.0f * m->zelle;
		balken.y = m->liste.y + (m->liste.h - balken.h) * (l->oben / max);
		Rechteck(r, balken, NeueGrafik ? KopfLeise() : Leise());
	}
}

static void Zeichnen(SDL_Renderer *r, float w, float h)
{
	SpielwahlMasse *m = &Sw.masse;
	float z;
	int gesetzt;

	SpielwahlMessen(m, w, h);
	RolleMessen();
	if (LayoutRolleGleitet(&Sw.rolle))
		AnimationBis((unsigned long)SDL_GetTicks() + 40);
	KnoepfeSetzen();
	z = m->zelle;
	gesetzt = Gesetzt();

	Rechteck(r, (LayoutRect){ 0, 0, w, h }, Papier());
	Rechteck(r, m->kopf, Tinte());
	if (gesetzt) {
		SatzMitte(r, SatzTitel, z * 1.25f, m->kopf, m->kopf.h * 0.1f,
		          m->kopf.h * 0.5f, "HASCS IV", Papier());
		SatzMitte(r, SatzText, z * 0.78f, m->kopf, m->kopf.h * 0.55f,
		          m->kopf.h * 0.35f, Sw.ueberschrift, KopfLeise());
	} else {
		TextMitte(r, m->kopf, m->kopf.h * 0.18f, z * 1.2f, "HASCS IV", Papier());
		TextMitte(r, m->kopf, m->kopf.h * 0.18f + z * 1.3f, z * 0.8f,
		          Sw.ueberschrift, KopfLeise());
	}
	if (ListeSichtbar()) ListeZeichnen(r, gesetzt);
	if (DetailSichtbar()) DetailZeichnen(r, gesetzt);
	if (gesetzt)
		SatzMitte(r, SatzText, z * 0.78f, m->fuss, m->fuss.y, m->fuss.h,
		          Hinweis(), Leise());
	else
		TextMitte(r, m->fuss, m->fuss.y + (m->fuss.h - z * 0.8f) / 2.0f,
		          z * 0.8f, Hinweis(), Leise());
}

/* Fuer Puppet: was die Liste zeigt und wo, in Fensterpixeln wie der
   Abzug -- ein Treiber kann danach klicken. Je Spielzeile Titel,
   Unterzeile und Verzeichnis; die Reihenfolge aller Spiele; die Knoepfe
   der Beschreibung. */
static void (*VorigerZusatz)(FILE *f);
static void ZustandSchreiben(FILE *f)
{
	unsigned i;
	const GameEntry *e = Markiert();
	fprintf(f, "spielwahl=%s\n", Sw.ueberschrift);
	fprintf(f, "spielwahl_anzahl=%u\n", Sw.liste.anzahl);
	fprintf(f, "spielwahl_markiert=%u\n", Sw.liste.markiert);
	fprintf(f, "spielwahl_markiert_schluessel=%s\n", e ? e->dir_name : "");
	fprintf(f, "spielwahl_markiert_titel=%s\n", e ? e->title : "");
	fprintf(f, "spielwahl_erste=%u\n", Sw.liste.erste);
	fprintf(f, "spielwahl_oben=%.3f\n", Sw.liste.oben);
	fprintf(f, "spielwahl_zweispaltig=%d\n", Sw.masse.zweispaltig);
	fprintf(f, "spielwahl_detail=%s\n", DetailSichtbar() && e ? e->dir_name : "");
	fprintf(f, "spielwahl_adresse=%s%s\n", e && e->kuerzel[0] ? SpielwahlAdresse : "",
	        e ? e->kuerzel : "");
	fprintf(f, "spielwahl_reihe=");
	for (i = 0; i < Sw.anzahl; i++)
		if (!Sw.istKopf[i] && Sw.katalog && Sw.spiel[i] >= 0)
			fprintf(f, "%s|", Sw.katalog->games[Sw.spiel[i]].dir_name);
	fprintf(f, "\n");
	fprintf(f, "spielwahl_reihe_titel=");
	for (i = 0; i < Sw.anzahl; i++)
		if (!Sw.istKopf[i] && Sw.katalog && Sw.spiel[i] >= 0)
			fprintf(f, "%s|", Sw.katalog->games[Sw.spiel[i]].title);
	fprintf(f, "\n");
	/* Nur, was ganz zu sehen ist: ein Treiber klickt in die Mitte. */
	if (ListeSichtbar())
		for (i = 0; i < Sw.liste.anzahl; i++) {
			LayoutRect r = SpielwahlEintrag(&Sw.masse, Sw.liste.oben, i,
			                                Sw.liste.anzahl);
			if (r.w <= 0.0f || r.y < Sw.masse.liste.y - 0.5f
			 || r.y + r.h > Sw.masse.liste.y + Sw.masse.liste.h + 0.5f)
				continue;
			if (Sw.istKopf[i]) {
				fprintf(f, "spielwahl_kopf_%u=%s\n", i, Sw.kopf[i]);
				continue;
			}
			fprintf(f, "spielwahl_%u=%.0f,%.0f %.0fx%.0f \"%s\"\n", i,
			        r.x, r.y, r.w, r.h, Sw.titel[i] ? Sw.titel[i] : "");
			fprintf(f, "spielwahl_unter_%u=%s\n", i, Sw.unter[i]);
			if (Sw.katalog && Sw.spiel[i] >= 0)
				fprintf(f, "spielwahl_schluessel_%u=%s\n", i,
				        Sw.katalog->games[Sw.spiel[i]].dir_name);
		}
	for (i = 0; i < Sw.knoepfe; i++)
		fprintf(f, "spielwahl_knopf_%u=%.0f,%.0f %.0fx%.0f \"%s\"\n", i,
		        Sw.knopf[i].r.x, Sw.knopf[i].r.y, Sw.knopf[i].r.w,
		        Sw.knopf[i].r.h, Sw.knopf[i].text);
}
static void Zustand(FILE *f)
{
	if (VorigerZusatz) VorigerZusatz(f);
	ZustandSchreiben(f);
}

void SpielwahlZustand(FILE *f)
{
	ZustandSchreiben(f);
}

/* Eine Liste zeigen, bis gewaehlt oder abgebrochen ist: der Index der
   Zeile, oder -1; ein Knopf der Beschreibung setzt *knopf (sonst -1).
   `start` ist markiert, wenn die Liste aufgeht. */
static int Waehlen(unsigned start, int *knopf)
{
	EingabeTyp e;
	void (*zuvor)(struct SDL_Renderer *, float, float) = VollbildZeichnen;
	int ergebnis = -2;

	*knopf = -1;
	Sw.liste.markiert = start < Sw.liste.anzahl ? start : 0;
	Sw.liste.erste = 0;
	Sw.liste.kopf = Sw.istKopf;
	Sw.druck = Sw.druckKnopf = -1;
	Sw.detailOffen = Sw.tipps = 0;
	VorigerZusatz = PuppetZustandZusatz;
	PuppetZustandZusatz = Zustand;
	VollbildZeichnen = Zeichnen;
	memset(&Sw.rolle, 0, sizeof Sw.rolle);
	Sw.gemessenH = Sw.gemessenZ = 0.0f;
	WischenAnbieten(&ListeWisch);
	{
		/* Die Masse, bevor das erste Bild sie rechnet: die erste Taste
		   kann vorher kommen (Puppet). */
		LayoutTyp l;
		LayoutJetzt(&l);
		SpielwahlMessen(&Sw.masse, l.fensterW, l.fensterH);
		SpielwahlSichtbarHalten(&Sw.liste, Sw.masse.sichtbar);
		RolleMessen();
		KnoepfeSetzen();
	}
	while (ergebnis == -2) {
		unsigned vorher = Sw.liste.markiert;
		Eingabe(&e);
		switch (e.Art) {
		case EingabeTaste:
			/* Hochkant schliesst Zurueck oder Esc die Beschreibung,
			   nicht die Spielwahl. */
			if ((e.Taste == 27 || e.Taste == ZurueckTaste) && Sw.detailOffen
			 && !Sw.masse.zweispaltig) {
				Sw.detailOffen = 0;
				break;
			}
			if (e.Taste == ZurueckTaste) {
				if (!Sw.katalog) ergebnis = -1;
				break;
			}
			switch (SpielwahlTaste(&Sw.liste, Sw.masse.sichtbar, e.Taste,
			                       Sw.titel)) {
			case SpielwahlGewaehlt: ergebnis = (int)Sw.liste.markiert; break;
			case SpielwahlAbbruch:  ergebnis = -1; break;
			default: MarkierungHalten(); break;
			}
			break;
		case EingabeBewegung:
			/* Die Maus zeigt, sie waehlt nicht: quer stuende sonst bei
			   jeder Bewegung ueber die Liste eine andere Beschreibung
			   daneben, und der Weg zum Knopf fuehrte ueber andere Spiele.
			   Nur die Liste der Sprachen folgt ihr. */
			if (!Sw.katalog) {
				int i = SpielwahlBei(&Sw.masse, &Sw.liste, (float)e.x, (float)e.y);
				if (i >= 0 && Waehlbar(&Sw.liste, (unsigned)i))
					Sw.liste.markiert = (unsigned)i;
			}
			break;
		case EingabeDruck:
			if (e.Knopf == EingabeLinks) {
				Sw.druckKnopf = DetailSichtbar()
				                ? KnopfBei((float)e.x, (float)e.y) : -1;
				Sw.druck = ListeSichtbar() && Sw.druckKnopf < 0
				           ? SpielwahlBei(&Sw.masse, &Sw.liste,
				                          (float)e.x, (float)e.y) : -1;
			}
			break;
		case EingabeLos:
			/* Getroffen ist, wo gedrueckt *und* losgelassen wurde. */
			if (e.Knopf == EingabeLinks && Sw.druckKnopf >= 0
			 && KnopfBei((float)e.x, (float)e.y) == Sw.druckKnopf) {
				const SwKnopf *k = &Sw.knopf[Sw.druckKnopf];
				if (k->art == KnopfTipps) Sw.tipps = !Sw.tipps;
				else if (k->art == KnopfZurueck) Sw.detailOffen = 0;
				else { *knopf = Sw.druckKnopf; ergebnis = (int)Sw.liste.markiert; }
			} else if (e.Knopf == EingabeLinks && Sw.druck >= 0
			 && Waehlbar(&Sw.liste, (unsigned)Sw.druck)
			 && SpielwahlBei(&Sw.masse, &Sw.liste, (float)e.x,
			                 (float)e.y) == Sw.druck) {
				Sw.liste.markiert = (unsigned)Sw.druck;
				MarkierungHalten();   /* ein angeschnittener kommt ganz */
				/* Die Sprachen waehlt ein Tippen; ein Spiel zeigt es
				   (hochkant auf seiner Seite), gespielt wird mit dem
				   Knopf. */
				if (!Sw.katalog) ergebnis = Sw.druck;
				else if (!Sw.masse.zweispaltig) Sw.detailOffen = 1;
			}
			Sw.druck = Sw.druckKnopf = -1;
			break;
		case EingabeRad:
			/* Eine Raste eine Zeile, gleitend. */
			if (ListeSichtbar())
				RolleGleiten(Sw.rolle.ziel - (e.Rad > 0 ? 1.0f : -1.0f));
			break;
		case EingabeEnde:
			ergebnis = -1;
			break;
		default:
			break;
		}
		if (Sw.liste.markiert != vorher) Sw.tipps = 0;
		KnoepfeSetzen();
	}
	VollbildZeichnen = zuvor;
	PuppetZustandZusatz = VorigerZusatz;
	WischenAnbieten(NULL);
	return ergebnis;
}

/* Wer aus einem Spiel zurueckkommt, findet es markiert -- nach seinem
   Verzeichnis, nicht nach der Zeile: die Reihenfolge haengt an games.json. */
static char Zuletzt[128];

int SpielwahlZeigen(const GameCatalog *catalog, int *lang_out)
{
	int i, z, knopf;
	if (lang_out) *lang_out = 0;
	for (;;) {
		static int spiel[SwMax];
		static const char *kopf[SwMax];
		unsigned start = 0, n;
		int einstieg = -1;
		memset(&Sw, 0, sizeof Sw);
		Sw.katalog = catalog;
		Sw.ueberschrift = "Ein Spiel w\xc3\xa4hlen";
		n = SpielwahlOrdnen(catalog, SpielwahlEditor, spiel, kopf, SwMax);
		Sw.anzahl = Sw.liste.anzahl = n;
		for (i = 0; i < (int)n; i++) {
			Sw.spiel[i] = spiel[i];
			if (spiel[i] < 0) {
				Sw.istKopf[i] = 1;
				Sw.kopf[i] = kopf[i];
				continue;
			}
			{
				const GameEntry *e = &catalog->games[spiel[i]];
				Sw.titel[i] = e->title;
				snprintf(Sw.unter[i], sizeof Sw.unter[i], "%s%s%s", e->author,
				         e->author[0] && e->year[0] ? " \xc2\xb7 " : "", e->year);
				if (Zuletzt[0] && strcmp(e->dir_name, Zuletzt) == 0)
					start = (unsigned)i;
				if (e->einstieg && einstieg < 0) einstieg = i;
			}
		}
		if (!Zuletzt[0] && einstieg >= 0) start = (unsigned)einstieg;
		z = Waehlen(start, &knopf);
		if (z < 0 || Sw.spiel[z] < 0) return -1;
		snprintf(Zuletzt, sizeof Zuletzt, "%s", catalog->games[Sw.spiel[z]].dir_name);
		if (knopf >= 0) {
			/* Ein Knopf der Beschreibung: Spielen in einer Sprache, oder
			   das Hinweisspiel. */
			const SwKnopf *k = &Sw.knopf[knopf];
			if (k->art == KnopfUnter) {
				snprintf(Zuletzt, sizeof Zuletzt, "%s",
				         catalog->games[k->wert].unter);
				return k->wert;
			}
			if (lang_out) *lang_out = k->wert;
			return Sw.spiel[z];
		}
		{
			int g = Sw.spiel[z];
			if (catalog->games[g].num_languages <= 1 || !lang_out)
				return g;

			/* Die Sprache, in derselben Liste. Esc fuehrt zurueck. */
			{
				const GameEntry *e = &catalog->games[g];
				char frage[160];
				int s;
				memset(&Sw, 0, sizeof Sw);
				snprintf(frage, sizeof frage, "%s \xe2\x80\x93 Sprache", e->title);
				Sw.ueberschrift = frage;
				Sw.anzahl = Sw.liste.anzahl = (unsigned)e->num_languages;
				for (i = 0; i < e->num_languages; i++) {
					Sw.titel[i] = e->languages[i].display_name;
					Sw.spiel[i] = -1;
				}
				s = Waehlen(0, &knopf);
				if (s >= 0) {
					*lang_out = s;
					return g;
				}
			}
		}
	}
}

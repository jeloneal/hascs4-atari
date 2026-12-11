/* Die Karte des Levels -- siehe Karte.h. */
#include "compat.h"
#include <SDL3/SDL.h>
#include "Karte.h"
#include "Global.h"
#include "Graphics.h"
#include "System.h"
#include "Anzeige.h"
#include "Puppet.h"
#include "Satz.h"

/* Die Karte steht seit L4 (PLAN-UI Schritt 7, 2026-10-10) in
   Fensterpixeln ueber der Welt, nicht mehr als Fenster des alten Schirms:
   dort war sie 368 Punkte breit, gleich wie gross das Fenster ist, und
   wurde hochgerechnet. Wo sie steht, sagt LayoutKarte; sie fragt bei
   jedem Bild und jedem Ereignis neu, so folgt sie einem Fenster, dessen
   Groesse sich aendert. */
#define FelderStart 61.0f    /* so viele Felder breit beim Oeffnen */
#define RadFaktor   1.25f    /* je Rastung des Mausrads */
#define ZiehSchwelle 3       /* so weit darf ein Klick wandern */

static int Offen;
static void (*VorigerZusatz)(FILE *f);
static float Zelle, Links, Oben;
static int Gedrueckt, Gezogen;
static float DruckX, DruckY, LetztX, LetztY;
/* Das Kartenrechteck in Fensterpixeln, zuletzt gemessen. */
static LayoutRect R = { 0.0f, 0.0f, 368.0f, 368.0f };
static float WeltKachel = 16.0f;   /* eine Weltkachel in Fensterpixeln */

int KarteOffen(void) { return Offen; }
float KarteZelle(void) { return Zelle; }
float KarteLinks(void) { return Links; }
float KarteOben(void) { return Oben; }

void KarteFenster(float *x, float *y, float *w, float *h)
{
	*x = R.x; *y = R.y; *w = R.w; *h = R.h;
}

KarteKlasse KarteKlasseVon(int xl, int yl)
{
	BITSET s;
	if (xl < 0 || yl < 0 || xl > (int)LevelBreite || yl > (int)LevelHoehe)
		return KarteAussen;
	if (!(LevelKarte & Level[xl][yl].Spezial)) return KarteUnbekannt;
	s = Felder[Level[xl][yl].Feld].Spezial;
	if (FeldLava & s)   return KarteLava;
	if (FeldWasser & s) return KarteWasser;
	if (FeldBegehbar & s)
		return (FeldSumpf & s) ? KarteSumpf : KarteBoden;
	if (FeldDurchsichtig & s) return KarteHindernis;
	return KarteWand;
}

/* Breite und Hoehe des Levels in Feldern: die Koordinaten laufen von 0
   bis einschliesslich LevelBreite. */
static float LevelB(void) { return (float)LevelBreite + 1.0f; }
static float LevelH(void) { return (float)LevelHoehe + 1.0f; }

/* Was die Karte zeigt: das ganze Level, oder das Quadrat der magischen
   Sicht (Quadrat), dessen Koordinaten bei einem zyklischen Level ueber
   die Naht reichen. Ausserhalb ist Hintergrund. */
static int Quadrat, QX, QY, QN;
static float BereichX(void) { return Quadrat ? (float)QX : 0.0f; }
static float BereichY(void) { return Quadrat ? (float)QY : 0.0f; }
static float BereichB(void) { return Quadrat ? (float)QN : LevelB(); }
static float BereichH(void) { return Quadrat ? (float)QN : LevelH(); }

/* Die Klasse einer Zelle der Karte. Im Quadrat steht ausserhalb nichts,
   und ein zyklisches Level setzt sich ueber die Naht fort. */
static KarteKlasse ZellKlasse(int x, int y)
{
	unsigned xl, yl;
	if (!Quadrat) return KarteKlasseVon(x, y);
	if (x < QX || y < QY || x >= QX + QN || y >= QY + QN) return KarteAussen;
	if (!LvlCyclic) return KarteKlasseVon(x, y);
	NormalKoords(x, y, &xl, &yl);
	return KarteKlasseVon((int)xl, (int)yl);
}

/* Wo das Feld (xl, yl) des Levels auf der Karte steht: im Quadrat eines
   zyklischen Levels vielleicht eine Runde weiter. 0, wenn nirgends. */
static int ImBereich(int *x, int *y)
{
	int b = (int)LevelBreite + 1, h = (int)LevelHoehe + 1;
	if (!Quadrat) return 1;
	if (LvlCyclic) {
		while (*x < QX) *x += b;
		while (*x >= QX + QN && *x - b >= QX) *x -= b;
		while (*y < QY) *y += h;
		while (*y >= QY + QN && *y - h >= QY) *y -= h;
	}
	return *x >= QX && *y >= QY && *x < QX + QN && *y < QY + QN;
}

/* So klein, dass das ganze Level ins Fenster passt -- weiter hinaus gibt
   es nichts zu sehen, das Level steht genau einmal da. */
static float ZelleKlein(void)
{
	float a = R.w / BereichB(), b = R.h / BereichH();
	float z = a < b ? a : b;
	return z < 1.0f ? 1.0f : z;
}

/* Naeher heran als eine Weltkachel geht es nicht. */
static float ZelleMax(void)
{
	float k = ZelleKlein(), g = WeltKachel;
	return k > g ? k : g;
}

/* Eine Achse begrenzen: passt das Level hinein, steht es in der Mitte;
   sonst laesst es keinen leeren Rand. */
static float AchseBegrenzen(float start, float von, float felder,
                            float fenster)
{
	float sicht = fenster / Zelle;
	if (felder <= sicht) return von + (felder - sicht) / 2.0f;
	if (start < von) return von;
	if (start > von + felder - sicht) return von + felder - sicht;
	return start;
}

static void Begrenzen(void)
{
	if (Zelle < ZelleKlein()) Zelle = ZelleKlein();
	if (Zelle > ZelleMax()) Zelle = ZelleMax();
	Links = AchseBegrenzen(Links, BereichX(), BereichB(), R.w);
	Oben = AchseBegrenzen(Oben, BereichY(), BereichH(), R.h);
}

/* Wo die Karte jetzt steht. Hat sich das Fenster geaendert, behaelt sie
   die Mitte und den Anteil des Levels, den sie zeigt. */
static void Messen(void)
{
	LayoutTyp l;
	LayoutRect n;
	LayoutJetzt(&l);
	n = LayoutKarte(&l, NULL);
	WeltKachel = l.kachel > 0.0f ? l.kachel
	           : n.w / (float)(l.weltKacheln ? l.weltKacheln : 1);
	if (n.w <= 0.0f || n.h <= 0.0f) return;
	if (n.w != R.w || n.h != R.h) {
		float mx = Links + R.w / Zelle / 2.0f, my = Oben + R.h / Zelle / 2.0f;
		Zelle *= n.w / R.w;
		R = n;
		Links = mx - R.w / Zelle / 2.0f;
		Oben = my - R.h / Zelle / 2.0f;
		Begrenzen();
	}
	R = n;
}

void KarteSchirmZuLevel(float px, float py, float *xl, float *yl)
{
	*xl = Links + (px - R.x) / Zelle;
	*yl = Oben + (py - R.y) / Zelle;
}

void KarteFeldMitte(int xl, int yl, float *px, float *py)
{
	*px = R.x + ((float)xl + 0.5f - Links) * Zelle;
	*py = R.y + ((float)yl + 0.5f - Oben) * Zelle;
}

/* Um den Schirmpunkt (px, py) auf die Zellgroesse z zoomen: was unter ihm
   lag, bleibt dort -- sofern die Begrenzung es zulaesst. */
static void Zoomen(float z, float px, float py)
{
	float xl, yl;
	KarteSchirmZuLevel(px, py, &xl, &yl);
	Zelle = z;
	if (Zelle < ZelleKlein()) Zelle = ZelleKlein();
	if (Zelle > ZelleMax()) Zelle = ZelleMax();
	Links = xl - (px - R.x) / Zelle;
	Oben = yl - (py - R.y) / Zelle;
	Begrenzen();
}

static int ImFenster(float px, float py)
{
	return px >= R.x && py >= R.y && px < R.x + R.w && py < R.y + R.h;
}

/* Farben je Klasse. Wand und Boden liegen weit auseinander, und beide
   weit genug vom Unbekannten, damit eine Wand nicht im Dunkel verschwindet;
   was ausserhalb des Levels liegt, ist noch dunkler als das Unbekannte,
   so sieht man, wo das Level endet. */
static const Uint8 KlassenFarbe[][3] = {
	[KarteUnbekannt] = { 30,  30,  38},
	[KarteWand]      = {118, 108,  98},
	[KarteBoden]     = {228, 218, 192},
	[KarteHindernis] = {146, 166, 112},
	[KarteWasser]    = { 72, 112, 196},
	[KarteLava]      = {218,  82,  36},
	[KarteSumpf]     = {112, 128,  82},
	[KarteAussen]    = { 10,  10,  12},
};
static const Uint8 KantenFarbe[3] = { 52,  46,  40};
static const Uint8 TuerFarbe[3]   = {150,  92,  40};
static const Uint8 LeiterFarbe[3] = {232, 190,  60};
static const Uint8 SpielerFarbe[3] = {214, 36,  36};
static const Uint8 KopfFarbe[3]   = { 24,  22,  20};
static const Uint8 KopfSchrift[3] = {236, 226, 204};
static const Uint8 KopfHilfe[3]   = {150, 140, 124};

static void Farbe(SDL_Renderer *r, const Uint8 f[3])
{
	SDL_SetRenderDrawColor(r, f[0], f[1], f[2], 255);
}

static int Begehbar(KarteKlasse k)
{
	return k != KarteUnbekannt && k != KarteWand && k != KarteAussen;
}

/* Der Kopf in der Schrift der Anzeige (2026-10-17): der Levelname in
   Kapitaelchen, rechts die Bedienung -- mit dem Finger, was er tun kann;
   passt sie nicht, wenigstens wie die Karte zugeht. */
static int KopfGesetzt(SDL_Renderer *r, LayoutRect k)
{
	const char *hilfe = LayoutFinger()
		? "ziehen \xc2\xb7 zwei Finger zoomen \xc2\xb7 tippen schlie\xc3\x9ft"
		: "ziehen \xc2\xb7 Rad zoomt \xc2\xb7 Taste schlie\xc3\x9ft";
	const char *kurz = LayoutFinger() ? "tippen schlie\xc3\x9ft"
	                                  : "Taste schlie\xc3\x9ft";
	float zh = k.h * 0.5f, rand = k.h * 0.4f, gl, hb, nb;
	char name[128];
	if (!NeueGrafik || !SatzBereit() || zh < 6.0f) return 0;
	gl = SatzGrundlinie(k.y, k.h, zh);
	hb = SatzBreite(SatzText, zh * 0.8f, hilfe);
	if (hb > (k.w - 2.0f * rand) * 0.6f) {
		hilfe = kurz;
		hb = SatzBreite(SatzText, zh * 0.8f, hilfe);
	}
	nb = k.w - 3.0f * rand - hb;
	SatzKuerzen(SatzTitel, zh, LevelName, nb, name, sizeof name);
	SatzSetzen(r, SatzTitel, zh, k.x + rand, gl, name,
	           KopfSchrift[0], KopfSchrift[1], KopfSchrift[2], 255);
	if (nb > zh)
		SatzSetzen(r, SatzText, zh * 0.8f, k.x + k.w - rand - hb, gl, hilfe,
		           KopfHilfe[0], KopfHilfe[1], KopfHilfe[2], 255);
	return 1;
}

/* Der Kopf: der Levelname links, die Bedienung rechts, so weit Platz
   ist. */
static void KopfMalen(SDL_Renderer *r, LayoutRect k)
{
	static const char hilfe[] = "ziehen, Rad zoomt, Taste schließt";
	const unsigned zeichen = 33;   /* "ß" sind zwei Byte, ein Zeichen */
	SDL_FRect f;
	float zh = k.h * 0.7f, rand = k.h * 0.4f;
	unsigned spalten, n;
	f.x = k.x; f.y = k.y; f.w = k.w; f.h = k.h;
	Farbe(r, KopfFarbe);
	SDL_RenderFillRect(r, &f);
	if (KopfGesetzt(r, k)) return;
	if (zh < 6.0f) return;
	spalten = (unsigned)((k.w - 2.0f * rand) / (zh / 2.0f));
	n = SchriftSetzen(r, k.x + rand, k.y + (k.h - zh) / 2.0f, zh,
	                  LevelName, spalten, KopfSchrift[0], KopfSchrift[1],
	                  KopfSchrift[2]);
	if (n + 3 + zeichen <= spalten)
		SchriftSetzen(r, k.x + k.w - rand - (float)zeichen * zh / 2.0f,
		              k.y + (k.h - zh) / 2.0f, zh, hilfe, zeichen,
		              KopfHilfe[0], KopfHilfe[1], KopfHilfe[2]);
}

/* Eine Zelle, ihre Kanten auf ganze Pixel gerundet -- sonst bleiben
   zwischen zwei Zellen Fugen stehen. */
static SDL_FRect ZellRect(int x, int y)
{
	SDL_FRect f;
	float l = SDL_roundf(R.x + ((float)x - Links) * Zelle);
	float o = SDL_roundf(R.y + ((float)y - Oben) * Zelle);
	float rr = SDL_roundf(R.x + ((float)x + 1 - Links) * Zelle);
	float u = SDL_roundf(R.y + ((float)y + 1 - Oben) * Zelle);
	f.x = l; f.y = o; f.w = rr - l; f.h = u - o;
	return f;
}

static void KarteMalen(SDL_Renderer *r, const LayoutTyp *l)
{
	SDL_FRect fenster, f;
	LayoutRect kopf;
	SDL_Rect clip;
	int x0, y0, x1, y1, x, y;
	unsigned i;
	float kante, punkt = R.w / 92.0f;

	(void)LayoutKarte(l, &kopf);
	KopfMalen(r, kopf);

	fenster.x = R.x; fenster.y = R.y; fenster.w = R.w; fenster.h = R.h;
	clip.x = (int)SDL_floorf(R.x); clip.y = (int)SDL_floorf(R.y);
	clip.w = (int)SDL_ceilf(R.x + R.w) - clip.x;
	clip.h = (int)SDL_ceilf(R.y + R.h) - clip.y;
	SDL_SetRenderClipRect(r, &clip);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	Farbe(r, KlassenFarbe[KarteAussen]);
	SDL_RenderFillRect(r, &fenster);

	x0 = (int)SDL_floorf(Links); y0 = (int)SDL_floorf(Oben);
	x1 = (int)SDL_ceilf(Links + R.w / Zelle);
	y1 = (int)SDL_ceilf(Oben + R.h / Zelle);
	if (x0 < (int)BereichX()) x0 = (int)BereichX();
	if (y0 < (int)BereichY()) y0 = (int)BereichY();
	if (x1 > (int)(BereichX() + BereichB()) - 1)
		x1 = (int)(BereichX() + BereichB()) - 1;
	if (y1 > (int)(BereichY() + BereichH()) - 1)
		y1 = (int)(BereichY() + BereichH()) - 1;

	for (x = x0; x <= x1; x++)
		for (y = y0; y <= y1; y++) {
			f = ZellRect(x, y);
			Farbe(r, KlassenFarbe[ZellKlasse(x, y)]);
			SDL_RenderFillRect(r, &f);
		}

	/* Wandkanten: wo Begehbares an eine bekannte Wand grenzt, ein dunkler
	   Strich auf der Seite des Begehbaren. Das zeichnet die Raeume nach. */
	kante = Zelle / 6.0f;
	if (kante < 1.0f) kante = 1.0f;
	Farbe(r, KantenFarbe);
	for (x = x0; x <= x1; x++)
		for (y = y0; y <= y1; y++) {
			SDL_FRect z;
			if (!Begehbar(ZellKlasse(x, y))) continue;
			z = ZellRect(x, y);
			if (ZellKlasse(x - 1, y) == KarteWand) {
				f = z; f.w = kante;
				SDL_RenderFillRect(r, &f);
			}
			if (ZellKlasse(x + 1, y) == KarteWand) {
				f = z; f.x = z.x + z.w - kante; f.w = kante;
				SDL_RenderFillRect(r, &f);
			}
			if (ZellKlasse(x, y - 1) == KarteWand) {
				f = z; f.h = kante;
				SDL_RenderFillRect(r, &f);
			}
			if (ZellKlasse(x, y + 1) == KarteWand) {
				f = z; f.y = z.y + z.h - kante; f.h = kante;
				SDL_RenderFillRect(r, &f);
			}
		}

	/* Tueren und Leitern, auf bekannten Feldern. Ein Teleport nicht: den
	   sieht der Spieler im Spiel auch nicht. */
	for (i = 1; i <= AnzahlParameter; i++) {
		const ParameterTyp *p = &Parameter[i];
		const Uint8 *c = NULL;
		float mx, my, g;
		int px = (int)p->x, py = (int)p->y;
		switch (p->Art) {
		case FTuerOffen: case FTuerZu: case FTuerVerschlossen:
			c = TuerFarbe; break;
		case FLeiterBeide: case FLeiterHoch: case FLeiterRunter:
			c = LeiterFarbe; break;
		default: continue;
		}
		if (!ImBereich(&px, &py)
		 || ZellKlasse(px, py) == KarteUnbekannt
		 || ZellKlasse(px, py) == KarteAussen)
			continue;
		KarteFeldMitte(px, py, &mx, &my);
		g = Zelle * 0.6f;
		if (g < punkt / 2.0f) g = punkt / 2.0f;
		f.x = mx - g / 2.0f; f.y = my - g / 2.0f;
		f.w = g; f.h = g;
		Farbe(r, c);
		SDL_RenderFillRect(r, &f);
	}

	/* Der Spieler: ein roter Punkt mit hellem Rand, nie kleiner als ein
	   Zweiundneunzigstel der Karte, damit man ihn auch ganz herausgezoomt
	   findet. */
	{
		float mx, my, g = Zelle, rand = punkt / 4.0f;
		int sx = (int)Spieler.x, sy = (int)Spieler.y;
		static const Uint8 hell[3] = {255, 255, 255};
		if (g < punkt) g = punkt;
		(void)ImBereich(&sx, &sy);
		KarteFeldMitte(sx, sy, &mx, &my);
		f.x = mx - g / 2.0f - rand; f.y = my - g / 2.0f - rand;
		f.w = g + 2.0f * rand; f.h = g + 2.0f * rand;
		Farbe(r, hell);
		SDL_RenderFillRect(r, &f);
		f.x = mx - g / 2.0f; f.y = my - g / 2.0f;
		f.w = g; f.h = g;
		Farbe(r, SpielerFarbe);
		SDL_RenderFillRect(r, &f);
	}
	SDL_SetRenderClipRect(r, NULL);
}

static void Ueberlagerung(SDL_Renderer *r, const LayoutTyp *l)
{
	if (!Offen) return;
	Messen();
	KarteMalen(r, l);
}

/* Was der Puppet ueber die offene Karte meldet: wo sie steht, in den
   Fensterpixeln, in denen seine CLICK, DRAG und WHEEL dann gemeint sind,
   und wie gross ein Feld ist. */
static void Zustand(FILE *f)
{
	if (VorigerZusatz) VorigerZusatz(f);
	fprintf(f, "karte=%.0f,%.0f %.0fx%.0f\n", R.x, R.y, R.w, R.h);
	fprintf(f, "karte_zelle=%.2f\n", Zelle);
	fprintf(f, "karte_zelle_max=%.2f\n", ZelleMax());
	fprintf(f, "karte_links=%.2f\nkarte_oben=%.2f\n", Links, Oben);
}

/* Sie oeffnet kein Fenster im alten Schirm mehr: sie malt ueber die
   Welt, und darunter bleibt alles, wie es war. */
void KarteOeffnen(void)
{
	Messen();
	Zelle = R.w / FelderStart;
	Begrenzen();
	/* Der Spieler in der Mitte, soweit die Begrenzung es zulaesst. */
	Links = (float)Spieler.x + 0.5f - R.w / Zelle / 2.0f;
	Oben = (float)Spieler.y + 0.5f - R.h / Zelle / 2.0f;
	Begrenzen();
	Gedrueckt = Gezogen = 0;
	if (!Offen) {
		VorigerZusatz = PuppetZustandZusatz;
		PuppetZustandZusatz = Zustand;
	}
	Offen = 1;
	WeltUeberlagerung = Ueberlagerung;
	ZiehenMitTaste(1);           /* Ziehen verschiebt die Karte */
}

void KarteSchliessen(void)
{
	if (Offen) PuppetZustandZusatz = VorigerZusatz;
	Offen = 0;
	Quadrat = 0;
	Gedrueckt = 0;
	WeltUeberlagerung = NULL;
	ZiehenMitTaste(0);
}

int KarteEreignis(const EingabeTyp *e)
{
	float vx, vy;
	Messen();
	vx = R.w / 4.0f; vy = R.h / 4.0f;
	switch (e->Art) {
	case EingabeTaste:
		switch (e->Taste) {
		case '4': Links -= vx / Zelle; break;
		case '6': Links += vx / Zelle; break;
		case '8': Oben -= vy / Zelle; break;
		case '2': Oben += vy / Zelle; break;
		case '7': Links -= vx / Zelle; Oben -= vy / Zelle; break;
		case '9': Links += vx / Zelle; Oben -= vy / Zelle; break;
		case '1': Links -= vx / Zelle; Oben += vy / Zelle; break;
		case '3': Links += vx / Zelle; Oben += vy / Zelle; break;
		case '+': case '=':   /* = ist + ohne Umschalt */
			Zoomen(Zelle * RadFaktor, R.x + R.w / 2.0f, R.y + R.h / 2.0f);
			return 1;
		case '-':
			Zoomen(Zelle / RadFaktor, R.x + R.w / 2.0f, R.y + R.h / 2.0f);
			return 1;
		default:
			return 0;   /* jede andere Taste schliesst */
		}
		Begrenzen();
		return 1;
	case EingabeDruck:
		if (e->Knopf != EingabeLinks) return 0;
		if (!ImFenster((float)e->x, (float)e->y)) return 0;
		Gedrueckt = 1; Gezogen = 0;
		DruckX = LetztX = (float)e->x;
		DruckY = LetztY = (float)e->y;
		return 1;
	case EingabeBewegung:
		if (!Gedrueckt) return 1;
		if (!Gezogen
		 && SDL_fabsf((float)e->x - DruckX) < ZiehSchwelle
		 && SDL_fabsf((float)e->y - DruckY) < ZiehSchwelle)
			return 1;
		Gezogen = 1;
		Links -= ((float)e->x - LetztX) / Zelle;
		Oben -= ((float)e->y - LetztY) / Zelle;
		LetztX = (float)e->x; LetztY = (float)e->y;
		Begrenzen();
		return 1;
	case EingabeLos:
		if (e->Knopf != EingabeLinks || !Gedrueckt) return 1;
		Gedrueckt = 0;
		if (Gezogen) {
			Links -= ((float)e->x - LetztX) / Zelle;
			Oben -= ((float)e->y - LetztY) / Zelle;
			Begrenzen();
			return 1;
		}
		return 0;           /* ein Klick ohne Ziehen schliesst */
	case EingabeRad: {
		float px = (float)e->x, py = (float)e->y;
		if (!ImFenster(px, py)) {
			px = R.x + R.w / 2.0f;
			py = R.y + R.h / 2.0f;
		}
		Zoomen(Zelle * SDL_powf(RadFaktor, e->Rad), px, py);
		return 1;
	}
	case EingabeEnde:
		return 0;
	default:
		return 1;
	}
}

void KarteZeigen(void)
{
	EingabeTyp e;
	KarteOeffnen();
	do
		Eingabe(&e);
	while (KarteEreignis(&e));
	KarteSchliessen();
}


unsigned KarteQuadrateGezeigt;

/* Ganz hinausgezoomt, so steht das ganze Quadrat da -- die magische Sicht
   ist ein Blick, kein Ausschnitt, den man erst suchen muss. */
void KarteQuadratOeffnen(int x0, int y0, unsigned n)
{
	if (n == 0) n = 1;
	KarteOeffnen();
	Quadrat = 1; QX = x0; QY = y0; QN = (int)n;
	Zelle = 0.0f;
	Links = (float)x0; Oben = (float)y0;
	Begrenzen();
}

void KarteQuadratZeigen(int x0, int y0, unsigned n)
{
	EingabeTyp e;
	KarteQuadrateGezeigt++;
	KarteQuadratOeffnen(x0, y0, n);
	do
		Eingabe(&e);
	while (KarteEreignis(&e));
	KarteSchliessen();
}

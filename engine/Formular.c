/* Formulare -- siehe Formular.h */
#include <stdio.h>
#include <string.h>
#include "Formular.h"

float (*FormTextBreite)(int titel, float hoehe, const char *text);

int FormularObenFuer(int eintrag, int spalten, int sicht, int zeilen, int oben)
{
	int zeile = spalten > 0 ? eintrag / spalten : eintrag;
	if (sicht < 1) sicht = 1;
	if (zeile < oben) oben = zeile;
	if (zeile >= oben + sicht) oben = zeile - sicht + 1;
	if (oben > zeilen - sicht) oben = zeilen - sicht;
	return oben < 0 ? 0 : oben;
}

static FormularTyp Aktuell;
static int Da;

void FormularZeigen(const FormularTyp *f)
{
	if (!f) { Da = 0; return; }
	Aktuell = *f;
	if (Aktuell.n > FormMax) Aktuell.n = FormMax;
	Da = 1;
}

void FormularWeg(void) { Da = 0; }

const FormularTyp *FormularJetzt(void) { return Da ? &Aktuell : NULL; }

static int HatRechts(const FormularTyp *f)
{
	int i;
	for (i = 0; f && i < f->n; i++) if (f->e[i].seite == 2) return 1;
	return 0;
}

static FormMasse MasseFuer(const LayoutTyp *l, const FormularTyp *f, float u, int spalten,
                           int voll)
{
	FormMasse m;
	float ppp = LayoutPixelProPunkt();
	int finger = LayoutFinger();
	float platz = voll ? l->fensterW : l->welt.w;
	memset(&m, 0, sizeof m);
	int rechts = HatRechts(f);
	m.tipp = ppp > 0.0f ? (finger ? 44.0f : 24.0f) * ppp : 0.0f;
	if (m.tipp < 1.3f * u) m.tipp = 1.3f * u;
	m.rand = u;                               /* Rahmen samt Luft */
	/* Mit einer rechten Seite (die Beschreibung im Rucksack) breiter:
	   wo das passt, stehen beide nebeneinander. */
	m.breite = (rechts ? 32.0f : spalten > 2 ? 36.0f : spalten > 1 ? 26.0f : 18.0f) * u;
	if (m.breite > platz - u) m.breite = platz - u;   /* ein halber Rand je Seite */
	if (m.breite < 10.0f * u) m.breite = 10.0f * u;
	m.spalten = spalten;
	m.nebeneinander = rechts && m.breite >= 22.0f * u;
	m.voll = voll;
	m.u = u;
	return m;
}

/* Die kleinste Schrift eines Formulars ist 0,66 Zeilen (FormFrage). */
#define FormKleinsteSchrift 0.66f

/* Ob es so hineinpasst: in die Welt, oder voll in die Seite. */
static int Passt(const LayoutTyp *l, const FormularTyp *f, FormMasse m)
{
	return FormularLegen(f, m, NULL) <= (m.voll ? l->fensterH : l->welt.h);
}

/* Spalten, dann kleiner bis `unten`, auf einer Buehne. */
static FormMasse Einpassen(const LayoutTyp *l, const FormularTyp *f, float u, float unten,
                           int voll)
{
	FormMasse m = MasseFuer(l, f, u, 1, voll);
	int i, wahlen = 0, s;
	if (Passt(l, f, m)) return m;
	/* Listen zum Waehlen zuerst in Spalten, wo die Breite es hergibt;
	   erst dann werden Schrift und Luft kleiner -- die Tippziele nie. */
	for (i = 0; i < f->n; i++) wahlen += f->e[i].art == FormWahl;
	for (s = 2; s <= 3 && wahlen >= 2 * s - 1; s++) {
		FormMasse n = MasseFuer(l, f, u, s, voll);
		if (n.breite < (voll ? 8.0f : 10.0f) * u * (float)s) break;
		m = n;
		if (Passt(l, f, m)) return m;
	}
	while (m.u > unten && !Passt(l, f, m)) {
		float k = m.u * 0.92f;
		m = MasseFuer(l, f, k > unten ? k : unten, m.spalten, voll);
	}
	return m;
}

/* ---- Liste und Detail (FormularTyp.bereiche) ------------------------ */

static float Element(const FormElement *e, FormMasse m, float x, float y,
                     float w, int spalte, FormPlatz *p);

/* Wie breit ein Text gesetzt ist; ohne Anzeige geschaetzt. */
static float Breite(int titel, float hoehe, const char *t)
{
	if (FormTextBreite) return FormTextBreite(titel, hoehe, t);
	return (float)strlen(t) * hoehe * 0.5f;
}

/* Gehoert ein Element zum Kopf, zur Liste oder zum Detail? */
static int IstKopf(const FormElement *e)  { return e->art == FormKopf; }
static int IstListe(const FormElement *e) { return e->art == FormWahl && e->seite == 1; }

/* Was das Detail an Breite braucht, und was die Knoepfe nebeneinander. */
static float DetailBedarf(const FormularTyp *f, float u, float tipp, float *knoepfe)
{
	float b = 0.0f, w;
	int i;
	*knoepfe = 0.0f;
	for (i = 0; i < f->n; i++) {
		const FormElement *e = &f->e[i];
		if (IstKopf(e) || IstListe(e)) continue;
		switch (e->art) {
		case FormZeile:
			w = Breite(0, 0.68f * u, e->text) + (e->bild >= 0 ? 2.0f * u : 0.0f);
			if (e->text2[0]) w += 1.5f * u + Breite(0, 0.68f * u, e->text2);
			break;
		case FormFrage:
			w = Breite(0, 0.66f * u, e->text);
			break;
		case FormKnoepfe: {
			float a = Breite(1, 0.72f * u, e->text), c = Breite(1, 0.72f * u, e->text2);
			float k = (a > c ? a : c) + 1.6f * u;
			if (k < tipp) k = tipp;
			*knoepfe = 2.0f * k + 0.4f * u;
			w = k;
			break;
		}
		case FormKnopf:
			w = Breite(1, 0.72f * u, e->text) + 1.6f * u;
			break;
		default:
			w = 0.0f;
		}
		if (w > b) b = w;
	}
	return b;
}

/* Wie hoch das Detail in dieser Breite wird. */
static float DetailHoehe(const FormularTyp *f, FormMasse m, float breite)
{
	float h = 0.0f;
	int i, vor = -1;
	for (i = 0; i < f->n; i++) {
		const FormElement *e = &f->e[i];
		FormPlatz p;
		if (IstKopf(e) || IstListe(e)) continue;
		if (vor >= 0 && f->e[vor].art != e->art) h += 0.25f * m.u;
		if (e->art == FormKnoepfe && m.knoepfeUntereinander)
			h += 2.0f * m.tipp + 0.25f * m.u;
		else
			h += Element(e, m, 0.0f, 0.0f, breite, -1, &p);
		vor = i;
	}
	return h;
}

/* Wie hoch ein Detail von f->detailFest Zeilen hoechstens wird: Name mit
   Bild, Art, Werte mit Zahl, und die Knoepfe. */
static float DetailFestHoehe(const FormularTyp *f, FormMasse m)
{
	static FormularTyp s;
	FormElement *e;
	int i;
	memset(&s, 0, sizeof s);
	for (i = 0; i < f->detailFest && s.n < FormMax - 1; i++) {
		e = &s.e[s.n++];
		e->art = i == 1 ? FormFrage : FormZeile;
		e->seite = 2;
		e->bild = i == 0 ? 0 : -1;
		snprintf(e->text, sizeof e->text, "Xg");
		if (i >= 2) snprintf(e->text2, sizeof e->text2, "0");
	}
	e = &s.e[s.n++];
	e->art = FormKnoepfe;
	e->bild = -1;
	snprintf(e->text, sizeof e->text, "X");
	snprintf(e->text2, sizeof e->text2, "X");
	return DetailHoehe(&s, m, m.detailB);
}

/* Die Masse eines Formulars mit Liste und Detail (Lew Palm, 2026-10-17,
   der Rucksack): die Schrift fest, die Spalten gemessen, hoechstens vier;
   breiter als hoch das Detail rechts, sonst darunter; was nicht passt,
   scrollt. Ein Finger hat die ganze Seite, eine Maus die Welt. */
static FormMasse MasseBereiche(const LayoutTyp *l, const FormularTyp *f, float u)
{
	FormMasse m;
	float ppp = LayoutPixelProPunkt(), W, H, deckel, innen, knoepfe, lw, lh, bild;
	float zeileH, kopfH = 1.6f * u, luft = 0.4f * u, dh;
	int n = 0, i, k, kmax, zeilenMax;
	m = MasseFuer(l, f, u, 1, LayoutFinger());
	m.voll = LayoutFinger() || l->welt.h <= 0.0f;
	W = m.voll ? l->fensterW : l->welt.w;
	H = m.voll ? l->fensterH : l->welt.h;
	/* Nicht groesser als ein Blatt: auf 4K ein Rucksack, kein Plakat. */
	deckel = ppp > 0.0f ? 1000.0f * ppp : W;
	innen = (W - u < deckel ? W - u : deckel) - 2.0f * m.rand;
	zeileH = m.tipp;
	bild = zeileH * 0.8f < 1.6f * u ? zeileH * 0.8f : 1.6f * u;
	/* Die Spalte: so breit wie der laengste Name, mit Bild und Luft. */
	m.spalteB = 0.0f;
	for (i = 0; i < f->n; i++)
		if (IstListe(&f->e[i])) {
			float w = 0.3f * u + (f->e[i].bild >= 0 ? bild + 0.5f * u : 0.0f)
			        + Breite(0, 0.72f * u, f->e[i].text) + 0.6f * u;
			if (w > m.spalteB) m.spalteB = w;
			n++;
		}
	if (m.spalteB < 6.0f * u) m.spalteB = 6.0f * u;
	m.detailB = DetailBedarf(f, u, m.tipp, &knoepfe) + 0.2f * u;
	if (m.detailB < 12.0f * u) m.detailB = 12.0f * u;
	m.breit = W >= H;
	/* Fest: so breit, wie ein Detail daneben hoechstens wird -- nicht
	   nach dem Gewaehlten, sonst wanderten Liste und Fenster. */
	if (m.breit && f->detailFest > 0) m.detailB = 0.45f * innen;
	if (m.breit) {
		if (m.detailB > 0.45f * innen) m.detailB = 0.45f * innen;
		lw = innen - m.detailB - u;
	} else {
		m.detailB = innen;
		lw = innen;
	}
	if (m.spalteB > lw) m.spalteB = lw;          /* ein Name wird gekuerzt */
	m.knoepfeUntereinander = knoepfe > m.detailB;
	dh = DetailHoehe(f, m, m.detailB);
	m.detailH = 0.0f;
	if (f->detailFest > 0) {
		float fest = DetailFestHoehe(f, m);
		if (fest > dh) dh = fest;
		m.detailH = dh;
	}
	lh = H - u - 2.0f * m.rand - kopfH - luft - (m.breit ? 0.0f : dh + luft);
	/* Daneben nie hoeher als die Liste sein darf: das feste Detail ist
	   ein Vorrat, keine Seite mehr. */
	if (m.breit && m.detailH > lh) m.detailH = lh > 0.0f ? lh : 0.0f;
	zeilenMax = (int)(lh / zeileH);
	if (zeilenMax < 1) zeilenMax = 1;
	kmax = (int)(lw / m.spalteB);
	if (kmax > 4) kmax = 4;
	if (kmax > n) kmax = n;
	if (kmax < 1) kmax = 1;
	/* So wenige Spalten wie moeglich, solange alles hineinpasst. */
	for (k = 1; k < kmax && (n + k - 1) / k > zeilenMax; k++) ;
	m.spalten = k;
	m.zeilen = n > 0 ? (n + k - 1) / k : 0;
	m.sicht = m.zeilen < zeilenMax ? m.zeilen : zeilenMax;
	m.breite = 2.0f * m.rand + (m.breit
	         ? (float)k * m.spalteB + u + m.detailB
	         : ((float)k * m.spalteB > m.detailB ? innen : m.detailB));
	if (!m.breit) {
		/* Hoch: Liste und Detail ueber die ganze Breite, die Spalten
		   teilen sie -- eine Markierung bis an den Rand. */
		m.detailB = m.breite - 2.0f * m.rand;
		m.spalteB = m.detailB / (float)k;
	}
	return m;
}

FormMasse FormularMasse(const LayoutTyp *l)
{
	const FormularTyp *f = FormularJetzt();
	float u = LayoutAnzeigeZeile(l), unten;
	FormMasse m;
	if (u <= 0.0f) u = 16.0f;
	/* Mit dem Finger eine Spur groesser als eine Zeile der Anzeige: am
	   Handy ist die Anzeige an ihrem Mindestmass, und ein Fenster ist,
	   worauf man gerade schaut (Lew Palm, 2026-10-17: "ein bisschen
	   groesser"). */
	if (LayoutFinger()) u *= 1.2f;
	if (!f || l->welt.h <= 0.0f) return MasseFuer(l, f, u, 1, 0);
	/* Nie unter eine lesbare Schrift; ohne Mass (Tests in Pixeln) wie
	   bisher bis 40 %. */
	{
		float ppp = LayoutPixelProPunkt();
		unten = ppp > 0.0f ? (LayoutFinger() ? 12.0f : 11.0f) * ppp / FormKleinsteSchrift
		                   : u * 0.4f;
		if (unten > u) unten = u;
	}
	if (f->bereiche) {
		if (u < unten / 0.72f * FormKleinsteSchrift) u = unten / 0.72f * FormKleinsteSchrift;
		return MasseBereiche(l, f, u);
	}
	m = Einpassen(l, f, u, unten, 0);
	/* Die Seite ist hoeher (hoch: ohne die Anzeige darunter) oder
	   breiter (quer: ohne die Anzeige daneben, Platz fuer Spalten). */
	if (!Passt(l, f, m))
		m = Einpassen(l, f, u, unten, 1);
	return m;
}

static LayoutRect Rechteck(float x, float y, float w, float h)
{
	LayoutRect r;
	r.x = x; r.y = y; r.w = w; r.h = h;
	return r;
}

/* Ein Element an (x, y), w breit: seine Hoehe. `spalte` ist bei einer
   Wahl in zwei Spalten die Spalte (0, 1), sonst -1. */
static float Element(const FormElement *e, FormMasse m, float x, float y,
                     float w, int spalte, FormPlatz *p)
{
	float u = m.u, h;
	memset(p, 0, sizeof *p);
	p->schrift = 0.72f * u;
	switch (e->art) {
	case FormKopf:    h = 1.6f * u; p->schrift = 1.0f * u; break;
	case FormInfo:    h = 1.3f * u; break;
	case FormZeile:   h = 1.15f * u; p->schrift = 0.68f * u; break;
	case FormFrage:   h = 1.2f * u; p->schrift = 0.66f * u; break;
	case FormAbstand: h = 0.6f * u; break;
	case FormKnopf:
	case FormKnoepfe: h = m.tipp > 1.6f * u ? m.tipp : 1.6f * u; break;
	case FormFeld:    h = 1.0f * u + m.tipp; break;
	default:          h = m.tipp; break;
	}
	if (spalte >= 0) { w /= (float)m.spalten; x += (float)spalte * w; }
	p->zeile = Rechteck(x, y, w, h);
	if (e->art == FormWert) {
		/* Name ... [-] Wert [+]: die Knoepfe quadratisch, so gross
		   wie ein Tippziel, rechts. */
		float k = m.tipp, wert = 2.2f * u;
		p->ziel[1] = Rechteck(x + w - k, y, k, h);
		p->ziel[0] = Rechteck(p->ziel[1].x - wert - k, y, k, h);
	} else if (e->art == FormWahl || e->art == FormKnopf) {
		p->ziel[0] = p->zeile;
	} else if (e->art == FormFeld) {
		p->ziel[0] = Rechteck(x, y + 1.0f * u, w, m.tipp);
	} else if (e->art == FormPaar || e->art == FormKnoepfe) {
		float luft = e->art == FormKnoepfe ? 0.4f * u : 0.0f;
		p->ziel[0] = Rechteck(x, y, (w - luft) / 2.0f, h);
		p->ziel[1] = Rechteck(x + (w + luft) / 2.0f, y, (w - luft) / 2.0f, h);
	}
	if (e->bild >= 0 && (e->art == FormWahl || e->art == FormZeile)) {
		float b = h * 0.8f;
		if (b > 1.6f * u) b = 1.6f * u;
		p->bild = Rechteck(x + 0.3f * u, y + (h - b) / 2.0f, b, b);
	}
	return h;
}

int FormularListe(const FormularTyp *f, FormMasse m, LayoutRect *liste,
                  int *mehrOben, int *mehrUnten)
{
	int oben;
	if (!f || !f->bereiche) return 0;
	oben = f->oben;
	if (oben > m.zeilen - m.sicht) oben = m.zeilen - m.sicht;
	if (oben < 0) oben = 0;
	liste->x = m.rand;
	liste->y = m.rand + 1.6f * m.u + 0.4f * m.u;
	liste->w = (float)m.spalten * m.spalteB;
	liste->h = (float)m.sicht * m.tipp;
	*mehrOben = oben > 0;
	*mehrUnten = oben + m.sicht < m.zeilen;
	return 1;
}

static float LegenBereiche(const FormularTyp *f, FormMasse m, FormPlatz *platz)
{
	float u = m.u, kopfH = 1.6f * u, luft = 0.4f * u, innen = m.breite - 2.0f * m.rand;
	float listeY = m.rand + kopfH + luft, dx, dy, ende;
	int i, li = 0, oben, vor = -1;
	FormPlatz p;
	oben = f->oben;
	if (oben > m.zeilen - m.sicht) oben = m.zeilen - m.sicht;
	if (oben < 0) oben = 0;
	ende = listeY + (float)m.sicht * m.tipp;
	if (m.breit) { dx = m.rand + (float)m.spalten * m.spalteB + u; dy = listeY; }
	else         { dx = m.rand; dy = ende + luft; }
	for (i = 0; i < f->n && i < FormMax; i++) {
		const FormElement *e = &f->e[i];
		memset(&p, 0, sizeof p);
		if (IstKopf(e)) {
			Element(e, m, m.rand, m.rand, innen, -1, &p);
		} else if (IstListe(e)) {
			int zeile = li / m.spalten, spalte = li % m.spalten;
			li++;
			if (zeile >= oben && zeile < oben + m.sicht)
				Element(e, m, m.rand + (float)spalte * m.spalteB,
				        listeY + (float)(zeile - oben) * m.tipp, m.spalteB, -1, &p);
			/* sonst weggescrollt: kein Platz, kein Ziel */
		} else {
			if (vor >= 0 && f->e[vor].art != e->art) dy += 0.25f * u;
			if (e->art == FormKnoepfe && m.knoepfeUntereinander) {
				p.schrift = 0.72f * u;
				p.ziel[0].x = p.ziel[1].x = dx;
				p.ziel[0].w = p.ziel[1].w = m.detailB;
				p.ziel[0].h = p.ziel[1].h = m.tipp;
				p.ziel[0].y = dy;
				p.ziel[1].y = dy + m.tipp + 0.25f * u;
				p.zeile = p.ziel[0];
				p.zeile.h = 2.0f * m.tipp + 0.25f * u;
				dy += p.zeile.h;
			} else
				dy += Element(e, m, dx, dy, m.detailB, -1, &p);
			vor = i;
		}
		if (platz) platz[i] = p;
	}
	/* Das Fenster so hoch wie sein festes Detail: sonst wuerde es mit
	   einem kuerzeren niedriger und rutschte, mittig gestellt, unter dem
	   Finger weg. */
	if (m.detailH > 0.0f) {
		float fest = (m.breit ? listeY : ende + luft) + m.detailH;
		if (fest > dy) dy = fest;
	}
	return (dy > ende ? dy : ende) + m.rand;
}

float FormularLegen(const FormularTyp *f, FormMasse m, FormPlatz *platz)
{
	float innen = m.breite - 2.0f * m.rand, u = m.u;
	float sb = m.nebeneinander ? (innen - u) / 2.0f : innen;
	float y = m.rand, ys[3];
	int i, seite, vorSeite = 0, lauf = 0;
	if (!f) return 0.0f;
	if (f->bereiche) return LegenBereiche(f, m, platz);
	ys[0] = ys[1] = ys[2] = y;
	for (i = 0; i < f->n && i < FormMax; i++) {
		const FormElement *e = &f->e[i];
		FormPlatz p;
		float x, w, h, *py;
		int spalte = -1, weiter = 1;
		seite = m.nebeneinander ? e->seite : 0;
		/* Eine Folge von Seiten beginnt, wo die volle Breite endet, und
		   die volle Breite geht unter der laengeren Seite weiter. */
		if (seite != 0 && vorSeite == 0) ys[1] = ys[2] = y;
		if (seite == 0 && vorSeite != 0) y = ys[1] > ys[2] ? ys[1] : ys[2];
		vorSeite = seite;
		x = m.rand + (seite == 2 ? sb + u : 0.0f);
		w = seite == 0 ? innen : sb;
		py = seite == 0 ? &y : &ys[seite];
		if (e->art == FormWahl && m.spalten > 1) {
			/* In Spalten: von links nach rechts im Wechsel, eine
			   Zeile hoch, bis die Folge endet. */
			spalte = lauf % m.spalten;
			lauf++;
			weiter = spalte == m.spalten - 1 || i + 1 >= f->n || f->e[i + 1].art != FormWahl;
		} else
			lauf = 0;
		h = Element(e, m, x, *py, w, spalte, &p);
		if (platz) platz[i] = p;
		if (!weiter) continue;
		*py += h;
		/* Zwischen zwei Tippzielen ein Spalt, damit ein Finger nicht
		   zwei trifft -- nicht zwischen Zeilen einer Liste. */
		if (i + 1 < f->n && e->art != f->e[i + 1].art
		 && e->art != FormAbstand && f->e[i + 1].art != FormAbstand)
			*py += 0.25f * u;
	}
	if (ys[1] > y) y = ys[1];
	if (ys[2] > y) y = ys[2];
	return y + m.rand;
}

static int Drin(LayoutRect r, float x, float y)
{
	return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

int FormularTreffer(const FormularTyp *f, FormMasse m, float x, float y,
                    FormZiel *ziel)
{
	FormPlatz p[FormMax];
	int i, k;
	if (!f) return 0;
	FormularLegen(f, m, p);
	for (i = 0; i < f->n && i < FormMax; i++)
		for (k = 0; k < f->e[i].ziele && k < 2; k++)
			if (Drin(p[i].ziel[k], x, y)) {
				*ziel = f->e[i].ziel[k];
				return 1;
			}
	return 0;
}

int FormularOrt(const FormularTyp *f, FormMasse m, unsigned ax, unsigned ay,
                float *x, float *y)
{
	FormPlatz p[FormMax];
	int i, k, bi = -1, bk = 0;
	unsigned best = ~0u;
	if (!f) return 0;
	FormularLegen(f, m, p);
	/* Genau die Kachel, sonst die naechste in derselben Zeile: die alte
	   Maske nahm einen Klick irgendwo auf ihrer Zeile. */
	for (i = 0; i < f->n && i < FormMax; i++)
		for (k = 0; k < f->e[i].ziele && k < 2; k++) {
			const FormZiel *z = &f->e[i].ziel[k];
			unsigned d;
			if (z->ay != ay) continue;
			d = z->ax > ax ? z->ax - ax : ax - z->ax;
			if (d < best) { best = d; bi = i; bk = k; }
		}
	if (bi < 0) return 0;
	*x = p[bi].ziel[bk].x + p[bi].ziel[bk].w / 2.0f;
	*y = p[bi].ziel[bk].y + p[bi].ziel[bk].h / 2.0f;
	return 1;
}

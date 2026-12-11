/* Der Rucksack, aufgeschlagen (siehe Rucksack.h) */
#include <stdio.h>
#include <string.h>
#include "compat.h"
#include "Rucksack.h"
#include "Graphics.h"
#include "Output.h"
#include "System.h"
#include "Layout.h"
#include "Spieler.h"
#include "Formular.h"

/* RucksackWahl steht in Global.c: Puppet liest es, und Puppet wird auch
   ohne diese Datei gebunden (SDLDemo, die Einheitentests). */

/* ---- Aufbau ---------------------------------------------------------- */

/* Wofuer der Bund steht: sein erster Schluessel mit Bild. Ein Schluessel,
   den vor dem 2026-10-17 ein Gespraech gab, hat keins (SchluesselGestalt),
   und ein Bund nur aus solchen stand ohne Bild im Rucksack. */
static GegenstandTyp *BundSchluessel(void)
{
	unsigned i;
	for (i = 1; i <= AnzahlSchluessel; i++)
		if (SchluesselBund[i].Sprite != 0) return &SchluesselBund[i];
	return &SchluesselBund[1];
}

/* Wo eine Art in der Liste steht (Lew Palm, 2026-10-17: "wo ist meine
   zweite Phiole?"): Waffen, Ruestungen, Ringe, Staebe, Rollen, Phiolen,
   dann der Rest. */
static unsigned ArtRang(unsigned art)
{
	switch (art) {
	case GWaffe:      return 0;
	case GRuestung:   return 1;
	case GRing:       return 2;
	case GZauberstab: return 3;
	case GPergament:  return 4;
	case GPhiole:     return 5;
	default:          return 6;
	}
}

void RucksackAufbauen(RucksackAufbauTyp *a)
{
	unsigned i, inhalt, rang;
	memset(a, 0, sizeof *a);
	/* Nach Art, und innerhalb einer Art in der Folge des Rucksacks. */
	for (rang = 0; rang <= 6; rang++)
		for (i = 1; i <= MaxRuck; i++)
			if (Spieler.Rucksack[i].KennNummer != 0
			 && ArtRang(Spieler.Rucksack[i].KennNummer) == rang)
				a->platz[a->gegenstaende++] = i;
	a->anzahl = a->gegenstaende;
	if (AnzahlSchluessel > 0) {
		a->bund = 1;
		a->platz[a->anzahl++] = 0;
	}
	a->spalten = a->gegenstaende > RucksackJeSpalte ? 2 : 1;
	a->zeilen = (a->gegenstaende + a->spalten - 1) / a->spalten;
	a->x1 = 0;
	a->y1 = 4;
	a->listeY = a->y1 + 4;
	a->beschreibungX = a->x1 + 2 + a->spalten * RucksackSpalteBreite + 1;
	a->x2 = a->beschreibungX + RucksackBeschreibungBreite + 1;
	inhalt = a->zeilen + (a->bund ? 1 : 0);
	if (inhalt < RucksackBeschreibungZeilen) inhalt = RucksackBeschreibungZeilen;
	a->fussY = a->listeY + inhalt + 1;
	a->y2 = a->fussY + 2;
}

void RucksackEintragKachel(const RucksackAufbauTyp *a, unsigned e,
                           unsigned *tx, unsigned *ty)
{
	unsigned spalte = 0, zeile = a->zeilen;          /* der Bund */
	if (e < a->gegenstaende) {
		spalte = e / a->zeilen;
		zeile = e % a->zeilen;
	}
	*tx = a->x1 + 2 + spalte * RucksackSpalteBreite;
	*ty = a->listeY + zeile;
}

int RucksackTreffer(const RucksackAufbauTyp *a, unsigned tx, unsigned ty)
{
	unsigned e;
	for (e = 0; e < a->anzahl; e++) {
		unsigned x, y;
		RucksackEintragKachel(a, e, &x, &y);
		if (ty == y && tx >= x && tx < x + RucksackSpalteBreite)
			return (int)e;
	}
	return -1;
}

/* ---- Was ueber einen Gegenstand gesagt wird -------------------------- */

void GegenstandArt(const GegenstandTyp *g, char *aus, size_t n)
{
	snprintf(aus, n, "%s", GegenstandArtWort(g->KennNummer));
	/* Wie eine Waffe gefuehrt wird, sagt sie jedem, der sie in der Hand
	   haelt -- auch unerkannt. Dieselben Bits wie im Kampf (Spieler.c):
	   1 schiesst, 2 braucht beide Haende, 3 wird geworfen. */
	if (g->KennNummer == GWaffe) {
		size_t l = strlen(aus);
		if ((1u << 2) & g->Spezial) l += snprintf(aus + l, l < n ? n - l : 0, ", zweihändig");
		if ((1u << 3) & g->Spezial) l += snprintf(aus + l, l < n ? n - l : 0, ", Wurfwaffe");
		else if ((1u << 1) & g->Spezial) snprintf(aus + l, l < n ? n - l : 0, ", Fernwaffe");
	}
}

static unsigned Zeile(GegenstandWertTyp *w, unsigned k, unsigned max,
                      const char *was, const char *wert)
{
	if (k >= max) return k;
	snprintf(w[k].was, sizeof w[k].was, "%s", was);
	snprintf(w[k].wert, sizeof w[k].wert, "%s", wert);
	return k + 1;
}

/* Was eine Zahl von null bedeutet, steht in CLAUDE.md ("A counter of zero
   means no limit"): sie wird nicht gezeigt. */
unsigned GegenstandWerte(const GegenstandTyp *g, GegenstandWertTyp *w,
                         unsigned max)
{
	unsigned k = 0;
	char t[32];
	if (g->KennNummer == 0) return 0;
	if (!(GErkannt & g->Flags))
		return Zeile(w, k, max, "", "noch nicht erkannt");
	switch (g->KennNummer) {
	case GWaffe:
		if (g->WaffenSchaden > 0) {
			if (g->WaffenBonus > 0)
				snprintf(t, sizeof t, "1-%u +%u", g->WaffenSchaden, g->WaffenBonus);
			else
				snprintf(t, sizeof t, "1-%u", g->WaffenSchaden);
			k = Zeile(w, k, max, "Schaden", t);
		}
		if (g->WaffenAnwendungen > 0) {
			snprintf(t, sizeof t, "%u", g->WaffenAnwendungen);
			k = Zeile(w, k, max, "Anwendungen", t);
		}
		break;
	case GRuestung:
		if (g->RuestBonus > 0)
			snprintf(t, sizeof t, "%u +%u", g->RuestSchutz, g->RuestBonus);
		else
			snprintf(t, sizeof t, "%u", g->RuestSchutz);
		k = Zeile(w, k, max, "Schutz", t);
		if (g->RuestAnwendungen > 0) {
			snprintf(t, sizeof t, "%u", g->RuestAnwendungen);
			k = Zeile(w, k, max, "Anwendungen", t);
		}
		break;
	case GRing:
		/* Wie lange er etwa haelt, nicht die Zahl der Abriebschritte:
		   ein HASCS-I-Ring hat einen, zu 1 % je Zug (Rules.
		   RingZehrtProzent), und "Dauer 1" hiesse "gleich weg". */
		if (g->RingDauer > 0 && Rules.RingZehrtProzent > 0) {
			snprintf(t, sizeof t, "etwa %u Z\xc3\xbcge",
			         g->RingDauer * 100u / Rules.RingZehrtProzent);
			k = Zeile(w, k, max, "H\xc3\xa4lt", t);
		}
		break;
	case GZauberstab:
		if (g->ZStabAbw > 0) {
			snprintf(t, sizeof t, "%u %%", g->ZStabAbw);
			k = Zeile(w, k, max, "Verschleiß", t);
		}
		break;
	case GPergament:
		if (g->PergamentAnwendungen > 0) {
			snprintf(t, sizeof t, "%u", g->PergamentAnwendungen);
			k = Zeile(w, k, max, "Anwendungen", t);
		}
		break;
	case GPhiole:
		if (g->PhioleAnwendungen > 0) {
			snprintf(t, sizeof t, "%u", g->PhioleAnwendungen);
			k = Zeile(w, k, max, "Anwendungen", t);
		}
		break;
	case GGold:
		snprintf(t, sizeof t, "%u", g->Gold);
		k = Zeile(w, k, max, "Menge", t);
		break;
	case GNahrung:
		snprintf(t, sizeof t, "%u", g->Nahrung);
		k = Zeile(w, k, max, "Nährwert", t);
		break;
	case GLicht:
		if (g->LichtWeite > 0) {
			snprintf(t, sizeof t, "%u", g->LichtWeite);
			k = Zeile(w, k, max, "Reichweite", t);
		}
		if (g->LichtDauer > 0) {
			snprintf(t, sizeof t, "%u", g->LichtDauer);
			k = Zeile(w, k, max, "Dauer", t);
		}
		break;
	case GSchluessel:
		break;
	default:
		if (g->DialogAnzahl > 0) {
			snprintf(t, sizeof t, "%u", g->DialogAnzahl);
			k = Zeile(w, k, max, "Anwendungen", t);
		}
	}
	if (GMagisch & g->Flags && GVerflucht & g->Flags)
		k = Zeile(w, k, max, "", "magisch, verflucht");
	else if (GMagisch & g->Flags)
		k = Zeile(w, k, max, "", "magisch");
	else if (GVerflucht & g->Flags)
		k = Zeile(w, k, max, "", "verflucht");
	return k;
}

/* Wie ein Gegenstand heisst, so wie die Liste ihn nennt: ein unerkannter
   Ring, Stab, eine Rolle, eine Phiole unter dem Namen ihrer Art
   (#420#-#423#, wie PrintGegenstand), alles andere mit seinem Namen. */
static void ListenName(const GegenstandTyp *g, char *aus, size_t n)
{
	const char *q = GegenstandName(g);
	if (!(GErkannt & g->Flags))
		switch (g->KennNummer) {
		case GRing:       q = "#420#"; break;
		case GZauberstab: q = "#421#"; break;
		case GPergament:  q = "#422#"; break;
		case GPhiole:     q = "#423#"; break;
		default: break;
		}
	TextAufloesen(q, aus, n);
}

/* ---- Zeichnen -------------------------------------------------------- */

/* Text in eine Breite von `zeichen` Zellen, gekuerzt wie eine
   Beschriftung -- unter Kirchners Grafik laeuft eine Zelle nicht in die
   naechste Spalte. */
static void Schreiben(unsigned spalte, unsigned zeile, const char *text,
                      unsigned zeichen)
{
	char kurz[128];
	LabelKuerzen(text, zeichen, kurz, sizeof kurz);
	PrintAt(spalte, zeile, kurz);
}

static void Beschreiben(const RucksackAufbauTyp *a, int wahl)
{
	unsigned bx = a->beschreibungX, by = a->listeY;
	unsigned sp = bx * ZeichenJeKachelX;
	unsigned breite = RucksackBeschreibungBreite * ZeichenJeKachelX;
	char t[128];
	FillRectangle(bx, by, bx + RucksackBeschreibungBreite - 1,
	              by + RucksackBeschreibungZeilen - 1, &SystemSprite[0]);
	if (wahl < 0 || (unsigned)wahl >= a->anzahl) return;
	if (a->platz[wahl] == 0) {                          /* der Bund */
		SetSprite(bx, by, GetItemSprite(BundSchluessel()));
		Schreiben(sp + 3, by, "Schlüsselbund", breite - 3);
		snprintf(t, sizeof t, "%u Schlüssel", AnzahlSchluessel);
		Schreiben(sp, by + 1, t, breite);
		Schreiben(sp, by + 2, "Ein Klick schlägt ihn auf.", breite);
		return;
	}
	{
		GegenstandTyp *g = &Spieler.Rucksack[a->platz[wahl]];
		GegenstandWertTyp w[RucksackBeschreibungZeilen];
		unsigned k, n;
		SetSprite(bx, by, GetItemSprite(g));
		ListenName(g, t, sizeof t);
		Schreiben(sp + 3, by, t, breite - 3);
		GegenstandArt(g, t, sizeof t);
		Schreiben(sp, by + 1, t, breite);
		n = GegenstandWerte(g, w, RucksackBeschreibungZeilen - 2);
		for (k = 0; k < n; k++) {
			/* Beschriftung und Wert mit mindestens vier Zellen
			   dazwischen: zwei Stuecke, der Wert an seiner Spalte
			   (Zeilensatz.h) -- eine kleine Tabelle. */
			if (w[k].was[0]) {
				Schreiben(sp, by + 2 + k, w[k].was, 12);
				Schreiben(sp + 16, by + 2 + k, w[k].wert, breite - 16);
			} else
				Schreiben(sp, by + 2 + k, w[k].wert, breite);
		}
	}
}

static void Markieren(const RucksackAufbauTyp *a, int wahl)
{
	unsigned x, y;
	if (wahl < 0 || (unsigned)wahl >= a->anzahl) {
		FensterMarkeWeg();
		RucksackWahl = 0;
		return;
	}
	RucksackEintragKachel(a, (unsigned)wahl, &x, &y);
	FensterMarkieren(x, y, x + RucksackSpalteBreite - 1);
	RucksackWahl = a->platz[wahl] ? a->platz[wahl] : MaxRuck + 1;
}

static void RucksackForm(const RucksackAufbauTyp *a, int wahl, RucksackZweck z);

void RucksackZeichnen(const RucksackAufbauTyp *a, int wahl, RucksackZweck z)
{
	unsigned e;
	unsigned spaltenText = RucksackSpalteBreite * ZeichenJeKachelX - 4;
	ReserveScreen(a->x1, a->y1, a->x2, a->y2);
	TextMode = 1;
		PrintAt(a->x1 + 2, a->y1 + 2, "#500#");
	TextMode = 0;
	if (a->anzahl == 0)
		PrintAt((a->x1 + 2) * ZeichenJeKachelX, a->listeY,
		        "Der Rucksack ist leer.");
	for (e = 0; e < a->anzahl; e++) {
		unsigned x, y;
		char t[128];
		RucksackEintragKachel(a, e, &x, &y);
		if (a->platz[e] == 0) {
			SetSprite(x, y, GetItemSprite(BundSchluessel()));
			SchluesselbundZeile(t, sizeof t);
		} else {
			SetSprite(x, y, GetItemSprite(&Spieler.Rucksack[a->platz[e]]));
			GegenstandText(&Spieler.Rucksack[a->platz[e]], t, sizeof t);
		}
		Schreiben(x * ZeichenJeKachelX + 3, y, t, spaltenText);
	}
	PrintAt((a->x1 + 2) * ZeichenJeKachelX, a->fussY,
	        z == RucksackWaehlen
	        ? "Klick oder Return: diesen nehmen, Esc: keinen"
	        : "Klick: in die Hand, Rechtsklick: ablegen");
	Beschreiben(a, wahl);
	Markieren(a, wahl);
	RucksackForm(a, wahl, z);
}

/* ---- Als Formular ---------------------------------------------------- */

/* Der Rucksack als Formular (Formular.h, Lew Palm 2026-10-17): links die
   Liste, rechts -- oder am Handy darunter -- was der gewaehlte Gegenstand
   ist, und Knoepfe fuer das, was man mit ihm tut. Am Handy gibt es keinen
   Rechtsklick; "Ablegen" ist ein Knopf. Die Knoepfe zeigen auf zwei
   Kacheln der Fusszeile, die die Schleife unten so versteht. */
#define NehmenX(a)  ((a)->x1 + 2)
#define AblegenX(a) ((a)->x1 + 14)

/* Die erste sichtbare Zeile der Liste; steht nach der Maske noch da
   (Rucksack.h, fuer Tests und die Puppe). */
int RucksackOben;

static FormElement *Neu(FormularTyp *f, FormArt art, int seite, const char *text)
{
	FormElement *e = &f->e[f->n < FormMax ? f->n++ : FormMax - 1];
	memset(e, 0, sizeof *e);
	e->art = art;
	e->seite = seite;
	e->bild = -1;
	if (text) snprintf(e->text, sizeof e->text, "%s", text);
	return e;
}

static void Ziel(FormElement *e, int k, unsigned ax, unsigned ay)
{
	e->ziel[k].ax = ax; e->ziel[k].ay = ay;
	if (e->ziele < k + 1) e->ziele = k + 1;
}

static void RucksackForm(const RucksackAufbauTyp *a, int wahl, RucksackZweck z)
{
	FormularTyp f;
	FormElement *e;
	char t[128];
	unsigned i;
	memset(&f, 0, sizeof f);
	f.x1 = a->x1; f.y1 = a->y1; f.x2 = a->x2; f.y2 = a->y2;
	/* Liste und Detail als zwei Flaechen, die Liste scrollt (Lew Palm,
	   2026-10-17). */
	f.bereiche = 1;
	f.oben = RucksackOben;
	/* So viele Zeilen, wie die laengste Beschreibung dessen braucht, was
	   im Rucksack ist -- nicht mehr, sonst stuende unten leerer Platz. */
	for (i = 0; i < a->anzahl; i++) {
		GegenstandWertTyp w[RucksackBeschreibungZeilen];
		int zeilen = 2;
		if (a->platz[i])
			zeilen += (int)GegenstandWerte(&Spieler.Rucksack[a->platz[i]], w,
			                               RucksackBeschreibungZeilen - 2);
		if (zeilen > f.detailFest) f.detailFest = zeilen;
	}
	TextAufloesen("#500#", t, sizeof t);
	Neu(&f, FormKopf, 0, t);
	if (a->anzahl == 0)
		Neu(&f, FormZeile, 1, "Der Rucksack ist leer.");
	for (i = 0; i < a->anzahl && f.n < FormMax - 10; i++) {
		unsigned x, y;
		GegenstandTyp *g = a->platz[i] ? &Spieler.Rucksack[a->platz[i]] : BundSchluessel();
		if (a->platz[i]) GegenstandText(g, t, sizeof t);
		else SchluesselbundZeile(t, sizeof t);
		e = Neu(&f, FormWahl, 1, t);
		e->bild = (int)GegenSpriteNummer(g);
		e->gewaehlt = (int)i == wahl;
		RucksackEintragKachel(a, i, &x, &y);
		Ziel(e, 0, x, y);
	}
	/* Was der gewaehlte ist -- wie Beschreiben, nur gesetzt. */
	if (wahl >= 0 && (unsigned)wahl < a->anzahl) {
		if (a->platz[wahl] == 0) {
			e = Neu(&f, FormZeile, 2, "Schlüsselbund");
			e->bild = (int)GegenSpriteNummer(BundSchluessel());
			snprintf(t, sizeof t, "%u Schlüssel", AnzahlSchluessel);
			Neu(&f, FormZeile, 2, t);
		} else {
			GegenstandTyp *g = &Spieler.Rucksack[a->platz[wahl]];
			GegenstandWertTyp w[RucksackBeschreibungZeilen];
			unsigned k, n;
			ListenName(g, t, sizeof t);
			e = Neu(&f, FormZeile, 2, t);
			e->bild = (int)GegenSpriteNummer(g);
			GegenstandArt(g, t, sizeof t);
			Neu(&f, FormFrage, 2, t);
			n = GegenstandWerte(g, w, RucksackBeschreibungZeilen - 2);
			for (k = 0; k < n; k++) {
				e = Neu(&f, FormZeile, 2, w[k].was[0] ? w[k].was : w[k].wert);
				if (w[k].was[0]) snprintf(e->text2, sizeof e->text2, "%s", w[k].wert);
			}
		}
		if (z == RucksackWaehlen)
			Ziel(Neu(&f, FormKnopf, 0, "Diesen nehmen"), 0, NehmenX(a), a->fussY);
		else if (a->platz[wahl] == 0)
			Ziel(Neu(&f, FormKnopf, 0, "Durchsehen"), 0, NehmenX(a), a->fussY);
		else {
			/* Nimm() legt Ruestung und Ring an (Lew Palm, 2026-10-17:
			   was man anzieht, nimmt man nicht in die Hand). */
			unsigned art = Spieler.Rucksack[a->platz[wahl]].KennNummer;
			e = Neu(&f, FormKnoepfe, 0, art == GRuestung || art == GRing
			        ? "Anziehen" : "In die Hand");
			snprintf(e->text2, sizeof e->text2, "Ablegen");
			/* Ihre Tasten (RucksackKnopfTaste): gezeigt, wer eine
			   Tastatur hat. */
			snprintf(e->marke, sizeof e->marke, "%c",
			         art == GRuestung || art == GRing ? 'A' : 'H');
			snprintf(e->marke2, sizeof e->marke2, "B");
			Ziel(e, 0, NehmenX(a), a->fussY);
			Ziel(e, 1, AblegenX(a), a->fussY);
		}
	}
	FormularZeigen(&f);
	BildGeaendert();
}

/* ---- Die Schleife ---------------------------------------------------- */

/* Liegt der Punkt (alter Schirm) im Fenster? Fuer einen Klick, der nicht
   als SDL-Ereignis kam (Puppet), entscheidet die Lage. */
static int ImFenster(const RucksackAufbauTyp *a, int bewegung, int x, int y)
{
	int da = MausImFenster(bewegung);
	unsigned tx, ty;
	if (da >= 0) return da;
	if (x < 0 || y < 0) return 0;
	tx = (unsigned)x / KachelKante; ty = (unsigned)y / KachelKante;
	return tx >= a->x1 && tx <= a->x2 && ty >= a->y1 && ty <= a->y2;
}

static GegenstandTyp *AnzeigeGegenstand(int teil)
{
	switch (teil) {
	case AnzHandRechts: return &Spieler.rechteHand;
	case AnzHandLinks:  return &Spieler.linkeHand;
	case AnzRuestung:   return &Spieler.Ruestung;
	case AnzRing:       return &Spieler.Ring;
	default:            return NULL;
	}
}

/* Die Liste, wie das Formular sie gerade legt: Spalten, sichtbare und
   alle Zeilen. 0, wenn kein Formular gesetzt wird (Kirchners Grafik). */
static int ListeJetzt(int *spalten, int *sicht, int *zeilen)
{
	LayoutTyp l;
	FormMasse m;
	LayoutJetzt(&l);
	if (!l.fensterFormular || !FormularJetzt() || !FormularJetzt()->bereiche) return 0;
	m = FormularMasse(&l);
	*spalten = m.spalten > 0 ? m.spalten : 1;
	*sicht = m.sicht;
	*zeilen = m.zeilen;
	return 1;
}

/* Was eine Taste mit dem Gewaehlten tut, wie seine Knoepfe (RucksackForm):
   A zieht an und H nimmt in die Hand -- nur, wo der Knopf das sagt --,
   B und Entf legen ab. 0 fuer keinen Knopf, sonst MausLinks oder
   MausRechts, wie ein Klick auf ihn. */
static BITSET RucksackKnopfTaste(const RucksackAufbauTyp *a, int wahl,
                                 RucksackZweck z, int taste)
{
	unsigned art;
	if (z == RucksackWaehlen || wahl < 0 || (unsigned)wahl >= a->anzahl
	 || a->platz[wahl] == 0)
		return 0;
	art = Spieler.Rucksack[a->platz[wahl]].KennNummer;
	if (taste >= 'A' && taste <= 'Z') taste += 'a' - 'A';
	if (taste == 'b' || taste == 127) return MausRechts;
	if (taste == 'a' && (art == GRuestung || art == GRing)) return MausLinks;
	if (taste == 'h' && art != GRuestung && art != GRing) return MausLinks;
	return 0;
}

GegenstandTyp *RucksackMaske(RucksackZweck z, unsigned *platz, BITSET *knopf)
{
	RucksackAufbauTyp a;
	int wahl = 0;
	*platz = 0;
	*knopf = 0;
	float radRest = 0.0f;
	RucksackOben = 0;
	for (;;) {
		int fertig = 0, gewaehlt = -1, gedrueckt = 0;
		GegenstandTyp *hand = NULL;
		RucksackAufbauen(&a);
		if (wahl >= (int)a.anzahl) wahl = (int)a.anzahl - 1;
		if (a.anzahl > 0 && wahl < 0) wahl = 0;
		RucksackZeichnen(&a, wahl, z);
		ZurueckAnbieten(1);
		while (!fertig) {
			EingabeTyp e;
			int alt = wahl;
			Eingabe(&e);
			switch (e.Art) {
			case EingabeEnde:
				fertig = 1;
				break;
			case EingabeTaste: {
				int sp, si, ze;
				if (a.anzahl == 0) { fertig = 1; break; }
				/* Im Formular laeuft die Liste zeilenweise ueber die
				   Spalten: 8/2 eine Zeile, 4/6 ein Eintrag. */
				if (ListeJetzt(&sp, &si, &ze)
				 && (e.Taste == '8' || e.Taste == '2' || e.Taste == '4' || e.Taste == '6')) {
					if (e.Taste == '8' && wahl - sp >= 0) wahl -= sp;
					else if (e.Taste == '2' && wahl + sp < (int)a.anzahl) wahl += sp;
					else if (e.Taste == '4' && wahl > 0) wahl--;
					else if (e.Taste == '6' && wahl + 1 < (int)a.anzahl) wahl++;
					RucksackOben = FormularObenFuer(wahl, sp, si, ze, RucksackOben);
					break;
				}
				if (e.Taste == '8' && wahl > 0) wahl--;
				else if (e.Taste == '2' && wahl + 1 < (int)a.anzahl) wahl++;
				else if (e.Taste == '4' && wahl >= (int)a.zeilen
				      && wahl < (int)a.gegenstaende)
					wahl -= (int)a.zeilen;
				else if (e.Taste == '6' && wahl + (int)a.zeilen < (int)a.gegenstaende)
					wahl += (int)a.zeilen;
				else if (e.Taste == '\r' || e.Taste == ' ') {
					gewaehlt = wahl;
					*knopf = MausLinks;
					fertig = 1;
				} else if (RucksackKnopfTaste(&a, wahl, z, e.Taste)) {
					gewaehlt = wahl;
					*knopf = RucksackKnopfTaste(&a, wahl, z, e.Taste);
					fertig = 1;
				} else if (e.Taste != '8' && e.Taste != '2'
				        && e.Taste != '4' && e.Taste != '6')
					fertig = 1;               /* jede andere Taste: zu */
				break;
			}
			case EingabeRad: {
				/* Das Rad und am Handy das Wischen scrollen die Liste;
				   die Wahl bleibt, wo sie ist. */
				int sp, si, ze, alt_oben = RucksackOben, schritte;
				if (!ListeJetzt(&sp, &si, &ze)) break;
				/* Am Handy kommt ein Wischen als viele Bruchteile
				   eines Schritts; abgeschnitten scrollte es nie
				   (Lew Palm, 2026-10-17). Gesammelt. */
				radRest += e.Rad;
				schritte = (int)radRest;
				radRest -= (float)schritte;
				RucksackOben -= schritte;
				if (RucksackOben > ze - si) RucksackOben = ze - si;
				if (RucksackOben < 0) RucksackOben = 0;
				if (RucksackOben != alt_oben) RucksackForm(&a, wahl, z);
				break;
			}
			case EingabeBewegung:
				if (ImFenster(&a, 1, e.x, e.y)) {
					int t = RucksackTreffer(&a, (unsigned)e.x / KachelKante,
					                        (unsigned)e.y / KachelKante);
					if (t >= 0) wahl = t;
				}
				break;
			case EingabeDruck:
				gedrueckt = e.Knopf;
				break;
			case EingabeLos:
				/* Nur ein Klick, dessen Druck die Maske selbst sah:
				   WaitInput meldet den Klick auf das Rucksacksymbol
				   schon beim Druecken, und sein Loslassen kam hier an
				   und schloss die Maske, kaum dass sie offen war --
				   wie bei der Karte und der Spielwahl. */
				if (gedrueckt != e.Knopf) { gedrueckt = 0; break; }
				gedrueckt = 0;
				*knopf = e.Knopf == EingabeRechts ? MausRechts : MausLinks;
				if (ImFenster(&a, 0, e.x, e.y)) {
					unsigned tx = (unsigned)e.x / KachelKante, ty = (unsigned)e.y / KachelKante;
					int t;
					/* Die Knoepfe des Formulars: mit dem Gewaehlten tun. */
					if (FormularJetzt() && ty == a.fussY
					 && (tx == NehmenX(&a) || tx == AblegenX(&a))) {
						if (wahl < 0 || (unsigned)wahl >= a.anzahl) { *knopf = 0; break; }
						gewaehlt = wahl;
						*knopf = tx == AblegenX(&a) ? MausRechts : MausLinks;
						fertig = 1;
						break;
					}
					t = RucksackTreffer(&a, tx, ty);
					/* Ins Fenster neben die Liste: nichts. */
					if (t < 0) { *knopf = 0; break; }
					/* Ein Finger waehlt nur; was mit dem Gewaehlten
					   geschieht, sagen die Knoepfe. Eine Maus nimmt wie
					   immer gleich. */
					if (FormularJetzt() && !MausZeigt) { wahl = t; *knopf = 0; break; }
					gewaehlt = t;
				} else
					hand = AnzeigeGegenstand(MausAnzeigeTeil(0));
				fertig = 1;
				break;
			default:
				break;
			}
			if (!fertig && wahl != alt) {
				Beschreiben(&a, wahl);
				Markieren(&a, wahl);
				RucksackForm(&a, wahl, z);
			}
		}
		ZurueckAnbieten(0);
		FormularWeg();
		RestoreScreen();
		RucksackWahl = 0;
		if (gewaehlt >= 0 && a.platz[gewaehlt] == 0) {
			ZeigeSchluesselbund();
			*knopf = 0;
			continue;                 /* zurueck in dieselbe Maske */
		}
		if (gewaehlt >= 0) {
			*platz = a.platz[gewaehlt];
			return &Spieler.Rucksack[*platz];
		}
		if (!hand) *knopf = 0;
		return hand;
	}
}

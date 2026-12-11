#include <stdio.h>
/* Screen module */
#include "compat.h"
#include "Charset.h"
#include "Screen.h"

#include "Graphics.h"
#include "Output.h"
#include "Global.h"
#include "System.h"
#include "Formular.h"
#include <string.h>
#include <stdlib.h>

/* Definitions of the globals Screen.h declares.
 * Every header declares these extern; this is where they live. */
ScreenType DScreen;
int DScreenActive;


/************************************************************************/

void NewScreen(unsigned sx, unsigned sy, unsigned sw, unsigned sh, char *t)
{
	DScreen.x = sx; DScreen.y = sy; DScreen.w = sw; DScreen.h = sh;
	Assign(DScreen.Title, t);
	DScreen.n = 0;
	DScreen.Zurueck = 0;
	DScreen.Fokus = 0;
	DScreen.FokusGezeigt = 0;
}

void ScreenZurueck(unsigned id) { DScreen.Zurueck = id; }

unsigned ScreenFokus(void)
{
	return DScreenActive && DScreen.FokusGezeigt ? DScreen.Fokus : 0;
}

unsigned AddObject(unsigned ox, unsigned oy, unsigned ow, unsigned oh, char *t, BITSET f)
{
	if (DScreen.n >= MaxObjects) return 0;
	DScreen.n += 1;
	DScreen.Obj[DScreen.n].x = ox; DScreen.Obj[DScreen.n].y = oy; DScreen.Obj[DScreen.n].w = ow; DScreen.Obj[DScreen.n].h = oh;
	Assign(DScreen.Obj[DScreen.n].Text, t); Assign(DScreen.Obj[DScreen.n].Input, "");
	DScreen.Obj[DScreen.n].Flags = f;
	return DScreen.n;
}

/************************************************************************/

void SetInputString(unsigned i, char *s)
{
	Assign(DScreen.Obj[i].Input, s);
}

void GetInputString(unsigned i, char *s, size_t ssize)
{
	AssignN(s, ssize, DScreen.Obj[i].Input);
}

void SetInputCard(unsigned i, unsigned c)
{
	CardToString(c, 1, DScreen.Obj[i].Input);
}

unsigned GetInputCard(unsigned i)
{
	return StringToCard(DScreen.Obj[i].Input);
}

unsigned GetFlagSelected(unsigned i)
{
	if (Inverted & DScreen.Obj[i].Flags)
		return 1;
	else
		return 0;
}

void SetFlagSelected(unsigned i, unsigned f)
{
	if (f == 0)
		DScreen.Obj[i].Flags &= ~Inverted;
	else
		DScreen.Obj[i].Flags |= Inverted;
}

/************************************************************************/

/* ---- Ein Menue als Formular ------------------------------------------
 *
 * Unter der neuen Grafik wird ein Menue aus seinen Objekten gesetzt
 * (Formular.h, Lew Palm 2026-10-17: am Handy waren Titelmaske und
 * Systemmenue winzig): ein Exit ist ein Knopf, zwei in einer Zeile ein
 * Paar, ein Exit mit Spalten (die Spielstaende) eine Zeile mit Werten
 * rechts; ein Feld ein Feld, ein Schalter eine Zeile mit "an"/"aus",
 * grosse Schrift eine Ueberschrift, Schmuck aus einem Zeichen nichts.
 * Jedes Element zeigt auf die Kachel seines Objekts -- HandleScreen
 * bleibt, wie es war. */
static void Bereinigt(const char *roh, char *aus, size_t n)
{
	char t[FormTextLaenge];
	char *a = t;
	size_t l;
	TextAufloesen(roh, t, sizeof t);
	while (*a == ' ') a++;
	l = strlen(a);
	while (l > 0 && a[l - 1] == ' ') a[--l] = '\0';
	snprintf(aus, n, "%s", a);
}

/* Teilt "Name      3. Level    12.10." an Luecken ab drei Leerzeichen:
   das erste Stueck nach links, die anderen nach rechts. */
/* Eine Zeile mit drei Leerzeichen am Stueck baut Spalten (die
   Spielstaende); in ihr trennen schon zwei. Disk.c schreibt
   "%-10.10s %2u  %7.7s  %5u", und nach einem Namen aus zehn Zeichen
   stehen vor dem Grad nur zwei -- bis 2026-10-17 klebte er dort am
   Namen, und unter "Gd" stand nichts. Rechts stehen die Spalten mit drei
   Leerzeichen getrennt, wie FormRechts (Anzeige.c) sie liest. */
static void Spalten(const char *t, char *links, size_t nl, char *rechts, size_t nr)
{
	const char *p = strstr(t, "  ");
	size_t l;
	rechts[0] = '\0';
	if (!p) { snprintf(links, nl, "%s", t); return; }
	l = (size_t)(p - t);
	snprintf(links, nl, "%.*s", (int)l, t);
	while (*p) {
		const char *q;
		while (*p == ' ') p++;
		q = strstr(p, "  ");
		l = q ? (size_t)(q - p) : strlen(p);
		if (l && strlen(rechts) + l + 4 < nr) {
			if (rechts[0]) strcat(rechts, "   ");
			strncat(rechts, p, l);
		}
		p += l;
	}
}

static int NurSchmuck(const char *t)
{
	size_t n = strlen(t), i;
	if (n < 4) return 0;
	for (i = 1; i < n; i++) if (t[i] != t[0]) return 0;
	return !((t[0] >= 'a' && t[0] <= 'z') || (t[0] >= 'A' && t[0] <= 'Z')
	      || (t[0] >= '0' && t[0] <= '9'));
}

static FormElement *Neu(FormularTyp *f, FormArt art)
{
	FormElement *e = &f->e[f->n < FormMax ? f->n++ : FormMax - 1];
	memset(e, 0, sizeof *e);
	e->art = art;
	e->bild = -1;
	return e;
}

static void Ziel(FormElement *e, int k, unsigned i)
{
	e->ziel[k].ax = DScreen.x + DScreen.Obj[i].x;
	e->ziel[k].ay = DScreen.y + DScreen.Obj[i].y;
	if (e->ziele < k + 1) e->ziele = k + 1;
}

static unsigned FindFlags(unsigned start, BITSET f);

/* Die Ziffer, die ein Exit waehlt (HandleScreen: der N-te Exit), wo kein
   Feld die Ziffern nimmt; 0 fuer keine. */
static unsigned ExitZiffer(unsigned obj)
{
	unsigned j, nr = 0;
	if (FindFlags(1, Editable) != 0) return 0;
	for (j = 1; j <= (unsigned)DScreen.n; j++)
		if (Exit & DScreen.Obj[j].Flags) {
			nr++;
			if (j == obj) return nr <= 9 ? nr : 0;
		}
	return 0;
}

static void Marke(FormElement *e, unsigned obj)
{
	unsigned z = ExitZiffer(obj);
	if (z >= 1 && z <= 9) { e->marke[0] = (char)('0' + z); e->marke[1] = '\0'; }
}

static void ScreenFormular(void)
{
	FormularTyp f;
	unsigned reihe[MaxObjects + 1], n = 0, i, j, letzteY = ~0u;
	char t[FormTextLaenge];
	memset(&f, 0, sizeof f);
	f.x1 = DScreen.x; f.y1 = DScreen.y;
	f.x2 = DScreen.x + DScreen.w - 1; f.y2 = DScreen.y + DScreen.h - 1;
	Bereinigt(DScreen.Title, t, sizeof t);
	if (t[0]) snprintf(Neu(&f, FormFrage)->text, FormTextLaenge, "%s", t);
	/* Nach Zeile, dann Spalte. */
	for (i = 1; i <= (unsigned)DScreen.n; i++) reihe[n++] = i;
	for (i = 1; i < n; i++)
		for (j = i; j > 0; j--) {
			ObjectType *a = &DScreen.Obj[reihe[j - 1]], *b = &DScreen.Obj[reihe[j]];
			if (a->y < b->y || (a->y == b->y && a->x <= b->x)) break;
			{ unsigned x = reihe[j]; reihe[j] = reihe[j - 1]; reihe[j - 1] = x; }
		}
	for (i = 0; i < n && f.n < FormMax - 1; i++) {
		ObjectType *o = &DScreen.Obj[reihe[i]];
		FormElement *e;
		unsigned exits = 0;
		Bereinigt(o->Text, t, sizeof t);
		/* Eine Luft zwischen Gruppen, nie zwei hintereinander. */
		if (letzteY != ~0u && o->y > letzteY + 1 && f.n > 0
		 && f.e[f.n - 1].art != FormAbstand)
			Neu(&f, FormAbstand);
		letzteY = o->y;
		if (SpriteFill & o->Flags) continue;
		if (!((Exit | Editable | Selectable) & o->Flags) && NurSchmuck(t)) continue;
		if (Exit & o->Flags) {
			for (j = i; j < n && DScreen.Obj[reihe[j]].y == o->y; j++)
				if (Exit & DScreen.Obj[reihe[j]].Flags) exits++;
			if (exits == 2 && i + 1 < n && (Exit & DScreen.Obj[reihe[i + 1]].Flags)
			 && DScreen.Obj[reihe[i + 1]].y == o->y) {
				e = Neu(&f, FormKnoepfe);
				snprintf(e->text, sizeof e->text, "%s", t);
				Bereinigt(DScreen.Obj[reihe[i + 1]].Text, e->text2, sizeof e->text2);
				Ziel(e, 0, reihe[i]);
				Ziel(e, 1, reihe[i + 1]);
				i++;
				continue;
			}
			if (strstr(t, "   ")) {
				e = Neu(&f, FormWahl);
				Spalten(t, e->text, sizeof e->text, e->text2, sizeof e->text2);
			} else {
				e = Neu(&f, FormKnopf);
				snprintf(e->text, sizeof e->text, "%s", t);
			}
			e->gewaehlt = (Inverted & o->Flags) != 0;
			Marke(e, reihe[i]);
			Ziel(e, 0, reihe[i]);
		} else if (Editable & o->Flags) {
			e = Neu(&f, FormFeld);
			snprintf(e->text, sizeof e->text, "%s", t);
			snprintf(e->text2, sizeof e->text2, "%s", o->Input);
			e->gewaehlt = (Edited & o->Flags) != 0;
			Ziel(e, 0, reihe[i]);
		} else if (Selectable & o->Flags) {
			e = Neu(&f, FormWahl);
			snprintf(e->text, sizeof e->text, "%s", t);
			e->gewaehlt = (Inverted & o->Flags) != 0;
			snprintf(e->text2, sizeof e->text2, "%s", e->gewaehlt ? "an" : "aus");
			Ziel(e, 0, reihe[i]);
		} else if ((BigText & o->Flags) && t[0]) {
			e = Neu(&f, FormKopf);
			snprintf(e->text, sizeof e->text, "%s", t);
		} else if (t[0] || o->Input[0]) {
			e = Neu(&f, FormZeile);
			if (strstr(t, "   ") && !o->Input[0])
				Spalten(t, e->text, sizeof e->text, e->text2, sizeof e->text2);
			else {
				snprintf(e->text, sizeof e->text, "%s", t);
				snprintf(e->text2, sizeof e->text2, "%s", o->Input);
				e->mittig = (Centered & o->Flags) && !o->Input[0];
			}
		}
	}
	FormularZeigen(&f);
	BildGeaendert();
}

void DrawObject(unsigned i)
{
	unsigned ox, oy, j, k;
	ox = DScreen.x + DScreen.Obj[i].x;
	oy = DScreen.y + DScreen.Obj[i].y;
	if ((Editable|Selectable|Exit) & DScreen.Obj[i].Flags)
		FillRectangle(ox, oy, ox + DScreen.Obj[i].w - 1, oy + DScreen.Obj[i].h - 1, &SystemSprite[0]);
	
	if (SpriteFill & DScreen.Obj[i].Flags) {
		j = StringToCard(DScreen.Obj[i].Text);
		if (j < MaxSprites)
			FillRectangle(ox, oy, ox + DScreen.Obj[i].w - 1, oy + DScreen.Obj[i].h - 1, &FelderSprite[j]);
		else if (j < 2 * MaxSprites)
			FillRectangle(ox, oy, ox + DScreen.Obj[i].w - 1, oy + DScreen.Obj[i].h - 1, &MonsterSprite[j-MaxSprites]);
		else if (j < 3 * MaxSprites)
			FillRectangle(ox, oy, ox + DScreen.Obj[i].w - 1, oy + DScreen.Obj[i].h - 1, &SystemSprite[j-2*MaxSprites]);
		else if (j < 4 * MaxSprites)
			FillRectangle(ox, oy, ox + DScreen.Obj[i].w - 1, oy + DScreen.Obj[i].h - 1, &GegenSprite[j-3*MaxSprites]);
	} else if (BigText & DScreen.Obj[i].Flags) {
		TextMode = 1;
		/* Gezaehlt wird in Zeichen, nicht in Bytes: seit die Engine
		   UTF-8 spricht, ist ein Umlaut zwei Bytes, und wer sie zaehlt
		   schiebt den Text nach links. */
		if (Centered & DScreen.Obj[i].Flags)
			PrintAt(ox + DScreen.Obj[i].w / 2
			        - Utf8Length(DScreen.Obj[i].Text) / 2,
			        oy, DScreen.Obj[i].Text);
		else
			PrintAt(ox, oy , DScreen.Obj[i].Text);
		TextMode = 0;
	} else {
		if (Centered & DScreen.Obj[i].Flags)
			PrintAt(2 * ox + DScreen.Obj[i].w
			        - Utf8Length(DScreen.Obj[i].Text) / 2,
			        oy, DScreen.Obj[i].Text);
		else
			PrintAt(2 * ox, oy, DScreen.Obj[i].Text);
	}
	if (Editable & DScreen.Obj[i].Flags) {
		if (BigText & DScreen.Obj[i].Flags)
			TextMode = 1;
		Print(DScreen.Obj[i].Input);
		if (Edited & DScreen.Obj[i].Flags)
			Print("_");
		if (BigText & DScreen.Obj[i].Flags)
			TextMode = 0;
	} else if (Length(DScreen.Obj[i].Input) != 0) {
		if (BigText & DScreen.Obj[i].Flags) TextMode = 1;
		Print(DScreen.Obj[i].Input);
		TextMode = 0;
	}
	/* Unter Kirchners Grafik zeigt ein Zeiger links den Fokus -- die
	   neue rahmt ihn (Anzeige.c). Umdrehen ginge nicht: ein Schalter,
	   der an ist, ist schon umgedreht. */
	if (!NeueGrafik && DScreen.Obj[i].x > 0 && ((Exit | Selectable | Editable) & DScreen.Obj[i].Flags))
		PrintAt(2 * ox - 1, oy, ScreenFokus() == i ? ">" : " ");
	if (Inverted & DScreen.Obj[i].Flags)
		for (j = 1; j <= DScreen.Obj[i].w; j++)
			for (k = 1; k <= DScreen.Obj[i].h; k++)
				InvertFeld(ox + j - 1, oy + k - 1);
	else if (Outlined & DScreen.Obj[i].Flags && Exit & DScreen.Obj[i].Flags)
		DOutlineBar(ox, oy, ox + DScreen.Obj[i].w - 1, oy + DScreen.Obj[i].h - 1);
	else if (Outlined & DScreen.Obj[i].Flags)
		OutlineBar(ox, oy, ox + DScreen.Obj[i].w - 1, oy + DScreen.Obj[i].h - 1);
	if (DScreenActive) ScreenFormular();
}

void DrawScreen(void)
{
	unsigned i;
	ReserveScreen(DScreen.x, DScreen.y, DScreen.x + DScreen.w - 1, DScreen.y + DScreen.h - 1);
	PrintAt(2 * DScreen.x + DScreen.w - Length(DScreen.Title) / 2, DScreen.y, DScreen.Title);
	for (i = 1; i <= DScreen.n; i++)
		DrawObject(i);
	DScreenActive = 1;
	ScreenFormular();
}

/************************************************************************/

static unsigned FindObject(unsigned mx, unsigned my)
{
	unsigned i;
	if (mx < DScreen.x || my < DScreen.y) return 0;
	mx -= DScreen.x; my -= DScreen.y;
	for (i = 1; i <= DScreen.n; i++)
		if (mx >= DScreen.Obj[i].x && my >= DScreen.Obj[i].y && mx < DScreen.Obj[i].x + DScreen.Obj[i].w && my < DScreen.Obj[i].y + DScreen.Obj[i].h)
			return i;
	return 0;
}

static unsigned FindFlags(unsigned start, BITSET f)
{
	unsigned i;
	for (i = start; i <= DScreen.n; i++)
		if ((DScreen.Obj[i].Flags & f) != 0)
			return i;
	return 0;
}

static void EditObject(unsigned e, char ch)
{
	int ok;
	if (ch >= ' ') {
		if (BigText & DScreen.Obj[e].Flags)
			ok = Length(DScreen.Obj[e].Text) + Length(DScreen.Obj[e].Input)  < DScreen.Obj[e].w - 1;
		else
			ok = (Length(DScreen.Obj[e].Text) + Length(DScreen.Obj[e].Input) + 1) / 2 < DScreen.Obj[e].w;
		if (ok) {
			/* Ein Zeichen jenseits von ASCII kommt als Codepoint
			   herein und geht als UTF-8 in das Feld -- alles in
			   dieser Engine traegt UTF-8, ein Eingabefeld auch.
			   Frueher landete hier das Atari-Byte, und der Name
			   war danach in einem Spielstand, der kein gueltiges
			   UTF-8 mehr ist, und ein Dialog erkannte sein
			   Stichwort nicht wieder. */
			unsigned l = Length(DScreen.Obj[e].Input);
			if (WaitInputCodepoint >= 0x80) {
				/* Der Codepoint, nicht das Byte: ein Zeichen ohne
				   Atari-Entsprechung hat keins (FremdesZeichen). */
				char puf[8];
				size_t n = Utf8Aus(WaitInputCodepoint, puf, sizeof puf);
				if (n > 0 && l + n < sizeof DScreen.Obj[e].Input)
					memcpy(DScreen.Obj[e].Input + l, puf, n + 1);
			} else {
				DScreen.Obj[e].Input[l + 1] = '\0';
				DScreen.Obj[e].Input[l] = ch;
			}
		}
	} else if (ch == '\010' && Length(DScreen.Obj[e].Input) > 0) { /* Backspace */
		/* Ein ganzes Zeichen zurueck, nicht ein Byte: ein Umlaut ist
		   als UTF-8 zwei Bytes, und ein halb geloeschtes Zeichen
		   hinterlaesst einen kaputten String. */
		unsigned l = Length(DScreen.Obj[e].Input);
		while (l > 0
		    && ((unsigned char)DScreen.Obj[e].Input[l-1] & 0xC0) == 0x80)
			l--;
		if (l > 0) l--;
		DScreen.Obj[e].Input[l] = '\0';
	}
	else if (ch == '\033')
		*DScreen.Obj[e].Input = *"";
}

/* Was den Fokus tragen kann: was ein Klick waehlt, schaltet oder
   beschreibt. */
static int Fokussierbar(unsigned i)
{
	return ((Exit | Selectable | Editable) & DScreen.Obj[i].Flags) != 0;
}

/* Der naechste in einer Richtung (8 2 4 6), nach dem, was am Schirm
   steht: nur was ganz auf jener Seite liegt -- nach Kanten, nicht nach
   Mitten; ein breiter Schalter ueber zwei Knoepfen liegt mit seiner
   Mitte rechts vom linken und ist doch nicht sein rechter Nachbar.
   Am naechsten ist, was den kleinsten Abstand hat, die Abweichung quer
   zur Richtung (zwischen den Mitten, in halben Kacheln) doppelt
   gezaehlt. Hoch und runter gehen herum, wo nichts mehr kommt -- eine
   Liste untereinander ist das haeufigste Menue --, links und rechts
   nicht. */
static unsigned FokusNachbar(unsigned von, char richtung)
{
	ObjectType *a = &DScreen.Obj[von];
	int ah = (int)(a->h ? a->h : 1);
	int ax = 2 * (int)a->x + (int)a->w, ay = 2 * (int)a->y + ah;
	int waag = richtung == '4' || richtung == '6';
	unsigned i, best = 0, rund = 0;
	long bestW = 0, rundW = 0;
	for (i = 1; i <= (unsigned)DScreen.n; i++) {
		ObjectType *o = &DScreen.Obj[i];
		int oh = (int)(o->h ? o->h : 1), abstand, quer;
		long w;
		if (i == von || !Fokussierbar(i)) continue;
		switch (richtung) {
		case '6': abstand = (int)o->x - (int)(a->x + a->w); break;
		case '4': abstand = (int)a->x - (int)(o->x + o->w); break;
		case '2': abstand = (int)o->y - ((int)a->y + ah); break;
		default:  abstand = (int)a->y - ((int)o->y + oh); break;
		}
		quer = waag ? abs(2 * (int)o->y + oh - ay)
		            : abs(2 * (int)o->x + (int)o->w - ax);
		if (abstand >= 0) {
			w = 2L * abstand + 2L * quer;
			if (!best || w < bestW) { best = i; bestW = w; }
		} else if (!waag && (richtung == '2' ? (int)o->y + oh <= (int)a->y
		                                     : (int)o->y >= (int)a->y + ah)) {
			/* Herum: der fernste auf der anderen Seite. */
			w = -4L * abstand - quer;
			if (!rund || w > rundW) { rund = i; rundW = w; }
		}
	}
	return best ? best : rund;
}

/* Tab: der naechste in der Reihenfolge der Objekte, rundherum. */
static unsigned FokusFolge(unsigned von, int zurueck)
{
	unsigned n = (unsigned)DScreen.n, k, i = von;
	for (k = 0; k < n; k++) {
		i = zurueck ? (i <= 1 ? n : i - 1) : (i >= n ? 1 : i + 1);
		if (Fokussierbar(i)) return i;
	}
	return von;
}

unsigned HandleScreen(void)
{
	unsigned i, mx, my, edit, newedit, ende;
	BITSET mb;
	char mch;

	ende = 0;
	edit = FindFlags(1, Editable);
	newedit = edit;
	if (edit != 0) {
		DScreen.Obj[edit].Flags |= Edited;
		DrawObject(edit);
		BildschirmTastatur(1);
	}

	/* Return nimmt, was es immer nahm: das Feld, sonst den ersten
	   Knopf. */
	DScreen.Fokus = edit ? edit : FindFlags(1, Exit);
	DScreen.FokusGezeigt = 0;
	ZurueckAnbieten(DScreen.Zurueck != 0);
	while (ende == 0) {
		WaitInput(&mx, &my, &mb, &mch, -1); mx = mx / 16; my = my / 16;
		if (!mb && (mch == ZurueckTaste || (mch == 27 && edit == 0))) {
			ende = DScreen.Zurueck;   /* ohne Rueckweg: nichts */
		} else if (!mb && DScreen.Fokus != 0
		        && ((TastePfeil && (mch == '2' || mch == '4' || mch == '6' || mch == '8'))
		            || mch == '\t')) {
			unsigned alt = DScreen.Fokus, neu;
			neu = mch == '\t' ? FokusFolge(alt, TasteUmschalt)
			                  : FokusNachbar(alt, mch);
			if (neu == 0) neu = alt;
			DScreen.Fokus = neu;
			DScreen.FokusGezeigt = 1;
			if (Editable & DScreen.Obj[neu].Flags) newedit = neu;
			DrawObject(alt);
			DrawObject(neu);
			BildGeaendert();
		} else if (mb) {
			i = FindObject(mx, my);
			if (i != 0) {
				if (Selectable & DScreen.Obj[i].Flags) {
					DScreen.Obj[i].Flags = DScreen.Obj[i].Flags ^ Inverted;
					DrawObject(i);
				}
				if (Editable & DScreen.Obj[i].Flags)
					newedit = i;
				if (Exit & DScreen.Obj[i].Flags) {
					ende = i;
					DScreen.Obj[i].Flags |= Inverted;
					DrawObject(i);
					WaitTime(0);
				}
			}
		} else if (mch > '\0' && mch != '\015' && edit != 0) {
			EditObject(edit, mch);
			DrawObject(edit);
		} else if (mch >= '1' && mch <= '9' && edit == 0 && !TastePfeil) {
			/* Digit 1-9: select N-th Exit object (HASCS II keyboard nav) */
			unsigned target = mch - '0', count = 0;
			for (unsigned j = 1; j <= (unsigned)DScreen.n; j++) {
				if (Exit & DScreen.Obj[j].Flags) {
					if (++count == target) {
						ende = j;
						DScreen.Obj[j].Flags |= Inverted;
						DrawObject(j);
						WaitTime(0);
						break;
					}
				}
			}
		} else if (mch == '\015') {
			unsigned f = DScreen.Fokus;
			if (f != 0 && !(Editable & DScreen.Obj[f].Flags)) {
				/* Der Knopf im Fokus, wie Return den ersten nahm: ohne
				   Aufblitzen und ohne weiteres Warten; ein Schalter
				   schaltet. */
				if (Exit & DScreen.Obj[f].Flags) {
					ende = f;
				} else if (Selectable & DScreen.Obj[f].Flags) {
					DScreen.Obj[f].Flags ^= Inverted;
					DrawObject(f);
				}
			} else if (edit == 0) {
				/* RETURN without active edit: select first Exit */
				ende = FindFlags(1, Exit);
			} else {
				newedit = FindFlags(edit + 1, Editable);
				if (newedit == 0)
					ende = edit;
			}
		}
		if (newedit != edit && newedit != 0) {
			if (Editable & DScreen.Obj[DScreen.Fokus].Flags)
				DScreen.Fokus = newedit;
			DScreen.Obj[edit].Flags &= ~Edited;
			DrawObject(edit);
			edit = newedit;
			DScreen.Obj[edit].Flags |= Edited;
			DrawObject(edit);
		}
	}
	ZurueckAnbieten(0);
	DScreen.Fokus = 0;
	DScreen.FokusGezeigt = 0;
	if (FindFlags(1, Editable) != 0)
		BildschirmTastatur(0);
	return ende;
}

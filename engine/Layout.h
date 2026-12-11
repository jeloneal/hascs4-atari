#ifndef HASCS4_LAYOUT_H
#define HASCS4_LAYOUT_H

/* Wo was im Fenster steht -- in echten Fensterpixeln, aus der Groesse des
 * Fensters abgeleitet und aus nichts sonst (PLAN-UI, Schritt 7, L1).
 *
 * Entschieden von Lew Palm am 2026-10-07: der logische 640x400-Schirm und
 * das 40x25-Raster fallen. So viel Platz wie moeglich fuer die Welt, ohne
 * den Rahmen, der sie umgab; die Anzeige rechts behaelt ihren Aufbau, und
 * in einem Fenster, das hoeher ist als breit, wandert sie unter die Welt.
 *
 * Waehrend des Umzugs ist der alte Schirm nicht mehr der Schirm, sondern
 * die Quelle: seine Bereiche -- die Welt ohne Rahmen, die Anzeige, der
 * Levelname, ein offenes Fenster -- werden einzeln in diese Rechtecke
 * gelegt. Was noch keinen eigenen Platz hat (Charaktermaske, Startmenue,
 * Titelbild), zeigt den alten Schirm als Ganzes, eingepasst. Das ist der
 * Modus LayoutAltschirm.
 *
 * Alles hier ist eine reine Funktion seiner Argumente. Das ist die
 * Bedingung dafuer, dass es sich ueber ein Dutzend Fenstergroessen pruefen
 * laesst, ohne ein Fenster zu oeffnen. */

typedef struct { float x, y, w, h; } LayoutRect;

#define LayoutSpielansicht 0
#define LayoutAltschirm    1

typedef struct {
	int        modus;      /* LayoutSpielansicht oder LayoutAltschirm */
	int        hoch;       /* Anzeige unter statt neben der Welt */
	int        zweispaltig; /* hochkant und breit: Anzeige in zwei Spalten */
	/* Im Hochformat stehen die Meldungen auf einem Zettel unten links
	   in der Welt, und die Anzeige ist nur so hoch wie Kopf, Werte,
	   Ausruestung und Symbolreihe (Lew Palm, 2026-10-16) -- darunter
	   stand ein Feld fuer vier Zeilen, das meist leer war, und die
	   Welt bekam fest 62 % der Hoehe. AnzMeldungen liegt dann in
	   der Welt. */
	int        meldungenInWelt;
	/* Vor dem Spiel (Titelmaske, Name) zeigt die Anzeige nur ihren
	   Kopf; die Meldungen -- das Copyright -- stehen dann darunter in
	   ihr und nicht auf dem Zettel, den ein Titelfenster verdeckte.
	   Gesetzt von der Anzeige auf einer Kopie des Layouts. */
	int        meldungenUnterKopf;
	float      fensterW, fensterH;
	/* Wie viel der Seite ueber der Bildschirmtastatur frei ist, in
	   Pixeln von oben, wo die Seite es durch Schrumpfen sagt
	   (LayoutSeiteMessen); 0: unbekannt, dann die obere Haelfte. */
	float      tastaturFrei;
	unsigned   weltKacheln; /* Kacheln je Seite des Sichtbereichs, 2r+1 */
	LayoutRect welt;       /* der sichtbare Teil der Welt, ohne Rahmen */
	/* Mehr Welt auf breiten Schirmen (PLAN-UI Schritt 7, L6): das
	   Fenster zeigt weltSpalten x weltZeilen Kacheln, je kachel Pixel
	   gross, ab Sichtkachel (weltVonX, weltVonY) -- mittig im
	   Sichtbereich. Quadratisch nur, wo das Fenster es ist. */
	float      kachel;
	unsigned   weltSpalten, weltZeilen;
	unsigned   weltVonX, weltVonY;
	/* Wo Sichtkachel (weltVonX, weltVonY) beginnt. Die Welt fuellt ihre
	   ganze Flaeche (Lew Palm, 2026-10-12: keine Raender), die Zahl der
	   Spalten ist aber ungerade, damit der Held in der Mitte steht --
	   also ragt das Raster links und rechts bis zu einer halben Kachel
	   ueber `welt` hinaus, und die aeusseren Spalten sind angeschnitten. */
	float      weltRasterX, weltRasterY;
	LayoutRect anzeige;    /* die Anzeige rechts (oder unten) */
	LayoutRect banner;     /* der Levelname, ueber der Anzeige */
	float saeuleW;         /* wie breit die Saeule darin ist, wo ihr Papier
	                          breiter ist als sie (quer mit Finger, fuer
	                          die kurze Leiste); 0: so breit wie es */
	LayoutRect altschirm;  /* der ganze alte Schirm, eingepasst */
	int        fensterOffen;
	int        fensterNeu; /* neu gesetzt, mittig in Anzeigegroesse (L3) */
	LayoutRect fensterQuelle, fensterZiel;  /* ein offenes Fenster */
	/* Ein Fenster aus Fliesstext wird neu umbrochen (FensterFliessZeilen):
	   so viele Zeilen in dieser Zeilenhoehe, und ab welcher es zeigt,
	   wenn nicht alle hineinpassen (die neuesten stehen unten). */
	int        fensterFliess;
	float      fensterZeile;
	unsigned   fensterZeilen, fensterAb;
	/* Wo es steht, in Zeilen von oben, mit Bruchteil -- es scrollt in
	   Pixeln (fensterAb ist der ganze Teil), und wie viele Zeilen es
	   zeigt. Gleitet es gerade, ist fensterGleitet gesetzt. */
	float      fensterOben, fensterSeite;
	int        fensterGleitet;
	/* Wie dick sein Rahmen ist (sonst eine Zeile), und ob es die ganze
	   Seite hat, weil fuer Welt und Anzeige kein Platz ist (am Handy quer
	   mit Tastatur, LayoutKnappPunkte). */
	float      fensterRahmen;
	int        fensterVoll;
	float      fensterKopf;   /* Hoehe der Titelzeile des Partners, oder 0 */
	float      fensterFuss;   /* Hoehe der Fusszeile eines Gespraechs (Knopf "Weiter"), oder 0 */
	/* Ueber einer niedrigen Bildschirmtastatur eine knappe Leiste (Lew
	   Palm, 2026-10-26): ohne Kirchners Rahmen und Kopf, volle Breite;
	   rechts bleibt fuer das Kreuz frei, was fensterRechtsFrei sagt. */
	int        fensterKnapp;
	float      fensterRechtsFrei;
	/* Ein Formular (Formular.h) statt der Zellen des Fensters: gesetzt
	   aus seinem Modell, Klicks nach Bedeutung. */
	int        fensterFormular;
	/* Die kurze Symbolreihe und das Kontextmenue (Lew Palm, 2026-10-20):
	   unter der neuen Grafik zeigt die Symbolreihe nur Rucksack, Karte,
	   Ausruhen und System; Leiter und Reiten stehen als Knoepfe neben
	   dem Helden, wo sie gerade etwas tun (kontextZahl, je Knopf das
	   Feld der Symbolreihe, das er ausloest). LayoutBerechnen laesst
	   beides leer, LayoutJetzt fuellt es. */
	int        leisteKurz;
	/* Wer reitet, findet in der kurzen Leiste vorn "Absteigen" -- Feld 2
	   (Lew Palm, 2026-10-21: neben dem Helden schwebte es die ganze Zeit). */
	int        leisteReiten;
	unsigned   kontextZahl;
	int        kontextFeld[3];
	/* Die Lupe ist gewaehlt: der naechste Klick auf die Welt sieht an
	   (LupeNimmt, Global.c). Ihr Knopf steht dann gedrueckt. */
	int        lupeAn;
	/* Ebenso der Mund: der naechste Klick auf die Welt spricht an. */
	int        mundAn;
} LayoutTyp;

/* Die Rechtecke fuer ein Fenster von w x h Pixeln. `welt` ist die Zahl der
   Weltkacheln je Seite (2r+1), `modus` sagt, ob die Spielansicht gilt.
   Ein offenes Fenster des alten Schirms (Kachelecken, einschliesslich)
   gibt man mit LayoutFenster dazu: `neu` heisst, es wird neu gesetzt und
   steht mittig ueber der Welt in der Groesse der Anzeige; sonst liegt es
   im Massstab der Welt dort, wo es im alten Schirm lag. */
/* Wie gross ein Punkt ist, in Pixeln, und ob ein Finger tippt (Lew Palm,
   2026-10-16). Ein Punkt ist, was das System so nennt -- Android dp,
   Apple-Punkt, CSS-Pixel --, SDL sagt es mit SDL_GetWindowDisplayScale.
   Danach haelt LayoutBerechnen Mindestgroessen: eine Weltkachel
   LayoutKachelPunkte, eine Zeile der Anzeige LayoutZeilePunkte (oder so
   breit, wie das Fenster die Anzeige laesst). Wo die Mindestgroesse nicht
   passt, zeigt die Welt weniger Kacheln -- die Regeln haengen nicht daran.
   0 heisst: keine Mindestgroessen (die Tests, die Fenster in alten
   Pixeln messen). */
void LayoutMassSetzen(float pixelProPunkt, int finger);
float LayoutPixelProPunkt(void);
/* Ob ein Finger tippt (LayoutMassSetzen). */
int LayoutFinger(void);
/* Der Zoom des Spielers: ein Faktor auf die Weltkachel, nach den
   Mindestmassen -- zwei Finger im Browser, Strg und Mausrad am Desktop.
   Die Anzeige zoomt nicht mit; ihre Groesse ist die Lesbarkeit. */
#define LayoutZoomMin 0.5f
#define LayoutZoomMax 3.0f
void LayoutZoomSetzen(float zoom);
float LayoutZoom(void);
#define LayoutKachelPunkte(finger) ((finger) ? 32.0f : 24.0f)
#define LayoutZeilePunkte(finger)  ((finger) ? 20.0f : 12.0f)
/* Und Hoechstmasse (Lew Palm, 2026-10-17): auf einem grossen Schirm --
   4K auf 40 Zoll -- zeigt die Welt mehr, statt dass alles mitwaechst; die
   Anzeige bleibt so gross wie auf Full-HD (dort 41,5 pt, und das ist
   gut). Ein Finger braucht keine groessere Zeile als 36 pt. */
#define LayoutKachelHoechstens       56.0f
#define LayoutZeileHoechstens(finger) ((finger) ? 36.0f : 44.0f)
void LayoutBerechnen(LayoutTyp *l, float w, float h, unsigned welt, int modus);
void LayoutFenster(LayoutTyp *l, unsigned x1, unsigned y1,
                   unsigned x2, unsigned y2, int neu);
/* Wie viele Zeilen der Text des offenen Fensters braucht, in Schrift der
   Zeilenhoehe `zeile` und auf `breite` Pixel umbrochen -- 0, wenn er nicht
   fliessen darf. Gesetzt von der Anzeige (Anzeige.c); ohne sie fliesst
   nichts. */
extern unsigned (*FensterFliessZeilen)(float zeile, float breite);
/* Die erste Zeile (in derselben Schrift und Breite) des ersten Absatzes,
   der mit Zeile `quelle` des Protokolls oder spaeter beginnt; die Zahl
   aller Zeilen, wenn keiner. */
extern unsigned (*FensterFliessZeileAb)(float zeile, float breite, unsigned quelle);
/* Das Gespraech, dem das offene Fenster gehoert (Output.h:
   GespraechNummer), oder 0. Ein Gespraech behaelt Breite und Schrift,
   bis es endet, auch wenn ein Dialog sein Fenster schliesst und neu
   oeffnet (#WINDOW); seine Hoehe waechst und schrumpft nie (Lew Palm,
   2026-10-22). Gesetzt von der Anzeige. */
extern unsigned long (*FensterGespraech)(void);

/* Ein Gespraech scrollen: um `zeilen` (nach unten positiv), gleitend. */
void LayoutGespraechScrollen(float zeilen);
/* Ein Gespraech unter dem Finger schieben: um `pixel` Fensterpixel (nach
   unten positiv), sofort und ohne Gleiten -- der Text klebt am Finger
   (Lew Palm, 2026-10-23: zeilenweise und hakelig war "nicht so gut, wie
   man das heutzutage erwarten wuerde"). */
void LayoutGespraechSchieben(float pixel);
/* Wo das Gespraech steht, in Zeilen von oben, und wie hoch eine Zeile in
   Fensterpixeln ist (fuer Tests). */
float LayoutGespraechOben(void);
float LayoutGespraechZeile(void);
/* Beim naechsten Legen ab Zeile `quelle` des Protokolls zeigen -- das,
   was der Spieler noch nicht gelesen hat --, oder ans Ende, wenn alles
   von dort an hineinpasst. */
void LayoutGespraechZeigen(unsigned quelle);
/* Steht die Ansicht am Ende (beim zuletzt gelegten Fenster)? */
int LayoutGespraechAmEnde(void);
/* Wie viele Zeilen das zuletzt gelegte Gespraechsfenster zeigt. */
float LayoutGespraechSeite(void);
/* Wie lange ein Scrollschritt gleitet, in Millisekunden, und die Uhr,
   nach der er es tut (ohne Uhr springt er). Tests setzen 0. */
extern unsigned LayoutGleitMs;
extern unsigned long (*LayoutUhr)(void);
/* Eine Rolle: wo eine Liste oder ein Text steht, in Zeilen von oben,
   zwischen 0 und max -- das Gespraech und die Spielwahl scrollen mit ihr
   (Lew Palm, 2026-10-25: "vielleicht sogar mit dem gleichen Code"). Ein
   Ziel (Rad, Tasten) gleitet ueber LayoutGleitMs hin und beginnt dort,
   wo sie gerade steht; ein Finger schiebt sofort, ohne Gleiten, und der
   Schwung danach kommt von der Seite (web/shell.html). */
typedef struct {
	float ziel, von, max;
	unsigned long seit;
} LayoutRolle;
float LayoutRolleJetzt(const LayoutRolle *r);
void  LayoutRolleZiel(LayoutRolle *r, float ziel);
void  LayoutRolleSchieben(LayoutRolle *r, float um);
int   LayoutRolleGleitet(const LayoutRolle *r);
/* Wird das Ende kuerzer, rueckt die Rolle mit, ohne zu gleiten. */
void  LayoutRolleMax(LayoutRolle *r, float max);
/* Wie breit Bild und Name des Gespraechspartners in der Titelzeile sind,
   bei dieser Zeilenhoehe (gesetzt von der Anzeige, die den Kopf setzt):
   ein Fenster aus Fliesstext wird mindestens so breit. */
extern float (*FensterKopfBreite)(float zeile);
/* Wie hoch die Titelzeile des Partners ist, in Zeilen. */
#define LayoutKopfZeilen 1.5f
/* Ob ein Formular gerade als Formular gesetzt wird (Anzeige.c: nicht
   unter Kirchners Grafik, die das alte Raster zeigt). Liegt und trifft
   ein Fenster nach seinem Formular, waehrend das Raster gezeichnet ist,
   trifft kein Tippen seinen Knopf (Lew Palm, 2026-10-17, am Handy unter
   F1). Ohne Anzeige: ja. */
extern int (*FensterFormularGesetzt)(void);
/* Ob die Bildschirmtastatur offen ist (System.c, BildschirmTastatur).
   Mit einem Finger steht ein Textfenster dann oben auf der Seite, in der
   Haelfte ueber der Tastatur -- dasselbe Fenster, mit Rahmen, Breite und
   Schrift (Lew Palm, 2026-10-22; bis dahin nahm es die ganze Seite). Ein
   Formular nimmt weiter die ganze Seite, wenn es nicht anders passt. */
void LayoutTastaturSetzen(int an);
/* Nach welcher Groesse gelegt wird, wenn die Seite ow x oh misst. */
float LayoutSeiteMessen(float ow, float oh, float *w, float *h);
/* Ob ein Fenster aus Fliesstext eine Titelzeile fuer den Gespraechs-
   partner hat (Output.c, GespraechSetzen): LayoutTyp.fensterKopf. */
void LayoutGespraechKopf(int an);

/* Wie viele Kacheln der Welt ein Fenster von w x h Pixeln zeigen will,
   wenn der Sichtbereich es zulaesst: in der knapperen Richtung die 23
   des Originals, in der anderen, so viele hineinpassen -- ungerade, damit
   der Spieler in der Mitte steht, und hoechstens 2 * LayoutSichtMax + 1. */
#define LayoutSichtMax 127
void LayoutWeltWunsch(float w, float h, unsigned *spalten, unsigned *zeilen);

/* Die Sichtkachel unter dem Fensterpunkt (fx, fy); 0, wenn er nicht auf
   der Welt liegt. */
int LayoutWeltBei(const LayoutTyp *l, float fx, float fy,
                  unsigned *vx, unsigned *vy);

/* Welche Sichtkachel auf Kachel 1 des alten Schirms steht: er traegt die
   mittleren 23 x 23 des Sichtbereichs. */
unsigned LayoutAltVersatz(unsigned weltKacheln);

/* Wo im Fenster der Teil der Welt steht, den der alte Schirm traegt (die
   Quelle ist LayoutWeltQuelle mit hoechstens 23 Kacheln). */
LayoutRect LayoutAltWelt(const LayoutTyp *l);

/* Die Bereiche des alten Schirms, in dessen Punkten (640 x 400). */
LayoutRect LayoutWeltQuelle(unsigned welt);
LayoutRect LayoutAnzeigeQuelle(void);
LayoutRect LayoutBannerQuelle(void);
LayoutRect LayoutAltQuelle(void);

/* Fensterpixel -> Punkt des alten Schirms und zurueck. 0, wenn der Punkt
   in keinem Bereich liegt -- ein Klick auf schwarzen Rand trifft nichts. */
int LayoutFensterNachAlt(const LayoutTyp *l, float fx, float fy,
                         float *ax, float *ay);
int LayoutAltNachFenster(const LayoutTyp *l, float ax, float ay,
                         float *fx, float *fy);

/* Wo die Karte steht (PLAN-UI Schritt 7, L4): ueber der Welt, in
   Fensterpixeln, und oben eine Kachelzeile fuer ihren Kopf (Levelname,
   Bedienung). Im Altschirm dort, wo die Welt im eingepassten alten
   Schirm liegt. `kopf` darf NULL sein. */
LayoutRect LayoutKarte(const LayoutTyp *l, LayoutRect *kopf);

/* Das Kreuz eines offenen Fensters am Handy (ZurueckTaste): oben rechts
   in ihm, ein Tippziel gross (44 pt). 0 ohne Fenster und mit der Maus. */
int LayoutZurueckKnopf(const LayoutTyp *l, LayoutRect *r);
/* Der Knopf "Weiter" eines Gespraechs (Lew Palm, 2026-10-24): unten
   rechts in seiner Fusszeile, mindestens ein Fingerziel hoch. 0, wenn
   das Fenster keine hat (kein fliessendes Gespraech). */
int LayoutWeiterKnopf(const LayoutTyp *l, LayoutRect *r);

/* Die Anzeige von innen (PLAN-UI Schritt 7, L2).
 *
 * Sie wird nicht mehr aus dem alten Schirm kopiert, sondern aus dem
 * Spielzustand gezeichnet, und zwar Teil fuer Teil an das Rechteck, das
 * LayoutAnzeigeTeil dafuer nennt. Dieselbe Funktion sagt, was ein Klick
 * trifft: wer einen Teil verschiebt, verschiebt seinen Klick mit. Das ist
 * die Aussage, die frueher MenueFeldBei fuer die Symbolreihe allein
 * machte, jetzt fuer die ganze Anzeige und in Fensterpixeln. */
enum {
	AnzLevelname,      /* der Name des Levels, ganz oben */
	AnzName,           /* der Name des Helden */
	AnzWerte,          /* die Basiswerte, drei Zeilen */
	AnzStand,          /* EP, Grad, Nahrung -- TP, Gold */
	AnzHandRechts,     /* die vier Ausruestungszeilen, anklickbar */
	AnzHandLinks,
	AnzRuestung,
	AnzRing,
	AnzMenue,          /* AnzMenue + i: das i-te Feld der Symbolreihe */
	AnzMeldungen = AnzMenue + 7,
	AnzKontext,        /* AnzKontext + i: der i-te Knopf neben dem Helden */
	AnzLupe = AnzKontext + 3, /* die Lupe, nur in der kurzen Leiste */
	AnzMund,           /* der Mund, ebenso (2026-10-24) */
	AnzTeile
};
#define AnzMenueFelder 7
/* So viele Knoepfe hat das Kontextmenue hoechstens: zwei fuer eine
   Leiter, einer zum Reiten. */
#define LayoutKontextMax 3
/* Ein Knopf neben dem Helden, der kein Feld der Symbolreihe ist, sondern
   ein Rechtsklick auf ein Feld daneben (KontextAktionen, Global.c). */
#define KontextUntersuchen 100
/* Die Felder der Symbolreihe, die die kurze Leiste nicht mehr zeigt:
   Leiter hinauf, Leiter hinunter, Reiten. */
#define LayoutKurzWeg 3
/* Ein Knopf des Kontextmenues ist mindestens so gross, in Punkten. */
#define LayoutKontextPunkte(finger) ((finger) ? 44.0f : 28.0f)
/* Wie gross die Meldungen gesetzt sind, in Textzeilen der Anzeige. */
#define MeldungSchriftU 0.68f
/* Um das Papier des Zettels der Meldungen liegt Raum fuer seinen Schatten,
   in Textzeilen der Anzeige: links und oben wenig, rechts und unten mehr
   (er faellt nach rechts unten). AnzMeldungen umfasst beides -- ein Teil
   zeichnet nur in seinem Rechteck. */
#define ZettelSchattenLU 0.15f
#define ZettelSchattenRU 0.45f

/* Wo Teil `teil` im Fenster steht. Leer (w = h = 0), solange keine
   Spielansicht gilt oder es den Teil nicht gibt. */
LayoutRect LayoutAnzeigeTeil(const LayoutTyp *l, int teil);
/* Wie hoch eine Textzeile der Anzeige ist, in Pixeln. */
float LayoutAnzeigeZeile(const LayoutTyp *l);
/* Die Zeilen der Meldungen, von unten gezaehlt: Zeile 0 ist die neueste.
   Wie viele es gibt, haengt von der Hoehe ab, die die Meldungen bekommen;
   jede ist so hoch wie in jedem Fenster, damit mehr Platz mehr Zeilen
   heisst und nicht mehr Luft zwischen acht. */
unsigned LayoutMeldungsZeilen(const LayoutTyp *l);
LayoutRect LayoutMeldungsZeile(const LayoutTyp *l, unsigned i);
/* Der anklickbare Teil unter einem Fensterpunkt, oder -1. */
int LayoutAnzeigeBei(const LayoutTyp *l, float fx, float fy);
/* Uebergang, bis die Spiellogik Bedeutungen statt Koordinaten nimmt: der
   Punkt des alten Schirms, auf dem dieser Teil lag, und umgekehrt der
   Teil, den ein Punkt des alten Schirms meint (oder -1). */
int LayoutAnzeigeAlt(int teil, float *ax, float *ay);
int LayoutAnzeigeAusAlt(float ax, float ay);

/* Das Kontextmenue, wie das Spiel es zwischen zwei Zuegen setzt: n
   Knoepfe, je das Feld der Symbolreihe, das er ausloest. LayoutJetzt
   uebernimmt es in jedes Layout der Spielansicht, zusammen mit der Frage,
   ob die Symbolreihe kurz ist (LayoutLeisteKurzFrage, gesetzt von der
   Anzeige; ohne sie ist sie es nicht). */
void LayoutKontextSetzen(unsigned n, const int *felder);
void LayoutReitenSetzen(int reitet);
void LayoutLupeSetzen(int an);
void LayoutMundSetzen(int an);
void LayoutKontextUebernehmen(LayoutTyp *l);
extern int (*LayoutLeisteKurzFrage)(void);
/* Ob ein Teil ein Knopf des Kontextmenues ist. */
int LayoutIstKontext(int teil);

/* Das Layout, mit dem zuletzt ins Fenster gezeichnet wurde -- danach
   richtet sich, was ein Klick trifft. */
const LayoutTyp *LayoutAktuell(void);
void LayoutSetzen(const LayoutTyp *l);

#endif

#ifndef HASCS4_ZEILENSATZ_H
#define HASCS4_ZEILENSATZ_H
/* Zeilensatz -- wie eine Fensterzeile proportional gesetzt wird
 * (2026-10-12, Entwurf "Kirchner", Lew Palm).
 *
 * Ein Fenster ist in Zeichenzellen geschrieben: die Autoren haben mit
 * Leerzeichen eingerueckt, zentriert, Blocksatz gemacht, Spalten und
 * Preislisten mit Punkten gefuellt und Rahmen aus Sternen gezogen. In
 * Garamond ist jedes Zeichen anders breit, und wer die Zeile einfach
 * hintereinander setzt, verliert das alles. Gemessen ueber alle 27
 * Spiele (28086 Textzeilen, ~/exchange/dialog_festbreite.txt) sind 872
 * Zeilen tabellen- oder bildartig; daraus diese Regeln:
 *
 *  - Prosa wird proportional gesetzt, ab der Zelle, in der sie beginnt;
 *    eine Einrueckung bleibt also. Zwei oder drei Leerzeichen (Blocksatz)
 *    werden eines.
 *  - Ab vier Leerzeichen beginnt ein neues Stueck, und es steht an seiner
 *    alten Spalte ("fuerstlich belohnen.          gez. D.").
 *  - Acht oder mehr Punkte vor weiterem Text sind Fuehrungspunkte: was
 *    danach kommt, steht an seiner Spalte, und die Punkte werden
 *    dazwischen neu gefuellt ("Bier ........ 50 GS"). Weniger Punkte, oder
 *    Punkte am Zeilenende, sind Auslassungspunkte und bleiben Text.
 *  - Eine Zeile mit gleich viel Leerraum links und rechts (bis auf zwei
 *    Zellen, mindestens vier auf jeder Seite) ist zentriert und wird im
 *    Fenster zentriert gesetzt -- es sei denn, ein Bild steht darin.
 *  - Eine Zeile mit vier gleichen Rahmenzeichen in Folge ("====",
 *    "****", "∙∙∙∙") oder mit demselben Rahmenzeichen am Anfang und am
 *    Ende (" *      Text     *") ist ein Bild aus Zeichen und bleibt in
 *    festen Zellen -- proportional fiele es auseinander.
 *  - Eine umgedrehte Zelle beginnt ein Stueck, wo die Umkehrung beginnt,
 *    und eine Zelle, die kein Zeichen traegt (ein Bild), trennt.
 */

#define ZeilensatzBild 0xFFFFFFFFu   /* eine Zelle ohne Zeichen: ein Bild */
#define ZeilenStueckLaenge 256

typedef enum { ZeileProsa = 0, ZeileMittig, ZeileFest } ZeilenArt;

typedef struct {
	unsigned von;       /* erste Zelle, in der das Stueck steht */
	unsigned laenge;    /* Zellen, die es im Original belegt */
	unsigned bis;       /* so weit darf es reichen: das naechste Stueck
	                       oder das Zeilenende */
	int umgedreht;
	int fuehrer;        /* davor stehen Fuehrungspunkte, vom Ende des
	                       vorigen Stuecks bis hier */
	char text[ZeilenStueckLaenge];   /* UTF-8, Luecken auf eine gekuerzt */
} ZeilenStueck;

/* Gliedert eine Zeile von `n` Zellen: `cp` die Codepoints (0 oder ' '
   leer, ZeilensatzBild fuer ein Bild), `umgedreht` je Zelle oder NULL.
   Schreibt hoechstens `max` Stuecke nach `st` und ihre Zahl nach
   `anzahl`; bei ZeileFest keine. */
ZeilenArt ZeileGliedern(const unsigned *cp, const unsigned char *umgedreht,
                        unsigned n, ZeilenStueck *st, unsigned max,
                        unsigned *anzahl);

/* Ein Fenster als Absaetze, die neu umbrochen werden koennen (Lew Palm,
 * 2026-10-16: der Text der Dialogfenster war am Handy zu klein, weil die
 * Zeilen der Autoren fuer eine feste Breite umbrochen sind). Eine Zeile
 * setzt die vorige fort, wenn ihr erstes Wort dort nicht mehr gepasst
 * haette oder die vorige ohne Satzzeichen (. ! ? :, auch vor einem
 * schliessenden Anfuehrungszeichen oder einer Klammer) endet -- im
 * Deutschen beginnt auch ein Substantiv gross. Nur ein Satzende, nach dem
 * das naechste Wort noch gepasst haette, ist ein gewollter Umbruch.
 * Silbentrennung ("Kriegs-" / "geschehen") wird zusammengezogen. Fuer
 * sich bleiben: eine Leerzeile (mehrere sind eine), eine zentrierte
 * Zeile, ein Listenpunkt (- * oder Ziffer mit Punkt), die Zeile mit dem
 * Eingabezeichen am Ende, eine anders eingerueckte Zeile.
 *
 * Gemessen ueber alle Dialogfenster der 27 Spiele
 * (~/exchange/dialog_absaetze.txt, ~/exchange/dialog_zweifel.txt).
 *
 * `zellen` Zeile fuer Zeile, `breite` Zellen je Zeile, `umgedreht` wie
 * zellen oder NULL. Eine Spalte, Fuehrungspunkte, eine Zeile aus
 * Rahmenzeichen oder eine umgedrehte Zelle wird eine Zeile eines Blocks
 * (FliessAbsatz.block). -1 nur, wenn eine Zelle ein Bild statt eines
 * Zeichens traegt (FliessGrund sagt es). Sonst die Zahl der Absaetze;
 * Leerzeilen am Anfang und am Ende zaehlen nicht. */
#define FliessAbsatzLaenge 2048
typedef struct {
	char text[FliessAbsatzLaenge];   /* UTF-8, Luecken auf eine gekuerzt */
	int mittig;
	int leer;                        /* eine Leerzeile, ohne Text */
	int linie;                       /* Schmuck: 1 ueber die Breite,
	                                    2 mittig in eigener Laenge */
	int antwort;                     /* FliessAntwort oder FliessEingabe */
	unsigned quelle;                 /* die Zeile, mit der er beginnt */
	unsigned bild;                   /* ein Bild des Gespraechs (1 ...), sonst 0 */
	/* Eine Zeile eines Blocks (2026-11-16): Spalten, Fuehrungspunkte,
	   ein Bild aus Zeichen, umgedrehte Zellen -- was neu umbrochen
	   auseinanderfiele. Sie bleibt in Kirchners Zellen, ein Absatz je
	   Zeile, im selben Fluss. Zeilen, zwischen denen nur Leerzeilen
	   stehen, sind ein Block (dieselbe Nummer, 1 ...) und werden
	   gemeinsam gesetzt, damit ihre Spalten untereinander stehen. */
	unsigned block;
	unsigned von;                    /* Block: Zelle des ersten Zeichens */
	unsigned spalten;                /* Block: Zellen der Quellzeile */
	unsigned char umgedreht[32];     /* Block: je Zelle ab `von` ein Bit */
} FliessAbsatz;
int FliessAbsaetze(const unsigned *zellen, const unsigned char *umgedreht,
                   unsigned breite, unsigned zeilen, FliessAbsatz *aus, int max);

/* Warum ein Fenster nicht fliesst: der Grund des letzten -1 von
   FliessAbsaetze/FliessAbsaetzeZeilen oder der Pruefungen des Fensters
   (Anzeige.c), und die Zeile des Protokolls oder Fensters, an der es lag. */
typedef enum {
	FliessGrundKeiner = 0,
	FliessGrundBild,          /* eine Zelle traegt ein Bild, kein Zeichen */
	FliessGrundUmgedreht,     /* eine umgedrehte Zelle */
	FliessGrundFest,          /* ein Bild aus Zeichen (ZeileFest) */
	FliessGrundFuehrung,      /* Fuehrungspunkte: eine Preisliste */
	FliessGrundSpalte,        /* Stuecke weit auseinander: Spalten */
	FliessGrundZahl,          /* ein Stueck nur aus einer Zahl */
	FliessGrundStuecke,       /* keine oder mehr als acht Stuecke */
	FliessGrundLang,          /* zusammengefuegt zu lang */
	FliessGrundFremdeTinte,   /* Tinte im Fenster, die kein Zeichen ist */
	FliessGrundBildOhnePunkte,/* ein Bild im Protokoll ohne seine Punkte */
	FliessGrundMarke,         /* eine Markierung (Rucksack, Menue) */
	FliessGrundZuViel,        /* mehr Absaetze, als gehalten werden */
	FliessGrundZahlEnde
} FliessGrundTyp;
extern FliessGrundTyp FliessGrund;
extern unsigned FliessGrundZeile;
const char *FliessGrundName(FliessGrundTyp g);

/* Dasselbe ueber das Protokoll eines Gespraechs (Output.h): je Zeile ihre
 * eigene Breite (`zeilenBreite`, 0 = `breite`) und ihre Art
 * (`zeilenArt`): eine Antwort des Spielers (FliessAntwort) oder die
 * Eingabe, die er gerade tippt (FliessEingabe), ist immer ein Absatz fuer
 * sich -- davor endet einer, danach beginnt einer. */
enum { FliessZeileText = 0, FliessAntwort = 1, FliessEingabe = 2,
       FliessBildZeile = 3 };
/* Eine Zeile der Art FliessBildZeile ist ein Streifen eines Bildes; die
   erste Zelle traegt seine Nummer. Aufeinanderfolgende Streifen desselben
   Bildes sind ein Absatz (FliessAbsatz.bild) -- ein Block im Fluss. */
int FliessAbsaetzeZeilen(const unsigned *zellen, unsigned breite, unsigned zeilen,
                         const unsigned char *zeilenBreite,
                         const unsigned char *zeilenArt,
                         FliessAbsatz *aus, int max);

/* Eine Schmucklinie (FliessAbsatz.linie) auf n Zeichen: jeder Lauf
   gleicher Zeichen behaelt seinen Anteil, keiner verschwindet, solange
   n fuer jeden eines hat, und was die Rundung uebrig laesst, bekommt der
   erste. Schreibt nach aus (UTF-8, abgeschlossen, hoechstens max Bytes)
   und gibt zurueck, wie viele Zeichen es wurden. */
unsigned SchmuckDehnen(const char *text, unsigned n, char *aus, size_t max);

#endif

#ifndef HASCS4_GRAPHICS_H
#define HASCS4_GRAPHICS_H

#include <stdint.h>   /* uint16_t below; do not rely on the includer */

/*
   Grafik- und Textausgaben auf den HASCS II Bildschirm.

   Version 1.00 02.08.93
   Version 2.00 03.04.12  ;-)
*/


#define MaxSprites 160

/* Das Layout des Bildschirms -- und die eine Stelle, die es kennen soll.
 *
 * Wer die Masse des Sichtfensters aendert, aendert hier. Was sich schon
 * daraus ableitet, tut es: die Ausdehnung der Weltflaeche und der groesste
 * Sichtradius, der darauf passt (SichtRadiusFuerLayout).
 *
 * Es ist noch nicht die *einzige* Stelle, und das gehoert dazugesagt statt
 * versprochen: 122 rohe 640/400/16000 stehen ueber den Baum verstreut, 35
 * davon in Graphics.c (meist asserts) und 20 in System.c. PLAN-UI Schritt 7
 * traegt die Messung, den Plan und die Make-Pruefung, die rohe Rasterzahlen
 * ausserhalb dieses Blocks verbieten soll -- ohne sie ist "eine Stelle" ein
 * Kommentar und keine Tatsache. Genau so ist die 11 entstanden, mit dem
 * Anspruch im Kommentar daneben.
 *
 * KachelKante ist *kein* Layout: 16 Punkte legt die Atari-Grafik fest.
 */
#define KachelKante  16    /* Punkte je Kachelkante -- aus den Daten, nicht aus dem Layout */
#define RasterBreite 40    /* Kachelspalten des logischen Schirms */
#define RasterHoehe  25    /* Kachelzeilen */
#define PanelSpalte  25    /* ab hier steht die Anzeige rechts */
#define BildBreite   (RasterBreite * KachelKante)
#define BildHoehe    (RasterHoehe  * KachelKante)

/* Das Textraster. Heute genau zwei Textspalten je Kachelspalte und eine
   Textzeile je Kachelzeile -- aber das ist eine Tatsache ueber den
   Atari-ST-Schirm und nicht ueber HASCS IV, und darum steht es hier als
   abgeleitete Groesse und nicht als 80 und 25 im Maschinencode.

   Was noch *nicht* abgeleitet ist und deshalb hier benannt wird: die
   Wortpackung in SetMonoChar setzt zwei Zeichen in ein 16-Bit-Wort des
   Bildspeichers und verschiebt um acht. Eine andere Zeichenbreite
   verlangt dort echte Arbeit, keine Umbenennung. */
#define ZeichenBreite 8    /* Punkte je Textzelle, waagerecht */
#define ZeichenHoehe 16    /* und senkrecht */
#define TextRasterBreite  (BildBreite / ZeichenBreite)
#define TextRasterHoehe   (BildHoehe  / ZeichenHoehe)
#define ZeichenJeKachelX (KachelKante / ZeichenBreite)
#define ZeichenJeKachelY (KachelKante / ZeichenHoehe)

/* Das HUD rechts, und zwar *einmal*.
 *
 * Die Symbolreihe unten rechts stand an vier Stellen: PrintMenue
 * zeichnete sie (heute Anzeige.c), HandleClick entschluesselt sie noch einmal mit eigenen
 * Zahlen, die Puppet-Kachelkarte im Skill haelt eine dritte Kopie und
 * tests/playtest.sh eine vierte. Vier Kopien derselben Aussage, die
 * auseinanderlaufen koennen, ohne dass etwas scheitert -- ein Klick
 * landete dann auf dem Nachbarsymbol.
 *
 * Gezeichnet wird Feld i an Spalte MenueSpalte + i*MenueFeldBreite;
 * MenueFeldBei() ist die Umkehrung. Damit ist die Geometrie eine
 * Aussage und keine Uebereinkunft. */
#define MenueSpalte      PanelSpalte
#define MenueZeile       13
#define MenueFeldBreite  2
#define MenueFeldHoehe   2
#define MenueFelder      7

/* Die Anzeige rechts, in *Textzellen*.
 *
 * Das Kachelraster kennt nur PanelSpalte; die Beschriftungen der Anzeige
 * stehen in Textzellen, und die Umrechnung ist genau ZeichenJeKachelX.
 * Bisher stand das Ergebnis als 50, 61, 64, 75 und so fort im
 * Maschinencode -- achtzehn Zahlen, die alle dasselbe ueber das Layout
 * sagen. Die Abstaende *innerhalb* der Anzeige bleiben von Hand gesetzt:
 * sie sind fuer die Feldbreiten gewaehlt (HASCSGLO.I) und keine Folge
 * des Rasters. */
#define PanelTextSpalte (PanelSpalte * ZeichenJeKachelX)
#define PanelRechts     (RasterBreite - 2)   /* letzte Kachelspalte davon */

/* Der Rahmen des Schirms und die Trennlinien der Anzeige. Die beiden
   Balken um die Symbolreihe leiten sich aus ihr ab -- sie liegen
   unmittelbar darueber und darunter, und das ist keine Zufallszahl. */
#define SchirmRechts   (RasterBreite - 1)
#define SchirmUnten    (RasterHoehe - 1)
#define PanelTrenner   (PanelSpalte - 1)   /* die Linie links der Anzeige */
#define PanelBalkenOben  (MenueZeile - 1)
#define PanelBalkenUnten (MenueZeile + MenueFeldHoehe)
/* Die beiden Balken *innerhalb* der Anzeige: unter den Basiswerten
   (Zeilen 1..3) und unter dem EP/TP-Block (Zeilen 5..6). Eigene Zahlen,
   weil die Bloecke darueber ihre Hoehe aus den Spieldaten haben. */
#define PanelBalkenWerte       4
#define PanelBalkenAusruestung 7

/* Die Charaktermaske, in Kacheln. ReserveScreen nimmt *Ecken*, nicht
   Breite und Hoehe -- die Maske belegt also 8..30 und 2..18. Benannt,
   weil ihr Test genau das prueft: was die Maske zeichnet, bleibt in
   ihrem eigenen Rahmen. */
#define MaskeX1  8
#define MaskeY1  2
#define MaskeX2 30
#define MaskeY2 18

/* Die Maske von innen.
 *
 * Die Zeilen haengen am oberen Rand, die Spalten am linken -- damit
 * bewegt sich die Maske als Ganzes, wenn MaskeX1/MaskeY1 sich bewegen.
 * Die Abstaende selbst sind von Hand gewaehlt und bleiben Zahlen; was
 * hier gewonnen wird, ist dass sie nur noch *einmal* vorkommen.
 *
 * Und der Grund, warum Kachel- und Textspalten getrennte Namen haben:
 * PrintAt(25, …) meint Textspalte 25, SetSprite(25, …) in derselben
 * Zeile Kachelspalte 25 -- also Textspalte 50. Dieselbe Zahl, zwei
 * Orte. Wer sie verwechselt, schiebt eine Beschriftung aus dem Rahmen,
 * und genau das prueft test_die_charaktermaske_bleibt_in_ihrem_rahmen. */
#define MaskeZeileName    (MaskeY1 +  2)
#define MaskeZeileFrage   (MaskeY1 +  4)   /* "Welche Klasse?" */
#define MaskeZeilePunkte  (MaskeY1 +  5)   /* verbleibende Punkte */
#define MaskeZeileKlasse  (MaskeY1 +  6)   /* erste Klassenzeile */
#define MaskeZeileWerte   (MaskeY1 +  7)   /* erste Basiswertzeile */
#define MaskeZeileGenus   (MaskeY1 + 12)
#define MaskeZeileWeiter  (MaskeY1 + 14)

#define MaskeInnenKachel   (MaskeX1 +  3)  /* Pfeil und Name */
#define MaskeKlassenKachel (MaskeInnenKachel + 1)  /* die Klassensymbole */
#define MaskeGenusKachel   (MaskeX1 + 11)  /* der zweite Genus-Pfeil */
#define MaskeSymbolKachel  (MaskeX1 + 17)  /* + und die Klassensymbole */
#define MaskeSymbolKachel2 (MaskeSymbolKachel + 2)   /* - */
#define MaskeCursorKachel  (MaskeSymbolKachel - 1)   /* der Zeiger davor */

#define MaskeInnenText  (MaskeInnenKachel * ZeichenJeKachelX)
#define MaskeLabelText  ((MaskeKlassenKachel + 1) * ZeichenJeKachelX + 1)
                                                /* Beschriftung Phase 2 */
#define MaskeGenusText  (MaskeInnenText + 19)
#define MaskeWertText   (MaskeInnenText + 20)

/* Die Ausruestungszeilen rechts daneben, aus demselben Grund benannt. */
#define HandRechtsZeile   8
#define HandLinksZeile    9
#define RuestungZeile    10
#define RingZeile        11

/* Welches Menuefeld auf Bildkachel (x,y) liegt, oder -1. */
int MenueFeldBei(unsigned x, unsigned y);
/* Die Kachel oben links von Menuefeld i -- die Richtung, in der die
   Tastatur das Menue anspricht. */
void MenueFeldKachel(unsigned i, unsigned *x, unsigned *y);

/* Die Regel dahinter, als Funktion, damit sie geprueft werden kann und
   nicht nur ihr Ergebnis: eine Zeichenzelle muss das Bild *genau*
   teilen. Bliebe am Rand eine angebrochene Zelle, behauptete die
   Textebene dort ein Zeichen, das im Bild nur halb steht -- und der
   Hochaufloesungs-Durchgang setzte es ueber den Rand hinaus neu.
   Liefert 0 und laesst die Ausgaben unberuehrt, wenn es nicht aufgeht. */
int TextRasterFuerLayout(unsigned bildbreite, unsigned bildhoehe,
                         unsigned zeichenbreite, unsigned zeichenhoehe,
                         unsigned *spalten, unsigned *zeilen);
/* Wie viele Zeichenzellen eine Kachelkante bedeckt; 0, wenn es nicht
   aufgeht. */
unsigned ZeichenJeKachel(unsigned kachelkante, unsigned zeichenkante);



typedef uint16_t SpriteType[16];

typedef SpriteType SpriteArrayType[MaxSprites];

extern SpriteArrayType FelderSprite, MonsterSprite, SystemSprite, GegenSprite;

/* Welches Bild auf einer Kachel steht: bank 0 Felder, 1 Monster, 2 System,
   3 Gegenstaende, -1 keins (Zeichen, Muster, umgedreht). */
typedef struct { int bank; int index; } TileInfo;

/* Eine Leinwand: ein Ein-Bit-Bild mit seiner Buchfuehrung -- welches
 * Kachelbild auf welcher Kachel steht, welches Zeichen in welcher Zelle,
 * und welche Zelle umgedreht ist.
 *
 * Es gibt zwei (PLAN-UI L5, Schritt 5): den alten Schirm, 40 x 25 Kacheln,
 * und die Leinwand des offenen Fensters, so gross wie das Fenster, das
 * ReserveScreen aufzieht. Geschrieben wird weiter in Koordinaten des
 * alten Schirms -- so sind die Spiele geschrieben --, und was ins Fenster
 * faellt, landet auch auf seiner Leinwand. Gesetzt wird das Fenster nur
 * aus ihr (FensterZeichnen), nicht aus dem alten Schirm.
 *
 * Umgedreht ist eine Aussage, keine Vermutung: InvertFeld dreht sie um,
 * jedes Neuschreiben der Zelle nimmt sie zurueck. Bis 2026-10-11 riet
 * jeder Leser aus den Pixeln, ob eine Zelle besser auf das Negativ ihres
 * Zeichens passt. */
typedef struct {
	unsigned b, h;              /* Kacheln */
	unsigned ox, oy;            /* wo sie im alten Schirm liegt, Kacheln */
	uint16_t *pix;              /* Zeile um Zeile, b Worte, Big-Endian */
	unsigned *text;             /* Codepoint je Zelle, [zx * zh + zy] */
	unsigned char *umgedreht;   /* je Zelle, dieselbe Anordnung */
	TileInfo *kachel;           /* je Kachel, [tx * h + ty] */
	/* Eine markierte Zeile, Kacheln der Leinwand von markeX1 bis
	   markeX2 in markeY: was gewaehlt ist (der Rucksack). Ein Modell,
	   keine umgedrehten Zellen -- gesetzter Text haette darauf keinen
	   Grund. */
	int marke;
	unsigned markeX1, markeX2, markeY;
} LeinwandTyp;

/* Zellen einer Leinwand, waagerecht und senkrecht. */
#define LeinwandZellenX(L) ((L)->b * ZeichenJeKachelX)
#define LeinwandZellenY(L) ((L)->h * ZeichenJeKachelY)
/* 1, wenn der Punkt (px,py) der Leinwand Tinte traegt. */
int LeinwandPunkt(const LeinwandTyp *l, unsigned px, unsigned py);

/* Ob der alte Schirm noch beschrieben wird (PLAN-UI L5, Schritt 6). Im
   Spiel nicht mehr: was der Spieler sieht, kommt aus den Modellen --
   die Welt aus der Kachelebene, die Anzeige aus dem Spielzustand, ein
   Fenster aus seiner Leinwand. Nur der Editor zeigt ihn noch und
   schaltet ihn ein. */
extern int AltschirmBeschreiben;
/* Wie oft gezeichnet wurde, ohne dass ein Fenster oder der alte Schirm
   es traegt -- im Spiel ein Fehler: was gezeichnet wird, gehoert in ein
   Fenster. Puppet meldet es (ins_leere), der Playtest verlangt 0. */
extern unsigned long InsLeereGeschrieben;

/* Das Bild hat sich geaendert -- die Warteschleife zeigt dann ein neues,
   auch wenn keine Leinwand beschrieben wurde. */
void BildGeaendert(void);

/* Die Leinwand des offenen Fensters, NULL ohne eins. */
const LeinwandTyp *FensterLeinwand(void);
/* Eine Zeile des offenen Fensters markieren, Kacheln des alten Schirms
   von x1 bis x2 in y; FensterMarkeWeg nimmt die Markierung. */
void FensterMarkieren(unsigned x1, unsigned y, unsigned x2);
void FensterMarkeWeg(void);
/* Der alte Schirm als Leinwand -- fuer seine Eigentuemer und die Tests. */
const LeinwandTyp *SchirmLeinwand(void);
/* ReserveScreen oeffnet sie (Kacheln, einschliesslich des Rahmens),
   RestoreScreen und ClearScreenNoGame schliessen sie. Ein zweites
   Oeffnen ersetzt die erste, wie ein zweites ReserveScreen das Fenster. */
void FensterLeinwandOeffnen(unsigned x1, unsigned y1, unsigned x2, unsigned y2);
void FensterLeinwandSchliessen(void);
/* Wie oft ein Fenster aufging -- ein Gang (Weg.c) endet daran. */
extern unsigned long FensterGeoeffnet;

/* Ein Rechteck kopieren, in Punkten, wie Copy() es beschreibt: quelle
   NULL ist der Schirm selbst (Richtung 3), sonst ein Bild mit qpitch
   Bytes je Zeile (Richtung 4). Gerechnet wird bytebreit. */
void LeinwandKopieren(const unsigned char *quelle, int qpitch,
                      int sx, int sy, int w, int h, int dx, int dy);

/* setzt eine Sprite in einen 40 mal 25 Bildschirm */
extern void (*SetSprite)(unsigned, unsigned, SpriteType*);

/* setzt einen Buchstaben in einen 80 mal 25 Bildschirm */
extern void (*SetChar)(unsigned, unsigned, unsigned);

/* Das Bitmuster eines Zeichens, acht Pixel breit und sechzehn hoch,
   eine Zeile je Byte. Die eine Stelle, an der ein Codepoint zu
   Pixeln wird. */
const unsigned char *GlyphFor(unsigned codepoint);

/* Die Textebene: achtzig mal fuenfundzwanzig Codepoints, 0 wo kein
   Zeichen steht. Der Farbpfad setzt den Text daraus in der
   Zielaufloesung neu, statt Ein-Bit-Pixel zu vervielfachen. */
/* Stellt die Schrift der Engine her (und gibt eine vorherige frei). */
void SchriftLaden(void);

const unsigned *GetTextMap(void);
/* Wie viele Kacheln und Zellen etwas anderes nennen, als die Pixel zeigen
   -- auf dem alten Schirm und auf der Leinwand des Fensters --, und wie
   viele Punkte und Eintraege der Fensterleinwand anders sind als der
   alte Schirm an ihrer Stelle, solange er beschrieben wird; die erste
   Abweichung beschrieben in
   `erste`. 0 heisst: die Buchfuehrung stimmt. */
unsigned BuchfuehrungPruefen(char *erste, size_t groesse);

/* setzt einen 4x4 Ausschnitt eines Sprites */
extern void (*SetSpritePart)(unsigned, unsigned, unsigned, SpriteType*);

/* ein Spritefeld invertieren */
void InvertFeld(unsigned x, unsigned y);

void OutlineBar(unsigned x1, unsigned y1, unsigned x2, unsigned y2);
/* umrahmt das Rechteck mit einer oder zwei Linien */
void DOutlineBar(unsigned x1, unsigned y1, unsigned x2, unsigned y2);

/* Modus fÃ¼r Sprite setzen: ersetzen, oder, und ... */
unsigned SetSpriteMode(unsigned mode);


/* setzt Punkt x, y im Sprite auf Farbe c */
void EditSprite(SpriteType *Sprite, unsigned x,unsigned y,unsigned c);

/* ermittelt die Farbe des Punktes x, y im Sprite */
unsigned GetSprite(SpriteType Sprite, unsigned x, unsigned y);


/* kopiert Bildauschnitt eine Zeile nach oben */
void ScrollUp(unsigned x, unsigned y, unsigned w, unsigned h);

/* FÃ¼llt Bildschirmausschnitt */
void Fill(unsigned x, unsigned y, unsigned w, unsigned h, unsigned pattern);

void InitGraphics(void);

/* Test accessor for the framebuffer */
uint16_t GetBildschirmWord(unsigned index);

/* Load a 16x16 PNG file into a sprite slot.
 * Returns 1 on success, 0 if file not found or error. */
int LoadSpritePNG(const char *path, SpriteType *sprite);
/* Ein PNG als 8-Bit-RGBA (w * h * 4 Bytes, mit free() freizugeben), oder
   NULL. Der Weg, den LoadSpritePNG fuer die Ersatzbilder nimmt. */
uint8_t *PngLesen(const char *path, unsigned *w, unsigned *h);

/* Load PNG sprite replacements from a directory: files named by the
 * content hash of the original they replace, xxxxxxxx.png, plus an
 * optional untergrund.tsv. */
void LoadSpriteReplacements(const char *spritedir);

/* Dasselbe fuer ein bestimmtes Spiel: was in spritedir/spiele/<spiel>/
 * liegt, geht dem gemeinsamen Bild desselben Hashs vor, und die
 * untergrund.tsv dort kommt zur gemeinsamen hinzu. spiel NULL oder leer
 * ist LoadSpriteReplacements. */
void LoadSpriteReplacementsFuer(const char *spritedir, const char *spiel);

/* --- Color sprite system -------------------------------------------- */

/* Color sprites are stored in a hash map keyed by CRC32 of the
 * original 32-byte monochrome sprite data. This makes the mapping
 * content-based: same sprite appearance = same color replacement,
 * regardless of which game or sprite bank it comes from. */

typedef struct {
    uint32_t hash;      /* CRC32 of 32 bytes monochrome data */
    uint8_t *rgba;      /* malloc'd RGBA pixel data */
    unsigned w, h;      /* PNG dimensions (e.g. 48x48) */
} ColorSpriteEntry;

#define MAX_COLOR_SPRITES 4096

extern int HasColorSprites;        /* >0 if any color sprite was loaded */
extern unsigned ColorSpriteScale;  /* 1=mono only, 3=48x48 PNGs, etc. */
extern unsigned ColorSpriteLoadCount; /* how often the PNG directory was scanned */
/* Zaehlt jedes Leeren und jedes echte Neuladen der Ersatzbilder. Wer sich
   Ersatzbilder merkt (der Kachelrenderer), vergleicht damit -- sonst
   zeichnet er nach einem Wechsel weiter die alten. */
extern unsigned ColorSpriteGeneration;
extern int NeueGrafik;          /* 0: Kirchners Original, F1 oder o */
void SchriftQuelleWechseln(int neu);

/* Compute CRC32 hash of a monochrome sprite (32 bytes, big-endian) */
uint32_t SpriteContentHash(SpriteType sprite);
/* Wie oft der Hash wirklich gerechnet wurde (er wird gemerkt). Fuer Tests. */
extern unsigned long SpriteHashGerechnet;

/* Look up color sprite by monochrome content hash.
 * bank+index are used to find the SpriteType, then its hash is computed.
 * Returns pointer to entry, or NULL if no color replacement exists. */
ColorSpriteEntry *GetColorSprite(int bank, int index);
/* Was der alte Schirm ueber eine Kachel legt: GetColorSprite, ausser
   fuer die Systembilder der Bedienung (Knoepfe, Raster, Fensterrahmen),
   die Kirchners bleiben, auch wenn ihr Bild als Gegenstand gezeichnet ist. */
ColorSpriteEntry *ErsatzbildAufAltemSchirm(int bank, int index);
/* Number of PNG replacements currently held in memory. */
int GetColorSpriteCount(void);

void *GetTileMap(void); /* returns TileInfo(*)[25] */

/* Free all color sprite RGBA data */
void FreeColorSprites(void);

/* Ist das Bild mit diesem Inhalt ein Objekt, das auf einem Boden steht?
 *
 * Kirchner hat Moebel, Baeume und Truhen samt ihrem Boden in eine Kachel
 * gemalt. Ein neu gezeichnetes Objekt hat einen durchsichtigen Hintergrund,
 * und den Boden darunter legt der Renderer -- welcher, sagen die Nachbarn.
 * Welche Bilder das sind, steht in <spritedir>/untergrund.tsv neben den
 * Ersatzbildern: je Zeile der Inhalts-Hash des Objekts und, durch einen
 * Tabulator getrennt, der eines Bodens fuer den Fall, dass kein Nachbar
 * einer ist ("-" fuer keinen). Eine Zeile mit '#' ist Kommentar.
 * Gibt 1 fuer ein Objekt zurueck; *rueckfall ist dann der Boden oder 0. */
int SpriteUntergrund(uint32_t hash, uint32_t *rueckfall);
/* Ob das Objekt in der Wand steht (untergrund.tsv, dritte Spalte `wand`):
   ein Fenster, eine Tuer -- es bekommt die Wand der Nachbarn, nicht den Boden. */
int SpriteWandobjekt(uint32_t hash);
/* Ob ein Objekt eine Pflanze ist (untergrund.tsv, dritte Spalte
   `waechst`): nur sie steht auf ihrem gewachsenen eigenen Boden, wo
   ringsum keiner ist. */
int SpriteWaechst(uint32_t hash);

/* Die Gelaendeklasse eines Bildes aus <spritedir>/gelaende.tsv, oder -1,
   wenn sie nicht genannt ist. Fuer die Ufer: eine Bruecke ist fuer die
   Form des Flusses Wasser. */
#define GelaendeLand   0   /* nicht genannt: rundet nur gegen Wasser */
#define GelaendeWasser 1
#define GelaendeWiese  2
#define GelaendeWeg    3
#define GelaendeSand   4
#define GelaendeErde   5
#define GelaendeWald   6
#define GelaendeFels   7
#define GelaendeFest   8   /* rundet nicht und wird nicht gerundet: Teleporter,
                              Tafel, gezeichnetes Uferstueck */
int SpriteGelaende(uint32_t hash);
/* Das eigene Ersatzbild eines Felds der Felderbank im Satz des Levels,
   aus felder.tsv der Spielebene -- oder NULL. Es geht dem Bild vor. */
ColorSpriteEntry *FeldErsatz(unsigned feld);
/* Das eigene Ersatzbild eines Monsters nach seinem Namen, aus monster.tsv
   (Spielebene vor der gemeinsamen) -- oder NULL, auch unter Kirchners
   Grafik. *getarnt: ob es keinen Schatten werfen soll. */
const ColorSpriteEntry *MonsterErsatz(const char *name, int *getarnt);
/* Ob das Bild fliesst (gelaende.tsv, dritte Spalte `fliesst`): reines
   Wasser, das langsam durch seine Kachel wandert (SceneRender.c). */
int SpriteFliesst(uint32_t hash);
/* Ob ein Schritt auf das Bild staubt (gelaende.tsv, dritte Spalte
   `staubt`): ein Weg aus Erde oder Sand, keine Steinfliesen. Sand und
   Erde stauben ohnehin. */
int SpriteStaubt(uint32_t hash);
/* Ob das Bild sichtbar brennt (feuer.tsv): eine Fackel, eine Feuerschale,
   Lava. Nur ueber einer Lichtquelle auf einem solchen steigt Glut auf. */
int SpriteBrennt(uint32_t hash);
/* Bodenvarianten (<spritedir>/varianten/HASH_N.png): wie viele es zu
   einem Bild gibt -- 0 unter Kirchners Grafik -- und die k-te (ab 0). */
int SpriteVariantenZahl(uint32_t hash);
const ColorSpriteEntry *SpriteVariante(uint32_t hash, int k);
/* Gerechnete Flaechen (<spritedir>/flaechen.tsv): 1 Pflaster, 2 Wald, 0
   keine -- und 0 unter Kirchners Grafik. *unterlage ist der Boden aus der
   dritten Spalte oder 0. */
int SpriteFlaeche(uint32_t hash, uint32_t *unterlage);
/* Das Ersatzbild zu einem Inhalts-Hash, oder NULL. */
const ColorSpriteEntry *ColorSpriteNachHash(uint32_t hash);

#endif /* HASCS4_GRAPHICS_H */

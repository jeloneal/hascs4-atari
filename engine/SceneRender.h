
#ifndef HASCS4_SCENERENDER_H
#define HASCS4_SCENERENDER_H

/* Die Weltfläche als Kacheln, auf der GPU.
 *
 * Bis hierher war `Bildschirm[16000]` die Wahrheit und alles andere davon
 * abgeleitet: die Darstellung expandierte ein Bit je Pixel nach XRGB und
 * legte Farbsprites per Pixel darüber, alles auf der CPU. Das kann
 * ausdrücken, was ein Bit ausdrücken kann — und nicht mehr.
 *
 * Hier wird stattdessen die Szene gezeichnet: je Sichtbereichs-Kachel die
 * Liste aus `SceneCels()`, von hinten nach vorn, als Texturen. Damit sind
 * Farbmodulation (ausgegraute Erinnerung), Alpha (ein Monster steht auf dem
 * Boden, statt ihn zu ersetzen) und freie Skalierung möglich, ohne dass
 * irgendetwas davon hier schon benutzt wird.
 *
 * Dieser Schritt ändert mit Absicht nichts am Bild. Das ist sein Gate.
 */

struct SDL_Renderer;

/* Zeichnet die Weltfläche in den Renderer. `scale` ist die Skalierung der
   Präsentationsfläche, wie `GetColorScale()` sie liefert. Tut nichts,
   solange der Kachel-Renderer nicht eingeschaltet ist. */
void SceneRenderWorld(struct SDL_Renderer *r, unsigned scale);
/* Dieselbe Welt in ein Rechteck des Fensters (PLAN-UI Schritt 7, L5):
   Sichtkachel (0, 0) bei (x, y), eine Kachel kachel Pixel gross, und
   nichts ausserhalb des Clip-Rechtecks -- auf einem breiten Schirm ist
   der Sichtbereich in einer Richtung groesser als das Fenster. Nur fuer
   die Spielansicht. 1, wenn gezeichnet wurde. */
int SceneRenderWorldIn(struct SDL_Renderer *r, float x, float y, float kachel,
                       float clipX, float clipY, float clipW, float clipH);
/* Ein Bild beginnt: was einmal je Bild geschieht (Wasseruhr, Flaechen,
   Kantenraster, Zaehler), steht wieder aus -- der erste Durchlauf tut es. */
void SceneBildBeginn(void);

/* Gibt alle Texturen frei. Nach einem Spielwechsel nötig, weil die
   Sprite-Bänke dann andere sind. */
void SceneRenderFree(void);
/* Wie viele Schadenszahlen gezeichnet wurden -- je Zahl und Bild eine. */
unsigned long SceneSchadenszahlen(void);

/* Die Zahl aus SceneCels in Bank und Index zerlegen -- dieselbe Zuordnung,
   die der Renderer benutzt. Fuer Tests, die vergleichen wollen, was der
   alte und der neue Pfad fuer eine Kachel halten. */
void SceneNumberToBank(unsigned nummer, int *bank, unsigned *index);

/* Ein/aus. Solange aus, macht SceneRenderWorld nichts und die Darstellung
   ist die alte -- das ist die Vorgabe, bis das Gate steht. */
extern int SceneRenderEnabled;

/* Der Lichtabfall. Vorgabe an; Tests, die etwas anderes messen, schalten
   ihn ab -- siehe SceneRender.c. */
extern int SceneRenderLicht;
/* Der kuehle Ton der Nacht (EckLicht). An; ein Schalter, damit ein Test
   ein Bild mit und ohne vergleichen kann. */
extern int SceneFarbstimmung;
/* Ein neuer Level taucht aus dem Schwarz auf (UebergangZeichnen). An; die
   Tests schalten es ab (test_vor_jedem), die Puppe auch -- ihr Bild
   entstuende im ersten, schwarzen Augenblick. */
extern int SceneUebergang;
#define SceneUebergangMs 400
unsigned long SceneUebergaenge(void);
/* Partikel (Global.h) und die Glut ueber Lampen zeichnen. An; die Tests
   schalten sie ab (test_vor_jedem). Wie viele Teilchen je Art gezeichnet
   wurden, fuer Tests -- PartikelStaub und PartikelSpritzer statt
   PartikelSchritt, weil der Boden entscheidet. */
extern int ScenePartikel;
unsigned long ScenePartikelGezeichnet(int art);
/* Die Kachel unter der Maus hervorheben.
 *
 * SceneMausPixel nimmt die Mausstelle in Ausgabekoordinaten -- so, wie
 * SDL sie liefert -- und rechnet sie selbst um; die Teilung durch
 * GetColorScale() gehoert hierher und nicht zum Aufrufer (Pitfall 15).
 * Der Rueckgabewert ist 1, wenn sich die *Kachel* geaendert hat, und
 * nur dann lohnt ein neues Bild: eine Mausbewegung erzeugt hunderte
 * Ereignisse je Sekunde, ein Kachelwechsel ein paar (Pitfall 16).
 *
 * Ohne vorherige Bewegung ist nichts hervorgehoben -- das ist die
 * Vorgabe, damit die Tests, die den Kachelrenderer gegen den Mono-Pfad
 * vergleichen, nichts Zusaetzliches im Bild finden. */
int  SceneMausPixel(unsigned px, unsigned py);
/* Dasselbe nach Bedeutung: die Sichtkachel selbst, -1 fuer keine (L6). */
int SceneMausSicht(int vx, int vy);
void SceneMausFort(void);
/* Die aktuelle Kachel in Sichtkoordinaten, oder -1. */
void SceneMausKachel(int *vx, int *vy);

/* Wie Erinnertes aussieht, das der Spieler gerade nicht sieht. Getoent
   ist der alte Weg: die Lichtkarte dunkelt es blaeulich ab. Verblasst
   nimmt ihm dazu die Farbe -- die Vorgabe, gewaehlt von Lew Palm am
   2026-10-07 im Vergleich mit einer dritten Stufe, ziehendem Nebel, die
   ihm nicht gefiel und wieder ausgebaut ist. */
#define ErinnerungGetoent   0
#define ErinnerungVerblasst 1
extern int SceneErinnerung;

/* Haelt die Uhr der Kachelebene an (Flackern, Gleiten) -- fuer Tests, die
   zwei Bilder zum selben oder zu verschiedenen Zeitpunkten brauchen. 0
   laesst sie wieder laufen. */
void SceneUhrFest(unsigned long ms);
/* Dieselbe Uhr fuer alles, was sich in der Welt bewegt -- die Kamera, und
   die Figuren, die gleiten, gestossen werden oder blitzen (Global.c).
   Bis 2026-10-11 liefen die Figuren auf SDL_GetTicks, und ein Test, der
   die Uhr anhielt, hielt nur die Kamera an. */
unsigned long SceneUhr(void);

/* 0: jeder Boden zeigt sein Grundbild, keine Variante -- fuer Vergleiche
   mit dem Mono-Pfad, der nur das Grundbild kennt. Vorgabe 1. */
extern int SceneVarianten;
/* Zaehlt die Schatten unter Figuren (FigurSchatten). */
extern unsigned long SceneSchatten;
/* Zaehlt, wie oft die Lichtkarte gezeichnet wurde. */
extern unsigned long SceneLichtkarten;
/* Und wie oft sie dafuer gerechnet und hochgeladen wurde. */
extern unsigned long SceneLichtkartenGerechnet;
/* Wie oft die Kachelebene selbst das Renderziel gewechselt hat, um ein
   Bild zu bauen (frueher: das Wasser je Bild). Jeder Wechsel ist im
   Browser ein Warten auf die GPU. */
extern unsigned long SceneRenderziele;
/* Zaehlt, wie oft ein *lebender* Treffer-Blitz mitgezeichnet wurde. Das
   ist die Naht, an der ein Test pruefen kann, dass BlinkeFeld die
   Kachelebene erreicht -- der Blitz laeuft waehrend eines blockierenden
   Wartens ab und ist danach nicht mehr zu befragen. */
extern unsigned long SceneBlitze;
/* Zaehlt die gezeichneten Lampenscheine -- einer je sichtbarer Kachel,
   auf der eine gesetzte Lampe steht (FLicht). Die Fackel in der Hand hat
   keinen. Ein Test vergleicht das mit dem, was er selbst im Level und im
   Sichtbereich nachzaehlt. */
extern unsigned long SceneScheine;
/* Wie viele Felder beim Ablegen markiert gezeichnet wurden -- Testnaht. */
extern unsigned long SceneWahlMarken;
/* Wie viele Nummernschilder des Zielmodus gezeichnet wurden. */
extern unsigned long SceneZielMarken;
/* Wie viele Warnzeichen gefundener Fallen gezeichnet wurden (FallenZeichnen). */
extern unsigned long SceneFallenMarken;

/* Wie viel vom beleuchteten Bild an der Stelle (u, v) zu sehen ist, in
   Sichtkachel-Koordinaten (Kachel x reicht von x bis x+1): 1 ganz, 0 gar
   nicht. Das ist der Anteil der Sicht in der Lichtkarte -- und 0 auf
   jeder unbekannten Kachel. Die Naht, an der ein Test die Form der Sichtkante pruefen kann,
   ohne Tinte und Papier eines Kachelbildes herausrechnen zu muessen. */
float SceneSichtAnteil(float u, float v);
/* Wie viel an (u, v) ueberhaupt gezeigt wird, gesehen oder erinnert --
   0, wo die Unbekannt-Markierung steht. Die Kante zwischen Erinnertem und
   Unbekanntem misst sich hier, wie die zwischen Sichtbarem und Unbekanntem
   an SceneSichtAnteil. */
float SceneBekanntAnteil(float u, float v);
/* Die Raster, aus denen SceneSichtAnteil liest, aus dem jetzigen Feld --
   jedes gezeichnete Bild tut das selbst; ein Test, der das Feld von Hand
   veraendert hat, ruft es danach. */
void SceneKanteVorbereiten(void);

/* Die Kamera gleitet ueber `dauer` Millisekunden um `dx`,`dy` Kacheln
   nach -- nur die Darstellung, die Simulation ist laengst fertig.
   SceneKameraStill() bricht ab und setzt sie auf die Zielstelle. */
void SceneKameraSchiebt(int dx, int dy, unsigned dauer);
void SceneKameraStill(void);
/* Der beim letzten Zeichnen verwendete Versatz, in Ausgabepixeln. */
float SceneKameraVersatzX(void);
float SceneKameraVersatzY(void);

/* Ein Bild aus Bank 0..3 (Felder, Monster, System, Gegen) als Textur,
   aus demselben Katalog wie die Kacheln. *farbig ist 1 fuer ein
   Ersatzbild mit Alphakanal, 0 fuer das Mono-Bild auf weissem Papier.
   Die Bilder liegen in einem Atlas: *quelle ist der Ausschnitt in der
   Textur, mit dem gezeichnet wird. */
struct SDL_Texture;
struct SDL_FRect;
struct SDL_Texture *SceneBankTextur(struct SDL_Renderer *r, int bank,
                                     unsigned index, int *farbig,
                                     struct SDL_FRect *quelle);

/* Wie viele Kachelbilder der Katalog hält, und wie viele Vierecke das
   letzte Bild gekostet hat. Für Tests und Telemetrie. */
unsigned SceneRenderArtCount(void);
unsigned SceneRenderQuads(void);

/* Gerechnete Flaechen (Flaechen.h, sprites/flaechen.tsv).
 *
 * SceneFlaechen sagt, welche Fassung gilt: im Spiel immer FlaechenP2 (Lew
 * Palm, 2026-10-19 -- der Schalter F2/p, mit dem er P1, P2 und die
 * Kachelbilder verglich, ist weg). FlaechenHeute und FlaechenP1 setzen nur
 * noch Tests, zum Vergleich und fuer die Referenz des Prototyps.
 *
 * Gerechnet wird ein Stueck in einem eigenen Faden; bis es fertig ist,
 * zeigen seine Felder ihr Kachelbild. SceneFlaechenSofort rechnet statt
 * dessen gleich im Bild -- fuer Tests und den Puppenmodus, deren Bilder
 * nicht davon abhaengen duerfen, wie schnell ein Faden war.
 * SceneFlaechenAbwarten wartet auf alle laufenden Faeden; das naechste Bild
 * zeigt dann, was sie gerechnet haben. */
extern int SceneFlaechen;
extern int SceneFlaechenSofort;
/* Ob vor einem Bild auf seine Flaechen gewartet wird (1, die Vorgabe).
   Nur Tests stellen es ab, um ein Stueck zu spaet kommen zu lassen. */
extern int SceneFlaechenWarten;
int  SceneFlaechenAusstehend(void);
void SceneFlaechenAbwarten(void);
/* Zaehler: fertig gerechnete Stuecke, aus einem Stueck gezeichnete Felder,
   und die Rechenzeit des letzten Stuecks in Millisekunden. */
extern unsigned long SceneFlaechenGerechnet;
extern unsigned long SceneFlaechenFelder;
extern double SceneFlaechenMs;
/* Wie viele Stuecke in einem eigenen Faden gerechnet wurden. Im Browser
   ohne Faeden (ASYNCIFY, oder ohne COOP/COEP) bleibt es 0. */
extern unsigned long SceneFlaechenFaeden;

/* Wie viele Uferecken gezeichnet wurden -- fuer Tests. */
extern unsigned long SceneUferEcken;
/* Hat das letzte Bild Sichtkachel (vx, vy) ein Ufer angeschnitten? Fuer
   Tests, die den Kachelweg gegen den Mono-Pfad halten: dort, und nur
   dort, darf das Bild abweichen. */
int SceneUferAngeschnitten(unsigned vx, unsigned vy);

/* Der Level-Editor (EditorBild.c).
 *
 * Der Editor zeigt 24 x 24 Kacheln links oben im alten Schirm, Weltfeld
 * (weltX + v) auf Schirmkachel v. Ist `an` gesetzt und kein Spielfeld zu
 * sehen, zeichnet die Kachelebene diesen Ausschnitt statt des
 * Sichtbereichs: dieselben Ersatzbilder, derselbe Untergrund unter einem
 * Objekt, dieselben Ufer -- aber ohne Licht und ohne Sicht, alles hell und
 * alles bekannt. Gezeichnet wird nur eine Kachel, auf der der alte Schirm
 * noch das Bild des Felds zeigt; was darueber liegt (ein Dialog, die
 * Musterbearbeitung), bleibt dem alten Schirm.
 *
 * `markierung` sind Level-Bits (LevelMonster ...): wo eins gesetzt ist,
 * dreht der alte Schirm die Kachel um, und die Kachelebene zeichnet statt
 * dessen einen Rahmen. `vorschau` ist eine Nummer wie aus SceneCels, die
 * auf Schirmkachel (vorschauX, vorschauY) steht, oder -1. */
#define SceneEditorSpanne 24
typedef struct {
	int an;
	unsigned weltX, weltY;
	unsigned markierung;
	int vorschau;
	unsigned vorschauX, vorschauY;
} SceneEditorTyp;
extern SceneEditorTyp SceneEditor;
/* Hat das letzte Bild den Editor gezeichnet, und Schirmkachel (tx, ty)
   davon selbst? Alles andere im Ausschnitt gehoert dem alten Schirm. */
int SceneEditorZeichnet(void);
int SceneEditorKachelEigen(unsigned tx, unsigned ty);
/* Steht gerade ein Fenster des Editors offen (seine Maske wartet nicht)? */
int SceneEditorFensterOffen(void);

/* Der Zwischenspeicher der Welt (SceneRender.c, WeltAusSpeicher): an oder
   aus, und wie oft er wiederverwendet, neu gezeichnet und -- unter
   HASCS_WELTSPEICHER_PRUEFEN -- abweichend gefunden wurde. */
extern int WeltSpeicherAn;
extern unsigned long WeltSpeicherTreffer, WeltSpeicherNeu, WeltSpeicherAbweichungen;
/* Warum das letzte Bild neu gezeichnet wurde -- oder "wiederverwendet". */
extern const char *WeltSpeicherGrund;

#endif

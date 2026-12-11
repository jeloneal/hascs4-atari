/* Die Weltfläche als Kacheln, auf der GPU. Siehe SceneRender.h. */
#include "compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <SDL3/SDL.h>
#include "SceneRender.h"
#include "Graphics.h"
#include "System.h"
#include "Global.h"
#include "Flaechen.h"
#include "Output.h"
#include "Anzeige.h"

/* Vorgabe: aus.
 *
 * Der Renderer zeichnet nachweislich dieselben Kachelbilder an denselben
 * Stellen -- Kachelraster und Inhalt sind gemessen gleich --, aber das
 * fertige Bild weicht vom Mono-Pfad ab, und woran das liegt, ist noch
 * nicht geklaert. Solange das so ist, bleibt der gepruefte Pfad der
 * ausgelieferte. Wer ihn einschalten will, setzt dieses Flag. */
/* An. Der Kachel-Renderer ist ab jetzt der ausgelieferte Weg.
 *
 * Er stand lange auf aus, weil sein Bild um bis zu 90.590 Pixel vom
 * Mono-Pfad abwich und niemand sagen konnte, warum -- und ein
 * unerklaerter Unterschied ist kein Grund zum Ausliefern, egal wie gut
 * er aussieht. Die Abweichung ist inzwischen null: beide Wege liefern
 * dasselbe Bild, byteweise, und test_the_tile_renderer_puts_the_same_art
 * _in_the_same_places fordert das jetzt, statt es nur zu berichten. */
int SceneRenderEnabled = 1;

/* Der Lichtabfall, abschaltbar.
 *
 * Nicht fuer den Spieler, sondern fuer Tests, die etwas *anderes* messen:
 * dass beide Renderwege dieselbe Kunst an dieselbe Stelle legen, und dass
 * eine erinnerte Kachel gedaempft gezeichnet wird. Mit Licht sind die
 * beiden Bilder absichtlich verschieden und eine dunkle Kachel kann
 * "erinnert" oder bloss "weit weg" heissen -- beides macht jene Messungen
 * mehrdeutig. Ein Schalter ist ehrlicher, als die Messungen aufzuweichen,
 * bis sie wieder passen. */
int SceneRenderLicht = 1;
int SceneFarbstimmung = 1;
int SceneUebergang = 1;
int ScenePartikel = 1;

int SceneErinnerung = ErinnerungVerblasst;

static unsigned long UhrFest;
void SceneUhrFest(unsigned long ms) { UhrFest = ms; }

/* Der Ausschnitt: welche Weltfelder auf welche Kacheln des alten Schirms
 * fallen, gesetzt am Anfang jedes Bildes.
 *
 * Im Spiel ist es der Sichtbereich um den Spieler: Sichtkachel v steht auf
 * Schirmkachel v + 1 und zeigt Weltfeld Spieler.x - MaxSichtweite + v. Im
 * Editor sind es die 24 x 24 Kacheln links oben, Sichtkachel v auf
 * Schirmkachel v, Weltfeld XOff + v (SceneEditor). Alles, was ein Feld
 * nach seinen Nachbarn fragt -- Untergrund, Ufer, Flaechen, Varianten --,
 * rechnet mit diesen Zahlen und nicht mehr mit dem Spieler. */
static struct {
	int spanne;          /* Kacheln je Seite */
	int bildX, bildY;    /* Schirmkachel der Sichtkachel (0, 0) */
	int weltX, weltY;    /* Weltfeld der Sichtkachel (0, 0), ungeklemmt */
	int editor;          /* alles bekannt, kein Licht, keine Figur in Bewegung */
	/* Wohin gezeichnet wird (PLAN-UI Schritt 7, L5): der Punkt des Ziels,
	   an dem Sichtkachel (0, 0) beginnt, und die Kante einer Kachel, in
	   Pixeln des Ziels. Im alten Schirm sind das (bildX * 16 * scale)
	   und 16 * scale; im Fenster der Ursprung und die Kachel des
	   Weltrechtecks -- keine ganze Zahl, die Kanten werden gerundet. */
	float ox, oy, k;
	SDL_Rect welt;       /* die Weltflaeche im Ziel, darueber hinaus nichts */
} Aus = {0, 1, 1, 0, 0, 0, 16.0f, 16.0f, 16.0f, {16, 16, 368, 368}};
#define AusLetzte (Aus.spanne - 1)

/* Ein Bild zeichnet die Welt zweimal, solange der alte Schirm noch gelesen
   wird: einmal dorthin, einmal ins Fenster. Was je Bild einmal geschieht
   -- Wasseruhr, Flaechenauftraege, Kantenraster, die Zaehler der Tests --,
   geschieht im ersten Durchlauf; der zweite zeichnet nur. */
static int Wiederholt;
#define Zaehlen(x) do { if (!Wiederholt) (x)++; } while (0)

/* Wo Sichtkachel (vx, vy) im Ziel steht. Die Kanten auf ganze Pixel
   gerundet, jede fuer sich: zwei Nachbarn teilen sich die Kante, und
   zwischen ihnen bleibt keine Fuge, wie gross eine Kachel auch ist. */
static SDL_FRect AusKachel(int vx, int vy)
{
	SDL_FRect f;
	float l = SDL_roundf(Aus.ox + (float)vx * Aus.k);
	float o = SDL_roundf(Aus.oy + (float)vy * Aus.k);
	f.x = l; f.y = o;
	f.w = SDL_roundf(Aus.ox + (float)(vx + 1) * Aus.k) - l;
	f.h = SDL_roundf(Aus.oy + (float)(vy + 1) * Aus.k) - o;
	return f;
}

/* Welche Sichtkacheln im Weltrechteck zu sehen sind, mit `rand` Kacheln
   darum (das Gleiten verschiebt um bis zu eine). Der Sichtbereich ist
   quadratisch, das Fenster selten: bei 21:9 liegen schon die meisten
   Zeilen ausserhalb, und wer das Fenster sehr breit zieht, bekommt einen
   Radius, dessen Quadrat ein Vielfaches dessen ist, was gezeichnet wird.
   Was je Bild ueber Kacheln laeuft, laeuft darum nur hierueber. Im
   Editor ist alles zu sehen. */
static void AusSichtbar(int rand, int *x0, int *x1, int *y0, int *y1)
{
	/* Aus dem Layout des Fensters und nicht aus dem Ziel dieses
	   Durchlaufs: ein Bild kann die Welt zweimal zeichnen, in den alten
	   Schirm und ins Fenster, und was der erste je Bild fuellt, liest
	   der zweite. Das Fenster zeigt immer wenigstens die Mitte, die der
	   alte Schirm traegt. */
	int letzte = Aus.spanne - 1, m = (int)MaxSichtweite, hx, hy;
	int alt = (int)SichtMaxRadiusForScreen();
	LayoutTyp l;
	if (Aus.editor) {
		*x0 = *y0 = -rand; *x1 = *y1 = letzte + rand;
		return;
	}
	LayoutJetzt(&l);
	hx = (int)l.weltSpalten / 2;
	hy = (int)l.weltZeilen / 2;
	if (hx < alt) hx = alt;
	if (hy < alt) hy = alt;
	*x0 = m - hx - rand; *x1 = m + hx + rand;
	*y0 = m - hy - rand; *y1 = m + hy + rand;
	if (*x0 < -rand) *x0 = -rand;
	if (*y0 < -rand) *y0 = -rand;
	if (*x1 > letzte + rand) *x1 = letzte + rand;
	if (*y1 > letzte + rand) *y1 = letzte + rand;
}

SceneEditorTyp SceneEditor;
/* Welche Kacheln des Editors die Kachelebene selbst gezeichnet hat. */
static unsigned char EditorEigen[SceneEditorSpanne][SceneEditorSpanne];
static unsigned AusCels(int vx, int vy, unsigned *cels, unsigned char *z);

/* Die Zeit, nach der Flackern und Gleiten sich bewegen. */
static Uint64 Uhr(void)
{
	return UhrFest ? (Uint64)UhrFest : SDL_GetTicks();
}

unsigned long SceneUhr(void) { return (unsigned long)Uhr(); }

/* Wie stark eine erinnerte Kachel gedämpft wird. Weit genug vom Weiß des
   Papiers entfernt, dass der Unterschied auf den ersten Blick trägt, und
   hell genug, dass man die Form noch erkennt. */
#define ErinnertR 96
#define ErinnertG 96
#define ErinnertB 120

/* --- Der Kunstkatalog ------------------------------------------------
 *
 * Ein Kachelbild wird über seinen *Inhalt* erkannt, nicht über (Bank,
 * Index): dieselben 32 Byte sind dasselbe Bild, gleich in welchem Spiel
 * und in welcher Bank sie stehen. Genau so arbeitet auch die
 * PNG-Ersetzung, und darum wirkt eine neue Grafik überall, wo dieses Bild
 * vorkommt.
 *
 * Der Hash sucht, das Bild entscheidet: CRC32 über die Größenordnung des
 * Korpus kollidiert etwa eins zu tausend, und eine Kollision hieße, dass
 * zwei verschiedene Kacheln still dieselbe Textur bekommen. Die 32 Byte
 * liegen deshalb daneben und werden beim Treffer verglichen.
 */
#define ArtSlots 8192

/* Ein Kachelbild: eine Textur und der Ausschnitt darin, in Pixeln. Die
 * Kachelbilder liegen zu vielen auf Seiten eines Atlas (Lew Palm,
 * 2026-10-17, am Handy): ein Bild je Textur hiess ein Zeichenaufruf je
 * Kachel, weil SDL nur Aufrufe mit derselben Textur zusammenfasst -- rund
 * tausend je Bild, jeder ueber JavaScript. `eigen` heisst: die Textur
 * gehoert diesem Bild allein (fliessendes Wasser, eine gerechnete Flaeche)
 * und wird mit ihm freigegeben; eine Atlasseite wird nur ganz frei.
 * `fw`/`fh` nicht 0: fliessendes Wasser (WasserFliessenLassen) -- das Bild
 * liegt zweimal zweimal im Atlas, und `q` ist der Ausschnitt dieses
 * Augenblicks darin, `fw` x `fh` gross. */
typedef struct {
	SDL_Texture *t;
	SDL_FRect q;
	int eigen;
	int fw, fh;
} Bild;

static Bild BildGanz(SDL_Texture *t)
{
	Bild b;
	float w = 0.0f, h = 0.0f;
	memset(&b, 0, sizeof b);
	b.t = t;
	if (t) SDL_GetTextureSize(t, &w, &h);
	b.q.x = b.q.y = 0.0f; b.q.w = w; b.q.h = h;
	b.eigen = 1;
	return b;
}

static void BildFrei(Bild *b)
{
	if (b->t && b->eigen) SDL_DestroyTexture(b->t);
	memset(b, 0, sizeof *b);
}

typedef struct ArtEntryS {
	int          used;
	uint32_t     hash;
	unsigned char bytes[32];
	Bild mono;    /* immer da, undurchsichtig */
	Bild monoNeg; /* sein Negativ, erst bei Bedarf gebaut */
	Bild farbe;   /* Ersetzung, mit Alphakanal, oder leer */
	Bild grau;    /* dieselbe verblasst, erst bei Bedarf gebaut */
	const ColorSpriteEntry *quelle;   /* woraus farbe und grau entstehen */
	/* Fliessendes Wasser (WasserFliessenLassen): farbe und grau sind dann
	   Ausschnitte aus diesen beiden, die das Bild zweimal zweimal tragen,
	   und zu Beginn jedes Bildes rueckt der Ausschnitt auf den Stand der
	   Uhr -- so wandert es ueberall, wo mit diesem Bild gezeichnet wird,
	   Uferecken und Verblassen eingeschlossen. */
	Bild farbeKachel, grauKachel;
	int fliesst;
	/* Bodenvarianten: eigene Eintraege mit eigener Farbe, die das
	   Mono-Bild des Grundbilds mitbenutzen (geliehen, nicht freigeben). */
	int nvar, geliehen;
	struct ArtEntryS *var[4];
} ArtEntry;

static ArtEntry Art[ArtSlots];
static unsigned ArtCount;
#define ArtVarSlots 4096
static ArtEntry ArtVar[ArtVarSlots];
static unsigned ArtVarCount;
#define FliessMax 64
static unsigned FliessSlot[FliessMax], FliessZahl;
static int FliessX = -1, FliessY = -1;   /* zuletzt kopierter Versatz */
static int WasserImBild;
/* Und ob sonst etwas im Bild steht, das von der Uhr abhaengt: eine Flamme,
   ein Blitz, eine Zahl, eine gleitende oder gestossene Figur, eine Flaeche,
   die einblendet, die Kamera im Schritt. Wie WasserImBild erst beim
   Zeichnen bekannt -- ein Weltspeicher, in dem so etwas steht, gilt nie
   ein zweites Mal (WeltAusSpeicher). */
static int BewegtImBild;
static unsigned ArtGeneration;   /* ColorSpriteGeneration beim Fuellen */
static unsigned LastQuads;

unsigned SceneRenderArtCount(void) { return ArtCount; }
unsigned SceneRenderQuads(void)    { return LastQuads; }

static void StueckeFrei(void);
static void FeldArtFrei(void);
static void MonsterArtFrei(void);

static void WeltSpeicherFrei(void);
static void AtlasFrei(void);

void SceneRenderFree(void)
{
	unsigned i;
	WeltSpeicherFrei();
	StueckeFrei();
	FeldArtFrei();
	MonsterArtFrei();
	for (i = 0; i < ArtSlots; i++) {
		if (Art[i].used) {
			BildFrei(&Art[i].mono);
			BildFrei(&Art[i].monoNeg);
			BildFrei(&Art[i].farbe);
			BildFrei(&Art[i].grau);
			BildFrei(&Art[i].farbeKachel);
			BildFrei(&Art[i].grauKachel);
		}
		memset(&Art[i], 0, sizeof Art[i]);
	}
	for (i = 0; i < ArtVarCount; i++) {
		BildFrei(&ArtVar[i].farbe);
		BildFrei(&ArtVar[i].grau);
		memset(&ArtVar[i], 0, sizeof ArtVar[i]);
	}
	AtlasFrei();
	ArtVarCount = 0;
	ArtCount = 0;
	FliessZahl = 0;
	FliessX = FliessY = -1;
}

/* Der Atlas: Seiten von AtlasKante Pixeln, in Regalen gefuellt. Jedes Bild
   bekommt einen Rand von einem Pixel, der seinen eigenen Rand wiederholt --
   beim Vergroessern faellt eine Abtastung am Rand sonst auf den Nachbarn. */
#define AtlasKante 2048
#define AtlasSeitenMax 24
static SDL_Texture *AtlasSeite[AtlasSeitenMax];
static int AtlasSeiten, AtlasX, AtlasY, AtlasZeile;

static void AtlasFrei(void)
{
	int i;
	for (i = 0; i < AtlasSeiten; i++) SDL_DestroyTexture(AtlasSeite[i]);
	memset(AtlasSeite, 0, sizeof AtlasSeite);
	AtlasSeiten = AtlasX = AtlasY = AtlasZeile = 0;
}

/* Ein Bild aus RGBA-Bytes (ABGR8888: R, G, B, A im Speicher) in den Atlas;
   ein leeres Bild, wenn es nicht geht. */
static Bild AtlasLegen(SDL_Renderer *r, const uint8_t *rgba, int w, int h)
{
	Bild b;
	int bw = w + 2, bh = h + 2, x, y;
	uint8_t *px;
	SDL_Rect ziel;
	memset(&b, 0, sizeof b);
	if (w <= 0 || h <= 0 || bw > AtlasKante || bh > AtlasKante) return b;
	if (AtlasSeiten == 0 || AtlasX + bw > AtlasKante) {
		AtlasX = 0;
		AtlasY += AtlasZeile;
		AtlasZeile = 0;
	}
	if (AtlasSeiten == 0 || AtlasY + bh > AtlasKante) {
		SDL_Texture *t;
		if (AtlasSeiten == AtlasSeitenMax) return b;
		t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888,
		                      SDL_TEXTUREACCESS_STATIC, AtlasKante, AtlasKante);
		if (!t) return b;
		SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
		AtlasSeite[AtlasSeiten++] = t;
		AtlasX = AtlasY = AtlasZeile = 0;
	}
	px = (uint8_t *)malloc((size_t)bw * bh * 4);
	if (!px) return b;
	for (y = 0; y < bh; y++)
		for (x = 0; x < bw; x++) {
			int sx = x - 1 < 0 ? 0 : x - 1 >= w ? w - 1 : x - 1;
			int sy = y - 1 < 0 ? 0 : y - 1 >= h ? h - 1 : y - 1;
			memcpy(px + ((size_t)y * bw + x) * 4, rgba + ((size_t)sy * w + sx) * 4, 4);
		}
	ziel.x = AtlasX; ziel.y = AtlasY; ziel.w = bw; ziel.h = bh;
	SDL_UpdateTexture(AtlasSeite[AtlasSeiten - 1], &ziel, px, bw * 4);
	free(px);
	b.t = AtlasSeite[AtlasSeiten - 1];
	b.q.x = (float)(AtlasX + 1); b.q.y = (float)(AtlasY + 1);
	b.q.w = (float)w; b.q.h = (float)h;
	b.eigen = 0;
	AtlasX += bw;
	if (bh > AtlasZeile) AtlasZeile = bh;
	return b;
}

/* Ein Mono-Sprite als undurchsichtige Textur: Tinte schwarz, Papier weiß.
   Das ist die Atari-Konvention und dieselbe Zuordnung, die der alte
   Expandierer benutzt -- daran hängt die Pixelgleichheit.

   **Eine Sprite-Bank hält Host-Reihenfolge, der Bildpuffer Big-Endian.**
   AuswertSpriteArrayBuf baut `s[i][j] = buf[k]*256 + buf[k+1]` aus den
   Dateibytes, und SetMonoSprite schreibt `Bildschirm[i] = htons(Sprite[j])`.
   Das Wort hier noch einmal durch ntohs zu schicken drehte es ein zweites
   Mal und vertauschte in jeder Zeile die linke mit der rechten Hälfte --
   90.907 Pixel, und der offene Punkt von Schritt 2, bis er gefunden war. */
static Bild MonoTexture(SDL_Renderer *r, const SpriteType *s)
{
	uint8_t px[16 * 16 * 4];
	unsigned row, col;

	for (row = 0; row < 16; row++) {
		uint16_t w = (*s)[row];
		for (col = 0; col < 16; col++) {
			uint8_t v = (w >> (15 - col)) & 1 ? 0 : 255;
			uint8_t *p = px + (row * 16 + col) * 4;
			p[0] = p[1] = p[2] = v;
			p[3] = 255;
		}
	}
	return AtlasLegen(r, px, 16, 16);
}

/* Eine Farbersetzung als Bild, mit Alphakanal. */
static Bild ColorTexture(SDL_Renderer *r, const ColorSpriteEntry *c)
{
	return AtlasLegen(r, c->rgba, (int)c->w, (int)c->h);
}

/* Eine Farbersetzung, verblasst: die Helligkeit jedes Pixels bleibt, von
   seiner Farbe nur ein Rest. So sieht eine Erinnerung aus, nicht ein
   Schatten -- abgedunkelt wird sie weiterhin von der Lichtkarte. Ein
   Mono-Bild braucht das nicht, es hat keine Farbe. */
#define VerblasstRest 0.12f

static uint8_t *GrauPixel(const ColorSpriteEntry *c)
{
	size_t n = (size_t)c->w * c->h, i;
	uint8_t *px = (uint8_t *)malloc(n * 4);
	if (!px) return NULL;
	for (i = 0; i < n; i++) {
		const uint8_t *q = c->rgba + i * 4;
		float l = 0.299f * q[0] + 0.587f * q[1] + 0.114f * q[2];
		unsigned k;
		for (k = 0; k < 3; k++) {
			float v = l + ((float)q[k] - l) * VerblasstRest + 0.5f;
			px[i * 4 + k] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
		}
		px[i * 4 + 3] = q[3];
	}
	return px;
}

static Bild GrauTexture(SDL_Renderer *r, const ColorSpriteEntry *c)
{
	uint8_t *px = GrauPixel(c);
	Bild b;
	memset(&b, 0, sizeof b);
	if (!px) return b;
	b = AtlasLegen(r, px, (int)c->w, (int)c->h);
	free(px);
	return b;
}

/* Ein Bild zweimal zweimal nebeneinander in den Atlas: jeder Ausschnitt
   seiner Groesse darin ist das Bild, verschoben und umlaufend -- was
   frueher eine Zieltextur je Bild kostete, die jedes Bild neu befuellt
   wurde (am Handy ein Warten auf die GPU, 2026-10-17). */
static Bild AtlasKacheln(SDL_Renderer *r, const uint8_t *rgba, int w, int h)
{
	uint8_t *px = (uint8_t *)malloc((size_t)4 * w * h * 4);
	Bild b;
	int y, i;
	memset(&b, 0, sizeof b);
	if (!px) return b;
	for (y = 0; y < 2 * h; y++)
		for (i = 0; i < 2; i++)
			memcpy(px + ((size_t)y * 2 * w + (size_t)i * w) * 4,
			       rgba + (size_t)(y % h) * w * 4, (size_t)w * 4);
	b = AtlasLegen(r, px, 2 * w, 2 * h);
	free(px);
	return b;
}

/* Der Schatten einer Figur.
 *
 * Ein freigestelltes Monster schwebt sonst ueber dem Boden, statt darauf
 * zu stehen. Eine flache, weiche Ellipse am Fuss, ein wenig nach rechts,
 * weil das Licht der Bilder von links oben kommt -- in der Mitte am
 * dunkelsten, zum Rand hin ausgeblendet, damit sie auf jedem Boden ein
 * Schatten ist und keine Scheibe. Sie haengt am Rechteck der Figur und
 * laeuft also beim Gleiten und beim Stoss mit. Die Lichtkarte kommt
 * danach und dunkelt sie mit ihrem Boden ab, wie es sein soll. */
/* Die Fuesse der Figuren stehen fast an der Unterkante der Kachel: ein
   Schatten hoeher lag ganz hinter ihnen (gesehen 2026-10-09 im Fuersten
   der Finsternis, wo nur ein roter Probeschatten ueberhaupt zu finden
   war). Er reicht darum ein wenig ueber die Kachel hinaus. */
#define SchattenMitteX  0.57f
#define SchattenMitteY  0.93f
#define SchattenBreite  0.40f   /* Halbachsen, in Kacheln */
#define SchattenHoehe   0.13f
#define SchattenDichte  0.50f
#define SchattenTeile   20
unsigned long SceneSchatten;

static void FigurSchatten(SDL_Renderer *r, const SDL_FRect *z)
{
	SDL_Vertex v[SchattenTeile + 1];
	int idx[SchattenTeile * 3], i;
	SDL_BlendMode alt;
	float cx = z->x + z->w * SchattenMitteX, cy = z->y + z->h * SchattenMitteY;
	v[0].position.x = cx; v[0].position.y = cy;
	v[0].color.r = v[0].color.g = v[0].color.b = 0.0f;
	v[0].color.a = SchattenDichte;
	v[0].tex_coord.x = v[0].tex_coord.y = 0.0f;
	for (i = 0; i < SchattenTeile; i++) {
		float w = 2.0f * SDL_PI_F * (float)i / (float)SchattenTeile;
		SDL_Vertex *p = &v[i + 1];
		p->position.x = cx + SDL_cosf(w) * z->w * SchattenBreite;
		p->position.y = cy + SDL_sinf(w) * z->h * SchattenHoehe;
		p->color.r = p->color.g = p->color.b = 0.0f;
		p->color.a = 0.0f;
		p->tex_coord.x = p->tex_coord.y = 0.0f;
		idx[i * 3] = 0;
		idx[i * 3 + 1] = i + 1;
		idx[i * 3 + 2] = (i + 1) % SchattenTeile + 1;
	}
	SDL_GetRenderDrawBlendMode(r, &alt);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_RenderGeometry(r, NULL, v, SchattenTeile + 1, idx, SchattenTeile * 3);
	SDL_SetRenderDrawBlendMode(r, alt);
	Zaehlen(SceneSchatten);
}

/* Bewegtes Wasser.
 *
 * Eine langsame Drift nach rechts, eine Kachel in zehn Sekunden, und ein
 * Wiegen auf und ab von anderthalb Texeln: das Wasser zieht, ohne dass
 * es aussieht, als glitte die Kamera. In ganzen Texeln, weil die Bilder
 * Pixelkunst sind -- ein halber Texel verschmiert sie. Eine reine
 * Funktion der Zeit wie das Flackern; der Zufall gehoert dem Spiel. */
#define WasserDriftMs  10000.0
#define WasserWiegeMs  3200.0
#define WasserWiege    1.5

static void WasserVersatz(Uint64 ms, int w, int h, int *tx, int *ty)
{
	double t = (double)ms;
	int y = (int)SDL_floor(WasserWiege * SDL_sin(2.0 * SDL_PI_D * t / WasserWiegeMs) + 0.5);
	*tx = (int)SDL_fmod(SDL_floor(t * (double)w / WasserDriftMs), (double)w);
	*ty = ((y % h) + h) % h;
}

unsigned long SceneRenderziele;

/* Wo im zweimal zweimal gelegten Bild der Ausschnitt beginnt, der das Bild
   um t Texel nach rechts (unten) verschoben zeigt: an Stelle x steht das
   Original an (x - t) mod w, also beginnt er bei (w - t mod w) mod w. */
static int FliessAb(int t, int w)
{
	return w > 0 ? (w - t % w) % w : 0;
}

static Bild FliessAusschnitt(Bild kachel, int w, int h, int tx, int ty)
{
	Bild b = kachel;
	if (!b.t) return b;
	b.q.x += (float)FliessAb(tx, w);
	b.q.y += (float)FliessAb(ty, h);
	b.q.w = (float)w; b.q.h = (float)h;
	b.fw = w; b.fh = h;
	return b;
}

static void FliessEintragFuellen(ArtEntry *e, int tx, int ty)
{
	int w = (int)e->quelle->w, h = (int)e->quelle->h;
	e->farbe = FliessAusschnitt(e->farbeKachel, w, h, tx, ty);
	e->grau = FliessAusschnitt(e->grauKachel, w, h, tx, ty);
}

/* Ob das Wasser jetzt anders stuende als im letzten Bild (System.c,
   TaktBildNoetig): sein Versatz, oder ein Stueck Flaeche, das noch kommt. */
static int WasserBildFaellig(void)
{
	int tx, ty;
	if (FliessZahl == 0 || SceneFlaechenAusstehend()) return 1;
	WasserVersatz(Uhr(), 48, 48, &tx, &ty);
	return tx != FliessX || ty != FliessY;
}

__attribute__((constructor)) static void WasserAnmelden(void)
{
	WasserNeuesBild = WasserBildFaellig;
}

/* Zu Beginn jedes Bildes: alles fliessende Wasser auf den Stand der Uhr. */
static void WasserFliessenLassen(SDL_Renderer *r)
{
	unsigned i;
	int tx, ty;
	if (FliessZahl == 0) return;
	WasserVersatz(Uhr(), 48, 48, &tx, &ty);
	(void)r;
	if (tx == FliessX && ty == FliessY) return;
	for (i = 0; i < FliessZahl; i++)
		FliessEintragFuellen(&Art[FliessSlot[i]], tx, ty);
	FliessX = tx; FliessY = ty;
}

/* Der Katalogeintrag zu diesem Kachelbild, notfalls neu gebaut.
 *
 * Immer mit dem Mono-Bild als undurchsichtiger Grundlage, und darueber die
 * Farbersetzung, falls es eine gibt. Das ist noetig, weil die Ersetzungen
 * einen Alphakanal haben: ihr Papier ist durchsichtig. Wer nur sie zeichnet,
 * laesst durchscheinen, was zufaellig darunter liegt -- und das ist beim
 * erinnerten Feld die schwarze Unbekannt-Kachel aus dem Mono-Pfad. Der
 * Kachel-Renderer muss ein vollstaendiges Bild malen, nicht ein halbes auf
 * fremdem Grund. */
/* Ein Feld mit eigenem Ersatzbild (felder.tsv): ein Eintrag je Feld, nicht
   je Bild -- zwei Felder mit demselben Bild sehen verschieden aus. Er
   gilt, solange er dasselbe Bild traegt. */
static ArtEntry FeldArt[MaxSprites];

static void FeldArtFrei(void)
{
	unsigned i;
	for (i = 0; i < MaxSprites; i++) {
		BildFrei(&FeldArt[i].mono);
		BildFrei(&FeldArt[i].farbe);
		BildFrei(&FeldArt[i].grau);
		memset(&FeldArt[i], 0, sizeof FeldArt[i]);
	}
}

/* Bilder je Monster nach seinem Namen (MonsterErsatz, monster.tsv):
   eigene Eintraege, nach der Quelle gefunden -- ein getarntes Monster
   traegt oft das Bild seines Bodens, und am Hash haette es den Boden mit
   ersetzt. Bei jedem Wechsel der Ersatzbilder geleert (SceneRenderFree). */
#define MonsterArtMax 32
static struct { const ColorSpriteEntry *quelle; ArtEntry e; } MonsterArt[MonsterArtMax];

static void MonsterArtFrei(void)
{
	unsigned i;
	for (i = 0; i < MonsterArtMax; i++) {
		ArtEntry *e = &MonsterArt[i].e;
		BildFrei(&e->mono);
		BildFrei(&e->monoNeg);
		BildFrei(&e->farbe);
		BildFrei(&e->grau);
		memset(&MonsterArt[i], 0, sizeof MonsterArt[i]);
	}
}

static ArtEntry *MonsterArtVon(SDL_Renderer *r, const ColorSpriteEntry *q,
                               const SpriteType *mono)
{
	unsigned i;
	for (i = 0; i < MonsterArtMax; i++)
		if (MonsterArt[i].quelle == q) return &MonsterArt[i].e;
	for (i = 0; i < MonsterArtMax; i++)
		if (!MonsterArt[i].quelle) {
			ArtEntry *e = &MonsterArt[i].e;
			MonsterArt[i].quelle = q;
			e->used = 1;
			e->hash = SpriteContentHash((uint16_t *)(uintptr_t)*mono);
			memcpy(e->bytes, *mono, 32);
			e->mono = MonoTexture(r, mono);
			e->farbe = ColorTexture(r, q);
			e->quelle = q;
			return e;
		}
	return NULL;   /* mehr als 32 verschiedene: dann das Bild am Hash */
}

static int UntergrundKoord(int x, int y, unsigned *xl, unsigned *yl);

/* Das Bild nach Namen fuer das Monster auf der Kachel (wx, wy) der Welt,
   oder NULL. */
static const ColorSpriteEntry *MonsterBildAm(int wx, int wy, int *getarnt)
{
	unsigned xl, yl, mon;
	*getarnt = 0;
	if (!UntergrundKoord(wx, wy, &xl, &yl)) return NULL;
	if (!(LevelMonster & Level[xl][yl].Spezial)) return NULL;
	mon = FindMonster(xl, yl);
	if (!mon) return NULL;
	return MonsterErsatz(Monster[mon].Name, getarnt);
}

static ArtEntry *ArtLookup(SDL_Renderer *r, int bank, unsigned index,
			   const SpriteType *mono)
{
	uint32_t h = SpriteContentHash((uint16_t *)(uintptr_t)*mono);
	unsigned slot = h % ArtSlots, probe = 0;

	if (bank == 0 && index < MaxSprites) {
		ColorSpriteEntry *fe = FeldErsatz(index);
		if (fe) {
			ArtEntry *e = &FeldArt[index];
			if (!e->used || e->quelle != fe || memcmp(e->bytes, *mono, 32) != 0) {
				BildFrei(&e->mono);
				BildFrei(&e->farbe);
				BildFrei(&e->grau);
				memset(e, 0, sizeof *e);
				e->used = 1;
				e->hash = h;
				memcpy(e->bytes, *mono, 32);
				e->mono = MonoTexture(r, mono);
				e->farbe = ColorTexture(r, fe);
				e->quelle = fe;
			}
			return e;
		}
	}

	while (probe < ArtSlots) {
		ArtEntry *e = &Art[slot];
		if (!e->used) {
			ColorSpriteEntry *c = GetColorSprite(bank, (int)index);
			e->used = 1;
			e->hash = h;
			memcpy(e->bytes, *mono, 32);
			e->mono = MonoTexture(r, mono);
			memset(&e->monoNeg, 0, sizeof e->monoNeg);
			memset(&e->farbe, 0, sizeof e->farbe);
			if (c) e->farbe = ColorTexture(r, c);
			memset(&e->grau, 0, sizeof e->grau);
			e->quelle = c;
			memset(&e->farbeKachel, 0, sizeof e->farbeKachel);
			memset(&e->grauKachel, 0, sizeof e->grauKachel);
			e->fliesst = 0;
			if (c && e->farbe.t && SpriteFliesst(h) && FliessZahl < FliessMax) {
				uint8_t *grau = GrauPixel(c);
				Bild fk = AtlasKacheln(r, c->rgba, (int)c->w, (int)c->h);
				Bild gk = grau ? AtlasKacheln(r, grau, (int)c->w, (int)c->h) : fk;
				free(grau);
				if (fk.t && gk.t && grau) {
					int tx, ty;
					e->farbeKachel = fk;
					e->grauKachel = gk;
					e->fliesst = 1;
					FliessSlot[FliessZahl++] = slot;
					/* Auf den Stand, den alle anderen schon haben; der
					   erste setzt ihn -- die gemerkten Zuege rechnen
					   von dort. */
					if (FliessX < 0) {
						WasserVersatz(Uhr(), 48, 48, &tx, &ty);
						FliessX = tx; FliessY = ty;
					}
					FliessEintragFuellen(e, FliessX, FliessY);
				}
			}
			/* Bodenvarianten, nur fuer stehende Boeden: fliessendes
			   Wasser wandert schon. */
			e->nvar = 0;
			if (c && e->farbe.t && !e->fliesst) {
				int k, nv = SpriteVariantenZahl(h);
				for (k = 0; k < nv && k < 4 && ArtVarCount < ArtVarSlots; k++) {
					const ColorSpriteEntry *vc = SpriteVariante(h, k);
					ArtEntry *v = &ArtVar[ArtVarCount];
					if (!vc) break;
					memset(v, 0, sizeof *v);
					v->used = 1;
					v->hash = h;
					v->mono = e->mono;
					v->geliehen = 1;
					v->farbe = ColorTexture(r, vc);
					v->quelle = vc;
					if (!v->farbe.t) break;
					ArtVarCount++;
					e->var[e->nvar++] = v;
				}
			}
			ArtCount++;
			return e;
		}
		/* Der Hash hat gesucht, die Bytes entscheiden. */
		if (e->hash == h && memcmp(e->bytes, *mono, 32) == 0)
			return e;
		slot = (slot + 1) % ArtSlots;
		probe++;
	}
	return NULL;
}

/* Wie hell eine Kachel*ecke* ist: das Mittel der bis zu vier Kacheln,
   die sich diese Ecke teilen.

   Damit laeuft der Verlauf ueber die Kachelgrenze hinweg weiter, statt an
   ihr zu springen -- zwei benachbarte Kacheln teilen ihre Eckwerte und
   treffen sich dort im selben Ton. Wer stattdessen je Kachel einen Wert
   nimmt, bekommt genau die Sechzehn-Pixel-Stufen zurueck, gegen die
   dieser Schritt antritt. */
/* Wie hell eine Fackel gerade brennt.
 *
 * Eine Flamme schwingt nicht, sie rauscht. Gemessen hat die Helligkeit
 * einer Kerze ein breitbandiges Spektrum mit einem Gipfel um zehn Hertz,
 * und die Frequenz sinkt mit wachsendem Flammendurchmesser -- eine Fackel
 * flackert langsamer als eine Kerze. Zwei Sinus trafen die Frequenz
 * ungefaehr, aber nicht den Charakter: sie sind zu glatt, und das Auge
 * findet Periodizitaet erstaunlich schnell.
 *
 * Darum Wertrauschen in mehreren Oktaven -- naeherungsweise rosa
 * Rauschen, wie das gemessene Spektrum.
 *
 * Drei Dinge daran sind Absicht:
 *
 * Es ist eine *reine Funktion* von Zeit und Phase, kein gezogener
 * Zufall. Die Engine hat einen PRNG, aber der gehoert dem *Spiel*: wer
 * ihn fuers Zeichnen anzapft, verschiebt die Sequenz und aendert
 * Kampfausgaenge. Genau das hat hier schon einmal einen Kampftest kippen
 * lassen, als der Levelschreiber drei Zahlen fuer seinen Schluessel zog.
 *
 * Die Frequenzen bleiben unter der halben Taktrate. Geflackert wird
 * zwoelfmal je Sekunde, also ist bei sechs Hertz Schluss -- alles
 * darueber wuerde aliasen und als Zappeln ankommen statt als Flamme.
 *
 * Und die Amplitude waechst nach aussen (siehe Flackerfaktor): am Docht
 * steht das Licht fast still, am Rand des Scheins schwankt es. Das liest
 * sich wie ein atmender Lichtkreis, ohne dass die Reichweite selbst
 * gerechnet werden muss -- die waere Modell und muesste bei jedem Bild
 * neu bestimmt werden. */
/* Ohne Vorzeichen gerechnet. In int lief n*n*15731 ab n = 370 ueber --
   nach gut einer Minute Spielzeit fuer die schnellere Oktave --, und ein
   Ueberlauf von int ist undefiniert: -O0 wickelte ihn zufaellig wie hier,
   ein optimierender Build durfte anderes tun (Fund N3). Modulo 2^32
   gerechnet gibt das dieselben Bits wie der gewickelte int, das Flackern
   sieht also aus wie bisher. */
static float FlackerHash(int i)
{
	uint32_t n = (uint32_t)i;
	n = (n << 13) ^ n;
	return 1.0f - (float)((n * (n * n * 15731u + 789221u) + 1376312589u)
			      & 0x7fffffffu) / 1073741824.0f;
}

static float FlackerRauschen(float t)
{
	int i = (int)SDL_floorf(t);
	float f = t - (float)i;
	float u = f * f * (3.0f - 2.0f * f);          /* Smoothstep */
	return FlackerHash(i) * (1.0f - u) + FlackerHash(i + 1) * u;
}

/* Zwei Oktaven, beide unter sechs Hertz, plus eine sehr langsame Boe:
   ein seltenes, staerkeres Abdunkeln. Das macht aus gleichmaessigem
   Wabern eine Flamme, an der jemand vorbeigeht -- darum nur nach unten
   und mit dritter Potenz, also selten und dann deutlich. */
static float FlackerKurve(float phase)
{
	float t = (float)Uhr() / 1000.0f + phase * 17.0f;
	float n = 0.62f * FlackerRauschen(t * 2.2f)
	        + 0.38f * FlackerRauschen(t * 4.8f + 31.7f);
	float boe = FlackerRauschen(t * 0.35f + 71.3f);
	if (boe > 0.0f) boe = 0.0f;
	else            boe = boe * boe * boe;        /* nur nach unten */
	return n + 1.6f * boe;
}

/* Wie weit die Flamme gerade ins Rote geht: eine Flamme wird beim
   Abdunkeln roeter und beim Aufloderen gelber. Das ist der Hinweis, der
   aus einem Dimmer ein Feuer macht, und er kostet nichts -- die drei
   Kanaele werden ohnehin getrennt gerechnet. */
static float FlackerGlut(unsigned char phase)
{
	return FlackerKurve((float)phase / 256.0f);
}

/* Raster der Sichtkante, siehe weiter unten. Hier schon gebraucht, weil
   eine Ecke nur aus den Kacheln gemittelt wird, die sichtbar sind. */
static unsigned char *RasterSicht[2], *RasterErinnert[2];
static unsigned RasterSpan;

/* Der Wert einer Ecke, wahlweise aus dem laufenden oder aus dem
   aufgehobenen Feld -- gemittelt nur ueber die *sichtbaren* der vier
   Kacheln an ihr.

   Bis zur weichen Sichtkante stimmten auch unbekannte Kacheln mit ab, mit
   Helligkeit null; daraus entstand das Ausblenden am Rand des Sichtfelds.
   Das macht jetzt der Sichtanteil (SichtAnteilIn), und zwar in feiner
   Aufloesung. Die Farbe soll dort nur noch sagen, wie das Licht *ist*,
   nicht, wie viel davon zu sehen ist -- sonst wuerde der Rand zweimal
   dunkel. */
static float EckWert(int vx, int vy, int waerme, int vorher)
{
	int dx, dy, n = 0;
	unsigned summe = 0;
	for (dx = -1; dx <= 0; dx++)
		for (dy = -1; dy <= 0; dy++) {
			int x = vx + dx, y = vy + dy;
			if (x < 0 || y < 0
			 || x > (int)MaxSichtmal2 || y > (int)MaxSichtmal2)
				continue;
			if (!RasterSicht[vorher ? 1 : 0]
			 || !RasterSicht[vorher ? 1 : 0][(size_t)x * RasterSpan + y])
				continue;
			if (waerme)
				summe += vorher
				       ? SichtVorherWaerme((unsigned)x,
				                           (unsigned)y)
				       : SichtWaerme((unsigned)x,
				                     (unsigned)y);
			else
				summe += vorher
				       ? SichtVorherLicht((unsigned)x,
				                          (unsigned)y)
				       : SichtHelligkeit((unsigned)x,
				                         (unsigned)y);
			n++;
		}
	return n ? (float)summe / (float)n / 255.0f : 0.0f;
}

/* Das Wasser neben dem Weltspeicher (WeltAusSpeicher). Wird der Speicher
 * gezeichnet (Stanzen), stanzt ein Zug mit fliessendem Wasser (ZugWasser,
 * vom Aufrufer gesetzt) ein Loch in ihn -- durchsichtig, in genau seiner
 * Form -- und wird gemerkt. Je Bild zeichnen sich dann nur die gemerkten
 * Zuege mit dem Wasser dieses Augenblicks, die Lichtkarte darueber, und
 * der Speicher vormultipliziert obenauf: was ueber dem Wasser lag
 * (Ufer, Boot, Schatten, Schein), steht im Speicher ueber einem Loch und
 * ist dort von selbst vormultipliziert. */
static int Stanzen, ZugWasser, StanzenGescheitert;
typedef struct {
	SDL_Texture *t;
	int geo, hatSrc, v0, nv, i0, ni;
	SDL_FRect src, dst;
	float alpha, rot, gruen, blau;
	SDL_BlendMode blend;
	/* Fliesst sein Bild (fw nicht 0), steht der Ausschnitt fuer den
	   Versatz (fx, fy), mit dem er gemerkt wurde -- er rueckt nach. */
	int fw, fh, fx, fy;
} WasserZug;
static void WasserZugZeichnen(SDL_Renderer *r, const WasserZug *z);
static WasserZug *WasserZuege;
static int WasserZuegeN, WasserZuegeCap;
static SDL_Vertex *WasserEcken;
static int *WasserIdx;
static int WasserEckenN, WasserEckenCap, WasserIdxN, WasserIdxCap;

static int WasserMerken(const Bild *b, const SDL_FRect *src, const SDL_FRect *dst,
                        const SDL_Vertex *v, int nv, const int *idx, int ni)
{
	SDL_Texture *t = b->t;
	WasserZug *z;
	if (WasserZuegeN == WasserZuegeCap) {
		int c = WasserZuegeCap ? 2 * WasserZuegeCap : 256;
		WasserZug *n = realloc(WasserZuege, (size_t)c * sizeof *n);
		if (!n) return 0;
		WasserZuege = n; WasserZuegeCap = c;
	}
	if (v) {
		if (WasserEckenN + nv > WasserEckenCap) {
			int c = WasserEckenCap ? 2 * WasserEckenCap : 1024;
			SDL_Vertex *n;
			while (c < WasserEckenN + nv) c *= 2;
			n = realloc(WasserEcken, (size_t)c * sizeof *n);
			if (!n) return 0;
			WasserEcken = n; WasserEckenCap = c;
		}
		if (WasserIdxN + ni > WasserIdxCap) {
			int c = WasserIdxCap ? 2 * WasserIdxCap : 2048, *n;
			while (c < WasserIdxN + ni) c *= 2;
			n = realloc(WasserIdx, (size_t)c * sizeof *n);
			if (!n) return 0;
			WasserIdx = n; WasserIdxCap = c;
		}
	}
	z = &WasserZuege[WasserZuegeN++];
	memset(z, 0, sizeof *z);
	z->t = t;
	z->fw = b->fw; z->fh = b->fh;
	z->fx = FliessX; z->fy = FliessY;
	z->geo = v != NULL;
	if (src) { z->hatSrc = 1; z->src = *src; }
	if (dst) z->dst = *dst;
	SDL_GetTextureAlphaModFloat(t, &z->alpha);
	SDL_GetTextureColorModFloat(t, &z->rot, &z->gruen, &z->blau);
	SDL_GetTextureBlendMode(t, &z->blend);
	if (v) {
		z->v0 = WasserEckenN; z->nv = nv; z->i0 = WasserIdxN; z->ni = ni;
		memcpy(WasserEcken + WasserEckenN, v, (size_t)nv * sizeof *v);
		WasserEckenN += nv;
		if (idx) memcpy(WasserIdx + WasserIdxN, idx, (size_t)ni * sizeof *idx);
		else z->ni = 0;
		WasserIdxN += idx ? ni : 0;
	}
	return 1;
}

/* Ein Loch statt des Wassers: gemerkt, und seine Form durchsichtig
   gemacht -- im Modus NONE mit (0,0,0,0), was jeder Renderer kann; ein
   eigener Mischmodus kann es im Software-Renderer nicht. 0, wenn das nicht
   geht -- dann zeichnet der Aufrufer wie sonst, und der Speicher gilt
   nicht wieder (StanzenGescheitert). */
static int WasserStanzen(SDL_Renderer *r, const Bild *b, const SDL_FRect *src,
                         const SDL_FRect *dst, const SDL_Vertex *v, int nv,
                         const int *idx, int ni)
{
	SDL_BlendMode alt;
	Uint8 cr, cg, cb, ca;
	int ok = 1;
	(void)src;
	if (!WasserMerken(b, src, dst, v, nv, idx, ni) || (!v && !dst)) {
		StanzenGescheitert = 1;
		return 0;
	}
	SDL_GetRenderDrawBlendMode(r, &alt);
	SDL_GetRenderDrawColor(r, &cr, &cg, &cb, &ca);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	if (v) {
		SDL_Vertex leer[64];
		SDL_Vertex *w = nv <= 64 ? leer : malloc((size_t)nv * sizeof *w);
		int i;
		if (!w) ok = 0;
		else {
			for (i = 0; i < nv; i++) {
				w[i] = v[i];
				w[i].color.r = w[i].color.g = w[i].color.b = w[i].color.a = 0.0f;
			}
			ok = SDL_RenderGeometry(r, NULL, w, nv, idx, ni);
			if (w != leer) free(w);
		}
	} else {
		SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
		ok = SDL_RenderFillRect(r, dst);
	}
	SDL_SetRenderDrawBlendMode(r, alt);
	SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
	if (!ok) StanzenGescheitert = 1;
	return 1;
}

/* Ein Bild zeichnen; `src` ist ein Ausschnitt in seinen eigenen Pixeln,
   oder NULL fuer das ganze. */
static void TexZeichnen(SDL_Renderer *r, Bild b, const SDL_FRect *src,
                        const SDL_FRect *dst)
{
	SDL_FRect q = b.q;
	if (!b.t) return;
	if (src) { q.x += src->x; q.y += src->y; q.w = src->w; q.h = src->h; }
	if (Stanzen && ZugWasser && WasserStanzen(r, &b, &q, dst, NULL, 0, NULL, 0))
		return;
	SDL_RenderTexture(r, b.t, &q, dst);
}

/* Dreiecke mit einem Bild; die Texturkoordinaten der Ecken gehen von 0
   bis 1 ueber das Bild und werden hier auf seine Stelle im Atlas
   umgerechnet. */
static void GeoZeichnen(SDL_Renderer *r, Bild b, const SDL_Vertex *v,
                        int nv, const int *idx, int ni)
{
	SDL_Vertex w[256];
	float tw = 1.0f, th = 1.0f;
	int i;
	if (!b.t || nv > 256) return;
	SDL_GetTextureSize(b.t, &tw, &th);
	for (i = 0; i < nv; i++) {
		w[i] = v[i];
		w[i].tex_coord.x = (b.q.x + v[i].tex_coord.x * b.q.w) / tw;
		w[i].tex_coord.y = (b.q.y + v[i].tex_coord.y * b.q.h) / th;
	}
	if (Stanzen && ZugWasser && WasserStanzen(r, &b, NULL, NULL, w, nv, idx, ni))
		return;
	SDL_RenderGeometry(r, b.t, w, nv, idx, ni);
}

/* Die gemerkten Zuege, mit dem Wasser dieses Bilds -- nach Textur
   gruppiert, damit SDL eine Gruppe zu einem Zeichenaufruf zusammenfasst;
   nach Kacheln abwechselnd waren es am Handy fuenfhundert je Bild. Aber
   nur innerhalb einer Ebene: ein Zug liegt eine Ebene ueber dem hoechsten
   frueheren, den er ueberdeckt. Eine erinnerte Wasserkachel zeichnet Grau
   und darueber Farbe mit einem Verlauf, eine sichtbare nur Farbe -- nach
   Textur allein gruppiert lag alles Grau ueber aller Farbe, und die
   Sichtkante stand als harte graue Kacheln da (Die Grosse Flut). */
static void ZugKasten(const WasserZug *z, float *k)
{
	int i;
	if (!z->geo) {
		k[0] = z->dst.x; k[1] = z->dst.y;
		k[2] = z->dst.x + z->dst.w; k[3] = z->dst.y + z->dst.h;
		return;
	}
	k[0] = k[2] = WasserEcken[z->v0].position.x;
	k[1] = k[3] = WasserEcken[z->v0].position.y;
	for (i = 1; i < z->nv; i++) {
		const SDL_FPoint *p = &WasserEcken[z->v0 + i].position;
		if (p->x < k[0]) k[0] = p->x;
		if (p->y < k[1]) k[1] = p->y;
		if (p->x > k[2]) k[2] = p->x;
		if (p->y > k[3]) k[3] = p->y;
	}
}

/* Was mit fliessendem Wasser gemerkt ist, auf den Versatz dieses Bildes:
   der Ausschnitt rueckt im zweimal zweimal gelegten Bild nach. */
static void WasserZuegeNachfuehren(void)
{
	int i, k;
	for (i = 0; i < WasserZuegeN; i++) {
		WasserZug *z = &WasserZuege[i];
		float dx, dy, tw = 1.0f, th = 1.0f;
		if (!z->fw || (z->fx == FliessX && z->fy == FliessY)) continue;
		dx = (float)(FliessAb(FliessX, z->fw) - FliessAb(z->fx, z->fw));
		dy = (float)(FliessAb(FliessY, z->fh) - FliessAb(z->fy, z->fh));
		if (z->geo) {
			SDL_GetTextureSize(z->t, &tw, &th);
			for (k = 0; k < z->nv; k++) {
				WasserEcken[z->v0 + k].tex_coord.x += dx / tw;
				WasserEcken[z->v0 + k].tex_coord.y += dy / th;
			}
		} else {
			z->src.x += dx;
			z->src.y += dy;
		}
		z->fx = FliessX; z->fy = FliessY;
	}
}

/* Die Reihenfolge der gemerkten Zuege haengt nur an ihrer Lage, und die
   bleibt, solange der Speicher gilt: einmal je Aufnahme gerechnet
   (WasserZuegeStand zaehlt die Aufnahmen), nicht je Bild -- das waren
   n^2 Vergleiche in jedem Bild. */
static unsigned WasserZuegeStand;

static void WasserZuegeOrdnen(int **folge)
{
	static int *ebene, *f;
	static float *kasten;
	static int platz;
	static unsigned stand = (unsigned)-1;
	static int zahl = -1;
	int i, j, e, n = 0, hoechste = 0;
	if (stand == WasserZuegeStand && zahl == WasserZuegeN) { *folge = f; return; }
	if (WasserZuegeN > platz) {
		int *ne = realloc(ebene, (size_t)WasserZuegeN * sizeof *ne);
		int *nf = ne ? realloc(f, (size_t)WasserZuegeN * sizeof *nf) : NULL;
		float *nk = nf ? realloc(kasten, (size_t)WasserZuegeN * 4 * sizeof *nk) : NULL;
		if (ne) ebene = ne;
		if (nf) f = nf;
		if (nk) kasten = nk;
		if (!ne || !nf || !nk) { *folge = NULL; stand = (unsigned)-1; return; }
		platz = WasserZuegeN;
	}
	for (i = 0; i < WasserZuegeN; i++) {
		float *k = kasten + 4 * i;
		ZugKasten(&WasserZuege[i], k);
		ebene[i] = 0;
		for (j = 0; j < i; j++) {
			const float *m = kasten + 4 * j;
			if (k[0] < m[2] && m[0] < k[2] && k[1] < m[3] && m[1] < k[3]
			 && ebene[j] + 1 > ebene[i])
				ebene[i] = ebene[j] + 1;
		}
		if (ebene[i] > hoechste) hoechste = ebene[i];
	}
	for (e = 0; e <= hoechste; e++)
		for (i = 0; i < WasserZuegeN; i++) {
			SDL_Texture *t = WasserZuege[i].t;
			int k;
			if (ebene[i] != e) continue;
			for (j = 0; j < i; j++)
				if (ebene[j] == e && WasserZuege[j].t == t) break;
			if (j < i) continue;           /* schon eingereiht */
			for (k = i; k < WasserZuegeN; k++)
				if (ebene[k] == e && WasserZuege[k].t == t)
					f[n++] = k;
		}
	stand = WasserZuegeStand;
	zahl = WasserZuegeN;
	*folge = f;
}

/* Was ein Zug an der Textur einstellt, wird nur bei einem Wechsel gesetzt
   und am Ende fuer jede beruehrte Textur zurueckgelegt -- je Zug sieben
   Eigenschaftsaufrufe kosteten am Handy eine Millisekunde. */
typedef struct {
	SDL_Texture *t;
	float alpha, rot, gruen, blau;
	SDL_BlendMode blend;
} TexturZustand;

static void ZustandLesen(SDL_Texture *t, TexturZustand *z)
{
	z->t = t;
	SDL_GetTextureAlphaModFloat(t, &z->alpha);
	SDL_GetTextureColorModFloat(t, &z->rot, &z->gruen, &z->blau);
	SDL_GetTextureBlendMode(t, &z->blend);
}

static void ZustandSetzen(const TexturZustand *z)
{
	SDL_SetTextureAlphaModFloat(z->t, z->alpha);
	SDL_SetTextureColorModFloat(z->t, z->rot, z->gruen, z->blau);
	SDL_SetTextureBlendMode(z->t, z->blend);
}

static void WasserZuegeZeichnen(SDL_Renderer *r)
{
	TexturZustand alt[8], jetzt;
	int *folge, i, nalt = 0, gesetzt = 0;
	WasserZuegeNachfuehren();
	WasserZuegeOrdnen(&folge);
	memset(&jetzt, 0, sizeof jetzt);
	for (i = 0; i < WasserZuegeN; i++) {
		const WasserZug *z = &WasserZuege[folge ? folge[i] : i];
		int k;
		if (!gesetzt || jetzt.t != z->t || jetzt.alpha != z->alpha
		 || jetzt.rot != z->rot || jetzt.gruen != z->gruen
		 || jetzt.blau != z->blau || jetzt.blend != z->blend) {
			for (k = 0; k < nalt && alt[k].t != z->t; k++) ;
			if (k == nalt) {
				if (nalt == (int)(sizeof alt / sizeof alt[0])) {
					/* Mehr Texturen als gedacht: dieser Zug fuer sich,
					   mit Zuruecklegen. */
					WasserZugZeichnen(r, z);
					gesetzt = 0;
					continue;
				}
				ZustandLesen(z->t, &alt[nalt++]);
			}
			jetzt.t = z->t; jetzt.alpha = z->alpha;
			jetzt.rot = z->rot; jetzt.gruen = z->gruen; jetzt.blau = z->blau;
			jetzt.blend = z->blend;
			ZustandSetzen(&jetzt);
			gesetzt = 1;
		}
		if (z->geo)
			SDL_RenderGeometry(r, z->t, WasserEcken + z->v0, z->nv,
			                   z->ni ? WasserIdx + z->i0 : NULL, z->ni);
		else
			SDL_RenderTexture(r, z->t, z->hatSrc ? &z->src : NULL, &z->dst);
	}
	for (i = 0; i < nalt; i++) ZustandSetzen(&alt[i]);
}

static void WasserZugZeichnen(SDL_Renderer *r, const WasserZug *z)
{
	float a, cr, cg, cb;
	SDL_BlendMode b;
	SDL_GetTextureAlphaModFloat(z->t, &a);
	SDL_GetTextureColorModFloat(z->t, &cr, &cg, &cb);
	SDL_GetTextureBlendMode(z->t, &b);
	SDL_SetTextureAlphaModFloat(z->t, z->alpha);
	SDL_SetTextureColorModFloat(z->t, z->rot, z->gruen, z->blau);
	SDL_SetTextureBlendMode(z->t, z->blend);
	if (z->geo)
		SDL_RenderGeometry(r, z->t, WasserEcken + z->v0, z->nv,
		                   z->ni ? WasserIdx + z->i0 : NULL, z->ni);
	else
		SDL_RenderTexture(r, z->t, z->hatSrc ? &z->src : NULL, &z->dst);
	SDL_SetTextureAlphaModFloat(z->t, a);
	SDL_SetTextureColorModFloat(z->t, cr, cg, cb);
	SDL_SetTextureBlendMode(z->t, b);
}

/* Ein Kachelbild zeichnen: gedaempft, wenn es Erinnerung ist, sonst mit
   dem Lichtabfall an den vier Ecken.

   Gezeichnet wird mit SDL_RenderGeometry und Vertexfarben, also verlaeuft
   die Helligkeit *innerhalb* der Kachel. Ein SDL_SetTextureColorMod je
   Kachel koennte das nicht: es faerbt die Kachel als Ganzes und laesst
   die Stufen stehen. */
/* Eine Kachel zeichnen -- schlicht, ohne jede Faerbung.
 *
 * Hier standen bis zum 2026-09-26 drei Verfahren und danach eines mit
 * Eckfarben. Beides ist weg: die Schattierung liegt jetzt in *einer*
 * Textur, die nach allen Kacheln daruebermultipliziert wird
 * (LichtkarteZeichnen). Das ist weniger Code, es interpoliert ueber die
 * ganze Flaeche statt je Viereck -- und genau daraus ergeben sich die
 * weichen Raender, weil die GPU zwischen Texeln ohnehin interpoliert.
 *
 * Gerechnet wird damit je Kachelecke *einmal* statt bis zu viermal: 576
 * Texel bei Radius 11 gegen vorher 2116 Vertexfarben je Bild. */
static float FarbAnteilIn(float u, float v);
static void FarbLageZeichnen(SDL_Renderer *r, ArtEntry *e,
                             const SDL_FRect *dst, float u0, float v0);

/* Ob Erinnertes in diesem Bild verblasst gezeichnet wird: nur mit Licht,
   denn ohne Licht gibt es keinen Sichtanteil -- und ohne Licht soll der
   Kachelrenderer das Bild des Mono-Pfads liefern. */
static int Verblassen;

/* Welches Bild ein Boden auf dem Weltfeld (wx, wy) zeigt: das Grundbild
   oder eine seiner Varianten, fest nach dem Ort -- etwa die Haelfte der
   Felder bleibt Grundbild. Eine Mischung der Koordinaten mit dem Bild,
   damit zwei Boeden nicht dasselbe Muster haben; kein Zufall, der gehoert
   dem Spiel. */
int SceneVarianten = 1;

static ArtEntry *ArtAmOrt(ArtEntry *e, int wx, int wy)
{
	unsigned xl, yl;
	uint32_t m;
	if (!e || e->nvar == 0 || !SceneVarianten) return e;
	if (!LvlCyclic && (wx < 0 || wy < 0)) return e;
	NormalKoords(wx, wy, &xl, &yl);
	m = (uint32_t)xl * 0x9E3779B1u ^ (uint32_t)yl * 0x85EBCA77u ^ e->hash;
	m ^= m >> 15; m *= 0x2C1B3C6Du; m ^= m >> 12; m *= 0x297A2D39u; m ^= m >> 15;
	if (m % 100u < 50u) return e;
	return e->var[(m / 100u) % (uint32_t)e->nvar];
}

/* `bei` ist die linke obere Ecke der Kachel in Sichtkoordinaten, oder
   NULL fuer ein Bild, das nie verblasst (die Unbekannt-Markierung). */
static void DrawArtLage(SDL_Renderer *r, ArtEntry *e, const SDL_FRect *dst,
                        int grund, const float *bei)
{
	Bild lagen[2];
	int i;
	if (!e) return;
	if (bei && e->nvar)
		e = ArtAmOrt(e, Aus.weltX + (int)bei[0], Aus.weltY + (int)bei[1]);
	if (e->fliesst) WasserImBild = 1;
	/* Ueber dem Boden braucht ein Ersatzbild keinen deckenden Grund: sein
	   durchsichtiger Hintergrund soll den Boden zeigen, nicht das weisse
	   Papier des Mono-Bilds. Ohne Ersatzbild bleibt es beim Mono-Bild,
	   Papier eingeschlossen -- das ist das Bild des Originals. */
	lagen[0] = e->mono;
	if (!grund && e->farbe.t) memset(&lagen[0], 0, sizeof lagen[0]);
	lagen[1] = e->farbe;
	for (i = 0; i < 2; i++) {
		if (!lagen[i].t) continue;
		ZugWasser = e->fliesst;   /* das Wasser samt seiner Unterlage */
		if (i == 1 && bei && Verblassen)
			FarbLageZeichnen(r, e, dst, bei[0], bei[1]);
		else
			TexZeichnen(r, lagen[i], NULL, dst);
		ZugWasser = 0;
	}
}

/* Die weiche Sichtkante ************************************************
 *
 * Entschieden von Lew Palm am 2026-10-06: die Treppe am Rand des
 * Sichtfelds kommt weg, mit weichem Uebergang -- und **eine unbekannte
 * Kachel zeigt nie etwas**. Die erste Fassung desselben Tages liess die
 * Kante in die unbekannte Nachbarkachel hineinragen und zeichnete dort
 * deren Inhalt; in Botanis sah man so durch eine Wand auf eine
 * Schriftrolle im Raum dahinter.
 *
 * Eine gerade Linie durch eine Treppe schneidet entweder in die
 * unbekannten Kacheln oder in die bekannten. Sie schneidet jetzt in die
 * bekannten: an jeder Stufe wird die aeussere Ecke der Randkachel
 * abgeschnitten, entlang der Linie durch die beiden einspringenden Ecken
 * davor und danach. Bei einer 45-Grad-Treppe ist das die Diagonale der
 * Stufenkachel, bei 2:1 eine Linie ueber zwei Kacheln -- jede Stufenform
 * wird so zur Geraden. Eine Ecke, die keine Stufe ist (die Ecke eines
 * Raums, das Ende eines Gangs, eine einzeln stehende Kachel), wird nur
 * gerundet, sonst verschwaende ein Gangende ganz.
 *
 * Gezeigt wird dann nach dem Abstand zum Rand dieser Form, weich ueber
 * KantenBreite. "Bekannt" heisst gesehen oder erinnert: die Kante zum
 * Unbekannten ist dieselbe, ob dahinter Licht liegt oder Erinnerung --
 * die erste Fassung fragte nur nach dem Licht, und an erinnertem Boden
 * blieb die Treppe aus schwarzen Kaesten stehen.
 *
 * Innerhalb des Bekannten laeuft die Grenze zwischen Sicht und Erinnerung
 * wie bisher als geglaettetes Zelt (SichtAnteilIn) -- dort zeigt keine
 * Seite etwas, das sie nicht zeigen duerfte. */
#define KantenTexel 4        /* Werte der Lichtkarte je Kachelkante */
#define SichtUnten  0.22f    /* darunter nichts zu sehen */
#define SichtOben   0.50f    /* darueber alles */
#define KernRand    0.25f    /* so breit laeuft der Kern einer Kachel aus */
#define KantenBreite 0.25f   /* so breit blendet die Kante zum Unbekannten */
#define StufeMax    2        /* laengste Stufe, die zur Geraden wird: bei
                                1:3 fraesse der Schnitt fuenf Sechstel der
                                obersten Kachel, gemessen an einer
                                Hausecke in Alcatroz */
#define EckRundung  0.5f     /* Schenkel einer nur gerundeten Ecke */

/* Ein abgeschnittenes Eck: Dreieck aus der Ecke c und den Punkten a und
   b auf den beiden Kanten, die von ihr ausgehen. */
typedef struct { float ax, ay, bx, by, cx, cy; } EckSchnitt;
static EckSchnitt *Schnitte[2];
static unsigned SchnittZahl[2];

static int RasterBereit(void)
{
	unsigned span = MaxSichtmal2 + 1;
	int k;
	if (span == RasterSpan && RasterSicht[0] && Schnitte[1])
		return 1;
	for (k = 0; k < 2; k++) {
		free(RasterSicht[k]);
		free(RasterErinnert[k]);
		RasterSicht[k] = (unsigned char *)calloc((size_t)span * span, 1);
		RasterErinnert[k] = (unsigned char *)calloc((size_t)span * span, 1);
		free(Schnitte[k]);
		Schnitte[k] = (EckSchnitt *)malloc((size_t)span * span * 4
		                                   * sizeof(EckSchnitt));
		SchnittZahl[k] = 0;
	}
	if (!RasterSicht[0] || !RasterSicht[1] || !RasterErinnert[0]
	 || !RasterErinnert[1] || !Schnitte[0] || !Schnitte[1]) {
		RasterSpan = 0;
		return 0;
	}
	RasterSpan = span;
	return 1;
}

/* Ist Sichtkachel (x, y) bekannt, gesehen oder erinnert? Ausserhalb des
   Sichtbereichs gilt die naechste Kachel darin: der Rahmen schneidet das
   Bild ab, eine Kante dorthin gibt es nicht. */
static int Bekannt(int f, int x, int y)
{
	size_t i;
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x >= (int)RasterSpan) x = (int)RasterSpan - 1;
	if (y >= (int)RasterSpan) y = (int)RasterSpan - 1;
	i = (size_t)x * RasterSpan + y;
	return RasterSicht[f][i] || RasterErinnert[f][i];
}

/* Die abgeschnittenen Ecken eines Feldes. Eine Ecke einer bekannten
   Kachel ist frei, wenn die drei anderen Kacheln an ihr unbekannt sind.
   Ist sie die einzige freie Ecke ihrer Kachel, enden beide Kanten an ihr
   nach hoechstens StufeMax Kacheln in einer einspringenden Ecke, und ist
   eine davon nur eine Kachel lang, ist sie eine Stufe: ihr Schnitt reicht
   entlang beider Kanten bis zu diesen Ecken. Sonst -- die Ecke eines
   Raums, eine Wand, die neben einem Vorsprung endet -- wird sie nur
   gerundet; als Stufe genommen schnitte sie eine Wand der Laenge nach
   an. */
static void SchnitteBauen(int f)
{
	int x, y, sx, sy;
	unsigned n = 0;
	for (x = 0; x < (int)RasterSpan; x++)
		for (y = 0; y < (int)RasterSpan; y++) {
			int frei[4], k = 0, z;
			if (!Bekannt(f, x, y)) continue;
			for (sx = -1; sx <= 1; sx += 2)
				for (sy = -1; sy <= 1; sy += 2)
					frei[k++] = !Bekannt(f, x + sx, y)
					         && !Bekannt(f, x, y + sy)
					         && !Bekannt(f, x + sx, y + sy);
			z = frei[0] + frei[1] + frei[2] + frei[3];
			k = 0;
			for (sx = -1; sx <= 1; sx += 2)
				for (sy = -1; sy <= 1; sy += 2) {
					float lh = EckRundung, lk = EckRundung;
					float cx = (float)(x + (sx > 0)),
					      cy = (float)(y + (sy > 0));
					EckSchnitt *e;
					if (!frei[k++]) continue;
					if (z == 1) {
						int h = 1, v = 1;
						while (h < StufeMax
						    && Bekannt(f, x - h * sx, y)
						    && !Bekannt(f, x - h * sx, y + sy))
							h++;
						while (v < StufeMax
						    && Bekannt(f, x, y - v * sy)
						    && !Bekannt(f, x + sx, y - v * sy))
							v++;
						/* Eine Stufe endet an beiden Seiten
						   in einer einspringenden Ecke. Laeuft
						   eine Seite weiter oder endet sie in
						   einer vorspringenden, ist es eine
						   Wand oder ein Vorsprung. */
						if ((h == 1 || v == 1)
						 && Bekannt(f, x - h * sx, y)
						 && Bekannt(f, x - h * sx, y + sy)
						 && Bekannt(f, x, y - v * sy)
						 && Bekannt(f, x + sx, y - v * sy)) {
							lh = (float)h;
							lk = (float)v;
						}
					}
					e = &Schnitte[f][n++];
					e->cx = cx; e->cy = cy;
					e->ax = cx - lh * (float)sx; e->ay = cy;
					e->bx = cx; e->by = cy - lk * (float)sy;
				}
		}
	SchnittZahl[f] = n;
}

/* Sichtbar und erinnert je Sichtkachel, aus dem laufenden Feld (0) oder
   aus der Aufnahme vor einem Schritt (1). Das laufende Feld fragt
   SceneCels -- dieselbe Stelle, die entscheidet, was gezeichnet wird. */
static void RasterFuellen(int vorher)
{
	unsigned x, y;
	int x0, x1, y0, y1;
	if (!RasterBereit()) return;
	/* Nur ums Sichtbare, der Rest leer: die Kanten und die Lichtkarte
	   fragen ueber ihre Nachbarn hinaus, daher drei Kacheln Rand. */
	AusSichtbar(3, &x0, &x1, &y0, &y1);
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	memset(RasterSicht[vorher ? 1 : 0], 0, (size_t)RasterSpan * RasterSpan);
	memset(RasterErinnert[vorher ? 1 : 0], 0, (size_t)RasterSpan * RasterSpan);
	for (x = (unsigned)x0; x < RasterSpan && (int)x <= x1; x++)
		for (y = (unsigned)y0; y < RasterSpan && (int)y <= y1; y++) {
			size_t i = (size_t)x * RasterSpan + y;
			unsigned char z;
			if (vorher) {
				unsigned char a = SichtVorherZustand(x, y);
				RasterSicht[1][i] = a == SichtZustandSichtbar;
				RasterErinnert[1][i] = a == SichtZustandErinnert;
			} else {
				unsigned cels[MaxSceneCels];
				unsigned n = SceneCels(x, y, cels, MaxSceneCels, &z);
				RasterSicht[0][i] = n > 0 && z == SichtSichtbar;
				RasterErinnert[0][i] = n > 0 && z == SichtErinnert;
			}
		}
	SchnitteBauen(vorher ? 1 : 0);
}

static int Boden(float f)
{
	int i = (int)f;
	return (f < (float)i) ? i - 1 : i;
}

/* Wie viel von einem Zelt der Breite zwei, zentriert auf 0, links von z
   liegt. */
static float ZeltBis(float z)
{
	if (z <= -1.0f) return 0.0f;
	if (z < 0.0f) return (z + 1.0f) * (z + 1.0f) * 0.5f;
	if (z < 1.0f) return 1.0f - (1.0f - z) * (1.0f - z) * 0.5f;
	return 1.0f;
}

/* Ein Raster an der Stelle (u, v), mit dem Zelt geglaettet. Kacheln
   ausserhalb des Sichtbereichs zaehlen als null. */
static float RasterWert(const unsigned char *r, float u, float v)
{
	int bx = Boden(u), by = Boden(v), tx, ty;
	float summe = 0.0f;
	for (tx = bx - 1; tx <= bx + 1; tx++) {
		float wx;
		if (tx < 0 || tx >= (int)RasterSpan) continue;
		wx = ZeltBis((float)tx + 1.0f - u) - ZeltBis((float)tx - u);
		if (wx <= 0.0f) continue;
		for (ty = by - 1; ty <= by + 1; ty++) {
			float wy;
			if (ty < 0 || ty >= (int)RasterSpan) continue;
			if (!r[(size_t)tx * RasterSpan + ty]) continue;
			wy = ZeltBis((float)ty + 1.0f - v) - ZeltBis((float)ty - v);
			if (wy > 0.0f) summe += wx * wy;
		}
	}
	return summe;
}

/* Wie viel vom beleuchteten Bild an (u, v) zu sehen ist: die Sicht der
   Kacheln, mit dem Zelt geglaettet und weich geschnitten, und jede
   sichtbare Kachel in ihrem Kern ganz. Gegen das Unbekannte begrenzt das
   GezeigtesLichtIn; hier zaehlt nur die Grenze zur Erinnerung. */
static float SichtAnteilIn(int vorher, float u, float v)
{
	int f = vorher ? 1 : 0;
	float a = (RasterWert(RasterSicht[f], u, v) - SichtUnten)
	        / (SichtOben - SichtUnten);
	int tx = Boden(u), ty = Boden(v);
	if (a < 0.0f) a = 0.0f;
	if (a > 1.0f) a = 1.0f;
	a = a * a * (3.0f - 2.0f * a);
	if (tx >= 0 && ty >= 0 && tx < (int)RasterSpan && ty < (int)RasterSpan
	 && RasterSicht[f][(size_t)tx * RasterSpan + ty]) {
		float d = u - (float)tx, k;
		if ((float)tx + 1.0f - u < d) d = (float)tx + 1.0f - u;
		if (v - (float)ty < d) d = v - (float)ty;
		if ((float)ty + 1.0f - v < d) d = (float)ty + 1.0f - v;
		k = d / KernRand;
		if (k > 1.0f) k = 1.0f;
		if (k > a) a = k;
	}
	return a;
}

/* Wie viel Farbe ein Kachelbild an (u, v) behaelt: so viel, wie dort
   Sicht ist. Waehrend eines Schritts aus beiden Feldern gemischt, wie die
   Lichtkarte -- sonst sprange die Farbgrenze, waehrend das Licht
   ueberblendet. Gesetzt je Bild in SceneRenderWorld. */
static float FarbRest;
static int FarbDx, FarbDy;

static float FarbAnteilIn(float u, float v)
{
	float a = SichtAnteilIn(0, u, v);
	if (FarbRest > 0.0f)
		a += (SichtAnteilIn(1, u + (float)FarbDx, v + (float)FarbDy) - a)
		     * FarbRest;
	return a;
}

/* Die Farblage eines Kachelbilds, zwischen farbig und verblasst nach dem
   Sichtanteil. Ganz Gesehenes und ganz Erinnertes sind ein einziges
   Rechteck; nur wo die Sichtgrenze durch die Kachel laeuft, liegt erst
   das verblasste Bild und darueber das farbige, Ecke fuer Ecke so
   deckend, wie dort Sicht ist -- im Raster der Lichtkarte, damit Farbe
   und Licht an derselben Stelle gehen. */
/* Dasselbe fuer ein Paar Bilder und einen Ausschnitt daraus (src, in den
   Pixeln des Bilds; NULL ist das ganze) -- die gerechneten Flaechen
   zeichnen je Feld ein Stueck ihrer grossen Textur. */
static void FarbLageTex(SDL_Renderer *r, Bild farbe, Bild grau,
                        const SDL_FRect *src, const SDL_FRect *dst,
                        float u0, float v0)
{
	enum { G = KantenTexel, P = (KantenTexel + 1) * (KantenTexel + 1) };
	float a[P], sx = 0.0f, sy = 0.0f, sw = 1.0f, sh = 1.0f;
	SDL_Vertex v[P];
	int idx[G * G * 6], i, j, n = 0, alle = 1, keins = 1;
	if (src && farbe.q.w > 0.0f && farbe.q.h > 0.0f) {
		sx = src->x / farbe.q.w; sy = src->y / farbe.q.h;
		sw = src->w / farbe.q.w; sh = src->h / farbe.q.h;
	}
	for (i = 0; i <= G; i++)
		for (j = 0; j <= G; j++) {
			float w = FarbAnteilIn(u0 + (float)i / G, v0 + (float)j / G);
			if (w < 0.0f) w = 0.0f;
			if (w > 1.0f) w = 1.0f;
			if (w < 0.999f) alle = 0;
			if (w > 0.001f) keins = 0;
			a[i * (G + 1) + j] = w;
		}
	if (alle) { TexZeichnen(r, farbe, src, dst); return; }
	TexZeichnen(r, grau, src, dst);
	if (keins) return;
	for (i = 0; i <= G; i++)
		for (j = 0; j <= G; j++) {
			SDL_Vertex *p = &v[i * (G + 1) + j];
			p->position.x = dst->x + dst->w * (float)i / G;
			p->position.y = dst->y + dst->h * (float)j / G;
			p->tex_coord.x = sx + sw * (float)i / G;
			p->tex_coord.y = sy + sh * (float)j / G;
			p->color.r = p->color.g = p->color.b = 1.0f;
			p->color.a = a[i * (G + 1) + j];
		}
	for (i = 0; i < G; i++)
		for (j = 0; j < G; j++) {
			int k = i * (G + 1) + j;
			idx[n++] = k;     idx[n++] = k + G + 1; idx[n++] = k + 1;
			idx[n++] = k + 1; idx[n++] = k + G + 1; idx[n++] = k + G + 2;
		}
	GeoZeichnen(r, farbe, v, P, idx, n);
}

static void FarbLageZeichnen(SDL_Renderer *r, ArtEntry *e,
                             const SDL_FRect *dst, float u0, float v0)
{
	if (!e->grau.t && e->quelle) e->grau = GrauTexture(r, e->quelle);
	if (!e->grau.t) { TexZeichnen(r, e->farbe, NULL, dst); return; }
	FarbLageTex(r, e->farbe, e->grau, NULL, dst, u0, v0);
}

static float StreckenAbstand(float px, float py, float ax, float ay,
                             float bx, float by)
{
	float dx = bx - ax, dy = by - ay, t, qx, qy;
	t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
	if (t < 0.0f) t = 0.0f;
	if (t > 1.0f) t = 1.0f;
	qx = px - ax - t * dx; qy = py - ay - t * dy;
	return SDL_sqrtf(qx * qx + qy * qy);
}

/* Abstand eines Punktes zu einem Dreieck, 0 darin. */
static float DreieckAbstand(float px, float py, const EckSchnitt *e)
{
	float d1 = (px - e->bx) * (e->ay - e->by) - (e->ax - e->bx) * (py - e->by);
	float d2 = (px - e->cx) * (e->by - e->cy) - (e->bx - e->cx) * (py - e->cy);
	float d3 = (px - e->ax) * (e->cy - e->ay) - (e->cx - e->ax) * (py - e->ay);
	float d, m;
	int neg = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
	int pos = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
	if (!(neg && pos)) return 0.0f;
	m = StreckenAbstand(px, py, e->ax, e->ay, e->bx, e->by);
	d = StreckenAbstand(px, py, e->bx, e->by, e->cx, e->cy);
	if (d < m) m = d;
	d = StreckenAbstand(px, py, e->cx, e->cy, e->ax, e->ay);
	return d < m ? d : m;
}

/* Wie viel an (u, v) ueberhaupt gezeigt wird, gesehen oder erinnert: 0
   auf jeder unbekannten Kachel und in jedem abgeschnittenen Eck, und
   davon weg weich ansteigend ueber KantenBreite. */
static float BekanntAnteilIn(int vorher, float u, float v)
{
	int f = vorher ? 1 : 0;
	int tx = Boden(u), ty = Boden(v), x, y;
	float best = KantenBreite, a;
	unsigned k;
	if (!RasterSpan || !Bekannt(f, tx, ty)) return 0.0f;
	for (x = tx - 1; x <= tx + 1; x++)
		for (y = ty - 1; y <= ty + 1; y++) {
			float dx, dy, d;
			if (Bekannt(f, x, y)) continue;
			dx = (float)x - u;
			if (u - (float)(x + 1) > dx) dx = u - (float)(x + 1);
			if (dx < 0.0f) dx = 0.0f;
			dy = (float)y - v;
			if (v - (float)(y + 1) > dy) dy = v - (float)(y + 1);
			if (dy < 0.0f) dy = 0.0f;
			d = SDL_sqrtf(dx * dx + dy * dy);
			if (d < best) best = d;
		}
	for (k = 0; k < SchnittZahl[f]; k++) {
		const EckSchnitt *e = &Schnitte[f][k];
		if (e->cx - u > StufeMax + 1 || u - e->cx > StufeMax + 1
		 || e->cy - v > StufeMax + 1 || v - e->cy > StufeMax + 1)
			continue;
		{
			float d = DreieckAbstand(u, v, e);
			if (d < best) best = d;
		}
	}
	a = best / KantenBreite;
	return a * a * (3.0f - 2.0f * a);
}

/* Was vom beleuchteten Bild zu sehen ist: das Licht der Sicht, aber nie
   mehr, als an dieser Stelle ueberhaupt gezeigt wird. */
static float GezeigtesLichtIn(int vorher, float u, float v, float bekannt)
{
	float a = SichtAnteilIn(vorher, u, v);
	return a < bekannt ? a : bekannt;
}

/* Raster und abgeschnittene Ecken des laufenden Feldes, einmal je Bild. */
static void KanteVorbereiten(void)
{
	RasterFuellen(0);
}

static int AusschnittSetzen(void);

/* Die Testnaht nimmt den Ausschnitt, den ein Bild jetzt naehme -- nicht den
   des letzten gezeichneten. Ohne Bild davor war seine Spanne 0, das Raster
   blieb bis auf drei Kacheln Rand leer, und die Kantentests bestanden nur
   hinter einem Test, der schon gezeichnet hatte (2026-10-14). */
void SceneKanteVorbereiten(void)
{
	(void)AusschnittSetzen();
	KanteVorbereiten();
}

float SceneSichtAnteil(float u, float v)
{
	return GezeigtesLichtIn(0, u, v, BekanntAnteilIn(0, u, v));
}

float SceneBekanntAnteil(float u, float v)
{
	return BekanntAnteilIn(0, u, v);
}

/* Die Nummer, die SceneCels liefert, in Bank und Index. */
static const SpriteType *ArtOfNumber(unsigned nummer, int *bank, unsigned *index)
{
	if (nummer < 256) {
		*bank = 0; *index = nummer;
		return SpriteInBank(FelderSprite, nummer);
	}
	if (nummer < 512) {
		*bank = 1; *index = nummer - 256;
		return SpriteInBank(MonsterSprite, nummer - 256);
	}
	*bank = 2; *index = nummer - 512;
	return SpriteInBank(SystemSprite, nummer - 512);
}

/* Ein Bild aus einer Bank als Textur, fuer Zeichner ausserhalb der Welt
   (die Anzeige, L2). Dieselbe Quelle wie die Kacheln: das Ersatzbild, wo
   es eins gibt und die neue Grafik gilt, sonst das Mono-Bild mit
   undurchsichtigem Papier -- *farbig sagt, welches. */
SDL_Texture *SceneBankTextur(SDL_Renderer *r, int bank, unsigned index,
                             int *farbig, SDL_FRect *quelle)
{
	const SpriteType *mono;
	ArtEntry *e;
	if (!r || index >= MaxSprites) return NULL;
	switch (bank) {
	case 0: mono = &FelderSprite[index]; break;
	case 1: mono = &MonsterSprite[index]; break;
	case 2: mono = &SystemSprite[index]; break;
	case 3: mono = &GegenSprite[index]; break;
	default: return NULL;
	}
	if (ArtGeneration != ColorSpriteGeneration) {
		SceneRenderFree();
		ArtGeneration = ColorSpriteGeneration;
	}
	e = ArtLookup(r, bank, index, mono);
	if (!e) return NULL;
	if (e->farbe.t && NeueGrafik) {
		if (farbig) *farbig = 1;
		if (quelle) *quelle = e->farbe.q;
		return e->farbe.t;
	}
	if (farbig) *farbig = 0;
	if (quelle) *quelle = e->mono.q;
	return e->mono.t;
}

void SceneNumberToBank(unsigned nummer, int *bank, unsigned *index)
{
	ArtOfNumber(nummer, bank, index);
}

/* Die Kamera gleitet, statt zu springen.
 *
 * Bisher sprang die Ansicht eine ganze Kachel weit, sobald der Spieler
 * einen Schritt tat. Hier wird nur die *Darstellung* nachgezogen: die
 * Simulation ist laengst fertig, der Spieler steht schon auf dem neuen
 * Feld. Eine Eingabe wartet also nie auf eine Animation.
 *
 * Gemerkt werden Richtung, Startzeit und Dauer; der Versatz wird beim
 * Zeichnen ausgerechnet. Das Gegenteil -- den Versatz irgendwo
 * fortzuschreiben -- haette einen Zustand mehr, der zwischen zwei Bildern
 * falsch stehen bleiben kann. */
static int SlideDx, SlideDy;
/* Der Versatz des letzten Zeichnens -- nur damit ein Test sagen kann,
   ob wirklich verschoben wurde, statt aus einem gleichen Bild zu raten. */
static float LetzterVersatzX, LetzterVersatzY;
float SceneKameraVersatzX(void) { return LetzterVersatzX; }
float SceneKameraVersatzY(void) { return LetzterVersatzY; }
static Uint64 SlideStart, SlideDauer;

void SceneKameraSchiebt(int dx, int dy, unsigned dauer)
{
	if (dauer == 0 || (dx == 0 && dy == 0)) { SceneKameraStill(); return; }
	SlideDx = dx; SlideDy = dy;
	SlideStart = Uhr();
	SlideDauer = dauer;
	AnimationBis((unsigned long)(SDL_GetTicks() + dauer));
}

void SceneKameraStill(void)
{
	SlideDx = SlideDy = 0; SlideDauer = 0;
	AnimationEnde();
}

/* Wie weit die Kamera noch zurueckliegt, in Kacheln. 0, sobald sie
   angekommen ist -- und zwar exakt 0, damit kein halbes Pixel Versatz
   dauerhaft stehen bleibt. */
static float SlideRest(int *dx, int *dy)
{
	Uint64 jetzt;
	*dx = SlideDx; *dy = SlideDy;
	if (!SlideDauer) return 0.0f;
	jetzt = Uhr();
	if (jetzt >= SlideStart + SlideDauer) {
		SlideDauer = 0; SlideDx = SlideDy = 0;
		*dx = *dy = 0;
		return 0.0f;
	}
	return 1.0f - (float)(jetzt - SlideStart) / (float)SlideDauer;
}

/* Was auf einer Kachel *ausserhalb* des Sichtbereichs liegt.
 *
 * Waehrend des Gleitens ragt das Bild um bis zu eine Kachel ueber den
 * Sichtbereich hinaus. Dort sieht der Spieler nichts -- also gilt
 * dasselbe wie fuer jede andere unsichtbare Kachel: den erinnerten
 * Boden, wenn er dort war, sonst die Unbekannt-Kachel. */
static unsigned SceneRandKachel(int vx, int vy, unsigned char *zustand)
{
	int wx = Aus.weltX + vx;
	int wy = Aus.weltY + vy;
	unsigned xl, yl;
	*zustand = SichtUnbekannt;
	if (!LvlCyclic && (wx < 0 || wy < 0
			|| wx > (int)LevelBreite || wy > (int)LevelHoehe))
		return 0;
	NormalKoords(wx, wy, &xl, &yl);
	if (!InWorld(xl, yl)) return 0;
	if (!(LevelKarte & Level[xl][yl].Spezial)) return 0;
	*zustand = SichtErinnert;
	return Level[xl][yl].Feld;
}


/* Die Lichtkarte: eine kleine Textur, die ueber alles multipliziert wird.
 *
 * Ein Texel je *Kachelecke*, nicht je Kachel -- bei Radius 11 sind das
 * 26x26 = 676 Texel, einmal je Bild hochgeladen. Linear gefiltert und mit
 * SDL_BLENDMODE_MUL ueber die Weltflaeche gezogen erledigt die GPU die
 * Interpolation, und zwar ueber die ganze Flaeche statt je Viereck.
 *
 * Die Geometrie ist die Stelle, an der man das falsch macht: Texel i liegt
 * bei L + (i+0.5)*W/N. Damit das auf die Kachelecke i*s faellt, muss
 * W = N*s und L = -s/2 sein -- das Rechteck ragt also **eine halbe Kachel
 * ueber die Weltflaeche hinaus**. Vergisst man das, sitzt die ganze
 * Beleuchtung eine halbe Kachel daneben, und zwar so subtil, dass es wie
 * ein Rundungsfehler aussieht.
 *
 * Was in einem Texel steht, ist die Mischung aus beleuchteter Farbe und
 * gedaempfter Toenung, gesteuert davon, wie sichtbar die Ecke ist. Eine
 * Ecke mitten im Sichtfeld ist ganz beleuchtet, eine mitten im Erinnerten
 * ganz gedaempft -- dazwischen laeuft der Uebergang quer durch die
 * Randkachel statt an ihrer Kante. Das ist der Schattenwurf ohne Treppen.
 *
 * Die Unbekannt-Kacheln werden **nach** der Multiplikation gezeichnet und
 * bleiben davon unberuehrt: sie sind keine beleuchtete Landschaft, sondern
 * die Markierung "hier war ich nie", und mit dem Abfall multipliziert
 * verschwaenden sie (das ist beim ersten Anlauf des Kachelrenderers schon
 * einmal passiert). */
/* Wie oft die Lichtkarte tatsaechlich gezeichnet wurde -- damit ein Test
   "sie kam gar nicht vor" von "sie sah anders aus" unterscheiden kann. */
unsigned long SceneLichtkarten;
unsigned long SceneBlitze;
unsigned long SceneScheine;

/* Die Kachel unter der Maus, in Sichtkoordinaten; -1 heisst: die Maus
   steht nicht auf der Weltflaeche. */
static int MausVX = -1, MausVY = -1;

int SceneMausPixel(unsigned px, unsigned py)
{
	unsigned cs = GetColorScale();
	unsigned sx, sy, ux, uy;
	int vx = -1, vy = -1;

	if (cs == 0) cs = 1;
	sx = (px / cs) / KachelKante;   /* Bildkachel */
	sy = (py / cs) / KachelKante;
	/* Die Bildkachel traegt die Sichtkachel, die SichtAufSchirm ihr gibt. */
	if (SchirmAufSicht(sx, sy, &ux, &uy)) { vx = (int)ux; vy = (int)uy; }
	return SceneMausSicht(vx, vy);
}

int SceneMausSicht(int vx, int vy)
{
	if (vx < 0 || vy < 0
	 || vx > (int)MaxSichtmal2 || vy > (int)MaxSichtmal2)
		vx = vy = -1;
	if (vx == MausVX && vy == MausVY) return 0;
	MausVX = vx; MausVY = vy;
	return 1;
}

void SceneMausFort(void) { MausVX = MausVY = -1; }

void SceneMausKachel(int *vx, int *vy)
{
	if (vx) *vx = MausVX;
	if (vy) *vy = MausVY;
}
static SDL_Texture *Lichtkarte;
static unsigned LichtkarteSpan;
static Uint32 *LichtPuffer;
/* Zu welchem Renderer die Textur gehoert.
 *
 * Eine Textur ueberlebt ihren Renderer nicht. InitWorkstation legt einen
 * neuen an -- in einem Testlauf mehrfach --, und eine gemerkte Textur
 * zeigt danach ins Leere: SDL_RenderTexture scheitert still, das Bild
 * bleibt unbeleuchtet, und ein Zaehler der Zeichenaufrufe zaehlt munter
 * weiter. Genau so sah es aus: gefiltert 14 Zeichnungen und Licht, im
 * vollen Lauf 52286 Zeichnungen und keins.
 *
 * Dieselbe Familie wie Pitfall 14 -- was von einem Objekt abgeleitet ist,
 * darf nicht neben ihm zwischengespeichert werden, ohne dass jemand die
 * Zugehoerigkeit prueft. */
static SDL_Renderer *LichtkarteRenderer;

/* Was die Lichtkarte zuletzt gerechnet hat, gilt fuer den Schluessel des
   Weltspeichers, zu dem sie gerechnet wurde (LichtkarteAusSpeicher). */
static int LkGemerkt, LkGezeichnet;
static SDL_FRect LkQuelle, LkZiel;
unsigned long SceneLichtkartenGerechnet;

static void LichtkarteFrei(void)
{
	LkGemerkt = 0;
	if (Lichtkarte) { SDL_DestroyTexture(Lichtkarte); Lichtkarte = NULL; }
	free(LichtPuffer); LichtPuffer = NULL;
	LichtkarteSpan = 0;
	LichtkarteRenderer = NULL;
}

/* Zwei fertige Farben, anteilig. t = 1 ist ganz die zweite. */
static Uint32 Mischen(Uint32 a, Uint32 b, float t)
{
	unsigned k;
	Uint32 r = 0xFF000000u;
	for (k = 0; k < 3; k++) {
		unsigned sh = k * 8;
		float va = (float)((a >> sh) & 0xFF);
		float vb = (float)((b >> sh) & 0xFF);
		float v  = va + (vb - va) * t;
		unsigned u = (unsigned)(v + 0.5f);
		if (u > 255) u = 255;
		r |= u << sh;
	}
	return r;
}

/* Die Farbe einer Ecke der Lichtkarte, aus einem der beiden Felder.
 *
 * Eigene Funktion, seit waehrend eines Schritts zwei Felder nebeneinander
 * stehen: das aufgehobene und das neue. Beide werden fertig gerechnet und
 * erst dann ueberblendet -- jedes ist fuer sich stimmig (Helligkeit,
 * Anteil, Ton), waehrend ein Mischen der *Eingaben* Zwischentoene
 * ergaebe, die keines der beiden Felder je zeigt. */
/* Der Blitz an einer Ecke -- das **Maximum** der vier angrenzenden
 * Felder, nicht ihr Mittel.
 *
 * Licht ist stetig, ein Blitz ist ein Ereignis auf *einer* Kachel. Wuerde
 * hier gemittelt, bekaeme jede ihrer vier Ecken ein Viertel -- und weil
 * die GPU zwischen vier gleichen Ecken linear interpoliert, waere die
 * ganze Kachel gleichmaessig zu einem Viertel gefaerbt: der Blitz
 * vierfach verduennt und trotzdem ueber die Nachbarn verteilt. Mit dem
 * Maximum steht er voll auf seiner Kachel und laeuft nach aussen weich
 * aus, so wie Licht es tut. */
static float EckBlitz(int vx, int vy)
{
	int dx, dy;
	float m = 0.0f;
	for (dx = -1; dx <= 0; dx++)
		for (dy = -1; dy <= 0; dy++) {
			int x = vx + dx, y = vy + dy;
			float v;
			if (x < 0 || y < 0
			 || x > (int)MaxSichtmal2 || y > (int)MaxSichtmal2)
				continue;
			v = TrefferBlitzRest((unsigned)x, (unsigned)y);
			if (v > 0.0f) BewegtImBild = 1;
			if (v > m) m = v;
		}
	return m;
}

/* Aus einer fertigen Lichtfarbe wird zum Blitz hin ein gesaettigtes Rot:
 * Rot geht auf voll, Gruen und Blau werden heruntergezogen.
 *
 * Die Karte *multipliziert*, also ist voll das Meiste, was hier ueberhaupt
 * zu holen ist -- und genau deshalb ist ein Blitz eine Faerbung und keine
 * Aufhellung. Der Mono-Schirm ist ueberwiegend weisses Papier, auf dem
 * nichts mehr heller werden kann; rot werden kann es. In einer dunklen
 * Hoehle dagegen wirkt beides: die Kachel wird hell *und* rot. */
static Uint32 BlitzFarbe(Uint32 c, float t)
{
	float r = (float)((c >> 16) & 0xFF);
	float g = (float)((c >>  8) & 0xFF);
	float b = (float)( c        & 0xFF);
	unsigned R, G, B;
	r = r + (255.0f - r) * t;
	g = g * (1.0f - 0.78f * t);
	b = b * (1.0f - 0.88f * t);
	R = (unsigned)(r + 0.5f);
	G = (unsigned)(g + 0.5f);
	B = (unsigned)(b + 0.5f);
	if (R > 255) R = 255;
	if (G > 255) G = 255;
	if (B > 255) B = 255;
	return 0xFF000000u | (R << 16) | (G << 8) | B;
}

/* Die beleuchtete Farbe an einer Ecke, 0 bis 1 je Kanal -- ohne Sicht- und
   Erinnerungsanteil, die kommen in feiner Aufloesung dazu (FeldFarbe). */
static void EckLicht(int vx, int vy, int vorher, float *rgb)
{
		float h  = EckWert(vx, vy, 0, vorher);
		float wa = EckWert(vx, vy, 1, vorher);
		float glut, b, rr, gg, bb, waw, anteil;

		{
			unsigned px = (unsigned)(vx < 0 ? 0 : vx);
			unsigned py = (unsigned)(vy < 0 ? 0 : vy);
			glut = FlackerGlut(vorher
				? SichtVorherPhase(px, py)
				: SichtWaermePhase(px, py));
		}
		if (glut < -0.6f) glut = -0.6f;
		if (glut >  0.6f) glut =  0.6f;
		/* Das Flackern wirkt nur, wo Feuer hinreicht. */
		if (wa > 0.0f) BewegtImBild = 1;

		/* Licht ist additiv, und dazu gehoert die Saettigung.
		 *
		 * "Wirksame Waerme" ist das, was nach dem schon
		 * vorhandenen Licht noch Platz hat: wo es ohnehin
		 * hell ist, traegt eine Fackel nichts mehr bei. Die
		 * *Helligkeit* rechnete das immer schon so --
		 * h + (1-h)*wa ist genau das --, der *Farbton* aber
		 * nicht: er zog Gruen und Blau um einen Anteil von
		 * rohem wa herunter. In einem von Lampen ohnehin
		 * erleuchteten Bereich konnte die Fackel damit nichts
		 * mehr aufhellen, dunkelte aber zwei von drei
		 * Kanaelen ab -- gemeldet aus Das Grab von Manuleos,
		 * gemessen als 549 gegen 542 mittlere Helligkeit.
		 *
		 * Dasselbe gilt fuer den Flackerpuls: eine Fackel,
		 * die nichts mehr beitraegt, flackert auch nicht
		 * sichtbar. */
		waw = wa * (1.0f - h);
		b = h + waw * 0.72f;
		/* Der *Farbton* haengt nicht daran, wie viel Licht
		   noch Platz hat, sondern daran, welchen Anteil am
		   Licht das Feuer hat. In einer Hoehle kommt alles
		   von der Fackel -- voller warmer Ton. In einem
		   hellen Raum traegt eine Lampe wenig bei, also
		   toent sie auch wenig, und flackert entsprechend
		   schwach. Beides geht gegen null, wenn gar nichts
		   mehr Platz hat, und dann aendert eine Lichtquelle
		   ueberhaupt nichts -- auch nicht nach unten. */
		anteil = (b > 0.0001f) ? waw / b : 0.0f;
		if (anteil > 1.0f) anteil = 1.0f;
		b *= 1.0f + 0.18f * anteil * glut;
		if (b > 1.0f) b = 1.0f;
		if (b < 0.0f) b = 0.0f;
		rr = b;
		gg = b * (1.0f - (0.07f - 0.055f * glut) * anteil);
		bb = b * (1.0f - (0.30f - 0.13f  * glut) * anteil);
		/* Die Farbstimmung: was unter dem Tageslicht bleibt und nicht
		   vom Feuer kommt, ist Nacht und hat den kuehlen Ton von
		   Mondlicht (PLAN-UI, "Farbstimmung je Level", 2026-10-20).
		   Ein Level, der sich finster nennt, sah sonst aus wie ein zu
		   dunkel gestellter Schirm. Tageslicht (h = Grundhelligkeit)
		   bleibt neutral, und wo das Feuer den Ton angibt, toent es
		   warm wie bisher -- der kuehle Ton geht mit seinem Anteil. */
		if (SceneFarbstimmung) {
			float tag = Grundhelligkeit / 255.0f;
			float kuehl = (tag - h) / tag;
			if (kuehl < 0.0f) kuehl = 0.0f;
			if (kuehl > 1.0f) kuehl = 1.0f;
			kuehl *= 1.0f - anteil;
			rr *= 1.0f - 0.30f * kuehl;
			gg *= 1.0f - 0.14f * kuehl;
			bb *= 1.0f + 0.06f * kuehl;
		}
		if (gg < 0.0f) gg = 0.0f;
		if (gg > 1.0f) gg = 1.0f;
		if (bb < 0.0f) bb = 0.0f;
		if (bb > 1.0f) bb = 1.0f;

		rgb[0] = rr; rgb[1] = gg; rgb[2] = bb;
}

/* Die Farbe der Lichtkarte an (u, v), aus einem der beiden Felder: die
   beleuchtete Farbe, zwischen den Ecken verlaufend, mal ihrem
   Sichtanteil, plus die Erinnerungstoenung mal ihrem Anteil. */
static Uint32 FeldFarbe(int vorher, const float *ecken, unsigned eckSpan,
                        float u, float v)
{
	/* Erinnerungstoenung ist, was gezeigt, aber nicht gesehen wird. An
	   der Grenze zwischen Sicht und Unbekanntem ist das null -- sonst
	   bekaeme das Sichtfeld dort einen blaeulichen Saum. */
	float b = BekanntAnteilIn(vorher, u, v);
	float a = GezeigtesLichtIn(vorher, u, v, b);
	float e = b - a;
	int cx = Boden(u), cy = Boden(v), k;
	float fx, fy, rgb[3];
	unsigned R, G, B;
	if (cx < -1) cx = -1;
	if (cy < -1) cy = -1;
	if (cx > (int)eckSpan - 3) cx = (int)eckSpan - 3;
	if (cy > (int)eckSpan - 3) cy = (int)eckSpan - 3;
	fx = u - (float)cx; fy = v - (float)cy;
	if (fx < 0.0f) fx = 0.0f;
	if (fx > 1.0f) fx = 1.0f;
	if (fy < 0.0f) fy = 0.0f;
	if (fy > 1.0f) fy = 1.0f;
	for (k = 0; k < 3; k++) {
		const float *e00 = ecken + ((size_t)(cx + 1) * eckSpan + (cy + 1)) * 3;
		const float *e10 = ecken + ((size_t)(cx + 2) * eckSpan + (cy + 1)) * 3;
		const float *e01 = ecken + ((size_t)(cx + 1) * eckSpan + (cy + 2)) * 3;
		const float *e11 = ecken + ((size_t)(cx + 2) * eckSpan + (cy + 2)) * 3;
		rgb[k] = (e00[k] * (1 - fx) + e10[k] * fx) * (1 - fy)
		       + (e01[k] * (1 - fx) + e11[k] * fx) * fy;
	}
	R = (unsigned)((rgb[0] * a + (ErinnertR / 255.0f) * e) * 255.0f + 0.5f);
	G = (unsigned)((rgb[1] * a + (ErinnertG / 255.0f) * e) * 255.0f + 0.5f);
	B = (unsigned)((rgb[2] * a + (ErinnertB / 255.0f) * e) * 255.0f + 0.5f);
	if (R > 255) R = 255;
	if (G > 255) G = 255;
	if (B > 255) B = 255;
	return 0xFF000000u | (R << 16) | (G << 8) | B;
}

/* Die beleuchtete Farbe an jeder Ecke eines Feldes, Ecke c an u = c fuer
   c = -1 .. MaxSichtmal2 + 2. Eine Ecke ohne sichtbare Kachel bekommt das
   Mittel ihrer Nachbarn, die eine haben: der weiche Saum zwischen Sicht
   und Erinnerung liegt an solchen Ecken, und ohne das wuerde er zum Rand
   hin ein zweites Mal dunkel -- das Ausblenden besorgt allein der
   Sichtanteil. */
static void EckFarbenRechnen(int vorher, float *ecken, unsigned char *hat,
                             unsigned eckSpan)
{
	unsigned i, j, i0, i1, j0, j1;
	int dx, dy, x0, x1, y0, y1;
	/* Ecke i gehoert zu Sichtkachel i - 1; zwei Kacheln Rand, weil die
	   zweite Runde ihre Nachbarn borgt. */
	AusSichtbar(2, &x0, &x1, &y0, &y1);
	i0 = x0 + 1 < 0 ? 0 : (unsigned)(x0 + 1);
	j0 = y0 + 1 < 0 ? 0 : (unsigned)(y0 + 1);
	i1 = (unsigned)(x1 + 2) < eckSpan ? (unsigned)(x1 + 2) : eckSpan;
	j1 = (unsigned)(y1 + 2) < eckSpan ? (unsigned)(y1 + 2) : eckSpan;
	memset(hat, 0, (size_t)eckSpan * eckSpan);
	for (i = i0; i < i1; i++)
		for (j = j0; j < j1; j++) {
			int vx = (int)i - 1, vy = (int)j - 1, x, y;
			float *c = ecken + ((size_t)i * eckSpan + j) * 3;
			hat[(size_t)i * eckSpan + j] = 0;
			for (dx = -1; dx <= 0; dx++)
				for (dy = -1; dy <= 0; dy++) {
					x = vx + dx; y = vy + dy;
					if (x >= 0 && y >= 0
					 && x < (int)RasterSpan && y < (int)RasterSpan
					 && RasterSicht[vorher][(size_t)x * RasterSpan + y])
						hat[(size_t)i * eckSpan + j] = 1;
				}
			if (hat[(size_t)i * eckSpan + j]) EckLicht(vx, vy, vorher, c);
			else c[0] = c[1] = c[2] = 0.0f;
		}
	for (i = i0; i < i1; i++)
		for (j = j0; j < j1; j++) {
			float sum[3] = {0, 0, 0};
			int n = 0, k;
			if (hat[(size_t)i * eckSpan + j]) continue;
			for (dx = -1; dx <= 1; dx++)
				for (dy = -1; dy <= 1; dy++) {
					int x = (int)i + dx, y = (int)j + dy;
					if (x < 0 || y < 0 || x >= (int)eckSpan
					 || y >= (int)eckSpan
					 || hat[(size_t)x * eckSpan + y] != 1)
						continue;
					for (k = 0; k < 3; k++)
						sum[k] += ecken[((size_t)x * eckSpan + y) * 3 + k];
					n++;
				}
			if (n) {
				for (k = 0; k < 3; k++)
					ecken[((size_t)i * eckSpan + j) * 3 + k] = sum[k] / n;
				hat[(size_t)i * eckSpan + j] = 2;   /* geborgt */
			}
		}
}

/* Die Lichtkarte, in KantenTexel Werten je Kachelkante.
 *
 * Sie deckt die Kacheln -1 bis MaxSichtmal2 + 1 -- eine Kachel Rand, ueber
 * den die Ansicht waehrend eines Schritts hinausgleitet. Texel i liegt
 * bei u = -1 + (i + 0.5) / KantenTexel, und Kachel -1 beginnt am linken
 * Rand des Schirms: das Rechteck liegt also bei x = 0 plus Versatz.
 *
 * Gerechnet wird auf der CPU, was die GPU vorher zwischen Kachelecken
 * interpoliert hat. Das ist der Preis der weichen Kante: ihr Verlauf ist
 * keine Interpolation zwischen Ecken, sondern eine Funktion des Ortes.
 * Bei Radius 11 sind das 104 x 104 Texel je Bild. */
static float *EckenJetzt, *EckenVorher, *EckBlitze;
static unsigned char *EckHatJetzt, *EckHatVorher;
static unsigned EckSpanBereit;

static void LichtkarteZeichnen(SDL_Renderer *r,
			       float versatzX, float versatzY,
			       float rest, int rdx, int rdy)
{
	unsigned kacheln = MaxSichtmal2 + 3;
	unsigned span = kacheln * KantenTexel;
	unsigned eckSpan = MaxSichtmal2 + 4;
	float s = Aus.k;
	SDL_FRect dst, quelle;
	unsigned tx, ty, txVon, txBis, tyVon, tyBis;
	int blitzte = 0;

	/* Ohne Aufnahme gibt es nichts zu ueberblenden -- etwa beim ersten
	   Bild nach einem Teleport, wo die Kamera ohnehin springt. */
	if (!SichtVorherGueltig(NULL, NULL)) rest = 0.0f;

	/* Ohne Licht gar keine Karte.
	 *
	 * "Keine Schattierung" heisst keine -- auch keine Toenung. Das ist
	 * die Bedingung dafuer, dass der Kachelrenderer mit abgeschaltetem
	 * Licht dasselbe Bild liefert wie der Mono-Pfad, und genau das
	 * fordert test_the_tile_renderer_puts_the_same_art_in_the_same_places
	 * als Gate. Der Daempfungstest lief frueher ebenfalls mit
	 * abgeschaltetem Licht; er laeuft jetzt mit, weil die Toenung ein
	 * *Farbton* ist und von einer dunklen, aber neutralen Kachel
	 * unterscheidbar bleibt. */
	if (!SceneRenderLicht) return;

	/* Was jetzt gerechnet wird, ist nicht mehr die gemerkte Karte. */
	LkGemerkt = 0;
	LkGezeichnet = 0;
	RasterFuellen(0);
	if (rest > 0.0f) RasterFuellen(1);
	if (!RasterSpan) return;

	if (eckSpan != EckSpanBereit) {
		free(EckenJetzt); free(EckenVorher); free(EckBlitze);
		free(EckHatJetzt); free(EckHatVorher);
		EckenJetzt  = (float *)malloc((size_t)eckSpan * eckSpan * 3 * sizeof(float));
		EckenVorher = (float *)malloc((size_t)eckSpan * eckSpan * 3 * sizeof(float));
		EckBlitze   = (float *)malloc((size_t)eckSpan * eckSpan * sizeof(float));
		EckHatJetzt  = (unsigned char *)malloc((size_t)eckSpan * eckSpan);
		EckHatVorher = (unsigned char *)malloc((size_t)eckSpan * eckSpan);
		EckSpanBereit = (EckenJetzt && EckenVorher && EckBlitze
		              && EckHatJetzt && EckHatVorher) ? eckSpan : 0;
		if (!EckSpanBereit) return;
	}

	if (span != LichtkarteSpan || r != LichtkarteRenderer) {
		LichtkarteFrei();
		Lichtkarte = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
					       SDL_TEXTUREACCESS_STREAMING,
					       (int)span, (int)span);
		LichtPuffer = (Uint32 *)malloc((size_t)span * span * 4);
		if (!Lichtkarte || !LichtPuffer) { LichtkarteFrei(); return; }
		LichtkarteSpan = span;
		LichtkarteRenderer = r;
		SDL_SetTextureScaleMode(Lichtkarte, SDL_SCALEMODE_LINEAR);
		SDL_SetTextureBlendMode(Lichtkarte, SDL_BLENDMODE_MUL);
	}
	if (!Lichtkarte) return;
	Zaehlen(SceneLichtkartenGerechnet);

	EckFarbenRechnen(0, EckenJetzt, EckHatJetzt, eckSpan);
	if (rest > 0.0f)
		EckFarbenRechnen(1, EckenVorher, EckHatVorher, eckSpan);
	{
		int x0, x1, y0, y1;
		AusSichtbar(2, &x0, &x1, &y0, &y1);
		for (tx = 0; tx < eckSpan; tx++)
			for (ty = 0; ty < eckSpan; ty++)
				EckBlitze[(size_t)tx * eckSpan + ty] =
					((int)tx < x0 + 1 || (int)tx > x1 + 2
					 || (int)ty < y0 + 1 || (int)ty > y1 + 2)
					? 0.0f : EckBlitz((int)tx - 1, (int)ty - 1);
	}

	/* Gerechnet wird nur, was im Weltrechteck zu sehen ist, und eine
	   Kachel Rand darum. Der Sichtbereich ist quadratisch, das Fenster
	   nicht: bei 21:9 und breiter liegen die meisten Zeilen ausserhalb,
	   und bei Radius 74 (7680 x 1080) kosteten sie 124 von 140 ms je
	   Bild. */
	{
		float lx = ((float)Aus.welt.x - Aus.ox - versatzX) / s;
		float rx = ((float)(Aus.welt.x + Aus.welt.w) - Aus.ox - versatzX) / s;
		float oy = ((float)Aus.welt.y - Aus.oy - versatzY) / s;
		float uy = ((float)(Aus.welt.y + Aus.welt.h) - Aus.oy - versatzY) / s;
		int a;
		/* Kachel t (ab -1) liegt auf den Texeln (t+1)*KantenTexel ... */
		a = ((int)SDL_floorf(lx) - 1 + 1) * (int)KantenTexel;
		txVon = a < 0 ? 0 : (unsigned)a;
		a = ((int)SDL_ceilf(rx) + 1 + 1) * (int)KantenTexel;
		txBis = a > (int)span ? span : (a < 0 ? 0 : (unsigned)a);
		a = ((int)SDL_floorf(oy) - 1 + 1) * (int)KantenTexel;
		tyVon = a < 0 ? 0 : (unsigned)a;
		a = ((int)SDL_ceilf(uy) + 1 + 1) * (int)KantenTexel;
		tyBis = a > (int)span ? span : (a < 0 ? 0 : (unsigned)a);
		if (txVon >= txBis || tyVon >= tyBis) return;
	}
	for (ty = tyVon; ty < tyBis; ty++)
		for (tx = txVon; tx < txBis; tx++) {
			float u = -1.0f + ((float)tx + 0.5f) / (float)KantenTexel;
			float v = -1.0f + ((float)ty + 0.5f) / (float)KantenTexel;
			Uint32 farbe = FeldFarbe(0, EckenJetzt, eckSpan, u, v);

			/* Waehrend eines Schritts von der Aufnahme
			   herueberblenden. Der Ausschnitt ist zu Beginn des
			   Gleitens noch der alte (das macht der Versatz),
			   also gehoert dort auch noch das alte Licht hin.
			   Die alte Stelle zu dieser liegt um die
			   Schrittrichtung versetzt: beide Felder haben
			   verschiedene Mittelpunkte. */
			if (rest > 0.0f) {
				Uint32 alt = FeldFarbe(1, EckenVorher, eckSpan,
				                       u + (float)rdx,
				                       v + (float)rdy);
				farbe = Mischen(farbe, alt, rest);
			}

			/* Der Blitz kommt **nach** dem Ueberblenden und an
			   der echten Stelle -- er gehoert nicht zum
			   Lichtmodell, sondern ist ein Ereignis darueber. Er
			   verlaeuft zwischen den Ecken wie vorher das Licht. */
			{
				int cx = Boden(u), cy = Boden(v);
				float fx, fy, bl;
				if (cx < -1) cx = -1;
				if (cy < -1) cy = -1;
				if (cx > (int)eckSpan - 3) cx = (int)eckSpan - 3;
				if (cy > (int)eckSpan - 3) cy = (int)eckSpan - 3;
				fx = u - (float)cx; fy = v - (float)cy;
				bl = (EckBlitze[(size_t)(cx + 1) * eckSpan + (cy + 1)] * (1 - fx)
				    + EckBlitze[(size_t)(cx + 2) * eckSpan + (cy + 1)] * fx) * (1 - fy)
				   + (EckBlitze[(size_t)(cx + 1) * eckSpan + (cy + 2)] * (1 - fx)
				    + EckBlitze[(size_t)(cx + 2) * eckSpan + (cy + 2)] * fx) * fy;
				if (bl > 0.0f) {
					farbe = BlitzFarbe(farbe, bl);
					blitzte = 1;
				}
			}
			LichtPuffer[(size_t)ty * span + tx] = farbe;
		}

	{
		SDL_Rect teil;
		teil.x = (int)txVon; teil.y = (int)tyVon;
		teil.w = (int)(txBis - txVon); teil.h = (int)(tyBis - tyVon);
		SDL_UpdateTexture(Lichtkarte, &teil,
		                  LichtPuffer + (size_t)tyVon * span + txVon,
		                  (int)(span * 4));
		quelle.x = (float)teil.x; quelle.y = (float)teil.y;
		quelle.w = (float)teil.w; quelle.h = (float)teil.h;
	}
	/* Sie beginnt eine Kachel vor Sichtkachel 0; der gerechnete Teil
	   liegt um seinen Anfang versetzt. */
	dst.x = Aus.ox - s + versatzX + (float)txVon / (float)KantenTexel * s;
	dst.y = Aus.oy - s + versatzY + (float)tyVon / (float)KantenTexel * s;
	dst.w = quelle.w / (float)KantenTexel * s;
	dst.h = quelle.h / (float)KantenTexel * s;
	(void)kacheln;

	/* Nur ueber die Weltflaeche, und das ist keine Feinheit.
	 *
	 * Die Karte ist *ein* Rechteck ueber span Kacheln und beginnt eine
	 * halbe Kachel links von Bildkachel 0 -- sie reicht also ueber die
	 * Weltflaeche (Bildkacheln 1 bis MaxSichtmal2+1) hinaus. Solange
	 * jede Kachel einzeln gefaerbt wurde, konnte das nicht passieren;
	 * mit einer Karte lag die Zierumrandung des Spielfelds mit darunter
	 * und wurde mitgedunkelt. Gemeldet aus dem laufenden Spiel.
	 *
	 * Der Clip dafuer existierte schon, er wurde nur beim Gleiten
	 * gesetzt. Jetzt immer -- und der vorherige wird zurueckgelegt,
	 * damit das Gleiten seinen eigenen behaelt. */
	{
		SDL_Rect vorher;
		bool hatte = SDL_GetRenderClipRect(r, &vorher);
		SDL_SetRenderClipRect(r, &Aus.welt);
		SDL_RenderTexture(r, Lichtkarte, &quelle, &dst);
		Zaehlen(SceneLichtkarten);
		if (blitzte) Zaehlen(SceneBlitze);
		LkQuelle = quelle; LkZiel = dst;
		LkGezeichnet = !blitzte;
		if (hatte && (vorher.w > 0 || vorher.h > 0))
			SDL_SetRenderClipRect(r, &vorher);
		else
			SDL_SetRenderClipRect(r, NULL);
	}
}

/* Der Schein einer gesetzten Lampe.
 *
 * Die Kachel, auf der eine Lampe steht, soll heller sein als ihre
 * Umgebung (Lew Palm, 2026-10-06) -- und das kann die Lichtkarte nicht
 * ausdruecken. Sie hat einen Wert je Kachel*ecke*, und die Lampenkachel
 * teilt jede ihrer vier Ecken mit drei Nachbarn, die von derselben Lampe
 * fast ebenso hell beleuchtet werden. Gemessen lag die Lampenkachel bei
 * 115 % ihrer Nachbarn: heller, aber nicht als Quelle zu erkennen.
 *
 * Darum eine eigene Ebene, und zwar eine *additive*. Die Lichtkarte
 * multipliziert, und auf weissem Papier kann Multiplizieren nichts
 * aufhellen; ein Schein dagegen legt Licht dazu -- auch auf die Tinte des
 * Lampenbildes, und genau das liest man als Leuchten. Er ist zwei Kacheln
 * breit und faellt bis zu seinem Rand auf null ab, reicht also eine halbe
 * Kachel in die Nachbarn hinein und hat keine Kante.
 *
 * Er flackert mit der Phase seiner Lampe, wie das Licht, das sie wirft.
 * Nur gesetzte Lampen (FLicht) und nur auf einer *sichtbaren* Kachel: eine
 * erinnerte Lampe brennt nicht fuer den Spieler, und die Fackel in der
 * eigenen Hand bekaeme sonst einen Heiligenschein. */
#define ScheinStaerke 0.26f   /* Anteil von Weiss in der Mitte */
#define ScheinFlackern 0.35f  /* wie stark er mit der Flamme atmet */

static SDL_Texture *ScheinTextur;
static SDL_Renderer *ScheinRenderer;

static SDL_Texture *ScheinBild(SDL_Renderer *r)
{
	enum { N = 64 };
	static Uint32 px[N * N];
	int x, y;

	if (ScheinTextur && ScheinRenderer == r) return ScheinTextur;
	if (ScheinTextur) SDL_DestroyTexture(ScheinTextur);
	ScheinTextur = NULL;
	ScheinRenderer = NULL;
	for (y = 0; y < N; y++)
		for (x = 0; x < N; x++) {
			/* Abstand zur Mitte, 0 dort und 1 am Rand des
			   Quadrats; quadratisch abfallend, damit die Mitte
			   traegt und der Rand ausklingt. Ohne Wurzel: der
			   Abfall ueber d^2 ist hier ohnehin gewollt. */
			float dx = ((float)x + 0.5f) / (float)N * 2.0f - 1.0f;
			float dy = ((float)y + 0.5f) / (float)N * 2.0f - 1.0f;
			float f = 1.0f - (dx * dx + dy * dy);
			Uint32 a;
			if (f < 0.0f) f = 0.0f;
			f = f * f;
			a = (Uint32)(f * 255.0f + 0.5f);
			/* Warmes Weiss: das Feuer, nicht eine Leuchtstoffroehre. */
			px[y * N + x] = (a << 24) | 0x00FFF0D8u;
		}
	ScheinTextur = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
	                                 SDL_TEXTUREACCESS_STATIC, N, N);
	if (!ScheinTextur) return NULL;
	SDL_UpdateTexture(ScheinTextur, NULL, px, N * 4);
	SDL_SetTextureBlendMode(ScheinTextur, SDL_BLENDMODE_ADD);
	SDL_SetTextureScaleMode(ScheinTextur, SDL_SCALEMODE_LINEAR);
	ScheinRenderer = r;
	return ScheinTextur;
}

/* Partikel *************************************************************
 *
 * Was ein Teilchen tut, folgt aus seinem Keim und seinem Alter, nie aus
 * dem Zufall des Spiels (PLAN-UI: kein Effekt veraendert einen Wurf). Ein
 * Teilchen ist ein kleines Quadrat; Funken, Magie und Glut leuchten
 * (additiv, nach der Lichtkarte), Staub und Spritzer sind Stoff und
 * nehmen das Licht ihrer Kachel an. */
static unsigned long PartikelZahl[PartikelArten];

unsigned long ScenePartikelGezeichnet(int art)
{
	return art > 0 && art < PartikelArten ? PartikelZahl[art] : 0;
}

static float KeimZahl(unsigned keim, unsigned k)
{
	unsigned h = keim ^ (k * 0x9E3779B9u);
	h ^= h >> 16; h *= 0x7feb352du;
	h ^= h >> 15; h *= 0x846ca68bu;
	h ^= h >> 16;
	return (float)(h & 0xFFFFFFu) / 16777216.0f;
}

static void Teilchen(SDL_Renderer *r, float x, float y, float g,
                     float R, float G, float B, float A)
{
	SDL_FRect f;
	if (A <= 0.0f || g <= 0.0f) return;
	if (A > 1.0f) A = 1.0f;
	f.x = x - g / 2.0f; f.y = y - g / 2.0f; f.w = f.h = g;
	SDL_SetRenderDrawColor(r, (Uint8)(R > 255 ? 255 : R), (Uint8)(G > 255 ? 255 : G),
	                       (Uint8)(B > 255 ? 255 : B), (Uint8)(A * 255.0f + 0.5f));
	SDL_RenderFillRect(r, &f);
}

/* Was ein Schritt auf (lx, ly) zeigt: Spritzer im Wasser, Staub auf Sand,
   Erde und einem Weg, den gelaende.tsv `staubt` nennt (ein Erdweg, eine
   sandige Strasse), sonst nichts -- auf Wiese, Wald, Stein, Fliesen oder
   einer Bruecke staubt es nicht. */
static int SchrittBoden(unsigned lx, unsigned ly)
{
	SpriteType *sp;
	uint32_t h;
	int g;
	unsigned f;
	if (!InWorld(lx, ly)) return 0;
	f = Level[lx][ly].Feld;
	sp = SpriteInBank(FelderSprite, f);
	if (!sp) return 0;
	h = SpriteContentHash(*sp);
	g = SpriteGelaende(h);
	if (g == GelaendeFest) return 0;
	if (g == GelaendeWasser) return PartikelSpritzer;
	if (f < MaxSprites && (Felder[f].Spezial & FeldWasser)) return PartikelSpritzer;
	if (g == GelaendeSand || g == GelaendeErde) return PartikelStaub;
	if (g == GelaendeWeg && SpriteStaubt(h)) return PartikelStaub;
	return 0;
}

static void PartikelZeichnen(SDL_Renderer *r, float versatzX, float versatzY)
{
	unsigned i, j;
	float s = Aus.k;
	if (!ScenePartikel) return;
	for (i = 0; i < PartikelMax; i++) {
		unsigned lx, ly, keim, vx, vy;
		PartikelArt art;
		float a, cx, cy, fuss, licht;
		SDL_FRect k;
		int was;
		if (!PartikelLesen(i, &lx, &ly, &art, &a, &keim)) continue;
		BewegtImBild = 1;
		if (!LevelSichtUmrechnung(lx, ly, &vx, &vy)) continue;
		k = AusKachel((int)vx, (int)vy);
		cx = k.x + versatzX + k.w / 2.0f;
		cy = k.y + versatzY + k.h * 0.45f;
		fuss = k.y + versatzY + k.h * 0.86f;
		was = art == PartikelSchritt ? SchrittBoden(lx, ly) : (int)art;
		if (!was) continue;
		licht = SichtHelligkeit(vx, vy) / 255.0f;
		if (licht < 0.3f) licht = 0.3f;
		switch (was) {
		case PartikelFunken:
			SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
			for (j = 0; j < 12; j++) {
				float w = 6.2831853f * KeimZahl(keim, j);
				float v = (0.30f + 0.45f * KeimZahl(keim, j + 40)) * s;
				float weg = 1.0f - (1.0f - a) * (1.0f - a);
				float x = cx + SDL_cosf(w) * v * weg;
				float y = cy + SDL_sinf(w) * v * weg + 0.30f * s * a * a;
				Teilchen(r, x, y, s / 14.0f * (1.0f - 0.5f * a),
				         255.0f, 235.0f - 120.0f * a, 150.0f - 130.0f * a,
				         1.0f - a);
			}
			break;
		case PartikelMagie:
			SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
			for (j = 0; j < 14; j++) {
				float w = 6.2831853f * KeimZahl(keim, j) + a * 3.0f;
				float rad = (0.12f + 0.30f * a) * s * (0.6f + 0.4f * KeimZahl(keim, j + 40));
				float x = cx + SDL_cosf(w) * rad;
				float y = cy + SDL_sinf(w) * rad * 0.6f - 0.40f * s * a;
				float z = SDL_sinf(3.14159f * a);
				Teilchen(r, x, y, s / 15.0f, 190.0f + 40.0f * z, 130.0f, 255.0f,
				         0.9f * (1.0f - a));
			}
			break;
		case PartikelStaub:
			/* Aufgewirbelter Staub ist heller als der Boden, aus dem er
			   kommt: sandfarben und duenn war er auf Sand unsichtbar
			   (Lew Palm, 2026-10-20). Er nimmt das Licht der Kachel an,
			   leuchtet also nachts nicht. */
			SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
			for (j = 0; j < 8; j++) {
				float x = cx + (KeimZahl(keim, j) - 0.5f) * 0.60f * s
				        + (KeimZahl(keim, j + 20) - 0.5f) * 0.35f * s * a;
				float y = fuss - 0.20f * s * a * (0.5f + KeimZahl(keim, j + 40));
				float g = s * (0.12f + 0.18f * a) * (0.7f + 0.6f * KeimZahl(keim, j + 60));
				float d = 1.0f - a;
				Teilchen(r, x, y, g, 240.0f * licht, 232.0f * licht, 214.0f * licht,
				         0.60f * d);
			}
			break;
		case PartikelSpritzer:
			SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
			for (j = 0; j < 9; j++) {
				float x = cx + (KeimZahl(keim, j) - 0.5f) * 0.70f * s * a;
				float y = fuss - SDL_sinf(3.14159f * a) * s
				        * (0.18f + 0.22f * KeimZahl(keim, j + 40));
				Teilchen(r, x, y, s / 17.0f, 215.0f * licht, 232.0f * licht,
				         255.0f * licht, 0.85f * (1.0f - a));
			}
			break;
		default:
			continue;
		}
		PartikelZahl[was]++;
	}
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

/* Glut, die ueber einer Lampe aufsteigt: fuenf Funken je Lampe, jeder in
   seinem eigenen Takt, eine reine Funktion von SceneUhr und dem Ort der
   Lampe. */
static void GlutZeichnen(SDL_Renderer *r, unsigned xl, unsigned yl,
                         const SDL_FRect *lampe)
{
	unsigned j, keim = xl * 73856093u ^ yl * 19349663u;
	float s = lampe->w;
	float cx = lampe->x + lampe->w / 2.0f, cy = lampe->y + lampe->h / 2.0f - 0.18f * s;
	unsigned long t = SceneUhr();
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
	for (j = 0; j < 5; j++) {
		float takt = 1300.0f + 500.0f * KeimZahl(keim, j);
		float a = SDL_fmodf((float)t / takt + KeimZahl(keim, j + 10), 1.0f);
		float x = cx + (KeimZahl(keim, j + 20) - 0.5f) * 0.30f * s
		        + SDL_sinf(a * 6.0f + 6.0f * KeimZahl(keim, j + 30)) * 0.07f * s;
		float y = cy - a * 0.85f * s;
		Teilchen(r, x, y, s / 14.0f * (1.0f - 0.4f * a), 255.0f, 170.0f - 60.0f * a, 60.0f,
		         0.9f * SDL_sinf(3.14159f * a));
	}
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	PartikelZahl[PartikelGlut]++;
}

/* Ob auf (xl, yl) sichtbar etwas brennt: das Feldbild steht in
   feuer.tsv. Eine Lichtquelle auf blossem Boden ist eine Deckenlampe,
   die man nicht sieht -- sie leuchtet, aber sie sprueht nicht. */
static int LampeBrennt(unsigned xl, unsigned yl)
{
	SpriteType *sp = SpriteInBank(FelderSprite, Level[xl][yl].Feld);
	return sp && SpriteBrennt(SpriteContentHash(*sp));
}

static void LampenScheineZeichnen(SDL_Renderer *r,
                                  float versatzX, float versatzY)
{
	SDL_Texture *t;
	SDL_Rect vorher;
	bool hatte;
	float s = Aus.k;
	unsigned vx, vy;
	int x0, x1, y0, y1;

	/* Ohne Licht kein Schein -- dasselbe Gate wie fuer die Lichtkarte:
	   abgeschaltet liefert der Kachelrenderer das Bild des Mono-Pfads. */
	if (!SceneRenderLicht) return;
	t = ScheinBild(r);
	if (!t) return;

	hatte = SDL_GetRenderClipRect(r, &vorher);
	SDL_SetRenderClipRect(r, &Aus.welt);

	AusSichtbar(2, &x0, &x1, &y0, &y1);
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	for (vx = (unsigned)x0; vx <= MaxSichtmal2 && (int)vx <= x1; vx++)
		for (vy = (unsigned)y0; vy <= MaxSichtmal2 && (int)vy <= y1; vy++) {
			unsigned cels[MaxSceneCels], xl, yl, pi;
			unsigned char zustand;
			float glut, staerke;
			SDL_FRect dst;

			SceneCels(vx, vy, cels, MaxSceneCels, &zustand);
			if (zustand != SichtSichtbar) continue;
			SichtLevelUmrechnung(vx, vy, &xl, &yl);
			if (!InWorld(xl, yl)
			 || !(LevelParameter & Level[xl][yl].Spezial))
				continue;
			pi = FindParameter(xl, yl);
			if (pi == 0 || Parameter[pi].Art != FLicht) continue;

			glut = FlackerGlut(SichtWaermePhase(vx, vy));
			BewegtImBild = 1;        /* der Schein atmet mit seiner Lampe */
			if (glut < -0.6f) glut = -0.6f;
			if (glut >  0.6f) glut =  0.6f;
			staerke = ScheinStaerke * (1.0f + ScheinFlackern * glut);
			if (staerke > 1.0f) staerke = 1.0f;
			if (staerke < 0.0f) staerke = 0.0f;
			SDL_SetTextureAlphaMod(t, (Uint8)(staerke * 255.0f + 0.5f));

			/* Zwei Kacheln breit, mittig auf seiner. */
			dst.x = Aus.ox + (float)vx * s - s / 2.0f + versatzX;
			dst.y = Aus.oy + (float)vy * s - s / 2.0f + versatzY;
			dst.w = dst.h = 2.0f * s;
			SDL_RenderTexture(r, t, NULL, &dst);
			Zaehlen(SceneScheine);
			if (ScenePartikel && LampeBrennt(xl, yl)) {
				SDL_FRect lampe = AusKachel((int)vx, (int)vy);
				lampe.x += versatzX; lampe.y += versatzY;
				GlutZeichnen(r, xl, yl, &lampe);
				SDL_SetTextureAlphaMod(t, 255);
			}
		}

	if (hatte && (vorher.w > 0 || vorher.h > 0))
		SDL_SetRenderClipRect(r, &vorher);
	else
		SDL_SetRenderClipRect(r, NULL);
}

/* Wie weit ein Treffer die Figur von ihrer Kachel wegstellt, in
   Kachelkanten. Knapp ein Drittel: mehr stellt sie auf den Nachbarn,
   weniger sieht man bei sechzehn Pixeln nicht. */
#define StossWeite 0.3f

/* Eine Figur, die noch unterwegs ist, wird zwischen ihrer alten und
 * ihrer neuen Kachel gezeichnet.
 *
 * Gefragt wird das Monster auf dieser Sichtkachel: MonsterGleitRest
 * liefert 1 unmittelbar nach dem Schritt und 0, sobald er abgelaufen
 * ist, dazu die Strecke. Die Figur wird also um `rest` Kacheln
 * *zurueck* versetzt -- zum Schrittbeginn steht sie noch ganz auf der
 * alten Kachel, am Ende genau auf der neuen.
 *
 * Der Spieler braucht das nicht: er steht in der Bildmitte, und das
 * Nachziehen besorgt die Kamera (SceneKameraSchiebt). */
static void FigurVersatz(unsigned vx, unsigned vy, SDL_FRect *ziel)
{
	unsigned xl, yl, nr;
	int dx, dy;
	float rest;

	if (vx == MaxSichtweite && vy == MaxSichtweite) {
		/* Der Spieler gleitet nicht -- die Kamera tut es fuer ihn --,
		   aber er wird gestossen, wenn ihn etwas trifft. */
		rest = SpielerStossRest(&dx, &dy);
		if (rest > 0.0f) {
			BewegtImBild = 1;
			ziel->x += rest * (float)dx * Aus.k * StossWeite;
			ziel->y += rest * (float)dy * Aus.k * StossWeite;
		}
		return;
	}
	SichtLevelUmrechnung(vx, vy, &xl, &yl);
	if (!InWorld(xl, yl)) return;
	nr = FindMonster(xl, yl);
	if (nr == 0) return;
	rest = MonsterGleitRest(nr, &dx, &dy);
	if (rest > 0.0f) {
		BewegtImBild = 1;
		ziel->x -= rest * (float)dx * Aus.k;
		ziel->y -= rest * (float)dy * Aus.k;
	}

	/* Und der Stoss, *zusaetzlich*. Ein Monster kann im selben
	   Augenblick beides haben: es tritt heran und faengt sich einen.
	   Das Vorzeichen ist umgekehrt zum Gleiten -- dort wird die Figur
	   zu ihrer *alten* Kachel zurueckgezogen, hier von der
	   getroffenen *weg*. Der Ausschlag ist knapp ein Drittel Kachel;
	   mehr laesst sie auf der Nachbarkachel stehen, weniger sieht man
	   nicht. */
	rest = MonsterStossRest(nr, &dx, &dy);
	if (rest > 0.0f) {
		BewegtImBild = 1;
		ziel->x += rest * (float)dx * Aus.k * StossWeite;
		ziel->y += rest * (float)dy * Aus.k * StossWeite;
	}
}

/* Der Untergrund eines Objektfelds.
 *
 * Ein Objekt -- eine Truhe, ein Baum -- steht in untergrund.tsv und hat
 * ein Ersatzbild mit durchsichtigem Hintergrund (SpriteUntergrund). Der
 * eigene Boden des Objekts (der aus der Liste) gilt zuerst, wenn er
 * nebenan liegt -- oder neben einem Objekt mit demselben eigenen Boden,
 * das von hier ueber solche Objekte erreichbar ist (EigenerBodenNahe).
 * Sonst ist der Boden der haeufigste der vier Nachbarn, der begehbar,
 * kein Wasser und keine Lava, keine Bruecke und selbst kein Objekt ist:
 * dieselbe Truhe steht im Fliesenhaus auf Fliesen und im Holzhaus auf
 * Dielen. Bei Gleichstand gilt die Reihenfolge oben, links, rechts,
 * unten. Ist kein Nachbar Boden, der Boden der Gruppe, in der es steht
 * (RaumBodenNahe), und erst ohne den der Boden aus der Liste.
 * Gelesen wird die Welt selbst, nicht das Sichtfeld: auch am Rand der
 * Sicht hat ein Feld vier Nachbarn. Gibt 1 und die Feldnummer zurueck,
 * 0, wenn es keinen Untergrund gibt. */
static int FeldIstObjekt(unsigned feld, uint32_t *rueckfall)
{
	SpriteType *sp = SpriteInBank(FelderSprite, feld);
	if (!sp) return 0;
	return SpriteUntergrund(SpriteContentHash(*sp), rueckfall);
}

static const int UntergrundNachbar[4][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};

static int UntergrundKoord(int x, int y, unsigned *xl, unsigned *yl)
{
	if (!LvlCyclic && (x < 0 || y < 0
			|| x > (int)LevelBreite || y > (int)LevelHoehe))
		return 0;
	NormalKoords(x, y, xl, yl);
	return InWorld(*xl, *yl);
}

/* Ein Objekt sucht seinen eigenen Boden durch seinesgleichen: ein
   Streifen Bueschen am Weg ist ein Gebuesch, kein Busch je Kachel, und
   gehoert auf die Wiese, an die er reicht (Lew Palm, 2026-10-08,
   Eritra). Durch das *ganze* Gebuesch -- in Guram (Die Grosse Flut)
   lag die Wiese mehr als vier Bueschen weit vom Weg, und die Bueschen
   am Weg standen auf dem Weg (2026-10-09).

   Ein Gebuesch ist eine Zusammenhangskomponente, und ihr Ergebnis gilt
   fuer jeden ihrer Bueschen. Darum wird es je Bild einmal gesucht und
   fuer alle gemerkt -- sonst kostete ein grosses Gebuesch je Bild das
   Quadrat seiner Groesse. Ausgenommen ist nasser eigener Boden: der
   gilt nur gleich daneben, also nur fuer den, der daneben steht. */
typedef struct { unsigned bild; uint32_t eigen; unsigned feld; int gefunden; } UgErgebnis;
static UgErgebnis *UgSpeicher;
static unsigned *UgBesucht;
static int *UgSchlange;
static size_t UgGroesse;
static unsigned UgBildNr = 1, UgLauf;

static int UgPlatz(void)
{
	size_t n = (size_t)(LevelBreite + 1) * (size_t)(LevelHoehe + 1);
	if (n == UgGroesse && UgSpeicher) return 1;
	free(UgSpeicher); free(UgBesucht); free(UgSchlange);
	UgSpeicher = (UgErgebnis *)calloc(n, sizeof *UgSpeicher);
	UgBesucht = (unsigned *)calloc(n, sizeof *UgBesucht);
	UgSchlange = (int *)malloc(n * 3 * sizeof *UgSchlange);
	UgGroesse = (UgSpeicher && UgBesucht && UgSchlange) ? n : 0;
	return UgGroesse != 0;
}

/* Liegt der eigene Boden (Hash) neben (wx, wy), oder neben einem Objekt
   mit demselben eigenen Boden, das ueber solche Objekte erreichbar ist?
   Gleich daneben gilt er, was immer er ist -- eine Palisade steht im
   Wasser (Die Grosse Flut) --, weiter weg nur ein begehbarer, trockener:
   sonst stuende ein Palisadenwall, der vom Ufer ins Land laeuft, ganz im
   Wasser. */
static int EigenerBodenNahe(int wx, int wy, uint32_t eigen, int durch, unsigned *boden)
{
	unsigned xl, yl, hoch;
	size_t start;
	int kopf = 0, n = 0, i, nassNah = 0, trocken = 0, gefunden = 0;
	unsigned fund = 0;
	if (!UntergrundKoord(wx, wy, &xl, &yl) || !UgPlatz()) return 0;
	hoch = LevelHoehe + 1;
	start = (size_t)xl * hoch + yl;
	if (durch && UgSpeicher[start].bild == UgBildNr && UgSpeicher[start].eigen == eigen) {
		*boden = UgSpeicher[start].feld;
		return UgSpeicher[start].gefunden;
	}
	if (++UgLauf == 0) { memset(UgBesucht, 0, UgGroesse * sizeof *UgBesucht); UgLauf = 1; }
	UgBesucht[start] = UgLauf;
	UgSchlange[0] = (int)xl; UgSchlange[1] = (int)yl; UgSchlange[2] = 0; n = 1;
	while (kopf < n && !gefunden) {
		int x0 = UgSchlange[kopf * 3], y0 = UgSchlange[kopf * 3 + 1];
		int d = UgSchlange[kopf * 3 + 2];
		kopf++;
		for (i = 0; i < 4 && !gefunden; i++) {
			unsigned f;
			uint32_t r = 0;
			SpriteType *sp;
			size_t k;
			if (!UntergrundKoord(x0 + UntergrundNachbar[i][0],
			                     y0 + UntergrundNachbar[i][1], &xl, &yl))
				continue;
			f = Level[xl][yl].Feld;
			sp = SpriteInBank(FelderSprite, f);
			if (!sp) continue;
			if (!FeldIstObjekt(f, &r)) {
				int dicht;
				if (SpriteContentHash(*sp) != eigen) continue;
				dicht = (FeldBegehbar & Felder[f].Spezial)
				     && !((FeldWasser | FeldLava) & Felder[f].Spezial);
				if (!dicht) nassNah = 1;
				if (dicht || d == 0) {
					gefunden = 1; fund = f; trocken = dicht;
				}
				continue;
			}
			if (r != eigen || !durch) continue;
			k = (size_t)xl * hoch + yl;
			if (UgBesucht[k] == UgLauf) continue;
			UgBesucht[k] = UgLauf;
			UgSchlange[n * 3] = (int)xl; UgSchlange[n * 3 + 1] = (int)yl;
			UgSchlange[n * 3 + 2] = d + 1;
			n++;
		}
	}
	/* Fuer wen das Ergebnis gilt: ein trockener Fund oder ein
	   vergebliches Suchen ohne nassen eigenen Boden irgendwo am Rand
	   fuer das ganze Gebuesch, sonst nur fuer den Anfang. Abgebrochen
	   wird beim ersten Fund -- dann gilt er, ob alle besucht sind oder
	   nicht, denn jeder von ihnen erreicht denselben Boden. */
	{
		int alle = gefunden ? trocken : !nassNah;
		int j, bis = alle ? n : 1;
		for (j = 0; j < bis; j++) {
			UgErgebnis *e = &UgSpeicher[(size_t)UgSchlange[j * 3] * hoch
			                            + (size_t)UgSchlange[j * 3 + 1]];
			e->bild = UgBildNr; e->eigen = eigen;
			e->feld = fund; e->gefunden = gefunden;
		}
	}
	if (gefunden) *boden = fund;
	return gefunden;
}

/* Die Feldnummer eines Bildes in der Felderbank, fuer den Boden aus der
   Liste, wenn er nirgends nebenan liegt. */
static int BodenNachBild(uint32_t hash, unsigned *boden)
{
	unsigned k;
	for (k = 0; k < MaxSprites; k++) {
		SpriteType *sp = SpriteInBank(FelderSprite, k);
		if (sp && SpriteContentHash(*sp) == hash) {
			*boden = k;
			return 1;
		}
	}
	return 0;
}

/* Gewachsener Boden: darauf waechst, was in untergrund.tsv diesen Boden
   hat -- ein Busch auf seiner Wiese, auch mitten auf einem gepflasterten
   Platz (Guram, Die Grosse Flut, 2026-10-09). Weg, Steinboden, Wasser
   gehoeren nicht dazu: eine Truhe steht im Fliesenhaus auf Fliesen. */
static int GewachsenerBoden(uint32_t hash)
{
	switch (SpriteGelaende(hash)) {
	case GelaendeWiese: case GelaendeWald: case GelaendeErde: case GelaendeSand:
		return 1;
	}
	return 0;
}

/* Die Wand eines Wandobjekts: was links und rechts oder oben und unten
   nicht begehbar und kein Objekt ist, das gegenueberliegende Paar
   zuerst -- ein Fenster in einer Holzwand steht in Holz, eine Tuer im
   Fels im Fels (Lew Palm, 2026-10-09, Agent des Herzogs). Sonst die
   haeufigste solche Nachbarin, sonst die Wand aus der Liste. */
/* Wie weit eine Gruppe ihren Boden (RaumBodenNahe) und eine Reihe von
   Wandobjekten ihre Wand (WandDerReihe) sucht -- nur durch Objekte, also
   so teuer, wie die Gruppe gross ist. */
enum { RaumBodenWeite = 32 };

/* Ob ein Feld eine Wand ist, in der ein Fenster stehen kann: nicht
   begehbar, kein Objekt, kein Wasser. */
static int IstWand(unsigned f)
{
	SpriteType *sp;
	if (f >= MaxSprites || (FeldBegehbar & Felder[f].Spezial)) return 0;
	if (FeldIstObjekt(f, NULL)) return 0;
	sp = SpriteInBank(FelderSprite, f);
	return !(sp && SpriteGelaende(SpriteContentHash(*sp)) == GelaendeWasser);
}

/* Hat ein Wandobjekt keine Wand neben sich, steht es in der Wand seiner
   Reihe: ein Fenster mitten in einer Fensterreihe hat links und rechts
   Fenster, oben und unten Boden, und nahm die Wand der Liste -- in
   Mirdad standen Fensterreihen als graue Steinbaender in braunen
   Erdmauern (Bildpruefung 2026-10-19). Gesucht wird durch Wandobjekte,
   bis RaumBodenWeite Schritte; es gilt die haeufigste Wand in der
   kleinsten Entfernung. */
static int WandDerReihe(int wx, int wy, unsigned *wand)
{
	unsigned xl, yl, hoch, kand[16], zahl[16], nk = 0, k;
	size_t start;
	int kopf = 0, n = 0, i, fundWeite = -1;
	if (!UntergrundKoord(wx, wy, &xl, &yl) || !UgPlatz()) return 0;
	hoch = LevelHoehe + 1;
	start = (size_t)xl * hoch + yl;
	if (++UgLauf == 0) { memset(UgBesucht, 0, UgGroesse * sizeof *UgBesucht); UgLauf = 1; }
	UgBesucht[start] = UgLauf;
	UgSchlange[0] = (int)xl; UgSchlange[1] = (int)yl; UgSchlange[2] = 0; n = 1;
	while (kopf < n) {
		int x0 = UgSchlange[kopf * 3], y0 = UgSchlange[kopf * 3 + 1];
		int d = UgSchlange[kopf * 3 + 2];
		kopf++;
		if (fundWeite >= 0 && d > fundWeite) break;
		for (i = 0; i < 4; i++) {
			unsigned f;
			size_t j;
			SpriteType *sp;
			if (!UntergrundKoord(x0 + UntergrundNachbar[i][0],
			                     y0 + UntergrundNachbar[i][1], &xl, &yl))
				continue;
			f = Level[xl][yl].Feld;
			if (IstWand(f)) {
				for (k = 0; k < nk && kand[k] != f; k++) ;
				if (k == nk) {
					if (nk == 16) continue;
					kand[nk] = f; zahl[nk] = 0; nk++;
				}
				zahl[k]++;
				fundWeite = d;
				continue;
			}
			sp = SpriteInBank(FelderSprite, f);
			if (d + 1 > RaumBodenWeite || !sp
			 || !SpriteWandobjekt(SpriteContentHash(*sp))) continue;
			j = (size_t)xl * hoch + yl;
			if (UgBesucht[j] == UgLauf) continue;
			UgBesucht[j] = UgLauf;
			UgSchlange[n * 3] = (int)xl; UgSchlange[n * 3 + 1] = (int)yl;
			UgSchlange[n * 3 + 2] = d + 1;
			n++;
		}
	}
	if (!nk) return 0;
	for (k = 1, i = 0; k < nk; k++)
		if (zahl[k] > zahl[i]) i = (int)k;
	*wand = kand[i];
	return 1;
}

static int WandVon(int wx, int wy, uint32_t rueckfall, unsigned *wand)
{
	unsigned f[4], ok[4], i, k, best = 4, bz = 0;
	for (i = 0; i < 4; i++) {
		unsigned xl, yl;
		SpriteType *sp;
		ok[i] = 0;
		if (!UntergrundKoord(wx + UntergrundNachbar[i][0],
		                     wy + UntergrundNachbar[i][1], &xl, &yl))
			continue;
		f[i] = Level[xl][yl].Feld;
		if (f[i] >= MaxSprites || (FeldBegehbar & Felder[f[i]].Spezial)) continue;
		if (FeldIstObjekt(f[i], NULL)) continue;
		sp = SpriteInBank(FelderSprite, f[i]);
		if (sp && SpriteGelaende(SpriteContentHash(*sp)) == GelaendeWasser) continue;
		ok[i] = 1;
	}
	/* Reihenfolge der Nachbarn: oben, links, rechts, unten. */
	if (ok[1] && ok[2] && f[1] == f[2]) { *wand = f[1]; return 1; }
	if (ok[0] && ok[3] && f[0] == f[3]) { *wand = f[0]; return 1; }
	for (i = 0; i < 4; i++) {
		unsigned z = 0;
		if (!ok[i]) continue;
		for (k = 0; k < 4; k++) if (ok[k] && f[k] == f[i]) z++;
		if (z > bz) { bz = z; best = i; }
	}
	if (best < 4) { *wand = f[best]; return 1; }
	if (WandDerReihe(wx, wy, wand)) return 1;
	return rueckfall && BodenNachBild(rueckfall, wand);
}

/* Ob auf Feld f etwas stehen kann: begehbar -- eine Mauer daneben ist
   kein Boden (Lew Palm, 2026-10-06, ein Bett an der Wand in Maldon) --,
   fest -- in Manuleos ist Wasser begehbar, aber eine Kiste steht nicht
   darin (2026-10-07) --, selbst kein Objekt, nichts `fest`es und keine Bruecke:
   gelaende.tsv nennt sie Wasser, weil sie zum Fluss gehoert, und ein
   Busch waechst nicht auf ihr (2026-10-08, Eritra). */
static int TraegtObjekt(unsigned f)
{
	SpriteType *sp;
	if (f >= MaxSprites || !(FeldBegehbar & Felder[f].Spezial)) return 0;
	if ((FeldWasser | FeldLava) & Felder[f].Spezial) return 0;
	if (FeldIstObjekt(f, NULL)) return 0;
	sp = SpriteInBank(FelderSprite, f);
	if (!sp) return 1;
	switch (SpriteGelaende(SpriteContentHash(*sp))) {
	case GelaendeWasser:
	/* Und nichts, was die Liste `fest` nennt: eine Bruecke, ein Schiff,
	   ein Teleporter -- in Eine (fast) wahre Geschichte stand fast jeder
	   Busch der Insel auf Bohlen (Bildpruefung 2026-10-19). */
	case GelaendeFest:
		return 0;
	}
	return 1;
}

/* Hat ein Objekt keinen Boden neben sich, steht es auf dem Boden der
   Gruppe, in der es steht: an der Tafel der Fuerstenburg (Rhoden) hat ein
   Thron der Wandreihe nur Throne, Tische und Mauer ringsum, und er stand
   auf dem Rueckfallboden der Liste -- Agents Schachbrett mitten im hellen
   Saal (Lew Palm, 2026-10-19). Gesucht wird durch Objekte jeder Art
   ausser denen in einer Wand, bis RaumBodenWeite Schritte weit; es gilt der haeufigste Boden, der in der
   kleinsten Entfernung neben der Gruppe liegt. */
static int RaumBodenNahe(int wx, int wy, int gewachsenErlaubt, unsigned *boden)
{
	unsigned xl, yl, hoch, kand[16], zahl[16], nk = 0, k;
	size_t start;
	int kopf = 0, n = 0, i, fundWeite = -1;
	if (!UntergrundKoord(wx, wy, &xl, &yl) || !UgPlatz()) return 0;
	hoch = LevelHoehe + 1;
	start = (size_t)xl * hoch + yl;
	if (++UgLauf == 0) { memset(UgBesucht, 0, UgGroesse * sizeof *UgBesucht); UgLauf = 1; }
	UgBesucht[start] = UgLauf;
	UgSchlange[0] = (int)xl; UgSchlange[1] = (int)yl; UgSchlange[2] = 0; n = 1;
	while (kopf < n) {
		int x0 = UgSchlange[kopf * 3], y0 = UgSchlange[kopf * 3 + 1];
		int d = UgSchlange[kopf * 3 + 2];
		kopf++;
		if (fundWeite >= 0 && d > fundWeite) break;
		for (i = 0; i < 4; i++) {
			unsigned f;
			size_t j;
			if (!UntergrundKoord(x0 + UntergrundNachbar[i][0],
			                     y0 + UntergrundNachbar[i][1], &xl, &yl))
				continue;
			f = Level[xl][yl].Feld;
			if (TraegtObjekt(f)) {
				SpriteType *sp = SpriteInBank(FelderSprite, f);
				if (!gewachsenErlaubt && sp
				 && GewachsenerBoden(SpriteContentHash(*sp)))
					continue;
				for (k = 0; k < nk && kand[k] != f; k++) ;
				if (k == nk) {
					if (nk == 16) continue;
					kand[nk] = f; zahl[nk] = 0; nk++;
				}
				zahl[k]++;
				fundWeite = d;
				continue;
			}
			if (d + 1 > RaumBodenWeite || !FeldIstObjekt(f, NULL)) continue;
			/* Nicht durch ein Fenster, eine Tuer, eine Fackel: die gehoeren
			   zur Wand, und hinter ihr liegt ein anderer Raum (Mirdad,
			   Level 11: Stuehle hinter einer Fensterreihe standen auf dem
			   Wald davor, Bildpruefung 2026-10-19). */
			if (SpriteWandobjekt(SpriteContentHash(*SpriteInBank(FelderSprite, f))))
				continue;
			j = (size_t)xl * hoch + yl;
			if (UgBesucht[j] == UgLauf) continue;
			UgBesucht[j] = UgLauf;
			UgSchlange[n * 3] = (int)xl; UgSchlange[n * 3 + 1] = (int)yl;
			UgSchlange[n * 3 + 2] = d + 1;
			n++;
		}
	}
	if (!nk) return 0;
	for (k = 1, i = 0; k < nk; k++)
		if (zahl[k] > zahl[i]) i = (int)k;
	*boden = kand[i];
	return 1;
}

static int Waechst(unsigned feld)
{
	SpriteType *sp = SpriteInBank(FelderSprite, feld);
	return sp && SpriteWaechst(SpriteContentHash(*sp));
}

static int UntergrundVon(int wx, int wy, unsigned feld, unsigned *boden)
{
	unsigned kand[4], zahl[4], n = 0, i, k;
	uint32_t rueckfall = 0;
	if (!FeldIstObjekt(feld, &rueckfall)) return 0;
	{
		SpriteType *sp = SpriteInBank(FelderSprite, feld);
		if (sp && SpriteWandobjekt(SpriteContentHash(*sp)))
			return WandVon(wx, wy, rueckfall, boden);
	}
	/* Durch seinesgleichen nur, was waechst: ein Gebuesch ist eine
	   Flaeche, eine Pfostenreihe nicht -- ein Zaun, der an einer Stelle
	   die Wiese beruehrt, trug sie sonst bis in den Saal (Das glaeserne
	   Schwert, Bildpruefung 2026-10-19). Gleich daneben gilt der eigene
	   Boden fuer jedes Objekt (die Palisade im Wasser). */
	if (rueckfall && EigenerBodenNahe(wx, wy, rueckfall, Waechst(feld), boden)) return 1;
	for (i = 0; i < 4; i++) {
		unsigned xl, yl, f;
		if (!UntergrundKoord(wx + UntergrundNachbar[i][0],
		                     wy + UntergrundNachbar[i][1], &xl, &yl))
			continue;
		f = Level[xl][yl].Feld;
		if (!TraegtObjekt(f)) continue;
		for (k = 0; k < n && kand[k] != f; k++) ;
		if (k == n) { kand[n] = f; zahl[n] = 0; n++; }
		zahl[k]++;
	}
	if (n) {
		unsigned best = 0;
		SpriteType *sp;
		for (k = 1; k < n; k++)
			if (zahl[k] > zahl[best]) best = k;
		/* Was waechst, waechst auf seinem Boden -- aber nur gegen einen
		   gemachten: ein Gebuesch auf dem Pflasterplatz in Guram steht
		   auf Wiese, ein Baum am Strand in Agent auf Sand (Lew Palm,
		   2026-10-09, beides). Ist die Mehrheit selbst gewachsener
		   Boden, gilt sie. Und nur, was waechst (untergrund.tsv:
		   `waechst`): ein Zaun, ein Grab, ein Teleporter mit Wiese als
		   Rueckfall stand sonst im Saal auf Gras (2026-10-19). */
		sp = SpriteInBank(FelderSprite, kand[best]);
		if (rueckfall && GewachsenerBoden(rueckfall) && Waechst(feld)
		 && !(sp && GewachsenerBoden(SpriteContentHash(*sp)))
		 && BodenNachBild(rueckfall, boden))
			return 1;
		*boden = kand[best];
		return 1;
	}
	/* Was nicht waechst, holt sich keine Wiese von weit her: eine
	   Saeulenreihe zwischen Wand und Fels erreichte durch ihre Gruppe die
	   Wiese draussen (Das glaeserne Schwert, 2026-10-19). Ohne gemachten
	   Boden in Reichweite gilt der Rueckfall der Liste. */
	if (RaumBodenNahe(wx, wy, Waechst(feld), boden)) return 1;
	if (rueckfall && BodenNachBild(rueckfall, boden)) return 1;
	return 0;
}

/* Die gerechneten Flaechen **********************************************
 *
 * Ein Feld Pflaster oder Wald (sprites/flaechen.tsv) zeigt seinen Boden
 * aus einem Stueck gerechneter Flaeche (Flaechen.c) statt aus seinem
 * Kachelbild: Steine, die ueber Feldgrenzen laufen, ein Waldrand ohne
 * Raster, Baeume mit Lichtungen dazwischen. Ein Objekt, das auf einem
 * solchen Boden steht, steht auf dem gerechneten.
 *
 * Gerechnet wird je Stueck von StueckFelder x StueckFelder Feldern, mit
 * StueckRand Feldern Rand ringsum -- so liegen Steine und Baeume an der
 * Stueckgrenze genau wie im Nachbarstueck (die Teilungsprobe). Ein Stueck
 * kostet gut eine Zehntelsekunde; darum rechnet ein Faden, und bis er
 * fertig ist, zeigt das Feld sein Kachelbild wie bisher. Die Eingabe eines
 * Stuecks -- die Merkmale seiner Felder, die Unterlagen, Level, Fassung --
 * wird jedes Bild neu erhoben und verglichen: was immer sie aendert
 * (Levelwechsel, FeldWechseln, neue Ersatzbilder, der Schalter), macht das
 * Stueck ungueltig, ohne dass es jemand melden muss.
 *
 * Gewaehlt ist P2 (Lew Palm, 2026-10-19); der Schalter, mit dem er im
 * Spiel die Kachelbilder (heute) mit Prototyp 1 und 2 verglich, ist weg. */
int SceneFlaechen = FlaechenP2;
int SceneFlaechenSofort;
int SceneFlaechenWarten = 1;
unsigned long SceneFlaechenGerechnet;
unsigned long SceneFlaechenFaeden;
unsigned long SceneFlaechenFelder;
double SceneFlaechenMs;

#define StueckFelder 16
#define StueckRand   3
#define StueckSpan   (StueckFelder + 2 * StueckRand)
#define StueckPixel  (StueckFelder * FlaecheKante)
/* So viele Stuecke behaelt die Ansicht: was sie zeigt, und ein Rand,
   der vorausgerechnet wird. Eines mit Baeumen traegt vier Texturen zu
   768 x 768 -- 32 sind gut 300 MB im ungluecklichsten Fall. */
#define StueckeMax   32
/* Wie weit ueber das Sichtbare hinaus gerechnet wird, in Feldern: beim
   Laufen ist das naechste Stueck so meist fertig, bevor es zu sehen ist. */
#define StueckVoraus 4
/* Wie lange vor einem Bild auf das gewartet wird, was es zeigt: nach
   einem Levelwechsel oder Sprung lange, beim Laufen kurz. Danach blendet,
   was noch fehlt, ueber (StueckBlendeMs). */
#define StueckWartenFrischMs 2000
#define StueckWartenMs        150
#define StueckBlendeMs        250
#define VerwaistMax  64

typedef struct {
	int cx, cy;
	unsigned level, breite, hoehe;
	int modus, varianten, zyklisch;
	int kern;     /* ob im Stueck selbst ein Feld zu einer Flaeche gehoert */
	FlaechenFeld felder[StueckSpan * StueckSpan];
	uint32_t unterlage[StueckFelder * StueckFelder];
	signed char variante[StueckFelder * StueckFelder];
} StueckEingabe;

typedef struct {
	StueckEingabe ein;
	FlaechenAuftrag auftrag;
	FlaechenBild bild;
	SDL_AtomicInt fertig;
	int ok;
	double ms;
	SDL_Thread *faden;
} StueckAuftrag;

#define StueckFrei     0
#define StueckWartet   1   /* auf einen freien Faden */
#define StueckRechnet  2
#define StueckFertig   3

typedef struct {
	int zustand;
	StueckEingabe ein;
	StueckAuftrag *job;
	/* je Kernfeld ohne eigene Flaeche: ob die Flaeche eines Nachbarn
	   hineinreicht (eine Stufe, eine gerundete Ecke) */
	unsigned char ueberlauf[StueckFelder * StueckFelder];
	SDL_Texture *boden, *bodenGrau, *stempel, *stempelGrau;
	unsigned long benutzt;
	/* Wurde es gezeigt gebraucht, bevor es fertig war, blendet es ueber
	   sein Kachelbild ein, ab fertigUm (SceneUhr). */
	int verpasst;
	Uint64 fertigUm;
} Stueck;

static Stueck Stuecke[StueckeMax];

/* Faeden fuer die Rechnung: so viele, wie Kerne frei sind, wenigstens
   zwei, hoechstens acht -- ein Stueck kostet 60-90 ms, und was eine
   Ansicht braucht, soll in einer Runde fertig sein. */
static int FaedenMax(void)
{
	static int n;
	if (!n) {
		n = SDL_GetNumLogicalCPUCores() - 1;
		if (n < 2) n = 2;
		if (n > 8) n = 8;
	}
	return n;
}
static StueckAuftrag *Verwaist[VerwaistMax];
static int VerwaistZahl, Laufend;
static unsigned long StueckBildNr;
static SDL_Renderer *StueckRenderer;

typedef struct {
	uint32_t hash, rueck, unterlage;
	int gelaende, objekt, art;
} FeldInfo;
static FeldInfo FeldInfos[MaxSprites];
static int FlaechenImSpiel;

static int SDLCALL StueckFaden(void *p)
{
	StueckAuftrag *j = (StueckAuftrag *)p;
	Uint64 t0 = SDL_GetPerformanceCounter();
	j->ok = FlaechenRechnen(&j->auftrag, &j->bild);
	j->ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
	      / (double)SDL_GetPerformanceFrequency();
	SDL_SetAtomicInt(&j->fertig, 1);
	return 0;
}

static void JobFrei(StueckAuftrag *j)
{
	if (!j) return;
	if (j->faden) { SDL_WaitThread(j->faden, NULL); Laufend--; }
	FlaechenBildFrei(&j->bild);
	free(j);
}

static void StueckTexturenFrei(Stueck *s)
{
	if (s->boden) SDL_DestroyTexture(s->boden);
	if (s->bodenGrau) SDL_DestroyTexture(s->bodenGrau);
	if (s->stempel) SDL_DestroyTexture(s->stempel);
	if (s->stempelGrau) SDL_DestroyTexture(s->stempelGrau);
	s->boden = s->bodenGrau = s->stempel = s->stempelGrau = NULL;
}

/* Ein Stueck aufgeben. Rechnet sein Faden noch, wartet niemand auf ihn:
   der Auftrag kommt zu den Verwaisten und wird abgeraeumt, wenn er fertig
   ist. Er gehoert sich selbst -- die Eingabe ist seine eigene Kopie. */
static void StueckAufgeben(Stueck *s)
{
	if (s->job) {
		if (s->job->faden && !SDL_GetAtomicInt(&s->job->fertig)
		 && VerwaistZahl < VerwaistMax)
			Verwaist[VerwaistZahl++] = s->job;
		else
			JobFrei(s->job);
		s->job = NULL;
	}
	StueckTexturenFrei(s);
	s->zustand = StueckFrei;
	s->verpasst = 0;
}

static void VerwaisteAbraeumen(int warten)
{
	int i, n = 0;
	for (i = 0; i < VerwaistZahl; i++) {
		if (warten || SDL_GetAtomicInt(&Verwaist[i]->fertig)) JobFrei(Verwaist[i]);
		else Verwaist[n++] = Verwaist[i];
	}
	VerwaistZahl = n;
}

static void StueckeFrei(void)
{
	int i;
	for (i = 0; i < StueckeMax; i++) StueckAufgeben(&Stuecke[i]);
}

/* Flaechen.c kennt die Gelaendeklassen unter eigenem Namen. */
SDL_COMPILE_TIME_ASSERT(FlaechenLand, FlaechenGelaendeLand == GelaendeLand);
SDL_COMPILE_TIME_ASSERT(FlaechenWasser, FlaechenGelaendeWasser == GelaendeWasser);
SDL_COMPILE_TIME_ASSERT(FlaechenWiese, FlaechenGelaendeWiese == GelaendeWiese);
SDL_COMPILE_TIME_ASSERT(FlaechenWeg, FlaechenGelaendeWeg == GelaendeWeg);
SDL_COMPILE_TIME_ASSERT(FlaechenSand, FlaechenGelaendeSand == GelaendeSand);
SDL_COMPILE_TIME_ASSERT(FlaechenErde, FlaechenGelaendeErde == GelaendeErde);
SDL_COMPILE_TIME_ASSERT(FlaechenWald, FlaechenGelaendeWald == GelaendeWald);
SDL_COMPILE_TIME_ASSERT(FlaechenFels, FlaechenGelaendeFels == GelaendeFels);

static int Weich(int gelaende)
{
	return gelaende == GelaendeWiese || gelaende == GelaendeSand
	    || gelaende == GelaendeErde || gelaende == GelaendeWald;
}

/* Was die Rechnung von jedem Bild der Felderbank wissen muss -- einmal je
   Bild, nicht je Feld. Nur ein Bild mit Ersatzbild kann eine Flaeche sein:
   ohne neue Grafik gibt es keine. */
static void FeldInfosFuellen(void)
{
	unsigned f;
	FlaechenImSpiel = 0;
	for (f = 0; f < MaxSprites; f++) {
		FeldInfo *i = &FeldInfos[f];
		SpriteType *sp = SpriteInBank(FelderSprite, f);
		memset(i, 0, sizeof *i);
		if (!sp) continue;
		i->hash = SpriteContentHash(*sp);
		i->gelaende = SpriteGelaende(i->hash);
		i->objekt = SpriteUntergrund(i->hash, &i->rueck);
		if (ColorSpriteNachHash(i->hash))
			i->art = SpriteFlaeche(i->hash, &i->unterlage);
		if (i->art) FlaechenImSpiel = 1;
	}
}

/* Die Klasse, die das Ufer einem Boden gibt (UferKlasse), plus 1; 0 fuer
   ein festes Feld, das nichts rundet. */
static unsigned char FlaechenKlasse(unsigned feld)
{
	int g = FeldInfos[feld].gelaende;
	if (g < 0) g = (FeldWasser & Felder[feld].Spezial) ? GelaendeWasser : GelaendeLand;
	return g == GelaendeFest ? 0 : (unsigned char)(g + 1);
}

/* Ein Waldfleck unter WaldMindestens zusammenhaengenden Feldern ist keine
   Flaeche: der gerechnete Wald setzt seine Baeume in Lichtungen, und auf
   einem oder zwei Feldern blieb keine -- ein dunkler Fleck ohne Baum in
   der Wiese (Bildpruefung 2026-10-19). Er zeigt sein Kachelbild. */
enum { WaldMindestens = 4 };
static int WaldZuKlein(int wx, int wy)
{
	int qx[WaldMindestens], qy[WaldMindestens], n = 1, kopf = 0, i, k;
	qx[0] = wx; qy[0] = wy;
	while (kopf < n && n < WaldMindestens) {
		int x0 = qx[kopf], y0 = qy[kopf];
		kopf++;
		for (i = 0; i < 4 && n < WaldMindestens; i++) {
			int nx = x0 + UntergrundNachbar[i][0], ny = y0 + UntergrundNachbar[i][1];
			unsigned xl, yl, f;
			if (!UntergrundKoord(nx, ny, &xl, &yl)) continue;
			f = Level[xl][yl].Feld;
			if (f >= MaxSprites || FeldInfos[f].art != FlaecheWald) continue;
			for (k = 0; k < n && !(qx[k] == nx && qy[k] == ny); k++) ;
			if (k < n) continue;
			qx[n] = nx; qy[n] = ny; n++;
		}
	}
	return n < WaldMindestens;
}

/* Die Merkmale eines Weltfelds, wie szene.rechne sie erhebt; *boden ist
   der Boden, den es zeigt (bei einem Objekt der, auf dem es steht). */
static const FeldInfo *FeldMerkmal(int wx, int wy, FlaechenFeld *m, const FeldInfo **boden)
{
	unsigned xl, yl, f, b;
	const FeldInfo *fi;
	memset(m, 0, sizeof *m);
	*boden = NULL;
	if (!UntergrundKoord(wx, wy, &xl, &yl)) return NULL;
	f = Level[xl][yl].Feld;
	if (f >= MaxSprites) return NULL;
	fi = &FeldInfos[f];
	*boden = fi;
	m->art = (unsigned char)fi->art;
	if (fi->art == FlaecheWald && WaldZuKlein(wx, wy)) m->art = 0;
	m->setzen = m->art == FlaecheWald;
	m->weich1 = Weich(fi->gelaende) || fi->art;
	m->weich = m->weich1;
	m->klasse = FlaechenKlasse(f);
	if (fi->objekt && UntergrundVon(wx, wy, f, &b) && b < MaxSprites) {
		*boden = &FeldInfos[b];
		if (!m->art) m->art = (unsigned char)FeldInfos[b].art;
		if (Weich(FeldInfos[b].gelaende)) m->weich = 1;
		m->klasse = FlaechenKlasse(b);
	}
	return fi;
}

/* Was unter einem gerechneten Feld liegt, wo die Flaeche es freigibt (eine
   gerundete Ecke, ein ausgefranster Waldrand, die Wiese zwischen den
   Randsteinen): der haeufigste weiche Nachbar, der selbst keine Flaeche und
   kein Objekt ist, sonst der Boden aus flaechen.tsv, sonst der eigene. */
static uint32_t Unterlage(int wx, int wy, const FeldInfo *boden)
{
	uint32_t h[9];
	int z[9], n = 0, dx, dy, k, best = -1;
	for (dx = -1; dx <= 1; dx++)
		for (dy = -1; dy <= 1; dy++) {
			unsigned xl, yl, f;
			const FeldInfo *fi;
			if (!UntergrundKoord(wx + dx, wy + dy, &xl, &yl)) continue;
			f = Level[xl][yl].Feld;
			if (f >= MaxSprites) continue;
			fi = &FeldInfos[f];
			if (fi->art || fi->objekt || !Weich(fi->gelaende)) continue;
			for (k = 0; k < n && h[k] != fi->hash; k++) ;
			if (k == n) { h[n] = fi->hash; z[n] = 0; n++; }
			z[k]++;
		}
	for (k = 0; k < n; k++)
		if (best < 0 || z[k] > z[best]) best = k;
	if (best >= 0) return h[best];
	if (boden && boden->unterlage) return boden->unterlage;
	return boden ? boden->hash : 0;
}

/* Die Variante eines Bodens an einem Weltfeld, wie ArtAmOrt sie waehlt;
   -1 fuer das Grundbild. */
static int UnterlageVariante(uint32_t hash, int wx, int wy)
{
	unsigned xl, yl;
	uint32_t m;
	int nv;
	if (!SceneVarianten || SpriteFliesst(hash)) return -1;
	nv = SpriteVariantenZahl(hash);
	if (nv > 4) nv = 4;
	if (nv <= 0) return -1;
	if (!LvlCyclic && (wx < 0 || wy < 0)) return -1;
	NormalKoords(wx, wy, &xl, &yl);
	m = (uint32_t)xl * 0x9E3779B1u ^ (uint32_t)yl * 0x85EBCA77u ^ hash;
	m ^= m >> 15; m *= 0x2C1B3C6Du; m ^= m >> 12; m *= 0x297A2D39u; m ^= m >> 15;
	if (m % 100u < 50u) return -1;
	return (int)((m / 100u) % (uint32_t)nv);
}

static void EingabeBauen(StueckEingabe *e, int cx, int cy)
{
	int x, y;
	memset(e, 0, sizeof *e);
	e->cx = cx; e->cy = cy;
	e->level = Spieler.LevelNumber;
	e->breite = LevelBreite; e->hoehe = LevelHoehe;
	e->modus = SceneFlaechen;
	e->varianten = SceneVarianten;
	e->zyklisch = LvlCyclic ? 1 : 0;
	for (y = 0; y < StueckSpan; y++)
		for (x = 0; x < StueckSpan; x++) {
			int wx = cx * StueckFelder - StueckRand + x;
			int wy = cy * StueckFelder - StueckRand + y;
			FlaechenFeld *m = &e->felder[y * StueckSpan + x];
			const FeldInfo *boden;
			int kx = x - StueckRand, ky = y - StueckRand;
			int imKern = kx >= 0 && ky >= 0 && kx < StueckFelder && ky < StueckFelder;
			/* Ein Kernfeld jenseits des Levels gibt es nicht -- auch in
			   einem zyklischen nicht, dort liegt es schon am Anfang. */
			if (imKern && (wx > (int)LevelBreite || wy > (int)LevelHoehe)) continue;
			FeldMerkmal(wx, wy, m, &boden);
			/* Eine Flaeche reicht an einer Stufe bis zwei Felder in
			   ihre Nachbarn hinein: auch ein Stueck, das nur solche
			   Nachbarn hat, wird gerechnet. */
			if (m->art && kx >= -2 && ky >= -2 && kx < StueckFelder + 2 && ky < StueckFelder + 2)
				e->kern = 1;
			if (imKern && m->art) {
				uint32_t u = Unterlage(wx, wy, boden);
				e->unterlage[ky * StueckFelder + kx] = u;
				e->variante[ky * StueckFelder + kx] =
					(signed char)UnterlageVariante(u, wx, wy);
			}
		}
}

/* Die Ersatzbildpixel (x, y) einer Kachel, auf 48 Pixel gebracht. */
static const uint8_t *UnterlagePixel(const ColorSpriteEntry *c, int x, int y)
{
	unsigned sx = (unsigned)x * c->w / FlaecheKante, sy = (unsigned)y * c->h / FlaecheKante;
	return c->rgba + ((size_t)sy * c->w + sx) * 4;
}

/* Eine eigene Textur, nicht im Atlas: ein Stueck ist gross und wird neu
   gerechnet, sobald sich seine Eingabe aendert -- im Atlas, der nur ganz
   frei wird, liefe er voll. */
static SDL_Texture *PufferTextur(SDL_Renderer *r, uint8_t *px, int grau)
{
	SDL_Texture *t;
	size_t n = (size_t)StueckPixel * StueckPixel, i;
	uint8_t *g = NULL;
	if (grau) {
		g = (uint8_t *)malloc(n * 4);
		if (!g) return NULL;
		for (i = 0; i < n; i++) {
			const uint8_t *q = px + i * 4;
			float l = 0.299f * q[0] + 0.587f * q[1] + 0.114f * q[2];
			unsigned k;
			for (k = 0; k < 3; k++) {
				float v = l + ((float)q[k] - l) * VerblasstRest + 0.5f;
				g[i * 4 + k] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
			}
			g[i * 4 + 3] = q[3];
		}
	}
	t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888,
	                      SDL_TEXTUREACCESS_STATIC, StueckPixel, StueckPixel);
	if (t) {
		SDL_UpdateTexture(t, NULL, grau ? g : px, StueckPixel * 4);
		SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	}
	free(g);
	return t;
}

/* Das gerechnete Stueck in zwei Texturen: der Boden -- Flaeche, wo sie
   gerechnet ist, sonst die Unterlage, beschattet von den Baeumen -- und die
   Stempel darueber. Je eine verblasste dazu, fuer Erinnertes. */
static int StueckHochladen(SDL_Renderer *r, Stueck *s, const FlaechenBild *b)
{
	size_t n = (size_t)StueckPixel * StueckPixel;
	uint8_t *boden = (uint8_t *)calloc(n, 4), *st = NULL;
	int tx, ty, x, y, ok = 0;
	if (!boden) return 0;
	if (b->elementZahl) {
		st = (uint8_t *)calloc(n, 4);
		if (!st) { free(boden); return 0; }
	}
	for (ty = 0; ty < StueckFelder; ty++)
		for (tx = 0; tx < StueckFelder; tx++) {
			const FlaechenFeld *f = &s->ein.felder[(ty + StueckRand) * StueckSpan
			                                       + tx + StueckRand];
			uint32_t uh = s->ein.unterlage[ty * StueckFelder + tx];
			int k = s->ein.variante[ty * StueckFelder + tx];
			const ColorSpriteEntry *u;
			s->ueberlauf[ty * StueckFelder + tx] = 0;
			if (!f->art) {
				/* Was die Flaeche hier vom Nachbarn hereinreicht, und
				   sonst nichts: darunter zeichnet das Feld seinen
				   eigenen Boden. */
				for (y = 0; y < FlaecheKante; y++)
					for (x = 0; x < FlaecheKante; x++) {
						size_t p = (size_t)(ty * FlaecheKante + y) * StueckPixel
						         + (size_t)(tx * FlaecheKante + x);
						uint8_t *q = boden + p * 4;
						if (!b->boden[p]) continue;
						memcpy(q, FlaechenPalette[b->boden[p]], 3);
						q[3] = 255;
						if (b->schatten[p]) FlaechenAbdunkeln(q);
						s->ueberlauf[ty * StueckFelder + tx] = 1;
					}
				continue;
			}
			u = k >= 0 ? SpriteVariante(uh, k) : ColorSpriteNachHash(uh);
			for (y = 0; y < FlaecheKante; y++)
				for (x = 0; x < FlaecheKante; x++) {
					size_t p = (size_t)(ty * FlaecheKante + y) * StueckPixel
					         + (size_t)(tx * FlaecheKante + x);
					uint8_t *q = boden + p * 4;
					unsigned i = b->boden[p];
					if (i) {
						memcpy(q, FlaechenPalette[i], 3);
						q[3] = 255;
					} else if (u && u->rgba && u->w && u->h)
						memcpy(q, UnterlagePixel(u, x, y), 4);
					if (b->schatten[p] && q[3]) FlaechenAbdunkeln(q);
					if (st && b->stempel[p]) {
						memcpy(st + p * 4, FlaechenPalette[b->stempel[p]], 3);
						st[p * 4 + 3] = 255;
					}
				}
		}
	s->boden = PufferTextur(r, boden, 0);
	s->bodenGrau = PufferTextur(r, boden, 1);
	if (st) {
		s->stempel = PufferTextur(r, st, 0);
		s->stempelGrau = PufferTextur(r, st, 1);
	}
	ok = s->boden && s->bodenGrau && (!st || (s->stempel && s->stempelGrau));
	if (!ok) StueckTexturenFrei(s);
	free(boden); free(st);
	return ok;
}

/* Ist der Auftrag eines Stuecks fertig, wird er hochgeladen. */
static void StueckAbholen(SDL_Renderer *r, Stueck *s)
{
	StueckAuftrag *j = s->job;
	if (s->zustand != StueckRechnet || !j || !SDL_GetAtomicInt(&j->fertig)) return;
	if (j->faden) { SDL_WaitThread(j->faden, NULL); j->faden = NULL; Laufend--; }
	SceneFlaechenMs = j->ms;
	if (j->ok && StueckHochladen(r, s, &j->bild)) {
		SceneFlaechenGerechnet++;
		s->zustand = StueckFertig;
		s->fertigUm = SceneUhr();
	} else {
		fprintf(stderr, "FEHLER: Flaeche %d,%d nicht gerechnet\n", s->ein.cx, s->ein.cy);
		s->zustand = StueckFrei;
	}
	FlaechenBildFrei(&j->bild);
	free(j);
	s->job = NULL;
}

static void StueckStarten(SDL_Renderer *r, Stueck *s)
{
	StueckAuftrag *j;
	if (!s->ein.kern) { s->zustand = StueckFertig; return; }  /* nichts zu rechnen */
	if (!SceneFlaechenSofort && Laufend >= FaedenMax()) { s->zustand = StueckWartet; return; }
	j = (StueckAuftrag *)calloc(1, sizeof *j);
	if (!j) { s->zustand = StueckWartet; return; }
	j->ein = s->ein;
	j->auftrag.x0 = s->ein.cx * StueckFelder;
	j->auftrag.y0 = s->ein.cy * StueckFelder;
	j->auftrag.w = j->auftrag.h = StueckFelder;
	j->auftrag.rand = StueckRand;
	j->auftrag.level = s->ein.level;
	j->auftrag.pflaster = s->ein.modus;
	j->auftrag.felder = j->ein.felder;
	s->job = j;
	s->zustand = StueckRechnet;
	if (!SceneFlaechenSofort) {
		j->faden = SDL_CreateThread(StueckFaden, "Flaeche", j);
		if (j->faden) { Laufend++; SceneFlaechenFaeden++; return; }
	}
	StueckFaden(j);
	StueckAbholen(r, s);
}

/* Die Stuecke, die die Sichtkacheln im Rand `rand` brauchen, ohne die
   schon in liste[0..n). */
static int StueckeSammeln(int rand, int liste[][2], int n, int max)
{
	int ivx, ivy, k, sx0, sx1, sy0, sy1;
	AusSichtbar(rand, &sx0, &sx1, &sy0, &sy1);
	for (ivx = sx0; ivx <= sx1; ivx++)
		for (ivy = sy0; ivy <= sy1; ivy++) {
			unsigned xl, yl;
			int cx, cy;
			if (!UntergrundKoord(Aus.weltX + ivx, Aus.weltY + ivy, &xl, &yl))
				continue;
			cx = (int)xl / StueckFelder; cy = (int)yl / StueckFelder;
			for (k = 0; k < n && (liste[k][0] != cx || liste[k][1] != cy); k++) ;
			if (k == n && n < max) { liste[n][0] = cx; liste[n][1] = cy; n++; }
		}
	return n;
}

/* Das Stueck fuer (cx, cy) in diesem Bild: gefunden, mit unveraenderter
   Eingabe, oder auf einem freien bzw. dem am laengsten nicht gebrauchten
   Platz neu begonnen. NULL, wenn kein Platz frei wird. */
static Stueck *StueckFuer(SDL_Renderer *r, int cx, int cy)
{
	StueckEingabe ein;
	Stueck *s = NULL;
	int i;
	EingabeBauen(&ein, cx, cy);
	for (i = 0; i < StueckeMax; i++)
		if (Stuecke[i].zustand != StueckFrei && Stuecke[i].ein.cx == ein.cx
		 && Stuecke[i].ein.cy == ein.cy) { s = &Stuecke[i]; break; }
	if (s && memcmp(&s->ein, &ein, sizeof ein) != 0) StueckAufgeben(s);
	else if (s) {
		s->benutzt = StueckBildNr;
		if (s->zustand == StueckWartet) StueckStarten(r, s);
		return s;
	}
	if (!s || s->zustand != StueckFrei) {
		/* Ein freier Platz, sonst der am laengsten nicht gebrauchte,
		   der in diesem Bild nicht gebraucht wird. */
		s = NULL;
		for (i = 0; i < StueckeMax; i++)
			if (Stuecke[i].zustand == StueckFrei) { s = &Stuecke[i]; break; }
		if (!s)
			for (i = 0; i < StueckeMax; i++)
				if (Stuecke[i].benutzt != StueckBildNr
				 && (!s || Stuecke[i].benutzt < s->benutzt))
					s = &Stuecke[i];
		if (!s) return NULL;
		StueckAufgeben(s);
	}
	s->ein = ein;
	s->benutzt = StueckBildNr;
	StueckStarten(r, s);
	return s;
}

/* Ist die Ansicht frisch -- ein anderes Level, ein Sprung --, wartet ein
   Bild laenger auf seine Flaechen: sonst stuende es erst mit den
   Kachelbildern da und spraenge um (Lew Palm, 2026-10-13). */
static int AnsichtFrisch(void)
{
	static unsigned level;
	static int wx, wy, da;
	int frisch = !da || level != Spieler.LevelNumber
	          || abs(Aus.weltX - wx) > 2 || abs(Aus.weltY - wy) > 2;
	da = 1; level = Spieler.LevelNumber; wx = Aus.weltX; wy = Aus.weltY;
	return frisch;
}

/* Einmal je Bild: welche Stuecke die Ansicht braucht, ob ihre Eingabe noch
   stimmt, und was die Faeden inzwischen fertig haben. Was sichtbar ist,
   wird zuerst gestartet und abgewartet, auf so vielen Faeden, wie Kerne
   frei sind; ein Rand dahinter wird vorausgerechnet, ohne zu warten. */
static void FlaechenVorbereiten(SDL_Renderer *r)
{
	int i, k, n, nsicht;
	int need[160][2];
	Stueck *sicht[160];
	StueckBildNr++;
	VerwaisteAbraeumen(0);
	if (r != StueckRenderer) { StueckeFrei(); StueckRenderer = r; }
	for (i = 0; i < StueckeMax; i++) StueckAbholen(r, &Stuecke[i]);
	if (SceneFlaechen == FlaechenHeute || !NeueGrafik) return;
	FeldInfosFuellen();
	if (!FlaechenImSpiel) return;
	nsicht = StueckeSammeln(1, need, 0, 160);
	/* Vorausgerechnet wird nur im Hintergrund: wer gleich rechnet (Tests,
	   Puppe), braeuchte fuer den Rand je Stueck 60-90 ms im Bild. */
	n = SceneFlaechenSofort ? nsicht
	  : StueckeSammeln(1 + StueckVoraus, need, nsicht, 160);
	for (k = 0; k < nsicht; k++) sicht[k] = StueckFuer(r, need[k][0], need[k][1]);
	for (k = nsicht; k < n; k++) (void)StueckFuer(r, need[k][0], need[k][1]);
	if (!SceneFlaechenSofort) {
		Uint64 frist = SDL_GetTicks()
		             + (AnsichtFrisch() ? StueckWartenFrischMs : StueckWartenMs);
		if (!SceneFlaechenWarten) frist = 0;
		for (;;) {
			int offen = 0;
			for (k = 0; k < nsicht; k++) {
				Stueck *s = sicht[k];
				if (!s) continue;
				StueckAbholen(r, s);
				if (s->zustand == StueckWartet) StueckStarten(r, s);
				if (s->zustand == StueckRechnet || s->zustand == StueckWartet)
					offen = 1;
			}
			if (!offen || SDL_GetTicks() >= frist) break;
			SDL_Delay(2);
		}
		/* Was jetzt noch fehlt, kommt spaeter -- und blendet dann
		   ueber, statt umzuspringen. */
		for (k = 0; k < nsicht; k++)
			if (sicht[k] && sicht[k]->zustand != StueckFertig)
				sicht[k]->verpasst = 1;
		/* Freie Faeden fuer den Rand. */
		for (i = 0; i < StueckeMax; i++)
			if (Stuecke[i].zustand == StueckWartet
			 && Stuecke[i].benutzt == StueckBildNr)
				StueckStarten(r, &Stuecke[i]);
	}
}

/* Wie weit ein Stueck eingeblendet ist, 0 bis 1. */
static float StueckDeckung(const Stueck *s)
{
	Uint64 jetzt;
	if (!s->verpasst) return 1.0f;
	jetzt = SceneUhr();
	if (jetzt >= s->fertigUm + StueckBlendeMs) return 1.0f;
	BewegtImBild = 1;
	AnimationBis((unsigned long)SDL_GetTicks() + 32);
	return (float)(jetzt - s->fertigUm) / (float)StueckBlendeMs;
}

/* Das fertige Stueck, aus dem Weltfeld (wx, wy) seinen Boden nimmt, und
   wo darin -- oder NULL, dann zeigt es sein Kachelbild. */
static Stueck *FlaecheAm(int wx, int wy, SDL_FRect *src)
{
	unsigned xl, yl;
	int cx, cy, i;
	if (SceneFlaechen == FlaechenHeute || !FlaechenImSpiel) return NULL;
	if (!UntergrundKoord(wx, wy, &xl, &yl)) return NULL;
	cx = (int)xl / StueckFelder; cy = (int)yl / StueckFelder;
	for (i = 0; i < StueckeMax; i++) {
		Stueck *s = &Stuecke[i];
		int tx, ty;
		if (s->zustand != StueckFertig || s->benutzt != StueckBildNr
		 || s->ein.cx != cx || s->ein.cy != cy || !s->boden)
			continue;
		tx = (int)xl - cx * StueckFelder; ty = (int)yl - cy * StueckFelder;
		if (!s->ein.felder[(ty + StueckRand) * StueckSpan + tx + StueckRand].art)
			return NULL;
		src->x = (float)(tx * FlaecheKante); src->y = (float)(ty * FlaecheKante);
		src->w = src->h = (float)FlaecheKante;
		return s;
	}
	return NULL;
}

/* Das fertige Stueck, dessen Flaeche in das Weltfeld (wx, wy) hineinreicht,
   ohne dass es selbst dazugehoert -- oder NULL. */
static Stueck *FlaecheUeberlaufAm(int wx, int wy, SDL_FRect *src)
{
	unsigned xl, yl;
	int cx, cy, i;
	if (SceneFlaechen == FlaechenHeute || !FlaechenImSpiel) return NULL;
	if (!UntergrundKoord(wx, wy, &xl, &yl)) return NULL;
	cx = (int)xl / StueckFelder; cy = (int)yl / StueckFelder;
	for (i = 0; i < StueckeMax; i++) {
		Stueck *s = &Stuecke[i];
		int tx, ty;
		if (s->zustand != StueckFertig || s->benutzt != StueckBildNr
		 || s->ein.cx != cx || s->ein.cy != cy || !s->boden)
			continue;
		tx = (int)xl - cx * StueckFelder; ty = (int)yl - cy * StueckFelder;
		if (s->ein.felder[(ty + StueckRand) * StueckSpan + tx + StueckRand].art
		 || !s->ueberlauf[ty * StueckFelder + tx])
			return NULL;
		src->x = (float)(tx * FlaecheKante); src->y = (float)(ty * FlaecheKante);
		src->w = src->h = (float)FlaecheKante;
		return s;
	}
	return NULL;
}

/* Ein Feld aus einer Stuecktextur: farbig oder, wo Erinnerung ist,
   verblasst -- wie DrawArtLage es mit einem Kachelbild tut. */
static void FlaecheZeichnen(SDL_Renderer *r, SDL_Texture *farbe, SDL_Texture *grau,
                            const SDL_FRect *src, const SDL_FRect *dst, const float *bei,
                            float deckung)
{
	Uint8 a = (Uint8)(deckung * 255.0f + 0.5f);
	if (!farbe) return;
	if (a < 255) {
		SDL_SetTextureAlphaMod(farbe, a);
		if (grau) SDL_SetTextureAlphaMod(grau, a);
	}
	if (bei && Verblassen && grau) {
		Bild f = BildGanz(farbe), g = BildGanz(grau);
		f.eigen = g.eigen = 0;      /* das Stueck gibt sie frei */
		FarbLageTex(r, f, g, src, dst, bei[0], bei[1]);
	} else SDL_RenderTexture(r, farbe, src, dst);
	if (a < 255) {
		SDL_SetTextureAlphaMod(farbe, 255);
		if (grau) SDL_SetTextureAlphaMod(grau, 255);
	}
}

/* Der Boden eines Felds: aus der Flaeche, wenn es zu einer gehoert, sonst
   wie bisher. Unter der Flaeche das Mono-Bild, wie unter jedem Boden. */
static void BodenZeichnen(SDL_Renderer *r, ArtEntry *e, const SDL_FRect *dst,
                          const float *bei, Stueck *fl, const SDL_FRect *src,
                          Stueck *ueber, const SDL_FRect *usrc)
{
	float deckung = fl ? StueckDeckung(fl) : 1.0f;
	if (!fl) {
		DrawArtLage(r, e, dst, 1, bei);
		/* Darueber, was die Flaeche eines Nachbarn hereinreicht. */
		if (ueber) FlaecheZeichnen(r, ueber->boden, ueber->bodenGrau, usrc, dst, bei,
		                           StueckDeckung(ueber));
		return;
	}
	/* Kam das Stueck zu spaet, steht darunter noch das Kachelbild, und
	   die Flaeche blendet darueber ein. */
	if (deckung < 1.0f) DrawArtLage(r, e, dst, 1, bei);
	else if (e && e->mono.t) TexZeichnen(r, e->mono, NULL, dst);
	FlaecheZeichnen(r, fl->boden, fl->bodenGrau, src, dst, bei, deckung);
	Zaehlen(SceneFlaechenFelder);
}

int SceneFlaechenAusstehend(void)
{
	int i;
	for (i = 0; i < StueckeMax; i++)
		if (Stuecke[i].zustand == StueckRechnet || Stuecke[i].zustand == StueckWartet)
			return 1;
	return 0;
}

void SceneFlaechenAbwarten(void)
{
	int i;
	for (i = 0; i < StueckeMax; i++)
		if (Stuecke[i].job && Stuecke[i].job->faden) {
			SDL_WaitThread(Stuecke[i].job->faden, NULL);
			Stuecke[i].job->faden = NULL;
			Laufend--;
		}
	VerwaisteAbraeumen(1);
}

/* Die Ufer **************************************************************
 *
 * Ein Bach aus ganzen Kacheln ist eine Treppe aus rechten Winkeln (Lew
 * Palm, 2026-10-08, Eritra). Wasser und Land schneiden einander die Ecken
 * ab, und der Schnitt zeigt den Boden des Nachbarn: eine vorspringende
 * Ecke wird ein Viertelkreis, eine Stufe eine Gerade -- dieselbe
 * Stufenregel wie an der Sichtkante (SchnitteBauen), nur mit Rang. An
 * einer Stufe gehoert die Ecke beiden Seiten zugleich; schnitten beide,
 * laegen die Schnitte auf zwei Parallelen und es bliebe ein Zickzack. Also
 * schneidet dort nur die rangniedere: das Land. Andersherum zerfiele ein
 * Fluss, der diagonal ueber Ecken laeuft, in Rauten.
 *
 * Nur Darstellung. Ein Wasserfeld bleibt ein Wasserfeld, und eine
 * unbekannte Kachel schneidet nichts an -- sonst verriete ein Ufer, was
 * der Spieler nicht gesehen hat. */
#define UferRadius 0.5f
#define UferBogen  6

typedef struct { int klasse; unsigned feld; int sichtbar, angeschnitten, flaeche; } UferFeld;
static UferFeld *UferRaster;
static int UferVon, UferBis, UferN;   /* Sichtkacheln UferVon..UferBis */
unsigned long SceneUferEcken;

/* Geländeklasse einer Feldnummer: 1 Wasser, 0 Land. */
static int UferKlasse(unsigned feld)
{
	SpriteType *sp;
	int k;
	if (feld >= MaxSprites) return GelaendeLand;
	/* Was gelaende.tsv nennt, gilt -- eine Bruecke ist Wasser. */
	sp = SpriteInBank(FelderSprite, feld);
	if (sp && (k = SpriteGelaende(SpriteContentHash(*sp))) >= 0) return k;
	return (FeldWasser & Felder[feld].Spezial) ? GelaendeWasser : GelaendeLand;
}

static UferFeld *UferBei(int x, int y)
{
	if (!UferRaster || x < UferVon || y < UferVon || x > UferBis || y > UferBis)
		return NULL;
	return &UferRaster[(x - UferVon) * UferN + (y - UferVon)];
}

int SceneUferAngeschnitten(unsigned vx, unsigned vy)
{
	UferFeld *f = UferBei((int)vx, (int)vy);
	return f && f->klasse >= 0 && f->angeschnitten;
}

/* Gehoert Kachel (x, y) zur Klasse k? Unbekanntes gilt als gleich: dort
   wird nichts angeschnitten. Und Land, das gelaende.tsv nicht nennt,
   rundet nur gegen Wasser: sonst rundete ein Weg an jeder Hauswand und
   fuellte die Ecke mit Mauer. */
static int UferGleich(int x, int y, int k)
{
	UferFeld *f = UferBei(x, y);
	if (!f || f->klasse < 0 || f->klasse == k) return 1;
	if ((f->klasse == GelaendeWasser) != (k == GelaendeWasser)) return 0;
	return f->klasse == GelaendeLand || k == GelaendeLand;
}

/* Wer an einer Stufe die Ecke behaelt: der hoehere Rang. Wasser vor
   allem -- ein diagonaler Fluss bleibt ein Band --, dann der Weg aus
   demselben Grund, dann was eher Boden als Bewuchs ist. */
static int UferRang(int k)
{
	switch (k) {
	case GelaendeWasser: return 7;
	case GelaendeWeg:    return 6;
	case GelaendeSand:   return 5;
	case GelaendeErde:   return 4;
	case GelaendeWiese:  return 3;
	case GelaendeWald:   return 2;
	case GelaendeFels:   return 1;
	}
	return 0;
}

static void UferRasterFuellen(int rand)
{
	int x, y, n;
	UferVon = -rand - 1;
	UferBis = AusLetzte + rand + 1;
	n = UferBis - UferVon + 1;
	if (n != UferN || !UferRaster) {
		free(UferRaster);
		UferRaster = (UferFeld *)calloc((size_t)n * n, sizeof *UferRaster);
		UferN = UferRaster ? n : 0;
		if (!UferRaster) return;
	}
	for (x = UferVon; x <= UferBis; x++)
		for (y = UferVon; y <= UferBis; y++) {
			UferFeld *f = UferBei(x, y);
			unsigned cels[MaxSceneCels], nc, boden;
			unsigned char z;
			nc = AusCels(x, y, cels, &z);
			if (z == SichtUnbekannt || nc == 0 || cels[0] >= 256) {
				f->klasse = -1;
				f->angeschnitten = 0;
				f->flaeche = 0;
				continue;
			}
			{
				SDL_FRect q;
				f->flaeche = FlaecheAm(Aus.weltX + x, Aus.weltY + y, &q) != NULL;
			}
			f->feld = cels[0];
			if (UntergrundVon(Aus.weltX + x, Aus.weltY + y, cels[0], &boden))
				f->feld = boden;
			f->klasse = UferKlasse(f->feld);
			/* Ein festes Feld hat seine Kanten schon im Bild: es
			   zaehlt wie ein unbekanntes -- nichts wird gerundet,
			   weder es selbst noch ein Nachbar an ihm. Ein
			   Teleporter mitten im Dorf (Die Grosse Flut) traegt das
			   Wasser-Merkmal, und die Huette daneben fuellte ihre
			   Ecke mit ihm. */
			if (f->klasse == GelaendeFest) f->klasse = -1;
			f->sichtbar = z == SichtSichtbar;
			f->angeschnitten = 0;
		}
}

/* Ein Polygon in Kacheleinheiten an der Kante x = k (seite +1: behalte
   x >= k) oder y = k beschneiden (Sutherland-Hodgman). */
static int UferClip(const float *in, int n, float *out, int achse, float k, int seite)
{
	int i, m = 0;
	for (i = 0; i < n; i++) {
		const float *a = &in[2 * i], *b = &in[2 * ((i + 1) % n)];
		float da = (a[achse] - k) * (float)seite, db = (b[achse] - k) * (float)seite;
		if (da >= 0.0f) { out[2 * m] = a[0]; out[2 * m + 1] = a[1]; m++; }
		if ((da >= 0.0f) != (db >= 0.0f)) {
			float t = da / (da - db);
			out[2 * m] = a[0] + t * (b[0] - a[0]);
			out[2 * m + 1] = a[1] + t * (b[1] - a[1]);
			m++;
		}
	}
	return m;
}

/* Ein Polygon (Sichtkacheleinheiten) mit der Textur einer Kachel fuellen:
   je Zelle, die es schneidet, mit den Texturkoordinaten dieser Zelle --
   die Bodenbilder kacheln nahtlos, also laeuft das Bild ungebrochen
   hinein. */
static void UferPolygon(SDL_Renderer *r, Bild t, const float *p, int n,
                        float vx0, float vy0)
{
	float x0 = p[0], x1 = p[0], y0 = p[1], y1 = p[1];
	int i, cx, cy;
	for (i = 1; i < n; i++) {
		if (p[2 * i] < x0) x0 = p[2 * i];
		if (p[2 * i] > x1) x1 = p[2 * i];
		if (p[2 * i + 1] < y0) y0 = p[2 * i + 1];
		if (p[2 * i + 1] > y1) y1 = p[2 * i + 1];
	}
	for (cx = (int)SDL_floorf(x0); (float)cx < x1; cx++)
		for (cy = (int)SDL_floorf(y0); (float)cy < y1; cy++) {
			float a[64], b[64];
			SDL_Vertex v[32];
			SDL_FRect zelle;
			int idx[96], m, k, ni = 0;
			if (n > 16) return;
			m = UferClip(p, n, a, 0, (float)cx, 1);
			m = UferClip(a, m, b, 0, (float)(cx + 1), -1);
			m = UferClip(b, m, a, 1, (float)cy, 1);
			m = UferClip(a, m, b, 1, (float)(cy + 1), -1);
			if (m < 3) continue;
			/* Eine Stufe laeuft ueber mehrere Kacheln: angeschnitten
			   ist jede, in die gezeichnet wird. */
			{
				UferFeld *f = UferBei(cx, cy);
				if (f) f->angeschnitten = 1;
			}
			/* In der Kachel, wie sie gezeichnet steht: ihre Kanten
			   liegen auf ganzen Pixeln (AusKachel). Mit den
			   ungerundeten Punkten blieb dort, wo ein Schnitt an der
			   unteren oder rechten Kante seiner Kachel endet, eine
			   Pixelzeile der Kachel stehen -- der Rasterer schneidet
			   Eckpunkte ab, und eine Kante bei 328,7 deckt Zeile 328
			   nicht. Ein Strich Erde quer im Wasser, wo die Kachel
			   kein ganzes Pixel misst (Eritra, 2026-10-13). */
			zelle = AusKachel(cx, cy);
			for (k = 0; k < m; k++) {
				v[k].position.x = zelle.x + (b[2 * k] - (float)cx) * zelle.w + vx0;
				v[k].position.y = zelle.y + (b[2 * k + 1] - (float)cy) * zelle.h + vy0;
				v[k].tex_coord.x = b[2 * k] - (float)cx;
				v[k].tex_coord.y = b[2 * k + 1] - (float)cy;
				v[k].color.r = v[k].color.g = v[k].color.b = v[k].color.a = 1.0f;
			}
			for (k = 1; k + 1 < m; k++) {
				idx[ni++] = 0; idx[ni++] = k; idx[ni++] = k + 1;
			}
			GeoZeichnen(r, t, v, m, idx, ni);
		}
}

/* Eckpunkte, an denen eine Stufengerade endet: dort wird nicht gerundet.
   Wo eine gerade Kante in eine Treppe uebergeht, endet die Gerade der
   Stufe an der Ecke der letzten geraden Kachel -- und ein Bogen dort
   liess zwischen sich und der Geraden einen Keil stehen (Eritra). */
static unsigned char *UferEnde;
static int UferEndeN;

static unsigned char *UferEndeBei(float px, float py)
{
	int ix = (int)SDL_floorf(px + 0.5f) - UferVon;
	int iy = (int)SDL_floorf(py + 0.5f) - UferVon;
	if (!UferEnde || ix < 0 || iy < 0 || ix >= UferEndeN || iy >= UferEndeN)
		return NULL;
	return &UferEnde[ix * UferEndeN + iy];
}

static void UferZeichnen(SDL_Renderer *r, int rand,
                         float versatzX, float versatzY)
{
	int x, y, sx, sy, phase;
	if (UferEndeN != UferN + 1) {
		free(UferEnde);
		UferEnde = (unsigned char *)malloc((size_t)(UferN + 1) * (UferN + 1));
		UferEndeN = UferEnde ? UferN + 1 : 0;
	}
	if (UferEnde) memset(UferEnde, 0, (size_t)UferEndeN * UferEndeN);
	/* Erst die Stufen, dann die Rundungen: eine Rundung muss wissen, ob
	   an ihrer Ecke eine Gerade endet. */
	for (phase = 0; phase < 2; phase++)
	for (x = -rand; x <= AusLetzte + rand; x++)
		for (y = -rand; y <= AusLetzte + rand; y++) {
			UferFeld *t = UferBei(x, y);
			int frei[4], k = 0, z;
			if (!t || t->klasse < 0) continue;
			for (sx = -1; sx <= 1; sx += 2)
				for (sy = -1; sy <= 1; sy += 2)
					frei[k++] = !UferGleich(x + sx, y, t->klasse)
					         && !UferGleich(x, y + sy, t->klasse)
					         && !UferGleich(x + sx, y + sy, t->klasse);
			z = frei[0] + frei[1] + frei[2] + frei[3];
			k = 0;
			for (sx = -1; sx <= 1; sx += 2)
				for (sy = -1; sy <= 1; sy += 2) {
					float cx = (float)(x + (sx > 0)), cy = (float)(y + (sy > 0));
					float poly[2 * (UferBogen + 2)];
					int np = 0, stufe = 0, lh = 1, lk = 1, i;
					UferFeld *nb;
					ArtEntry *e;
					Bild tex;
					int bank; unsigned index;
					const SpriteType *sp;
					if (!frei[k++]) continue;
					if (z == 1) {
						int h = 1, v = 1, kl = t->klasse;
						while (h < StufeMax && UferGleich(x - h * sx, y, kl)
						    && !UferGleich(x - h * sx, y + sy, kl))
							h++;
						while (v < StufeMax && UferGleich(x, y - v * sy, kl)
						    && !UferGleich(x + sx, y - v * sy, kl))
							v++;
						if ((h == 1 || v == 1)
						 && UferGleich(x - h * sx, y, kl)
						 && UferGleich(x - h * sx, y + sy, kl)
						 && UferGleich(x, y - v * sy, kl)
						 && UferGleich(x + sx, y - v * sy, kl)) {
							stufe = 1; lh = h; lk = v;
						}
					}
					if (stufe != (phase == 0)) continue;
					nb = UferBei(x + sx, y);
					if (!nb || nb->klasse < 0) continue;
					/* An einer Stufe schneidet nur der niedere Rang. */
					if (stufe && UferRang(t->klasse) > UferRang(nb->klasse)) continue;
					if (stufe) {
						unsigned char *ende;
						poly[np++] = cx; poly[np++] = cy;
						poly[np++] = cx - (float)lh * (float)sx; poly[np++] = cy;
						poly[np++] = cx; poly[np++] = cy - (float)lk * (float)sy;
						if ((ende = UferEndeBei(poly[2], poly[3]))) *ende = 1;
						if ((ende = UferEndeBei(poly[4], poly[5]))) *ende = 1;
					} else {
						unsigned char *ende = UferEndeBei(cx, cy);
						if (ende && *ende) continue;
						/* Viertelkreis um (cx - R*sx, cy - R*sy): weg
						   ist, was ausserhalb liegt. */
						float mx = cx - UferRadius * (float)sx, my = cy - UferRadius * (float)sy;
						poly[np++] = cx; poly[np++] = cy;
						for (i = 0; i <= UferBogen; i++) {
							float w = (float)i / (float)UferBogen * 1.5707963f;
							poly[np++] = mx + UferRadius * (float)sx * SDL_cosf(w);
							poly[np++] = my + UferRadius * (float)sy * SDL_sinf(w);
						}
					}
					/* Eine Ecke ist nur eine Ecke, wenn dieselbe Flaeche
					   um sie herumgeht: beide geraden Nachbarn derselben
					   Klasse. Wo drei Klassen zusammenstossen -- Wiese
					   ueber Wasser links eines Wegs --, rundeten beide
					   Kacheln und fuellten die Ecke mit dem Dritten: erst
					   ein Doppelkeil, dann ein Wegkeil zwischen ihnen
					   (Lew Palm, 2026-10-08 und -09, Eritra). Dort bleibt
					   die Kante gerade. */
					if (!stufe) {
						UferFeld *nv = UferBei(x, y + sy);
						if (!nv || nv->klasse != nb->klasse) continue;
					}
					/* Eine gerechnete Flaeche rundet sich gegen Weiches
					   selbst (Flaechen.c), und eine Ecke wird nie mit
					   einem Stueck ihres Kachelbilds gefuellt -- das
					   stuende als Fremdkoerper neben der gerechneten.
					   Gegen Wasser oder Fels bleibt es beim Ufer. */
					if (nb->flaeche || (t->flaeche && Weich(nb->klasse)))
						continue;
					sp = ArtOfNumber(nb->feld, &bank, &index);
					e = ArtLookup(r, bank, index, sp);
					if (!e) continue;
					if (e->fliesst) WasserImBild = 1;
					tex = e->farbe.t ? e->farbe : e->mono;
					if (e->farbe.t && !t->sichtbar && Verblassen) {
						if (!e->grau.t && e->quelle) e->grau = GrauTexture(r, e->quelle);
						if (e->grau.t) tex = e->grau;
					}
					ZugWasser = e->fliesst;
					UferPolygon(r, tex, poly, np / 2, versatzX, versatzY);
					ZugWasser = 0;
					Zaehlen(SceneUferEcken);
				}
		}
}

/* Zeigt der alte Schirm auf Editorkachel (vx, vy) noch das Feld (xl, yl)?
 *
 * Die Kachelebene malt nach dem alten Schirm, und im Editor liegt ueber
 * dem Level alles Moegliche: ein Dialog, die Blockauswahl, die
 * Musterbearbeitung. Statt jedem davon nachzulaufen, fragt sie die Pixel:
 * steht dort das Bild, das der Editor fuer dieses Feld setzt
 * (KartenSpriteBei) -- oder, wenn das Feld markiert ist, sein Negativ --,
 * dann gehoert die Kachel dem Level, sonst dem alten Schirm. */
static int EditorKachelZeigt(int vx, int vy, unsigned xl, unsigned yl)
{
	const SpriteType *sp = KartenSpriteBei(xl, yl);
	unsigned tx = (unsigned)(Aus.bildX + vx), ty = (unsigned)(Aus.bildY + vy), row;
	int gleich = 1, umgekehrt = 1;
	if (tx >= RasterBreite || ty >= RasterHoehe) return 0;
	for (row = 0; row < 16; row++) {
		uint16_t w = ntohs(GetBildschirmWord((ty * 16 + row) * 40 + tx));
		if (w != (*sp)[row]) gleich = 0;
		if (w != (uint16_t)~(*sp)[row]) umgekehrt = 0;
	}
	if (gleich) return 1;
	return umgekehrt && (SceneEditor.markierung & Level[xl][yl].Spezial);
}

/* Was im Editor auf einem Feld steht: Boden, Gegenstand, Monster -- in
 * der Rangfolge von KartenSpriteBei, dessen oberstes Bild der alte Schirm
 * zeigt. Ein unsichtbares Monster zeigt der Editor auch. Ausserhalb eines
 * nicht zyklischen Levels steht nichts. */
static unsigned EditorCels(int vx, int vy, unsigned *out, unsigned char *z)
{
	unsigned xl, yl, n = 0, mon = 0, geg;
	*z = SichtUnbekannt;
	if (!UntergrundKoord(Aus.weltX + vx, Aus.weltY + vy, &xl, &yl)) return 0;
	if (vx >= 0 && vy >= 0 && vx <= AusLetzte && vy <= AusLetzte
	 && !EditorKachelZeigt(vx, vy, xl, yl))
		return 0;
	out[n++] = Level[xl][yl].Feld;
	if (LevelMonster & Level[xl][yl].Spezial) mon = FindMonster(xl, yl);
	if ((mon || !(LevelMonster & Level[xl][yl].Spezial))
	 && (LevelGegenstand & Level[xl][yl].Spezial)
	 && (geg = FindGegenstand(xl, yl)) != 0)
		out[n++] = GegenSpriteNummer(&Gegenstand[geg]);
	if (mon) out[n++] = 256 + Monster[mon].Typ;
	*z = SichtSichtbar;
	return n;
}

/* Was auf Sichtkachel (vx, vy) des Ausschnitts steht, auch eine Kachel
   ausserhalb (Rand beim Gleiten, Nachbar fuer die Ufer). */
static unsigned AusCels(int vx, int vy, unsigned *cels, unsigned char *z)
{
	if (Aus.editor) return EditorCels(vx, vy, cels, z);
	if (vx < 0 || vy < 0 || vx > AusLetzte || vy > AusLetzte) {
		cels[0] = SceneRandKachel(vx, vy, z);
		return *z == SichtUnbekannt ? 0 : 1;
	}
	return SceneCels((unsigned)vx, (unsigned)vy, cels, MaxSceneCels, z);
}

int SceneEditorZeichnet(void) { return Aus.editor; }

/* Der Editor laesst sein letztes Fenster als reserviert stehen
   (InitGlobal: ScreenReserved = Editor), auch wenn es laengst zu ist.
   Offen ist eins nur, solange seine Maske nicht wartet. */
int SceneEditorFensterOffen(void) { return !EditorMaskeAktiv; }

int SceneEditorKachelEigen(unsigned tx, unsigned ty)
{
	return Aus.editor && tx < SceneEditorSpanne && ty < SceneEditorSpanne
	    && EditorEigen[tx][ty];
}

/* Die Markierung des Editors: wo Kirchner die Kachel umdrehte, ein Rahmen
 * in der Farbe des Modus und ein Hauch derselben Farbe ueber der Kachel.
 * Der Rahmen ist zweifarbig -- aussen dunkel, innen hell --, damit er auf
 * jedem Boden steht, auf Wiese wie auf Wasser. */
static void EditorMarkierungZeichnen(SDL_Renderer *r)
{
	int vx, vy;
	Uint8 mr = 255, mg = 60, mb = 200;              /* Monster */
	float s = Aus.k, d = Aus.k / 16.0f;
	SDL_BlendMode alt;
	if (!SceneEditor.markierung) return;
	if (SceneEditor.markierung & LevelGegenstand) { mr = 255; mg = 210; mb = 0; }
	if (SceneEditor.markierung & LevelParameter)  { mr = 0;   mg = 230; mb = 255; }
	SDL_GetRenderDrawBlendMode(r, &alt);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	for (vx = 0; vx <= AusLetzte; vx++)
		for (vy = 0; vy <= AusLetzte; vy++) {
			unsigned xl, yl;
			SDL_FRect k, rand[4];
			int i;
			if (!EditorEigen[vx][vy]) continue;
			if (!UntergrundKoord(Aus.weltX + vx, Aus.weltY + vy, &xl, &yl)) continue;
			if (!(SceneEditor.markierung & Level[xl][yl].Spezial)) continue;
			k = AusKachel(vx, vy);
			SDL_SetRenderDrawColor(r, mr, mg, mb, 56);
			SDL_RenderFillRect(r, &k);
			for (i = 0; i < 2; i++) {
				float o = (float)i * d;
				rand[0].x = k.x + o; rand[0].y = k.y + o; rand[0].w = s - 2 * o; rand[0].h = d;
				rand[1].x = k.x + o; rand[1].y = k.y + s - o - d; rand[1].w = s - 2 * o; rand[1].h = d;
				rand[2].x = k.x + o; rand[2].y = k.y + o; rand[2].w = d; rand[2].h = s - 2 * o;
				rand[3].x = k.x + s - o - d; rand[3].y = k.y + o; rand[3].w = d; rand[3].h = s - 2 * o;
				if (i == 0) SDL_SetRenderDrawColor(r, 20, 20, 20, 230);
				else SDL_SetRenderDrawColor(r, mr, mg, mb, 255);
				SDL_RenderFillRects(r, rand, 4);
			}
		}
	SDL_SetRenderDrawBlendMode(r, alt);
}

/* Die Vorschau der Infozeile: das gewaehlte Bild auf Papier, in Farbe,
   wo es ein Ersatzbild gibt. Die Umrandung der Infozeile zieht durch
   ihre Kachel und nimmt sie damit aus der Farbebene -- also malt sie
   die Kachelebene selbst. */
static void EditorVorschauZeichnen(SDL_Renderer *r)
{
	float scale = Aus.k / 16.0f;   /* der Editor zeichnet im alten Schirm */
	int bank; unsigned index;
	const SpriteType *sp;
	ArtEntry *e;
	SDL_FRect k;
	if (SceneEditor.vorschau < 0) return;
	if (FensterOffen(NULL, NULL, NULL, NULL) && SceneEditorFensterOffen()) return;
	sp = ArtOfNumber((unsigned)SceneEditor.vorschau, &bank, &index);
	e = ArtLookup(r, bank, index, sp);
	if (!e) return;
	/* Einen Punkt eingerueckt: oben und unten laeuft die Umrandung der
	   Infozeile durch die Kachel, und die bleibt stehen. */
	k.x = (float)(SceneEditor.vorschauX * 16 + 1) * scale;
	k.y = (float)(SceneEditor.vorschauY * 16 + 1) * scale;
	k.w = k.h = 14.0f * scale;
	if (e->farbe.t) {
		SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
		SDL_RenderFillRect(r, &k);
		TexZeichnen(r, e->farbe, NULL, &k);
	} else
		TexZeichnen(r, e->mono, NULL, &k);
	Zaehlen(LastQuads);
}

/* Die Welt zeichnen, an die Geometrie in Aus. Was je Bild einmal
 * geschieht, hat SceneRenderWorld davor getan; ein zweiter Aufruf im
 * selben Bild (Wiederholt) zeichnet nur noch. */
static float BildGleitRest;
static int BildGleitDx, BildGleitDy;

/* Kirchners Grafik (F1, o): was der alte Schirm an dieser Stelle zeigte,
 * in der Aufloesung des Fensters. Dieselbe Regel wie SetNewSprite --
 * das oberste Bild, wenn der Spieler die Kachel sieht, sonst die
 * Unbekannt-Kachel, auch fuer das Erinnerte --, schwarz auf weiss, ohne
 * Licht, Ersatzbild, Ufer und Gleiten. Bis 2026-10-11 schaltete F1 die
 * Kachelebene ab und die Welt kam aus dem alten Schirm: ein breites
 * Fenster zeigte dann dessen 23 x 23, und ein Fenster stand an seinem
 * alten Platz mitten in der Welt (PLAN-UI L5). */
/* Das Negativ eines Mono-Bilds: so steht eine umgedrehte Kachel da
   (InvertSicht, BlinkeFeld). */
static Bild MonoNegativ(SDL_Renderer *r, ArtEntry *e)
{
	if (!e->monoNeg.t) {
		SpriteType s;
		unsigned i;
		memcpy(s, e->bytes, sizeof s);
		for (i = 0; i < 16; i++) s[i] = (uint16_t)~s[i];
		e->monoNeg = MonoTexture(r, (const SpriteType *)&s);
	}
	return e->monoNeg;
}

/* Die Kachel, wie der alte Schirm sie zeigte, umgedreht, wenn das Modell
   es sagt (SichtUmgedrehtAm). Dieselbe Regel wie SetNewSprite. */
static void KirchnerKachel(SDL_Renderer *r, int ivx, int ivy, SDL_FRect dst)
{
	unsigned cels[MaxSceneCels], n, nummer, index;
	unsigned char zustand;
	int bank;
	const SpriteType *sp;
	ArtEntry *e;
	Bild t;
	n = AusCels(ivx, ivy, cels, &zustand);
	nummer = (zustand == SichtSichtbar && n) ? cels[n - 1] : 513;
	sp = ArtOfNumber(nummer, &bank, &index);
	e = ArtLookup(r, bank, index, sp);
	if (!e || !e->mono.t) return;
	t = SichtUmgedrehtAm((unsigned)ivx, (unsigned)ivy) ? MonoNegativ(r, e) : e->mono;
	if (!t.t) return;
	TexZeichnen(r, t, NULL, &dst);
	Zaehlen(LastQuads);
}

/* Die Schadenszahlen (Global.h), zuletzt und in voller Helligkeit: sie
 * sind Rueckmeldung, nicht Welt, und muessen auch in einer finsteren
 * Hoehle zu lesen sein. Wie in heutigen Rollenspielen springt eine Zahl
 * kurz gross auf, steigt ueber ihrer Kachel und blendet in der zweiten
 * Haelfte aus; ein dunkler Rand haelt sie auf jedem Boden lesbar. Sie
 * haengt an der Kachel, also gleitet sie mit der Welt. */
static unsigned long ZahlenGezeichnet;

unsigned long SceneSchadenszahlen(void) { return ZahlenGezeichnet; }

static void SchadenszahlenZeichnen(SDL_Renderer *r, float versatzX,
                                   float versatzY)
{
	unsigned i;
	for (i = 0; i < SchadenszahlMax; i++) {
		unsigned lx, ly, wert, stapel, vx, vy, n;
		ZahlArt art;
		float alter, groesse, zh, auf, x, y, rand, fett;
		unsigned char fr, fg, fb, alpha;
		char text[12];
		SDL_FRect k;
		int ox, oy;
		if (!SchadenszahlLesen(i, &lx, &ly, &wert, &art, &alter, &stapel))
			continue;
		BewegtImBild = 1;
		if (!LevelSichtUmrechnung(lx, ly, &vx, &vy)) continue;
		switch (art) {
		case ZahlKritisch:         fr = 255; fg = 196; fb =  40; groesse = 0.98f; break;
		case ZahlMagie:            fr = 196; fg = 140; fb = 255; groesse = 0.74f; break;
		case ZahlErlitten:         fr = 255; fg =  70; fb =  52; groesse = 0.74f; break;
		case ZahlErlittenKritisch: fr = 255; fg =  40; fb =  28; groesse = 0.98f; break;
		case ZahlAbgewehrt:        fr = 140; fg = 182; fb = 222; groesse = 0.64f; break;
		case ZahlDaneben:          fr = 165; fg = 165; fb = 165; groesse = 0.56f; break;
		default:                   fr = 255; fg = 255; fb = 255; groesse = 0.74f; break;
		}
		/* Aufspringen: in den ersten 15 % von 135 % auf die Groesse. */
		if (alter < 0.15f) groesse *= 1.0f + 0.35f * (1.0f - alter / 0.15f);
		zh = groesse * Aus.k;
		/* Aufsteigen, schnell und dann langsamer. */
		auf = (0.15f + 0.55f * (1.0f - (1.0f - alter) * (1.0f - alter))
		       + 0.32f * (float)stapel) * Aus.k;
		alpha = alter < 0.55f ? 255
		      : (unsigned char)(255.0f * (1.0f - (alter - 0.55f) / 0.45f));
		SDL_snprintf(text, sizeof text, "%u", wert);
		n = (unsigned)SDL_strlen(text);
		k = AusKachel((int)vx, (int)vy);
		x = k.x + versatzX + (k.w - (float)n * zh / 2.0f) / 2.0f;
		y = k.y + versatzY + (k.h - zh) / 2.0f - auf;
		/* Fett: die Fuellung zweimal, um einen Strich versetzt, und der
		   Rand rundherum um die fette Form. */
		rand = zh / 11.0f;
		if (rand < 1.0f) rand = 1.0f;
		fett = zh / 22.0f;
		if (fett < 1.0f) fett = 1.0f;
		for (ox = -2; ox <= 2; ox++)
			for (oy = -2; oy <= 2; oy++)
				if ((ox || oy) && ox * ox + oy * oy <= 5)
					SchriftSetzenAlpha(r, x + (float)ox * rand * 0.5f,
					                   y + (float)oy * rand * 0.5f, zh,
					                   text, n, 18, 12, 8,
					                   (unsigned char)(alpha * 0.8f));
		for (ox = 0; ox <= 1; ox++)
			SchriftSetzenAlpha(r, x + (float)ox * fett - fett / 2.0f, y, zh,
			                   text, n, fr, fg, fb, alpha);
		ZahlenGezeichnet++;
	}
}

/* Ein neuer Level taucht aus dem Schwarz auf (PLAN-UI, "Uebergaenge beim
 * Levelwechsel", 2026-10-20). Der Wechsel wird hier erkannt, an der
 * Levelnummer, die gezeichnet wird, und nicht dort gemeldet, wo er
 * geschieht: Treppe, Teleport, Dialog, Laden und Wiederbelebung wechseln
 * den Level, und eine Meldung, die einer vergisst, waere ein Level ohne
 * Uebergang. Nur Aufblenden, kein Abblenden davor: das muesste das Laden
 * aufhalten, und das Spiel ist keine Darstellung. Auf SceneUhr, mit eigener
 * Frist fuer den Bildtakt (Pitfall 70). */
static int UebergangLevel = -1;
static unsigned long UebergangVon, UebergangZaehler;
static int UebergangLaeuft;

unsigned long SceneUebergaenge(void) { return UebergangZaehler; }

static void UebergangZeichnen(SDL_Renderer *r)
{
	unsigned long jetzt;
	float t;
	SDL_FRect f;
	if ((int)Spieler.LevelNumber != UebergangLevel) {
		UebergangLevel = (int)Spieler.LevelNumber;
		UebergangLaeuft = 0;
		if (SceneUebergang) {
			UebergangVon = SceneUhr();
			UebergangLaeuft = 1;
			UebergangZaehler++;
			AnimationBis((unsigned long)SDL_GetTicks() + SceneUebergangMs);
		}
	}
	if (!UebergangLaeuft || !SceneUebergang) { UebergangLaeuft = 0; return; }
	jetzt = SceneUhr();
	if (jetzt >= UebergangVon + SceneUebergangMs) { UebergangLaeuft = 0; return; }
	t = (float)(jetzt - UebergangVon) / (float)SceneUebergangMs;
	t = t * t * (3.0f - 2.0f * t);
	BewegtImBild = 1;
	f.x = (float)Aus.welt.x; f.y = (float)Aus.welt.y;
	f.w = (float)Aus.welt.w; f.h = (float)Aus.welt.h;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, 0, 0, 0, (Uint8)(255.0f * (1.0f - t) + 0.5f));
	SDL_RenderFillRect(r, &f);
}

static void KirchnerWeltZeichnen(SDL_Renderer *r)
{
	int ivx, ivy, x0, x1, y0, y1;
	AusSichtbar(0, &x0, &x1, &y0, &y1);
	for (ivx = x0; ivx <= x1; ivx++)
		for (ivy = y0; ivy <= y1; ivy++)
			KirchnerKachel(r, ivx, ivy, AusKachel(ivx, ivy));
}

/* Unter der neuen Grafik steht eine umgedrehte Kachel als Negativ ihres
   Originalbilds ueber allem, unbeleuchtet -- so kam sie bis 2026-10-11
   aus dem alten Schirm, nur dort, wo der eine Kachel hatte. Waehrend
   eines Treffers malt die Kachelebene statt dessen den Blitz. */
static void UmgedrehteZeichnen(SDL_Renderer *r)
{
	int ivx, ivy, x0, x1, y0, y1;
	AusSichtbar(0, &x0, &x1, &y0, &y1);
	for (ivx = x0; ivx <= x1; ivx++)
		for (ivy = y0; ivy <= y1; ivy++) {
			if (!SichtUmgedrehtAm((unsigned)ivx, (unsigned)ivy)) continue;
			if (TrefferBlitzRest((unsigned)ivx, (unsigned)ivy) > 0.0f) continue;
			if (SichtBlinktAm((unsigned)ivx, (unsigned)ivy)) continue;
			KirchnerKachel(r, ivx, ivy, AusKachel(ivx, ivy));
		}
}

/* Eine gefundene Falle (FalleMerken, Global.c) traegt ein Warnzeichen
   oben rechts in ihrer Kachel (Lew Palm, 2026-10-26: eine Markierung der
   Oberflaeche, nicht ein Bild der Welt -- das passte nicht in jedes
   Genre). Nur wo der Held das Feld sieht oder erinnert, erinnert blasser,
   unbeleuchtet wie die Oberflaeche; nicht unter Kirchners Grafik. Es
   gleitet mit der Welt und steht in ihrem Speicher: der Schluessel fragt
   dasselbe (WeltSchluessel). */
unsigned long SceneFallenMarken;
static void FallenZeichnen(SDL_Renderer *r, float versatzX, float versatzY)
{
	int ivx, ivy, x0, x1, y0, y1;
	SDL_Texture *t;
	if (!NeueGrafik || Aus.editor) return;
	t = AnzeigeFallenSymbol(r);
	if (!t) return;
	AusSichtbar(1, &x0, &x1, &y0, &y1);
	for (ivx = x0; ivx <= x1; ivx++)
		for (ivy = y0; ivy <= y1; ivy++) {
			unsigned cels[MaxSceneCels];
			unsigned char z;
			SDL_FRect k, d;
			float g, rand;
			if (ivx < 0 || ivy < 0) continue;
			if (!SichtFalleGezeigt((unsigned)ivx, (unsigned)ivy)) continue;
			(void)SceneCels((unsigned)ivx, (unsigned)ivy, cels,
			                MaxSceneCels, &z);
			k = AusKachel(ivx, ivy);
			g = SDL_roundf(k.w * 0.42f);
			rand = SDL_roundf(k.w * 0.04f);
			d.x = k.x + versatzX + k.w - g - rand;
			d.y = k.y + versatzY + rand;
			d.w = d.h = g;
			SDL_SetTextureAlphaMod(t, z == SichtSichtbar ? 255 : 140);
			SDL_RenderTexture(r, t, NULL, &d);
			Zaehlen(SceneFallenMarken);
		}
	SDL_SetTextureAlphaMod(t, 255);
}

/* Die Kachel unter der Maus. Sie gehoert nicht zur Welt, sondern zum
   Zeiger, und steht deshalb auch nicht im Zwischenspeicher der Welt. */
static int OhneMaus;
static void MausKachelZeichnen(SDL_Renderer *r)
{
	SDL_FRect h;
	SDL_BlendMode alt;
	if (MausVX < 0 || Aus.editor || !MausZeigt) return;
	h = AusKachel(MausVX, MausVY);
	SDL_GetRenderDrawBlendMode(r, &alt);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, 255, 255, 255, 44);
	SDL_RenderFillRect(r, &h);
	SDL_SetRenderDrawBlendMode(r, alt);
}

/* Beim Ablegen die Felder, die das Ding nehmen (WahlFeldFrei, Lew Palm,
   2026-10-24): warm getoent und umrandet, ueber allem in der Welt und wie
   die Mauskachel nicht im Zwischenspeicher -- die Wahl wechselt, ohne
   dass sich die Welt aendert. Unter Kirchners Grafik nur umrandet. */
unsigned long SceneWahlMarken;
static void WahlFelderZeichnen(SDL_Renderer *r)
{
	int vx, vy;
	SDL_BlendMode alt;
	if (Aus.editor || WahlArt() != WahlAblegen) return;
	SDL_GetRenderDrawBlendMode(r, &alt);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	for (vy = (int)MaxSichtweite - 1; vy <= (int)MaxSichtweite + 1; vy++)
		for (vx = (int)MaxSichtweite - 1; vx <= (int)MaxSichtweite + 1; vx++) {
			SDL_FRect h, s;
			float d;
			if (!WahlFeldFrei(vx, vy)) continue;
			h = AusKachel(vx, vy);
			d = h.w * 0.08f < 1.0f ? 1.0f : SDL_floorf(h.w * 0.08f);
			if (NeueGrafik) {
				SDL_SetRenderDrawColor(r, 255, 214, 120, 120);
				SDL_RenderFillRect(r, &h);
				SDL_SetRenderDrawColor(r, 255, 200, 90, 255);
			} else
				SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
			s = h; s.h = d; SDL_RenderFillRect(r, &s);
			s.y = h.y + h.h - d; SDL_RenderFillRect(r, &s);
			s = h; s.w = d; SDL_RenderFillRect(r, &s);
			s.x = h.x + h.w - d; SDL_RenderFillRect(r, &s);
			SceneWahlMarken++;
		}
	SDL_SetRenderDrawBlendMode(r, alt);
}

/* Der Zielmodus (ZielWaehlen, Spieler.c): das Kreuz als vier
   Eckwinkel ueber der Kachel und auf jedem Ziel mit Nummer ein kleines
   Schild oben links. Wie die Ablegefelder ueber allem und nicht im
   Zwischenspeicher der Welt; unter Kirchners Grafik schwarz. */
unsigned long SceneZielMarken;
static void ZielZeichnen(SDL_Renderer *r)
{
	unsigned i;
	SDL_BlendMode alt;
	if (Aus.editor || !ZielBild.aktiv) return;
	SDL_GetRenderDrawBlendMode(r, &alt);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	{
		SDL_FRect h = AusKachel(ZielBild.kx, ZielBild.ky), s;
		float d = h.w * 0.09f < 2.0f ? 2.0f : SDL_floorf(h.w * 0.09f);
		float l = h.w * 0.34f;
		int ecke;
		if (NeueGrafik) {
			SDL_SetRenderDrawColor(r, 255, 236, 170, 46);
			SDL_RenderFillRect(r, &h);
			SDL_SetRenderDrawColor(r, 255, 210, 80, 255);
		} else
			SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
		for (ecke = 0; ecke < 4; ecke++) {
			float x = ecke & 1 ? h.x + h.w - l : h.x;
			float y = ecke & 2 ? h.y + h.h - d : h.y;
			s.x = x; s.y = y; s.w = l; s.h = d; SDL_RenderFillRect(r, &s);
			s.x = ecke & 1 ? h.x + h.w - d : h.x;
			s.y = ecke & 2 ? h.y + h.h - l : h.y;
			s.w = d; s.h = l; SDL_RenderFillRect(r, &s);
		}
	}
	for (i = 0; i < ZielBild.n; i++) {
		SDL_FRect h = AusKachel(ZielBild.vx[i], ZielBild.vy[i]), s;
		char t[2];
		/* Gross genug zum Lesen, auch bei kleinen Kacheln, und ueber
		   die Ecke hinaus, damit es die Figur wenig deckt. */
		float g = h.w * 0.5f < 14.0f ? 14.0f : h.w * 0.5f;
		float rd = g * 0.08f < 1.0f ? 1.0f : g * 0.08f;
		int ox;
		t[0] = (char)('1' + i); t[1] = 0;
		s.x = h.x - g * 0.25f; s.y = h.y - g * 0.25f; s.w = g; s.h = g;
		if (NeueGrafik) {
			SDL_SetRenderDrawColor(r, 255, 210, 80, 255);
			SDL_RenderFillRect(r, &s);
			s.x += rd; s.y += rd; s.w -= 2 * rd; s.h -= 2 * rd;
			SDL_SetRenderDrawColor(r, 28, 22, 16, 235);
		} else
			SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
		SDL_RenderFillRect(r, &s);
		for (ox = 0; ox <= 1; ox++)   /* fett: zweimal, versetzt */
			SchriftSetzenAlpha(r, s.x + s.w * 0.25f + (float)ox * rd * 0.6f,
			                   s.y - s.h * 0.02f, s.h * 0.95f,
			                   t, 1, 255, 236, 180, 255);
		SceneZielMarken++;
	}
	SDL_SetRenderDrawBlendMode(r, alt);
}

static void WeltZeichnen(SDL_Renderer *r)
{
	int ivx, ivy, rand = 0, durchgang, sx0, sx1, sy0, sy1;
	float versatzX = 0.0f, versatzY = 0.0f;
	float gleitRest = 0.0f;
	int gleitDx = 0, gleitDy = 0;

	{
		/* Waehrend des Gleitens wird um bis zu eine Kachel weiter
		   gezeichnet, und der Rand wird abgeschnitten: sonst liefe
		   die Welt in den Rahmen und ins HUD. Der Stand des Gleitens
		   gilt fuer das ganze Bild -- der zweite Durchlauf fragt die
		   Uhr nicht noch einmal. */
		int rdx, rdy;
		float rest;
		if (!Wiederholt) {
			BildGleitRest = Aus.editor ? 0.0f : SlideRest(&BildGleitDx, &BildGleitDy);
			if (Aus.editor) BildGleitDx = BildGleitDy = 0;
		}
		rest = BildGleitRest; rdx = BildGleitDx; rdy = BildGleitDy;
		gleitRest = rest; gleitDx = rdx; gleitDy = rdy;
		/* Auf ganze Pixel, zur Null hin: dazwischen wuerde jede Textur
		   zwischen zwei Punkten abgetastet, und Pixelgrafik verschwimmt
		   beim Gleiten -- und unter einem Pixel Restweg steht die Welt
		   schon dort, wo sie ankommt. Bei einer Kachel von 48 Punkten
		   in 90 ms ist ein Pixel je zwei Millisekunden ohnehin feiner,
		   als ein Bild kommt. */
		versatzX = SDL_truncf(rest * rdx * Aus.k);
		versatzY = SDL_truncf(rest * rdy * Aus.k);
		rand = (rest != 0.0f) ? 1 : 0;
		if (rand) BewegtImBild = 1;
		/* Das Verblassen fragt den Sichtanteil schon beim Zeichnen
		   der Kacheln, vor der Lichtkarte -- also braucht es das
		   Raster des vorigen Felds jetzt und nicht erst dort. */
		Verblassen = SceneRenderLicht && RasterSpan && !Aus.editor
		          && SceneErinnerung >= ErinnerungVerblasst;
		FarbRest = !Aus.editor && SichtVorherGueltig(NULL, NULL) ? rest : 0.0f;
		FarbDx = rdx; FarbDy = rdy;
		if (Verblassen && FarbRest > 0.0f) RasterFuellen(1);
		if (!Wiederholt) {
			LetzterVersatzX = versatzX;
			LetzterVersatzY = versatzY;
		}
		/* Nichts ueber die Weltflaeche hinaus, immer. Im Editor stehen
		   rechts und unten die Rollpfeile, im Fenster daneben die
		   Anzeige. Bis 2026-10-17 nur beim Gleiten: in Ruhe malte die
		   Welt ueber ihren Rand, die Anzeige deckte es zu -- Fuellung
		   umsonst, und der Weltspeicher, der beschnitten zusammensetzt,
		   rundete die angeschnittene Randkachel im Software-Renderer
		   anders als frisch gezeichnet (Eritra, nach der Karte). */
		SDL_SetRenderClipRect(r, &Aus.welt);
	}
	if (!NeueGrafik && !Aus.editor) {
		KirchnerWeltZeichnen(r);
		/* Kein Aufblenden unter Kirchners Grafik -- aber der Level ist
		   gesehen, sonst blendete das Zurueckschalten auf. */
		UebergangLevel = (int)Spieler.LevelNumber;
		UebergangLaeuft = 0;
		SDL_SetRenderClipRect(r, NULL);
		return;
	}
	/* Vier Durchgaenge, und die Reihenfolge ist die ganze Regel:
	 *
	 *   1. die bekannten Kacheln ohne ihre Figuren,
	 *   2. die Figuren -- Monster und der Spieler,
	 *   3. die Lichtkarte darueber multipliziert,
	 *   4. die Unbekannt-Kacheln obendrauf.
	 *
	 * Der letzte Durchgang ist der Grund, warum der Eckwert eine
	 * unbekannte Kachel als "nicht sichtbar" zaehlen darf: der
	 * *sichtbare* Nachbar blendet dadurch weich aus, waehrend die
	 * Markierung selbst unberuehrt bleibt. Vertauscht man die
	 * Reihenfolge, verschwindet sie -- das hat der Kachelrenderer bei
	 * seinem ersten Anlauf schon einmal getan.
	 *
	 * Die Figuren haben einen eigenen Durchgang, seit ein Monster
	 * zwischen zwei Kacheln stehen kann: es ragt dann in die
	 * Nachbarkachel hinein, und die wuerde es im selben Durchgang mit
	 * ihrem Boden uebermalen. Ihr Durchgang liegt *vor* der
	 * Lichtkarte, nicht danach -- sonst stuende ein Monster in einer
	 * finsteren Ecke in voller Helligkeit da. Im Stillstand aendert
	 * die Trennung nichts: dort liegt jede Figur genau auf ihrer
	 * Kachel und ueberlappt nichts. */
	/* Seit den Ufern (2026-10-08) ist der erste Durchgang geteilt: erst
	   die Boeden aller Kacheln, dann die Ufer, dann alles darueber --
	   sonst uebermalte eine spaeter gezeichnete Nachbarkachel eine
	   Uferecke, und ein Busch am Ufer stuende unter dem Wasser. */
	AusSichtbar(rand + 1, &sx0, &sx1, &sy0, &sy1);
	if (sx0 < -rand) sx0 = -rand;
	if (sy0 < -rand) sy0 = -rand;
	if (sx1 > AusLetzte + rand) sx1 = AusLetzte + rand;
	if (sy1 > AusLetzte + rand) sy1 = AusLetzte + rand;
	for (durchgang = 0; durchgang < 4; durchgang++) {
	if (durchgang == 1) {
		UferRasterFuellen(rand);
		UferZeichnen(r, rand, versatzX, versatzY);
	}
	if (durchgang == 3 && Aus.editor) {
		/* Im Editor ist alles hell und alles bekannt: kein Licht,
		   keine Unbekannt-Kacheln -- statt dessen die Markierung. */
		EditorMarkierungZeichnen(r);
		break;
	}
	if (durchgang == 3) {
		LichtkarteZeichnen(r, versatzX, versatzY,
		                   gleitRest, gleitDx, gleitDy);
		/* Nach dem Licht, vor den Unbekannt-Markierungen: die
		   bleiben, was sie sind, auch wo ein Schein hineinreicht. */
		LampenScheineZeichnen(r, versatzX, versatzY);
	}
	for (ivx = sx0; ivx <= sx1; ivx++) {
		for (ivy = sy0; ivy <= sy1; ivy++) {
			unsigned cels[MaxSceneCels], n, i;
			unsigned char zustand;
			SDL_FRect dst;
			unsigned vx = (unsigned)ivx, vy = (unsigned)ivy;
			int unbekannt;
			Stueck *fl, *ueber;
			SDL_FRect fsrc, usrc;

			n = AusCels(ivx, ivy, cels, &zustand);
			unbekannt = (zustand == SichtUnbekannt || n == 0);
			/* Im Editor zeichnet die Kachelebene nur, was der alte
			   Schirm dort auch zeigt; alles andere bleibt ihm. */
			if (Aus.editor && unbekannt) continue;
			if (Aus.editor && ivx >= 0 && ivy >= 0
			 && ivx <= AusLetzte && ivy <= AusLetzte)
				EditorEigen[ivx][ivy] = 1;
			/* Durchgang 0 und 1 zeigen dieselben Kacheln --
			   einmal ohne, einmal nur die Figuren. */
			if (unbekannt != (durchgang == 3))
				continue;

			dst = AusKachel(ivx, ivy);
			dst.x += versatzX;
			dst.y += versatzY;

			if (unbekannt) {
				/* Schwarz, in jedem Spiel (Lew Palm, 2026-10-11).
				   Das Original nimmt Bild 1 der Systembank des
				   Spiels, und in Das Grab von Manuleos traegt das
				   einen weissen Strich; Kirchners Grafik zeigt es
				   weiter (KirchnerKachel). */
				SDL_BlendMode bm;
				SDL_GetRenderDrawBlendMode(r, &bm);
				SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
				SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
				SDL_RenderFillRect(r, &dst);
				SDL_SetRenderDrawBlendMode(r, bm);
				Zaehlen(LastQuads);
				continue;
			}
			/* Gehoert der Boden dieses Felds zu einer gerechneten
			   Flaeche, kommt er aus ihrem Stueck. */
			fl = durchgang <= 1
			   ? FlaecheAm(Aus.weltX + ivx, Aus.weltY + ivy, &fsrc)
			   : NULL;
			ueber = durchgang == 0 && !fl
			      ? FlaecheUeberlaufAm(Aus.weltX + ivx, Aus.weltY + ivy, &usrc)
			      : NULL;
			for (i = 0; i < n; i++) {
				int bank; unsigned index;
				const SpriteType *sp;
				SDL_FRect ziel = dst;
				/* Eine Figur traegt 256 + Typ; alles
				   darunter ist Boden oder Gegenstand. Und
				   der Spieler zu Fuss ist ein Systemsprite
				   (512 + Sprite), aber ebenfalls eine Figur:
				   die letzte Lage seiner Kachel. Ohne das
				   wird er nie gestossen gezeichnet. */
				int figur = (cels[i] >= 256 && cels[i] < 512)
				         || (!Aus.editor
				             && vx == MaxSichtweite && vy == MaxSichtweite
				             && i == n - 1 && i > 0);
				if (figur != (durchgang == 2)) continue;
				/* Durchgang 0 zeichnet nur den Boden (Lage 0,
				   bei einem Objektfeld den Boden der Nachbarn),
				   Durchgang 1 alles andere ausser den Figuren. */
				if (durchgang == 0 && i != 0) continue;
				if (figur && !Aus.editor)
					FigurVersatz(vx, vy, &ziel);
				sp = ArtOfNumber(cels[i], &bank, &index);
				{
					/* Die unterste Lage eines Objektfelds:
					   erst der Boden der Nachbarn, dann das
					   Objekt darauf, ohne eigenen Grund. */
					unsigned boden;
					int grund = i == 0, objekt = 0;
					float bei[2];
					bei[0] = (float)ivx; bei[1] = (float)ivy;
					if (i == 0 && cels[0] < 256
					 && UntergrundVon(Aus.weltX + ivx, Aus.weltY + ivy,
					                  cels[0], &boden)) {
						objekt = 1;
						grund = 0;
						if (durchgang == 0) {
							int bb; unsigned bi;
							const SpriteType *bs = ArtOfNumber(boden, &bb, &bi);
							BodenZeichnen(r, ArtLookup(r, bb, bi, bs),
							              &ziel, bei, fl, &fsrc, ueber, &usrc);
							Zaehlen(LastQuads);
							continue;
						}
					}
					/* Ein gewoehnlicher Boden steht schon da. */
					if (!(durchgang == 1 && i == 0 && !objekt)) {
						ArtEntry *e = NULL;
						int getarnt = 0;
						/* Ein Monster mit eigenem Bild nach Namen
						   (monster.tsv) -- das getarnte wirft keinen
						   Schatten, der verriete es. */
						if (figur && cels[i] >= 256 && cels[i] < 512 && !Aus.editor) {
							const ColorSpriteEntry *me =
								MonsterBildAm(Aus.weltX + ivx, Aus.weltY + ivy, &getarnt);
							if (me) e = MonsterArtVon(r, me, sp);
						}
						if (!e) e = ArtLookup(r, bank, index, sp);
						/* Nur unter einer freigestellten Figur: ein
						   Mono-Bild hat seinen Boden noch mitgemalt. */
						if (figur && e && e->farbe.t && !getarnt) FigurSchatten(r, &ziel);
						if (durchgang == 0)
							BodenZeichnen(r, e, &ziel, bei, fl, &fsrc, ueber, &usrc);
						else
							DrawArtLage(r, e, &ziel, grund, bei);
					}
					/* Ueber dem Boden und dem Objekt darauf, unter
					   allem, was dort liegt: Baeume und Unterholz
					   der Flaeche. Ein Gegenstand bleibt sichtbar. */
					if (durchgang == 1 && i == 0 && fl && fl->stempel)
						FlaecheZeichnen(r, fl->stempel, fl->stempelGrau,
						                &fsrc, &ziel, bei, StueckDeckung(fl));
					if (durchgang == 1 && i == 0 && !objekt) continue;
				}
				Zaehlen(LastQuads);
			}
		}
	}
	}
	if (!Aus.editor) UmgedrehteZeichnen(r);
	FallenZeichnen(r, versatzX, versatzY);
	if (!Aus.editor) {
		/* Eine Zahl ueber der obersten Reihe ragt nicht in den Kopf. */
		PartikelZeichnen(r, versatzX, versatzY);
		SchadenszahlenZeichnen(r, versatzX, versatzY);
		UebergangZeichnen(r);
	}
	/* Die Kachel unter der Maus, zuletzt und ohne Versatz.
	 *
	 * Ohne Versatz, weil der Zeiger auf dem *Schirm* steht und nicht
	 * in der Welt: waehrend eines Schritts wandert die Welt unter ihm
	 * durch, die hervorgehobene Kachel bleibt, wo er ist. */
	if (!OhneMaus) {
		MausKachelZeichnen(r);
		WahlFelderZeichnen(r);
		ZielZeichnen(r);
	}

	SDL_SetRenderClipRect(r, NULL);
	if (Aus.editor) EditorVorschauZeichnen(r);
}

/* Ein Bild beginnt (System.c, ComposeFrame): was je Bild einmal geschieht,
   steht noch aus. */
static int BildVorbereitet;
void SceneBildBeginn(void) { BildVorbereitet = 0; }

/* Den Ausschnitt fuer dieses Bild: Editor oder Spielansicht. 0, wenn keine
   Welt zu zeichnen ist. */
static int AusschnittSetzen(void)
{
	/* Nur wenn das Spielfeld auch das ist, was auf dem Schirm steht.
	   Der Kachel-Renderer malt nach der Mono-Fläche und würde sonst ein
	   Dialogfenster, das Launcher-Menü oder die Charaktermaske
	   übermalen -- und die Maske zeichnet an Screen.c vorbei, ist also
	   nicht am reservierten Schirm zu erkennen (Pitfall 26). */
	if (SceneEditor.an && !WorldIsVisible()) {
		/* Unter Kirchners Grafik ist der Editor der alte
		   schwarz-weisse, aus dem alten Schirm. */
		if (!NeueGrafik) { Aus.editor = 0; return 0; }
		Aus.spanne = SceneEditorSpanne;
		Aus.bildX = Aus.bildY = 0;
		Aus.weltX = (int)SceneEditor.weltX;
		Aus.weltY = (int)SceneEditor.weltY;
		Aus.editor = 1;
		return 1;
	}
	Aus.editor = 0;
	if (!WorldIsVisible()) return 0;
	Aus.spanne = (int)MaxSichtmal2 + 1;
	Aus.bildX = Aus.bildY = 1;
	Aus.weltX = (int)Spieler.x - (int)MaxSichtweite;
	Aus.weltY = (int)Spieler.y - (int)MaxSichtweite;
	return 1;
}

/* Was je Bild einmal geschieht, vor dem ersten Durchlauf, der zeichnet --
   ob er in den alten Schirm geht oder ins Fenster. */
static void BildVorbereiten(SDL_Renderer *r)
{
	LastQuads = 0;
	memset(EditorEigen, 0, sizeof EditorEigen);
	/* Das Wasser auf den Stand der Uhr, bevor eine Kachel es zeichnet --
	   und danach sagen, ob welches zu sehen war: dann haelt die
	   Wartschleife den Takt, sonst schlaeft sie (Pitfall 16). */
	WasserImBild = 0;
	BewegtImBild = 0;
	WasserFliessenLassen(r);
	/* Was ein Gebuesch fuer einen Boden hat, gilt fuer dieses Bild. */
	if (++UgBildNr == 0) UgBildNr = 1;
	/* Welche Stuecke gerechneter Flaeche dieses Bild braucht. */
	FlaechenVorbereiten(r);
	/* Welche unbekannten Kacheln die weiche Kante anschneidet -- einmal
	   je Bild, vor dem ersten Durchgang, der sie schon zeichnet. Ohne
	   Licht gibt es keine weiche Kante: dann bleibt alles, wie der
	   Mono-Pfad es zeigt. */
	if (SceneRenderLicht && !Aus.editor) KanteVorbereiten();
	BildVorbereitet = 1;
}

void SceneRenderWorld(struct SDL_Renderer *rr, unsigned scale)
{
	SDL_Renderer *r = (SDL_Renderer *)rr;

	LastQuads = 0;
	if (!SceneRenderEnabled || !r || scale == 0) return;
	/* Neu geladene Ersatzbilder gelten ab diesem Bild: ein Eintrag haelt
	   fest, ob es fuer sein Bild ein Ersatzbild gab, und das kann sich
	   mit dem Satz geaendert haben. Am Anfang des Bildes, nicht mittendrin
	   -- eine schon gezeichnete Textur darf nicht verschwinden. */
	if (ArtGeneration != ColorSpriteGeneration) {
		SceneRenderFree();
		ArtGeneration = ColorSpriteGeneration;
	}
	if (!AusschnittSetzen()) { AnimationWasser(0); return; }
	/* Im alten Schirm: Sichtkachel v auf Schirmkachel v + bild. */
	Aus.k = 16.0f * (float)scale;
	Aus.ox = (float)Aus.bildX * Aus.k;
	Aus.oy = (float)Aus.bildY * Aus.k;
	Aus.welt.x = Aus.editor ? 0 : (int)(16 * scale);
	Aus.welt.y = Aus.editor ? 0 : (int)(16 * scale);
	Aus.welt.w = Aus.welt.h = (int)((unsigned)Aus.spanne * 16 * scale);
	/* Wer den alten Schirm direkt zeichnet, zaehlt -- auch ein zweites
	   Mal in einem Bild, wie es die Tests tun. */
	Wiederholt = 0;
	BildVorbereiten(r);
	WeltZeichnen(r);
	/* Solange ein Faden an einer Flaeche rechnet, haelt die Wartschleife
	   den Takt -- sonst kaeme sein Ergebnis erst mit der naechsten Taste
	   auf den Schirm. */
	AnimationWasser(WasserImBild || SceneFlaechenAusstehend());
}

/* Der Zwischenspeicher der Welt (Lew Palm, 2026-10-16, am Handy: "dass fuer
 * jeden Frame nur die Dinge neu berechnet werden, die sich auch aendern
 * koennen"). Ein Bild der Welt kostete dort 100 ms -- rund tausend
 * Zeichenaufrufe, jeder ueber JavaScript --, auch wenn sich nichts
 * bewegt hatte und nur das Wasser floss oder die Maus wanderte.
 *
 * Die Welt wird in eine Textur gezeichnet und wiederverwendet, solange
 * ihr Schluessel gleich bleibt. Der Schluessel ist ein Fingerabdruck
 * dessen, was WeltZeichnen liest -- was auf jeder Kachel des Sichtbereichs
 * steht und in welchem Zustand, Licht, Waerme und Umkehrung, die fertigen
 * Flaechen, Ausschnitt und Massstab --, nicht eine Liste von Stellen, die
 * eine Aenderung melden muessten: eine vergessene Meldung waere ein
 * stehengebliebenes Bild. Zeitabhaengiges hat keinen Schluessel: solange
 * eine Frist laeuft (Gleiten, Stoss, Blitz, Zahl, Einblenden), Feuer
 * flackert oder Wasser fliesst, wird gezeichnet wie zuvor.
 *
 * HASCS_WELTSPEICHER_PRUEFEN=1 zeichnet bei jeder Wiederverwendung
 * zusaetzlich frisch und vergleicht Pixel fuer Pixel; eine Abweichung ist
 * ein FEHLER auf stderr (make playtest laeuft so). */
int WeltSpeicherAn = 1;
unsigned long WeltSpeicherTreffer, WeltSpeicherNeu, WeltSpeicherAbweichungen;
const char *WeltSpeicherGrund = "";
static SDL_Texture *WeltSpeicher, *WeltSpeicherProbe, *WeltSpeicherProbe2;
/* Ob im Speicher Loecher fuer das Wasser sind (WasserZuege). */
static int WeltSpeicherLoecher;
static int WeltSpeicherW, WeltSpeicherH, WeltSpeicherGueltig;
/* Ob im Speicher etwas steht, das sich mit der Zeit bewegt -- Wasser, eine
   Flamme, eine Zahl (WasserImBild, BewegtImBild). Das setzt erst das
   Zeichnen, also kann der Schluessel es nicht vorher wissen: ein solcher
   Speicher gilt nie ein zweites Mal. */
static int WeltSpeicherBewegt;
static Uint64 WeltSpeicherSchluessel;

static void WeltSpeicherFrei(void)
{
	if (WeltSpeicher) SDL_DestroyTexture(WeltSpeicher);
	if (WeltSpeicherProbe) SDL_DestroyTexture(WeltSpeicherProbe);
	if (WeltSpeicherProbe2) SDL_DestroyTexture(WeltSpeicherProbe2);
	WeltSpeicher = WeltSpeicherProbe = WeltSpeicherProbe2 = NULL;
	WeltSpeicherW = WeltSpeicherH = 0;
	WeltSpeicherGueltig = 0;
}

static Uint64 Fnv(Uint64 h, const void *p, size_t n)
{
	const unsigned char *b = (const unsigned char *)p;
	while (n--) { h ^= *b++; h *= 1099511628211ULL; }
	return h;
}
#define FNV(h, x) ((h) = Fnv((h), &(x), sizeof (x)))

/* 0, wenn das Bild von der Zeit abhaengt -- dann gibt es keinen. */
static int WeltSchluessel(Uint64 *schluessel)
{
	Uint64 h = 1469598103934665603ULL;
	int ivx, ivy, i, rand = 3, neu = NeueGrafik, licht = SceneRenderLicht;
	int erinnerung = SceneErinnerung, fl = SceneFlaechen;
	unsigned long gen = ColorSpriteGeneration;
	unsigned sp = SichtLichtSpan, ort[4];
	if (AnimationLaeuft() || AnimationFlackertAn() || SceneFlaechenAusstehend())
		return 0;
	FNV(h, Aus.ox); FNV(h, Aus.oy); FNV(h, Aus.k); FNV(h, Aus.welt);
	FNV(h, Aus.weltX); FNV(h, Aus.weltY); FNV(h, Aus.spanne);
	ort[0] = Spieler.x; ort[1] = Spieler.y; ort[2] = Spieler.LevelNumber;
	ort[3] = MaxSichtweite;
	FNV(h, ort); FNV(h, neu); FNV(h, licht); FNV(h, erinnerung); FNV(h, fl);
	FNV(h, gen);
	for (ivx = -rand; ivx <= Aus.spanne - 1 + rand; ivx++)
		for (ivy = -rand; ivy <= Aus.spanne - 1 + rand; ivy++) {
			unsigned cels[MaxSceneCels], n;
			unsigned char z = 0;
			int um;
			n = AusCels(ivx, ivy, cels, &z);
			FNV(h, n); FNV(h, z);
			h = Fnv(h, cels, n * sizeof cels[0]);
			um = ivx >= 0 && ivy >= 0 && ivx < Aus.spanne && ivy < Aus.spanne
			   && SichtUmgedrehtAm((unsigned)ivx, (unsigned)ivy);
			FNV(h, um);
			um = !Aus.editor && ivx >= 0 && ivy >= 0
			   && SichtFalleGezeigt((unsigned)ivx, (unsigned)ivy);
			FNV(h, um);
		}
	if (SichtLicht) h = Fnv(h, SichtLicht, (size_t)sp * sp);
	if (SichtWarm) h = Fnv(h, SichtWarm, (size_t)sp * sp);
	if (SichtWarmPhase) h = Fnv(h, SichtWarmPhase, (size_t)sp * sp);
	for (i = 0; i < StueckeMax; i++) {
		const Stueck *st = &Stuecke[i];
		int b[5];
		if (st->zustand != StueckFertig) continue;
		b[0] = st->ein.cx; b[1] = st->ein.cy; b[2] = st->boden != NULL;
		b[3] = st->stempel != NULL;
		/* Ein Stueck, das noch einblendet, aendert sich; eines, das
		   fertig eingeblendet ist, nicht mehr -- und das letzte Bild
		   der Blende darf nicht stehenbleiben. */
		b[4] = st->verpasst && SceneUhr() < st->fertigUm + StueckBlendeMs;
		FNV(h, b);
	}
	*schluessel = h;
	return 1;
}

static SDL_Texture *SpeicherTextur(SDL_Renderer *r, SDL_Texture *t, int w, int h)
{
	float tw = 0.0f, th = 0.0f;
	/* Die Textur sagt selbst, wie gross sie ist. Bis 2026-10-17 stand
	   hier der Vergleich mit WeltSpeicherW/H -- die schon die neue Groesse
	   tragen, wenn die Pruefung ihre Texturen holt: nach einem Wechsel der
	   Fenstergroesse (F11) blieben die Pruefbilder alt, und die Pruefung
	   meldete eine Abweichung, die auf dem Schirm keine war. */
	if (t && (!SDL_GetTextureSize(t, &tw, &th) || (int)tw != w || (int)th != h)) {
		SDL_DestroyTexture(t);
		t = NULL;
	}
	if (!t) {
		t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
		                      SDL_TEXTUREACCESS_TARGET, w, h);
		if (t) {
			SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
			SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
		}
	}
	return t;
}

/* Die Welt in eine Speichertextur, ohne die Kachel unter der Maus. Mit
   `stanzen` werden die Wasserzuege Loecher und gemerkt; der Grund ist dann
   durchsichtig, sonst schwarz wie das Fenster. */
static void InSpeicherZeichnen(SDL_Renderer *r, SDL_Texture *t, int stanzen)
{
	SDL_Texture *ziel = SDL_GetRenderTarget(r);
	SDL_SetRenderTarget(r, t);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, 0, 0, 0, stanzen ? 0 : 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	if (stanzen) {
		WasserZuegeN = WasserEckenN = WasserIdxN = 0;
		WasserZuegeStand++;
		StanzenGescheitert = 0;
		Stanzen = 1;
	}
	OhneMaus = 1;
	WeltZeichnen(r);
	OhneMaus = 0;
	Stanzen = 0;
	SDL_SetRenderTarget(r, ziel);
}

/* Die Lichtkarte ueber den Loechern des Speichers. Sie haengt an nichts,
   was der Schluessel nicht enthaelt -- Licht, Waerme, Phase, Sicht und
   Ausschnitt; Flackern, Gleiten und ein Blitz lassen keinen Speicher zu
   --, also ist sie zum selben Schluessel dieselbe: nur zeichnen, nicht
   rechnen und nicht hochladen (am Handy, 2026-10-17). Jeder andere Lauf
   von LichtkarteZeichnen ueberschreibt die Textur und vergisst sie. */
static void LichtkarteAusSpeicher(SDL_Renderer *r)
{
	static Uint64 fuer;
	if (LkGemerkt && fuer == WeltSpeicherSchluessel && Lichtkarte) {
		SDL_Rect vorher;
		bool hatte = SDL_GetRenderClipRect(r, &vorher);
		SDL_SetRenderClipRect(r, &Aus.welt);
		SDL_RenderTexture(r, Lichtkarte, &LkQuelle, &LkZiel);
		Zaehlen(SceneLichtkarten);
		if (hatte && (vorher.w > 0 || vorher.h > 0))
			SDL_SetRenderClipRect(r, &vorher);
		else
			SDL_SetRenderClipRect(r, NULL);
		return;
	}
	LichtkarteZeichnen(r, 0.0f, 0.0f, 0.0f, 0, 0);
	LkGemerkt = LkGezeichnet;
	fuer = WeltSpeicherSchluessel;
}

/* Was je Bild aus dem Speicher wird: das Wasser dieses Augenblicks und
   die Lichtkarte darueber, wo der Speicher Loecher hat, dann der Speicher.
   In das aktuelle Ziel, ohne die Kachel unter der Maus. */
static void WeltZusammensetzen(SDL_Renderer *r)
{
	SDL_FRect f;
	f.x = (float)Aus.welt.x; f.y = (float)Aus.welt.y;
	f.w = (float)Aus.welt.w; f.h = (float)Aus.welt.h;
	if (WeltSpeicherLoecher) {
		SDL_SetRenderClipRect(r, &Aus.welt);
		WasserZuegeZeichnen(r);
		if (SceneRenderLicht) LichtkarteAusSpeicher(r);
		SDL_SetRenderClipRect(r, NULL);
		SDL_SetTextureBlendMode(WeltSpeicher, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
	} else
		SDL_SetTextureBlendMode(WeltSpeicher, SDL_BLENDMODE_NONE);
	/* Nur, was die Textur hat: mit der Bildschirmtastatur ist das Layout
	   hoeher als die Leinwand (LayoutSeiteMessen), und ein Ausschnitt
	   ueber ihren Rand zog SDL in die Laenge. */
	if (f.x + f.w > (float)WeltSpeicherW) f.w = (float)WeltSpeicherW - f.x;
	if (f.y + f.h > (float)WeltSpeicherH) f.h = (float)WeltSpeicherH - f.y;
	if (f.w > 0.0f && f.h > 0.0f) SDL_RenderTexture(r, WeltSpeicher, &f, &f);
}

/* Liest die Weltflaeche einer Speichertextur; der Aufrufer gibt frei. */
static SDL_Surface *SpeicherLesen(SDL_Renderer *r, SDL_Texture *t)
{
	SDL_Texture *ziel = SDL_GetRenderTarget(r);
	SDL_Surface *s;
	SDL_SetRenderTarget(r, t);
	s = SDL_RenderReadPixels(r, &Aus.welt);
	SDL_SetRenderTarget(r, ziel);
	return s;
}

/* Das zusammengesetzte Bild gegen ein frisch gezeichnetes, beide auf dem
   Schwarz des Fensters. Mit Wasser darf ein Kanal um 2 abweichen: das
   Licht kommt dort in anderer Reihenfolge der Rundungen auf das Wasser. */
static void SpeicherPruefen(SDL_Renderer *r)
{
	SDL_Surface *a, *b;
	unsigned long anders = 0;
	int x, y, toleranz = WeltSpeicherLoecher ? 2 : 0;
	SDL_Texture *ziel;
	WeltSpeicherProbe = SpeicherTextur(r, WeltSpeicherProbe, WeltSpeicherW, WeltSpeicherH);
	WeltSpeicherProbe2 = SpeicherTextur(r, WeltSpeicherProbe2, WeltSpeicherW, WeltSpeicherH);
	if (!WeltSpeicherProbe || !WeltSpeicherProbe2) return;
	InSpeicherZeichnen(r, WeltSpeicherProbe, 0);
	ziel = SDL_GetRenderTarget(r);
	SDL_SetRenderTarget(r, WeltSpeicherProbe2);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	WeltZusammensetzen(r);
	SDL_SetRenderTarget(r, ziel);
	a = SpeicherLesen(r, WeltSpeicherProbe2);
	b = SpeicherLesen(r, WeltSpeicherProbe);
	if (a && b && a->w == b->w && a->h == b->h && a->format == b->format
	 && SDL_BYTESPERPIXEL(a->format) == 4) {
		for (y = 0; y < a->h; y++) {
			const Uint8 *pa = (const Uint8 *)a->pixels + (size_t)y * a->pitch;
			const Uint8 *pb = (const Uint8 *)b->pixels + (size_t)y * b->pitch;
			for (x = 0; x < a->w * 4; x++) {
				if ((x & 3) == 3) continue;   /* Alpha */
				if (abs((int)pa[x] - (int)pb[x]) > toleranz) { anders++; break; }
			}
		}
	}
	if (anders) {
		const char *dir = getenv("HASCS_WELTSPEICHER_BILDER");
		WeltSpeicherAbweichungen++;
		fprintf(stderr, "FEHLER: Weltzwischenspeicher weicht ab "
		        "(%lu Zeilen anders%s)\n", anders,
		        WeltSpeicherLoecher ? ", mit Wasser" : "");
		if (dir && WeltSpeicherAbweichungen <= 3) {
			char pfad[512];
			snprintf(pfad, sizeof pfad, "%s/speicher_%lu_alt.bmp", dir, WeltSpeicherAbweichungen);
			SDL_SaveBMP(a, pfad);
			snprintf(pfad, sizeof pfad, "%s/speicher_%lu_frisch.bmp", dir, WeltSpeicherAbweichungen);
			SDL_SaveBMP(b, pfad);
		}
	}
	SDL_DestroySurface(a);
	SDL_DestroySurface(b);
}

/* Zeichnet die Welt aus dem Speicher (und legt ihn an, wo noetig): 1, wenn
   gezeichnet ist; 0, wenn es diesmal keinen Schluessel gibt. */
static int WeltAusSpeicher(SDL_Renderer *r)
{
	Uint64 schluessel;
	int w, h;
	static int pruefen = -1;
	if (pruefen < 0) {
		const char *e = getenv("HASCS_WELTSPEICHER_PRUEFEN");
		pruefen = e && *e && *e != '0';
	}
	if (!WeltSpeicherAn || Aus.editor || SDL_GetRenderTarget(r)
	 || !SDL_GetRenderOutputSize(r, &w, &h) || w <= 0 || h <= 0)
		return 0;
	if (!WeltSchluessel(&schluessel)) {
		WeltSpeicherGrund = AnimationLaeuft() ? "frist"
		                  : AnimationFlackertAn() ? "flackern" : "flaeche";
		return 0;
	}
	if (!WeltSpeicher || WeltSpeicherW != w || WeltSpeicherH != h) {
		WeltSpeicher = SpeicherTextur(r, WeltSpeicher, w, h);
		WeltSpeicherW = w; WeltSpeicherH = h;
		WeltSpeicherGueltig = 0;
		if (!WeltSpeicher) return 0;
	}
	if (!WeltSpeicherGueltig || WeltSpeicherBewegt
	 || schluessel != WeltSpeicherSchluessel) {
		WeltSpeicherGrund = !WeltSpeicherGueltig ? "leer"
		                  : WeltSpeicherBewegt ? (StanzenGescheitert ? "stanzen" : "bewegt")
		                  : "geaendert";
		InSpeicherZeichnen(r, WeltSpeicher, 1);
		WeltSpeicherSchluessel = schluessel;
		WeltSpeicherGueltig = 1;
		WeltSpeicherBewegt = BewegtImBild || StanzenGescheitert;
		WeltSpeicherLoecher = WasserZuegeN > 0;
		WeltSpeicherNeu++;
	} else {
		WeltSpeicherTreffer++;
		WeltSpeicherGrund = "wiederverwendet";
		/* Das Wasser fliesst weiter, auch wenn der Speicher bleibt:
		   dann haelt die Warteschleife den Takt. */
		WasserImBild = WeltSpeicherLoecher;
		if (pruefen) SpeicherPruefen(r);
	}
	WeltZusammensetzen(r);
	SDL_SetRenderClipRect(r, &Aus.welt);
	MausKachelZeichnen(r);
	WahlFelderZeichnen(r);
	ZielZeichnen(r);
	SDL_SetRenderClipRect(r, NULL);
	return 1;
}

/* Dieselbe Welt in ein Rechteck des Fensters (PLAN-UI Schritt 7, L5): die
 * Sichtkachel (0, 0) bei (x, y), jede Kachel kachel Pixel gross. Ist in
 * diesem Bild schon in den alten Schirm gezeichnet worden, zeichnet sie nur
 * noch; sonst bereitet sie vor und zaehlt selbst. Nur fuer die
 * Spielansicht -- der Editor zeichnet in den alten Schirm. 1, wenn
 * gezeichnet wurde. */
int SceneRenderWorldIn(struct SDL_Renderer *rr, float x, float y, float kachel,
                       float clipX, float clipY, float clipW, float clipH)
{
	SDL_Renderer *r = (SDL_Renderer *)rr;
	int erster;
	if (!SceneRenderEnabled || !r || kachel <= 0.0f) return 0;
	erster = !BildVorbereitet;
	if (erster) {
		if (ArtGeneration != ColorSpriteGeneration) {
			SceneRenderFree();
			ArtGeneration = ColorSpriteGeneration;
		}
		if (!AusschnittSetzen()) { AnimationWasser(0); return 0; }
	}
	if (Aus.editor || !WorldIsVisible()) return 0;
	Aus.ox = x;
	Aus.oy = y;
	Aus.k = kachel;
	Aus.welt.x = (int)SDL_roundf(clipX);
	Aus.welt.y = (int)SDL_roundf(clipY);
	Aus.welt.w = (int)SDL_roundf(clipX + clipW) - Aus.welt.x;
	Aus.welt.h = (int)SDL_roundf(clipY + clipH) - Aus.welt.y;
	if (erster) {
		Wiederholt = 0;
		BildVorbereiten(r);
		LeistungAbschnitt("vorbereiten");
	} else
		Wiederholt = 1;
	if (Wiederholt || !WeltAusSpeicher(r))
		WeltZeichnen(r);
	Wiederholt = 0;
	if (erster) AnimationWasser(WasserImBild || SceneFlaechenAusstehend());
	return 1;
}

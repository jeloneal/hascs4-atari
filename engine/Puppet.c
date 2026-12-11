/* Puppet mode — file-based turn protocol for agentic control.
 *
 * When --puppet DIR is given, WaitInput delegates to PuppetWaitInput
 * which dumps PNG frames and game state, then polls for command files
 * written by an external controller (e.g. Claude Code).
 */

/* strcasestr ist eine GNU-Erweiterung: glibc zeigt sie auch so, musl
   (Emscripten, die Web-Fassung) erst damit. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include <arpa/inet.h>
#include <png.h>
#include <SDL3/SDL.h>

#include "compat.h"
#include "Puppet.h"
#include "Rucksack.h"
#include "Anzeige.h"
#include "Weg.h"
#include "System.h"
#include "Formular.h"
#include "Graphics.h"
#include "Global.h"
#include "Output.h"
#include "Spieler.h"
#include "Screen.h"
#include "GameScanner.h"
#include "SceneRender.h"
#include "Flaechen.h"
#include "Font.h"
#include "Version.h"
#include "Charset.h"

/* Weak references for functions only available when linked with
 * full engine (Global.o, Spieler.o).  Puppet.c is also
 * linked into the minimal test_runner which lacks these objects. */
__attribute__((weak)) void SichtLevelUmrechnung(unsigned, unsigned, unsigned*, unsigned*);
__attribute__((weak)) unsigned FindMonster(unsigned, unsigned);
__attribute__((weak)) unsigned FindGegenstand(unsigned, unsigned);
__attribute__((weak)) unsigned FindParameter(unsigned, unsigned);
__attribute__((weak)) void NahAngriff(unsigned, unsigned);
__attribute__((weak)) void PuppetLevelWechsel(unsigned);
__attribute__((weak)) void DoGegenstand(unsigned, unsigned);
__attribute__((weak)) void InfoMonster(unsigned, unsigned);
__attribute__((weak)) void Nimm(unsigned);
__attribute__((weak)) void Benutze(GegenstandTyp *);
__attribute__((weak)) void Wegwerfen(unsigned);
__attribute__((weak)) int LegeGegenstand(unsigned, unsigned, GegenstandTyp);
__attribute__((weak)) unsigned SetLightRange(void);
__attribute__((weak)) int ResolveTextId(unsigned, char*, unsigned);

/* Defined for real in GameScanner.c. This weak definition is load-bearing:
 * test_runner links Puppet.o without GameScanner.o, and a plain extern would
 * leave the symbol undefined. Where GameScanner.o is present its strong
 * definition wins, exactly as for the weak function stubs above.
 *
 * The type must be the REAL one. This was declared int here while
 * GameScanner.c defines it as HASCSVersion -- two types for one symbol,
 * merged by the linker, working only because the enum happens to be
 * int-sized on this target. */
__attribute__((weak)) HASCSVersion ActiveGameVersion;
__attribute__((weak)) char ActiveGameTitle[80];
__attribute__((weak)) char ActiveGameVerzeichnis[128];
/* Weg.c, ebenso: SDLDemo linkt Puppet.o ohne die Engine. */
__attribute__((weak)) const char *WegGrund = "";

/* ------------------------------------------------------------------ */
/* Globals                                                             */
/* ------------------------------------------------------------------ */

int PuppetMode = 0;
char PuppetDir[256] = "";
unsigned PuppetTimeout = 30;
void (*PuppetZustandZusatz)(FILE *f);

static unsigned puppet_frame = 0;

/* ------------------------------------------------------------------ */
/* Directory creation (like mkdir -p)                                  */
/* ------------------------------------------------------------------ */

static void puppet_mkdir_p(const char *path)
{
	char tmp[512];
	strncpy(tmp, path, sizeof tmp - 1);
	tmp[sizeof tmp - 1] = '\0';

	for (char *p = tmp + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			mkdir(tmp, 0755);
			*p = '/';
		}
	}
	mkdir(tmp, 0755);
}

/* ------------------------------------------------------------------ */
/* PNG frame dump                                                      */
/* ------------------------------------------------------------------ */

/* Was der Spieler tatsaechlich sieht -- nicht den 1-Bit-Puffer des alten
 * Schirms, den das Spiel nicht mehr beschreibt (PLAN-UI L5). */
/* Seit dem Layout (PLAN-UI Schritt 7) ist das das *Fenster*: was der
 * Spieler sieht, mit der Welt ohne Rahmen und der Anzeige daneben, nicht
 * der alte Schirm, aus dem es zusammengesetzt wird. */
int dump_screen_png(const char *path)
{
	SDL_Surface *s = (SDL_Surface *)CaptureFenster();
	FILE *f;
	png_structp png;
	png_infop info;
	unsigned y;
	unsigned char *row;

	if (!s) return -1;   /* kein Renderziel -- und der alte Schirm ist leer */
	f = fopen(path, "wb");
	if (!f) { SDL_DestroySurface(s); return -1; }
	png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	if (!png) { fclose(f); SDL_DestroySurface(s); return -1; }
	info = png_create_info_struct(png);
	if (!info || setjmp(png_jmpbuf(png))) {
		png_destroy_write_struct(&png, info ? &info : NULL);
		fclose(f); SDL_DestroySurface(s); return -1;
	}
	png_init_io(png, f);
	png_set_IHDR(png, info, s->w, s->h, 8, PNG_COLOR_TYPE_RGB,
		     PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
		     PNG_FILTER_TYPE_DEFAULT);
	png_write_info(png, info);
	row = malloc((size_t)s->w * 3);
	if (!row) {
		png_destroy_write_struct(&png, &info);
		fclose(f); SDL_DestroySurface(s); return -1;
	}
	for (y = 0; y < (unsigned)s->h; y++) {
		const Uint8 *src = (const Uint8 *)s->pixels + (size_t)y * s->pitch;
		unsigned x;
		for (x = 0; x < (unsigned)s->w; x++) {
			Uint8 r, g, bl, a;
			SDL_GetRGBA(((const Uint32 *)src)[x],
				    SDL_GetPixelFormatDetails(s->format),
				    NULL, &r, &g, &bl, &a);
			row[x * 3] = r; row[x * 3 + 1] = g; row[x * 3 + 2] = bl;
		}
		png_write_row(png, row);
	}
	png_write_end(png, NULL);
	png_destroy_write_struct(&png, &info);
	free(row);
	fclose(f);
	SDL_DestroySurface(s);
	return 0;
}


/* ------------------------------------------------------------------ */
/* State dump                                                          */
/* ------------------------------------------------------------------ */

static unsigned last_dialog_history_count = 0;

/* Dump item detail fields based on KennNummer */
static void dump_item_detail(FILE *f, GegenstandTyp *g)
{
	fprintf(f, " type=%u flags=%u", g->KennNummer, g->Flags);
	/* Und was der Lader daraus gemacht hat. Die drei Generationen zaehlen
	   Ringe, Phiolen, Pergamente und Zauberstaebe verschieden; was hier
	   steht, ist die Zaehlung von HASCS IV -- ohne sie laesst sich eine
	   Meldung wie "der Trank vergiftet mich" nicht nachpruefen. */
	if (g->WirkArt || g->WirkWert)
		fprintf(f, " wirkung=%u/%u", g->WirkArt, g->WirkWert);
	if (g->RingStatus || g->RingSonder || g->RingWertNr)
		fprintf(f, " ringstatus=%u ringsonder=%u ringwert=%u/%d",
			g->RingStatus, g->RingSonder, g->RingWertNr, g->RingWertUm);
	switch (g->KennNummer) {
	case GWaffe:
		fprintf(f, " damage=%u bonus=%u uses=%u",
			g->WaffenSchaden, g->WaffenBonus, g->WaffenAnwendungen);
		break;
	case GRuestung:
		fprintf(f, " protection=%u bonus=%u uses=%u",
			g->RuestSchutz, g->RuestBonus, g->RuestAnwendungen);
		break;
	case GRing:
		fprintf(f, " ring=%u effect=%u duration=%u",
			g->Ring, g->RingWirkung, g->RingDauer);
		break;
	case GZauberstab:
		fprintf(f, " wand=%u effect=%u burnout=%u",
			g->Zauberstab, g->ZStabWirkung, g->ZStabAbw);
		break;
	case GPergament:
		fprintf(f, " scroll=%u effect=%u uses=%u",
			g->Pergament, g->PergamentWirkung, g->PergamentAnwendungen);
		break;
	case GPhiole:
		fprintf(f, " phial=%u effect=%u uses=%u",
			g->Phiole, g->PhioleWirkung, g->PhioleAnwendungen);
		break;
	case GSchluessel:
		fprintf(f, " key_x=%u key_y=%u key_level=%u",
			g->SchluesselX, g->SchluesselY, g->SchluesselLevel);
		break;
	case GLicht:
		fprintf(f, " light_type=%u range=%u duration=%u",
			g->LichtArt, g->LichtWeite, g->LichtDauer);
		break;
	case GGold:
		fprintf(f, " amount=%u", g->Gold);
		break;
	case GNahrung:
		fprintf(f, " amount=%u", g->Nahrung);
		break;
	}
}

/* Resolve #NNN# text in object string, return resolved text */
static void resolve_obj_text(const char *raw, char *out, unsigned outsize)
{
	if (raw[0] == '#' && ResolveTextId) {
		unsigned n = 0;
		for (int i = 1; raw[i] >= '0' && raw[i] <= '9'; i++)
			n = n * 10 + raw[i] - '0';
		char resolved[64];
		if (ResolveTextId(n, resolved, sizeof resolved))
			snprintf(out, outsize, "%s (#%u#)", resolved, n);
		else
			snprintf(out, outsize, "%s", raw);
	} else {
		snprintf(out, outsize, "%s", raw);
	}
}

/* Exportiert, damit tests/test_integration.c pruefen kann, dass ein Leser
   diese Datei nie halb geschrieben sieht. Sonst nur von hier gerufen. */
/* Was am letzten Befehl falsch war, bis ein richtiger kommt -- damit ein
   Treiber, der nur state.txt liest, es auch erfaehrt. */
static char PuppetFehler[160];

void PuppetWriteState(void)
{
	char path[512], tmp[544];
	snprintf(path, sizeof path, "%s/state.txt", PuppetDir);
	/* Erst daneben schreiben, dann umbenennen. `fopen(path, "w")` kuerzt die
	   Datei sofort auf null und fuellt sie zeilenweise wieder auf -- gemessen
	   sahen 74% aller Lesungen waehrenddessen eine leere oder halbe Datei.
	   Ein rename() im selben Verzeichnis ist atomar, also sieht ein Leser
	   entweder den vorigen Zustand ganz oder den neuen ganz. */
	snprintf(tmp, sizeof tmp, "%s/state.txt.tmp", PuppetDir);

	FILE *f = fopen(tmp, "w");
	if (!f) return;

	fprintf(f, "frame=%u\n", puppet_frame);
	if (PuppetFehler[0])
		fprintf(f, "puppet_fehler=%s\n", PuppetFehler);

	/* --- Game mode inference --- */
	{
		const char *mode = "game";
		if (CharakterMaskeAktiv) {
			mode = "chargen";
		} else if (EditorMaskeAktiv) {
			mode = "editor";
		} else if (TitelbildVorspannAktiv) {
			mode = "titelbild";  /* der Vorspann vor der Titelmaske */
		} else if (VollbildZeichnen) {
			mode = "menu";  /* die Spielwahl, ein Schirm fuer sich */
		} else if (WeltUeberlagerung) {
			mode = "map";   /* nur die Karte malt ueber die Welt */
		} else if (DialogInputActive) {
			mode = "dialog_input";
		} else if (DScreenActive) {
			int has_exit = 0, has_edit = 0;
			for (int i = 1; i <= DScreen.n; i++) {
				if (Exit & DScreen.Obj[i].Flags) has_exit = 1;
				if (Editable & DScreen.Obj[i].Flags) has_edit = 1;
			}
			if (has_edit) mode = "dialog_input";
			else if (has_exit) mode = "menu";
			else mode = "dialog";
		} else if (DialogHistoryCount > last_dialog_history_count
		        || FensterOffen(NULL, NULL, NULL, NULL)) {
			/* Ein offenes Fenster ohne Knoepfe ist ein Dialog, auch
			   wenn die Historie nicht wuchs: DoInschrift leert sie
			   vorher, und nach einer laengeren Einleitung stand hier
			   "game" ueber einer offenen Inschrift (2026-10-17). */
			mode = "dialog";
		}
		last_dialog_history_count = DialogHistoryCount;
		fprintf(f, "game_mode=%s\n", mode);
	}
	/* Der gewaehlte Platz der offenen Rucksackmaske (Rucksack.h). */
	fprintf(f, "rucksack_wahl=%u\n", RucksackWahl);

	/* --- Player --- */
	fprintf(f, "player_x=%u\n", Spieler.x);
	fprintf(f, "player_y=%u\n", Spieler.y);
	fprintf(f, "player_hp=%u\n", Spieler.TP);
	fprintf(f, "player_hp_max=%u\n", Spieler.TPMax);
	fprintf(f, "player_nahrung=%u\n", Spieler.Nahrung);
	fprintf(f, "grafik=%s\n", NeueGrafik ? "neu" : "original");
	fprintf(f, "vollbild=%d\n", VollbildAn());
	fprintf(f, "level_karte=%d\n", LvlHasMap ? 1 : 0);
	/* Der Sichtbereich (L6): sein Radius, und welchen Teil davon das
	   Fenster zeigt -- Spalten x Zeilen ab Sichtkachel (x, y). CLICK_WORLD
	   nimmt Sichtkacheln, die Mitte ist sicht_radius. */
	{
		LayoutTyp l;
		LayoutJetzt(&l);
		fprintf(f, "sicht_radius=%u\n", MaxSichtweite);
		/* Die Masse in Pixeln und wie gross ein Punkt ist
		   (LayoutMassSetzen): Kachel und Zeile der Anzeige. */
		fprintf(f, "punkt=%.3f\n", LayoutPixelProPunkt());
		fprintf(f, "kachel=%.1f\n", l.kachel);
		fprintf(f, "anzeige_zeile=%.1f\n", LayoutAnzeigeZeile(&l));
		if (l.modus == LayoutSpielansicht) {
			fprintf(f, "welt_zeigt=%ux%u ab %u,%u\n", l.weltSpalten,
			        l.weltZeilen, l.weltVonX, l.weltVonY);
			/* Die Mitte der Heldenkachel in Fensterpixeln -- wohin
			   ein Test tippt, der kein CLICK_WORLD schicken kann
			   (der Webtest mit echten Beruehrungen). */
			fprintf(f, "held_im_fenster=%.0f,%.0f\n",
			        l.weltRasterX + ((float)MaxSichtweite - l.weltVonX + 0.5f) * l.kachel,
			        l.weltRasterY + ((float)MaxSichtweite - l.weltVonY + 0.5f) * l.kachel);
		}
		/* Die Ziele eines Formulars (Formular.h) in Fensterpixeln, mit
		   der alten Kachel, die ein Tippen dort bedeutet: wohin der
		   Webtest mit echten Beruehrungen tippt. */
		if (l.fensterFormular && FormularJetzt()) {
			const FormularTyp *fo = FormularJetzt();
			FormPlatz pl[FormMax];
			int i, k, n = 0;
			FormularLegen(fo, FormularMasse(&l), pl);
			for (i = 0; i < fo->n; i++)
				for (k = 0; k < fo->e[i].ziele; k++)
					fprintf(f, "formular_%d=%.0f,%.0f %.0fx%.0f %u,%u\n", n++,
					        l.fensterZiel.x + pl[i].ziel[k].x, l.fensterZiel.y + pl[i].ziel[k].y,
					        pl[i].ziel[k].w, pl[i].ziel[k].h,
					        fo->e[i].ziel[k].ax, fo->e[i].ziel[k].ay);
			fprintf(f, "formular_ziele=%d\n", n);
		}
		/* Ob die Welt das Level als zyklisch zeigt -- je Achse, nach
		   dem, was der Spieler erreichen kann (NahtPruefen). */
		fprintf(f, "naht_offen=%d,%d\n", LvlCyclic && NahtOffenX,
		        LvlCyclic && NahtOffenY);
	}
	/* Was gezeichnet wurde und auf keiner Leinwand landete (PLAN-UI L5):
	   im Spiel muss das 0 bleiben. */
	fprintf(f, "ins_leere=%lu\n", InsLeereGeschrieben);
	/* Zeigt die Anzeige noch den Titel statt eines Helden? */
	fprintf(f, "anzeige_titel=%d\n", AnzeigeTitel);
	fprintf(f, "titelbild=%d\n", TitelbildDa);
	/* Ob gerade Text erfragt wird (die Bildschirmtastatur), und wie
	   gross das Fenster ist, in das gezeichnet wird. */
	fprintf(f, "tastatur=%d\n", BildschirmTastaturAn);
	fprintf(f, "maus_zeigt=%d\n", MausZeigt);
	{
		unsigned alle, var, felder, mit = ErsatzInBanken(&alle, &var, &felder);
		fprintf(f, "ersatz_banken=%u/%u varianten=%u felder=%u\n",
		        mit, alle, var, felder);
	}
	/* Das Kontextmenue neben dem Helden und ob die Symbolreihe kurz ist
	   (Lew Palm, 2026-10-20): je Knopf Ort, Groesse und Name. */
	{
		LayoutTyp l;
		unsigned k;
		LayoutJetzt(&l);
		fprintf(f, "leiste_kurz=%d\n", l.leisteKurz);
		fprintf(f, "leiste_reiten=%d\n", l.leisteReiten);
		fprintf(f, "lupe=%d\n", LupeAktiv());
		fprintf(f, "lupe_leuchtet=%d\n", l.lupeAn);
		fprintf(f, "mund=%d\n", MundAktiv());
		fprintf(f, "mund_leuchtet=%d\n", l.mundAn);
		/* Was der Held gerade waehlt (WahlSetzen): 0 nichts, 1 zielen,
		   2 ablegen; der Teil der Anzeige, aus dem es kommt. */
		fprintf(f, "wahl=%d\n", WahlArt());
		fprintf(f, "wahl_teil=%d\n", WahlTeil());
		fprintf(f, "ziel=%d\n", ZielBild.aktiv ? ZielBild.art : 0);
		if (ZielBild.aktiv) {
			unsigned i;
			fprintf(f, "ziel_kreuz=%d,%d\n", ZielBild.kx, ZielBild.ky);
			fprintf(f, "ziel_n=%u\n", ZielBild.n);
			for (i = 0; i < ZielBild.n; i++)
				fprintf(f, "ziel_%u=%d,%d\n", i + 1, ZielBild.vx[i], ZielBild.vy[i]);
		}
		fprintf(f, "kontext=%u\n", l.kontextZahl);
		for (k = 0; k < l.kontextZahl; k++) {
			LayoutRect r = LayoutAnzeigeTeil(&l, AnzKontext + (int)k);
			const char *n = AnzeigeKnopfName(AnzKontext + (int)k);
			fprintf(f, "kontext_%u=%.0f,%.0f %.0fx%.0f \"%s\"\n", k,
			        r.x, r.y, r.w, r.h, n ? n : "");
		}
	}
	/* Ob Zurueck gerade etwas schliesst, und wo am Handy sein Kreuz
	   steht (ZurueckTaste). */
	fprintf(f, "zurueck=%d\n", ZurueckAngeboten());
	{
		LayoutTyp l;
		LayoutRect k;
		LayoutJetzt(&l);
		if (ZurueckAngeboten() && LayoutZurueckKnopf(&l, &k))
			fprintf(f, "kreuz=%d,%d %dx%d\n", (int)k.x, (int)k.y,
			        (int)k.w, (int)k.h);
		/* Der Knopf "Weiter" eines wartenden Gespraechs: 1 Weiter,
		   2 Fertig; und wo er steht. */
		fprintf(f, "weiter_art=%d\n", WeiterAngeboten());
		if (WeiterAngeboten() && LayoutWeiterKnopf(&l, &k))
			fprintf(f, "weiter=%d,%d %dx%d\n", (int)k.x, (int)k.y,
			        (int)k.w, (int)k.h);
	}
	/* Der Zwischenspeicher der Welt: wiederverwendet, neu gezeichnet,
	   und unter HASCS_WELTSPEICHER_PRUEFEN abweichend gefunden. */
	fprintf(f, "weltspeicher=%lu/%lu/%lu\n", WeltSpeicherTreffer,
	        WeltSpeicherNeu, WeltSpeicherAbweichungen);
	fprintf(f, "weltspeicher_grund=%s\n", WeltSpeicherGrund);
	{
		int fw, fh;
		FensterPixel(&fw, &fh);
		fprintf(f, "fenster=%dx%d\n", fw, fh);
	}
	fprintf(f, "version=%s\n", HascsVersion());
	fprintf(f, "spielstaende=%s\n", SpielstaendeFluechtig ? "fluechtig" : "dauerhaft");
	fprintf(f, "spielende=%s\n", SpielEnde == 1 ? "tod"
	        : SpielEnde == 3 ? "geloest" : "");
	/* Woher die Zellenschrift kam, leer fuer Kirchners Pixelschrift als
	   Rueckfall: im Browser gibt es kein System, das sie liefern koennte. */
	fprintf(f, "zellenschrift=%s\n", FontPfad());
	/* Wie der letzte Gang (Klicken und hinlaufen) endete. */
	fprintf(f, "weg_grund=%s\n", WegGrund);
	fprintf(f, "altschirm_bilder=%lu\n", AltschirmBilder);
	fprintf(f, "monster_klassisch=%d\n", MonsterKlassisch);
	fprintf(f, "hunger=%d\n", Hunger);
	fprintf(f, "spiel_verzeichnis=%s\n", ActiveGameVerzeichnis);
	fprintf(f, "flaechen=%s\n", SceneFlaechen == FlaechenP1 ? "P1"
	        : SceneFlaechen == FlaechenP2 ? "P2" : "heute");
	fprintf(f, "flaechen_gerechnet=%lu\n", SceneFlaechenGerechnet);
	fprintf(f, "flaechen_faeden=%lu\n", SceneFlaechenFaeden);
	fprintf(f, "player_gold=%u\n", Spieler.Gold);
	fprintf(f, "player_level=%u\n", Spieler.LevelNumber);
	fprintf(f, "player_status=0x%04x\n", Spieler.Status);
	fprintf(f, "player_st=%u\n", Spieler.St);
	fprintf(f, "player_ge=%u\n", Spieler.Ge);
	fprintf(f, "player_ko=%u\n", Spieler.Ko);
	fprintf(f, "player_in=%u\n", Spieler.In);
	fprintf(f, "player_zt=%u\n", Spieler.Zt);
	fprintf(f, "player_ch=%u\n", Spieler.Ch);
	fprintf(f, "player_sichtweite=%u\n", Spieler.Sichtweite);
	fprintf(f, "player_name=%s\n", Spieler.Name);
	fprintf(f, "player_typ=%u\n", Spieler.Typ);
	fprintf(f, "player_grad=%u\n", Spieler.Grad);
	fprintf(f, "player_ep=%lu\n", Spieler.EP);
	fprintf(f, "player_ep_next=%lu\n", Spieler.EPnext);
	fprintf(f, "player_moves=%lu\n", Spieler.Moves);
	fprintf(f, "player_lernen=%u\n", Spieler.Lernen);

	/* --- Equipment (with detail; suppress stale name when empty) --- */
	#define DUMP_EQUIP(label, slot) do { \
		if ((slot).KennNummer) { \
			fprintf(f, label "%s", (slot).Name); \
			dump_item_detail(f, &(slot)); \
		} else \
			fprintf(f, label); \
		fprintf(f, "\n"); \
	} while(0)
	DUMP_EQUIP("player_rhand=", Spieler.rechteHand);
	DUMP_EQUIP("player_lhand=", Spieler.linkeHand);
	DUMP_EQUIP("player_armor=", Spieler.Ruestung);
	DUMP_EQUIP("player_ring=",  Spieler.Ring);
	#undef DUMP_EQUIP

	/* --- Backpack (Fix 1+7: scan real slots, not AnzGegenstaende) --- */
	{
		unsigned real_count = 0;
		for (unsigned i = 1; i <= MaxRuck; i++)
			if (Spieler.Rucksack[i].KennNummer != 0) real_count++;
		fprintf(f, "player_backpack_count=%u\n", real_count);
		for (unsigned i = 1; i <= MaxRuck; i++) {
			if (Spieler.Rucksack[i].KennNummer == 0) continue;
			fprintf(f, "backpack_%u=%s", i, Spieler.Rucksack[i].Name);
			dump_item_detail(f, &Spieler.Rucksack[i]);
			fprintf(f, "\n");
		}
	}

	/* Dialog flags */
	for (unsigned i = 1; i <= MaxFlags; i++)
		fprintf(f, "flag_%u=%u\n", i, Spieler.Flags[i]);

	/* Level metadata */
	fprintf(f, "level_width=%u\n", LevelBreite);
	fprintf(f, "level_height=%u\n", LevelHoehe);
	fprintf(f, "level_name=%s\n", LevelName);
	fprintf(f, "level_number=%u\n", Spieler.LevelNumber);
	fprintf(f, "level_cyclic=%d\n", LvlCyclic);
	fprintf(f, "level_monsters=%u\n", AnzahlMonster);
	fprintf(f, "level_items=%u\n", AnzahlGegen);
	fprintf(f, "level_params=%u\n", AnzahlParameter);

	/* Game metadata */
	fprintf(f, "game_version=%d\n", ActiveGameVersion);
	fprintf(f, "game_title=%s\n", ActiveGameTitle);

	/* --- Nearby entities (visible in SichtBereich) --- */
	if (SichtLevelUmrechnung && FindMonster && FindGegenstand && FindParameter)
	{
		unsigned nc = 0, ic = 0, pc = 0;
		/* First pass: count */
		for (unsigned sy = 0; sy <= MaxSichtmal2; sy++)
			for (unsigned sx = 0; sx <= MaxSichtmal2; sx++) {
				if (!(LevelBekannt & SichtBereich[sx][sy].Spezial)) continue;
				if (LevelMonster & SichtBereich[sx][sy].Spezial) nc++;
				if (LevelGegenstand & SichtBereich[sx][sy].Spezial) ic++;
				if (LevelParameter & SichtBereich[sx][sy].Spezial) pc++;
			}
		fprintf(f, "nearby_monster_count=%u\n", nc);
		fprintf(f, "nearby_item_count=%u\n", ic);
		fprintf(f, "nearby_param_count=%u\n", pc);

		/* Second pass: dump with details */
		unsigned nm = 0, ni = 0, np = 0;
		for (unsigned sy = 0; sy <= MaxSichtmal2; sy++)
			for (unsigned sx = 0; sx <= MaxSichtmal2; sx++) {
				if (!(LevelBekannt & SichtBereich[sx][sy].Spezial)) continue;
				unsigned wx, wy;
				SichtLevelUmrechnung(sx, sy, &wx, &wy);

				/* Fix 3: absolute world coords (x=, y=) for direct use in commands */
				if (LevelMonster & SichtBereich[sx][sy].Spezial) {
					unsigned mi = FindMonster(wx, wy);
					if (mi && Monster[mi].Status > 0) {
						nm++;
						/* Status und Spezial gehoeren dazu: ob eine
						   Figur friedlich ist, jagt oder gar nicht
						   angreifbar ist, steht in genau diesen
						   beiden Zahlen, und ohne sie laesst sich
						   eine Meldung wie "der Koch ist ploetzlich
						   aggressiv" nicht nachpruefen. */
						fprintf(f, "nearby_monster_%u=%s id=%u x=%u y=%u hp=%u dialog=%u status=%u spezial=%u\n",
							nm, Monster[mi].Name, mi, wx, wy,
							Monster[mi].TP, Monster[mi].Sprich,
							Monster[mi].Status, Monster[mi].Spezial);
					}
				}
				if (LevelGegenstand & SichtBereich[sx][sy].Spezial) {
					unsigned gi = FindGegenstand(wx, wy);
					if (gi) {
						ni++;
						fprintf(f, "nearby_item_%u=%s id=%u x=%u y=%u type=%u\n",
							ni, Gegenstand[gi].Name, gi, wx, wy,
							Gegenstand[gi].KennNummer);
					}
				}
				if (LevelParameter & SichtBereich[sx][sy].Spezial) {
					unsigned pi = FindParameter(wx, wy);
					if (pi) {
						np++;
						static const char *pnames[] = {
							[0]="none", [1]="LeiterBeide", [2]="LeiterHoch",
							[3]="LeiterRunter", [4]="TuerOffen", [5]="TuerZu",
							[6]="TuerVerschlossen", [7]="Teleport", [8]="Dialog",
							[9]="Falle", [10]="FeldAenderung", [11]="MonsterStatus",
							[12]="Licht", [13]="Sound", [14]="Bild"
						};
						const char *pn = Parameter[pi].Art <= 14
							? pnames[Parameter[pi].Art] : "?";
						if (Parameter[pi].Art == FFalle)
							fprintf(f, "nearby_param_%u=%s id=%u x=%u y=%u gemerkt=%d\n",
								np, pn, pi, wx, wy,
								FalleBekanntAm(wx, wy));
						else
							fprintf(f, "nearby_param_%u=%s id=%u x=%u y=%u\n",
								np, pn, pi, wx, wy);
					}
				}
			}
	}

	/* --- Viewport map (Fix 6: readable chars instead of raw field numbers) ---
	 * Legend: .=floor #=wall ~=water !=lava %=swamp +=door
	 *         M=monster I=item P=param @=player ?=unknown */
	for (unsigned sy = 0; sy <= MaxSichtmal2; sy++) {
		fprintf(f, "viewport=");
		for (unsigned sx = 0; sx <= MaxSichtmal2; sx++) {
			BITSET sp = SichtBereich[sx][sy].Spezial;
			if (!(LevelBekannt & sp)) {
				fputc('?', f);
			} else if (sx == MaxSichtweite && sy == MaxSichtweite) {
				fputc('@', f);
			} else if (LevelMonster & sp) {
				fputc('M', f);
			} else if (LevelGegenstand & sp) {
				fputc('I', f);
			} else {
				unsigned feld = SichtBereich[sx][sy].Feld;
				BITSET fs = (feld < MaxSprites) ? Felder[feld].Spezial : 0;
				if (LevelParameter & sp) fputc('+', f);
				else if (FeldWasser & fs) fputc('~', f);
				else if (FeldLava & fs) fputc('!', f);
				else if (FeldSumpf & fs) fputc('%', f);
				else if (FeldBegehbar & fs) fputc('.', f);
				else fputc('#', f);
			}
		}
		fprintf(f, "\n");
	}

	/* Monsters on level (full list) */
	fprintf(f, "monster_count=%u\n", AnzahlMonster);
	for (unsigned i = 1; i <= AnzahlMonster; i++)
		fprintf(f, "monster_%u=%s x=%u y=%u hp=%u status=%u dialog=%u\n", i,
			Monster[i].Name, Monster[i].x, Monster[i].y,
			Monster[i].TP, Monster[i].Status, Monster[i].Sprich);

	/* Items on level (full list) */
	fprintf(f, "item_count=%u\n", AnzahlGegen);
	for (unsigned i = 1; i <= AnzahlGegen; i++)
		fprintf(f, "item_%u=%s x=%u y=%u type=%u\n", i,
			Gegenstand[i].Name, Gegenstand[i].x, Gegenstand[i].y,
			Gegenstand[i].KennNummer);

	/* --- Text window (8 lines) --- */
	for (int i = 0; i < 8; i++) {
		char line[64];
		GetTextWindowLine(i, line, sizeof line);
		fprintf(f, "text_%d=%s\n", i, line);
	}
	/* Und was oben herausgefallen ist, der Rueckblick der Anzeige. */
	for (unsigned i = 0; i < MeldungVerlaufAnzahl() && i < 16; i++)
		fprintf(f, "verlauf_%u=%s\n", i, MeldungVerlaufZeile(i));

	/* --- Dialog history (Fix 4: dump all entries, no cap) --- */
	{
		unsigned textcount = 0;
		for (unsigned i = 0; i < DialogHistoryCount; i++)
			if (!DialogHistoryIsPic[i]) textcount++;
		fprintf(f, "dialog_history_count=%u\n", textcount);
		unsigned shown = 0;
		for (unsigned i = 0; i < DialogHistoryCount; i++) {
			if (DialogHistoryIsPic[i]) continue;
			fprintf(f, "dialog_history_%u=%s\n", shown, DialogHistory[i]);
			shown++;
		}
	}

	/* --- Screen UI objects (with resolved text, Fix 2: only when active) --- */
	if (DScreenActive) {
		fprintf(f, "screen_title=%s\n", DScreen.Title);
		fprintf(f, "screen_rect=%u,%u,%u,%u\n",
			DScreen.x, DScreen.y, DScreen.w, DScreen.h);
		fprintf(f, "screen_objects=%d\n", DScreen.n);
		/* Der Knopf, den Return naehme, und ob er gezeigt wird. */
		fprintf(f, "screen_fokus=%u\n", DScreen.Fokus);
		fprintf(f, "screen_fokus_gezeigt=%d\n", DScreen.FokusGezeigt);
		for (int i = 1; i <= DScreen.n; i++) {
			ObjectType *o = &DScreen.Obj[i];
			unsigned ax = DScreen.x + o->x;
			unsigned ay = DScreen.y + o->y;
			char flags[64] = "";
			if (Exit & o->Flags) strcat(flags, "Exit ");
			if (Editable & o->Flags) strcat(flags, "Edit ");
			if (Selectable & o->Flags) strcat(flags, "Sel ");
			if (Inverted & o->Flags) strcat(flags, "Inv ");
			char resolved[128];
			resolve_obj_text(o->Text, resolved, sizeof resolved);
			fprintf(f, "obj_%d=tile(%u,%u) %ux%u [%s] \"%s\"\n",
				i, ax, ay, o->w, o->h, flags, resolved);
		}
	}

	if (PuppetZustandZusatz)
		PuppetZustandZusatz(f);

	/* Die letzte Zeile, immer. Ein Leser weiss damit, dass er die ganze
	   Datei vor sich hat -- und der Test weiss es auch. */
	fprintf(f, "state_end=1\n");
	if (fclose(f) != 0 || rename(tmp, path) != 0)
		remove(tmp);   /* lieber den alten Zustand stehen lassen */
}

/* ------------------------------------------------------------------ */
/* Command parsing                                                     */
/* ------------------------------------------------------------------ */

static int parse_command(const char *cmd,
                         unsigned *x, unsigned *y, BITSET *b, char *ch)
{
	*x = 0; *y = 0; *b = 0; *ch = '\0';
	MausOrtSetzen(-1, -1);

	if (strncasecmp(cmd, "KEY ", 4) == 0) {
		const char *name = cmd + 4;
		/* Strip trailing whitespace */
		char key[32];
		strncpy(key, name, sizeof key - 1);
		key[sizeof key - 1] = '\0';
		for (int i = strlen(key) - 1; i >= 0 && (key[i] == '\n' || key[i] == '\r' || key[i] == ' '); i--)
			key[i] = '\0';

		if (strcasecmp(key, "RETURN") == 0 || strcasecmp(key, "ENTER") == 0)
			*ch = '\r';
		else if (strcasecmp(key, "SPACE") == 0)
			*ch = ' ';
		else if (strcasecmp(key, "ESCAPE") == 0 || strcasecmp(key, "ESC") == 0)
			*ch = '\033';
		else if (strcasecmp(key, "BACKSPACE") == 0)
			*ch = '\010';
		else if (strcasecmp(key, "TAB") == 0)
			*ch = '\t';
		else if (strcasecmp(key, "UP") == 0 || strcasecmp(key, "DOWN") == 0
		      || strcasecmp(key, "LEFT") == 0 || strcasecmp(key, "RIGHT") == 0) {
			/* Ein Pfeil, wie ihn System.c liefert: die Richtungsziffer,
			   und TastePfeil sagt, dass sie keine Wahl ist. */
			*ch = strcasecmp(key, "UP") == 0 ? '8'
			    : strcasecmp(key, "DOWN") == 0 ? '2'
			    : strcasecmp(key, "LEFT") == 0 ? '4' : '6';
			TastePfeil = 1;
		}
		else if (strcasecmp(key, "F1") == 0) {
			/* Wie F1 in der echten Eingabe (System.c): umschalten und
			   weiter warten -- es entsteht keine Eingabe. In einer
			   Maske ist es der einzige Weg zu Kirchners Grafik. */
			GrafikUmschalten();
			return -2;
		}
		else if (strcasecmp(key, "F11") == 0) {
			VollbildSchalten(!VollbildAn());   /* wie F11, keine Eingabe */
			return -2;
		}
		else if (strcasecmp(key, "BACK") == 0)
			*ch = ZurueckTaste;   /* die Zurueck-Taste des Handys */
		else if (strcasecmp(key, "F5") == 0)
			*ch = 0x15; /* quicksave sentinel */
		else if (strcasecmp(key, "F9") == 0)
			*ch = 0x19; /* quickload sentinel */
		else if (strlen(key) == 1)
			*ch = key[0];
		else {
			fprintf(stderr, "puppet: unknown key '%s'\n", key);
			snprintf(PuppetFehler, sizeof PuppetFehler,
			         "unknown key '%s'", key);
			return -1;
		}
		return 1;

	} else if (strncasecmp(cmd, "CLICK_WORLD ", 12) == 0
	        || strncasecmp(cmd, "RCLICK_WORLD ", 13) == 0) {
		/* Eine Sichtkachel, nach Bedeutung (PLAN-UI L6): auch eine, die
		   der alte Schirm nicht traegt. Die Mitte ist MaxSichtweite. */
		int rechts = cmd[0] == 'R' || cmd[0] == 'r';
		unsigned vx, vy;
		if (sscanf(cmd + (rechts ? 13 : 12), "%u %u", &vx, &vy) == 2) {
			MausWeltSetzen(1, vx, vy);
			*x = 0; *y = 0;
			*b = rechts ? MausRechts : MausLinks;
			return 1;
		}

	} else if (strncasecmp(cmd, "CLICK_HUD ", 10) == 0
	        || strncasecmp(cmd, "RCLICK_HUD ", 11) == 0) {
		/* Ein Teil der Anzeige, nach Bedeutung (PLAN-UI L5): dort, wo das
		   Layout ihn hinlegt, und nicht an einer Kachelnummer des alten
		   Schirms, die keiner mehr sieht. */
		static const struct { const char *name; int teil; } teile[] = {
			{ "leiter_hoch", AnzMenue + 0 }, { "leiter_runter", AnzMenue + 1 },
			{ "reiten", AnzMenue + 2 }, { "rucksack", AnzMenue + 3 },
			{ "karte", AnzMenue + 4 }, { "ausruhen", AnzMenue + 5 },
			{ "system", AnzMenue + 6 },
			{ "hand_rechts", AnzHandRechts }, { "hand_links", AnzHandLinks },
			{ "ruestung", AnzRuestung }, { "ring", AnzRing },
			{ "kontext_0", AnzKontext + 0 }, { "kontext_1", AnzKontext + 1 },
			{ "kontext_2", AnzKontext + 2 }, { "lupe", AnzLupe },
			{ "mund", AnzMund },
		};
		int rechts = cmd[0] == 'R' || cmd[0] == 'r';
		const char *name = cmd + (rechts ? 11 : 10);
		float ax, ay;
		unsigned k;
		while (*name == ' ') name++;
		for (k = 0; k < sizeof teile / sizeof teile[0]; k++)
			if (strncasecmp(name, teile[k].name, strlen(teile[k].name)) == 0
			 && (name[strlen(teile[k].name)] == '\0'
			     || name[strlen(teile[k].name)] == '\n'
			     || name[strlen(teile[k].name)] == '\r'
			     || name[strlen(teile[k].name)] == ' '))
				break;
		if (k < sizeof teile / sizeof teile[0]
		 && LayoutAnzeigeAlt(teile[k].teil, &ax, &ay)) {
			MausWeltSetzen(0, 0, 0);
			MausOrtSetzen(0, teile[k].teil);
			*x = (unsigned)ax;
			*y = (unsigned)ay;
			*b = rechts ? MausRechts : MausLinks;
			return 1;
		}
		fprintf(stderr, "puppet: unknown HUD part '%s'\n", name);
		return 0;

	} else if (strncasecmp(cmd, "CLICK_OBJ ", 10) == 0) {
		/* Objekt n des offenen Menues, wie die obj_n-Zeilen des Zustands
		   es nennen -- das Modell, nicht seine Lage. */
		int i;
		if (sscanf(cmd + 10, "%d", &i) == 1 && DScreenActive
		 && i >= 1 && i <= DScreen.n) {
			ObjectType *o = &DScreen.Obj[i];
			MausWeltSetzen(0, 0, 0);
			*x = (DScreen.x + o->x + o->w / 2) * 16 + 8;
			*y = (DScreen.y + o->y) * 16 + 8;
			*b = MausLinks;
			return 1;
		}
		fprintf(stderr, "puppet: no object '%s'\n", cmd + 10);
		return 0;

	} else if (strncasecmp(cmd, "CLICK_BUTTON ", 13) == 0) {
		/* Ein Knopf des offenen Menues, nach seiner Beschriftung (ein
		   Teil davon, ohne Ansehen der Schreibung) -- so, wie die obj_-
		   Zeilen des Zustands ihn nennen. */
		char want[128];
		int i;
		snprintf(want, sizeof want, "%s", cmd + 13);
		want[strcspn(want, "\r\n")] = '\0';
		for (i = 1; DScreenActive && i <= DScreen.n; i++) {
			ObjectType *o = &DScreen.Obj[i];
			char resolved[128];
			resolve_obj_text(o->Text, resolved, sizeof resolved);
			if (!(Exit & o->Flags) && !(Selectable & o->Flags)) continue;
			if (!strcasestr(resolved, want)) continue;
			MausWeltSetzen(0, 0, 0);
			*x = (DScreen.x + o->x + o->w / 2) * 16 + 8;
			*y = (DScreen.y + o->y) * 16 + 8;
			*b = MausLinks;
			return 1;
		}
		fprintf(stderr, "puppet: no button '%s'\n", want);
		return 0;

	} else if (strncasecmp(cmd, "CLICK_TILE ", 11) == 0) {
		unsigned tx, ty;
		if (sscanf(cmd + 11, "%u %u", &tx, &ty) == 2) {
			MausWeltSetzen(0, 0, 0);
			*x = tx * 16 + 8;
			*y = ty * 16 + 8;
			*b = MausLinks;
			return 1;
		}

	} else if (strncasecmp(cmd, "CLICK ", 6) == 0) {
		unsigned px, py;
		if (sscanf(cmd + 6, "%u %u", &px, &py) == 2) {
			MausWeltSetzen(0, 0, 0);
			*x = px;
			*y = py;
			*b = MausLinks;
			return 1;
		}

	} else if (strncasecmp(cmd, "RCLICK_TILE ", 12) == 0) {
		unsigned tx, ty;
		if (sscanf(cmd + 12, "%u %u", &tx, &ty) == 2) {
			MausWeltSetzen(0, 0, 0);
			*x = tx * 16 + 8;
			*y = ty * 16 + 8;
			*b = MausRechts;
			return 1;
		}

	} else if (strncasecmp(cmd, "RCLICK ", 7) == 0) {
		unsigned px, py;
		if (sscanf(cmd + 7, "%u %u", &px, &py) == 2) {
			MausWeltSetzen(0, 0, 0);
			*x = px;
			*y = py;
			*b = MausRechts;
			return 1;
		}

	} else if (strncasecmp(cmd, "TYPE ", 5) == 0) {
		const char *text = cmd + 5;
		/* Push each character + RETURN as SDL key events.
		 * Return the first character immediately; the rest
		 * stay in the SDL queue for subsequent WaitInput calls. */
		int first = 1;
		for (const char *p = text; *p && *p != '\n' && *p != '\r'; p++) {
			if (first) {
				*ch = *p;
				first = 0;
			} else {
				SDL_Event ev;
				memset(&ev, 0, sizeof ev);
				ev.type = SDL_EVENT_KEY_DOWN;
				ev.key.key = (SDL_Keycode)(unsigned char)*p;
				SDL_PushEvent(&ev);
			}
		}
		/* Push RETURN to submit the input */
		SDL_Event ev;
		memset(&ev, 0, sizeof ev);
		ev.type = SDL_EVENT_KEY_DOWN;
		ev.key.key = SDLK_RETURN;
		SDL_PushEvent(&ev);

		if (first) {
			/* Empty TYPE — just press RETURN */
			*ch = '\r';
		}
		return 1;

	} else if (strncasecmp(cmd, "WHEEL_UP", 8) == 0) {
		extern int ScrollUpRequested;
		ScrollUpRequested = 1;
		*ch = '\r';
		return 1;

	} else if (strncasecmp(cmd, "WHEEL_DOWN", 10) == 0) {
		extern int ScrollDownRequested;
		ScrollDownRequested = 1;
		*ch = '\r';
		return 1;

	} else if (strncasecmp(cmd, "WINDOW ", 7) == 0) {
		/* Die Fenstergroesse, um die Darstellung quer und hochkant
		   anzusehen. Keine Eingabe: ein leeres Ereignis, kein Zug. */
		int fw, fh;
		SDL_Window *win = SDL_GetRenderWindow(GetRenderer());
		if (sscanf(cmd + 7, "%d %d", &fw, &fh) == 2 && fw > 0 && fh > 0
		 && win) {
			SDL_SetWindowSize(win, fw, fh);
			SDL_SyncWindow(win);
			return 1;
		}

	} else if (strncasecmp(cmd, "TELEPORT ", 9) == 0) {
		unsigned tx, ty, tl = 0;
		/* Ein drittes Argument wechselt das Level -- um eine Meldung aus
		   einem Level zu sehen, ohne den Weg dorthin zu spielen. */
		if (sscanf(cmd + 9, "%u %u %u", &tx, &ty, &tl) >= 2) {
			if (tl && PuppetLevelWechsel) PuppetLevelWechsel(tl);
			Spieler.x = tx;
			Spieler.y = ty;
			fprintf(stderr, "puppet: teleported to %u,%u\n", tx, ty);
			*ch = '5'; /* wait — triggers game loop redraw */
			return 1;
		}

	} else if (strncasecmp(cmd, "ATTACK_ID ", 10) == 0 && NahAngriff) {
		unsigned id;
		if (sscanf(cmd + 10, "%u", &id) == 1 && id >= 1 && id <= AnzahlMonster) {
			fprintf(stderr, "puppet: attack monster %u (%s) at %u,%u\n",
				id, Monster[id].Name, Monster[id].x, Monster[id].y);
			NahAngriff(Monster[id].x, Monster[id].y);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "ATTACK ", 7) == 0 && NahAngriff) {
		unsigned ax, ay;
		if (sscanf(cmd + 7, "%u %u", &ax, &ay) == 2) {
			NahAngriff(ax, ay);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "PICKUP_ID ", 10) == 0 && DoGegenstand) {
		unsigned id;
		if (sscanf(cmd + 10, "%u", &id) == 1 && id >= 1 && id <= AnzahlGegen) {
			fprintf(stderr, "puppet: pickup item %u (%s) at %u,%u\n",
				id, Gegenstand[id].Name, Gegenstand[id].x, Gegenstand[id].y);
			DoGegenstand(Gegenstand[id].x, Gegenstand[id].y);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "PICKUP ", 7) == 0 && DoGegenstand) {
		unsigned px, py;
		if (sscanf(cmd + 7, "%u %u", &px, &py) == 2) {
			DoGegenstand(px, py);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "TALK_ID ", 8) == 0 && InfoMonster) {
		unsigned id;
		if (sscanf(cmd + 8, "%u", &id) == 1 && id >= 1 && id <= AnzahlMonster) {
			fprintf(stderr, "puppet: talk to monster %u (%s) at %u,%u\n",
				id, Monster[id].Name, Monster[id].x, Monster[id].y);
			InfoMonster(Monster[id].x, Monster[id].y);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "TALK ", 5) == 0 && InfoMonster) {
		unsigned tx, ty;
		if (sscanf(cmd + 5, "%u %u", &tx, &ty) == 2) {
			InfoMonster(tx, ty);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "UNEQUIP ", 8) == 0) {
		/* Move equipped item to backpack (no UI prompt) */
		GegenstandTyp *item = NULL;
		const char *slot = cmd + 8;
		if (strncasecmp(slot, "RHAND", 5) == 0)
			item = &Spieler.rechteHand;
		else if (strncasecmp(slot, "LHAND", 5) == 0)
			item = &Spieler.linkeHand;
		else if (strncasecmp(slot, "ARMOR", 5) == 0)
			item = &Spieler.Ruestung;
		else if (strncasecmp(slot, "RING", 4) == 0)
			item = &Spieler.Ring;
		if (item && item->KennNummer != 0) {
			/* Find free backpack slot */
			unsigned free_slot = 0;
			for (unsigned i = 1; i <= MaxRuck; i++)
				if (Spieler.Rucksack[i].KennNummer == 0) { free_slot = i; break; }
			if (free_slot) {
				fprintf(stderr, "puppet: unequip %s to backpack %u\n",
					item->Name, free_slot);
				Spieler.Rucksack[free_slot] = *item;
				if (item->KennNummer == GLicht) {
					item->KennNummer = 0;
					item->Name[0] = '\0';
					if (SetLightRange) Spieler.Sichtweite = SetLightRange();
				} else {
					item->KennNummer = 0;
					item->Name[0] = '\0';
				}
			} else {
				/* Backpack full — drop on ground */
				fprintf(stderr, "puppet: unequip %s to ground\n", item->Name);
				if (LegeGegenstand)
					LegeGegenstand(Spieler.x, Spieler.y, *item);
				item->KennNummer = 0;
			}
			*ch = '5';
			return 1;
		}

	} else if ((strncasecmp(cmd, "USE_BACKPACK ", 13) == 0 ||
	            strncasecmp(cmd, "EQUIP ", 6) == 0) && Nimm) {
		const char *arg = cmd[0] == 'E' || cmd[0] == 'e' ? cmd + 6 : cmd + 13;
		unsigned n;
		if (sscanf(arg, "%u", &n) == 1 && n >= 1 && n <= MaxRuck
		    && Spieler.Rucksack[n].KennNummer != 0) {
			fprintf(stderr, "puppet: use backpack %u (%s)\n",
				n, Spieler.Rucksack[n].Name);
			Nimm(n);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "USE_EQUIPPED ", 13) == 0 && Benutze) {
		const char *slot = cmd + 13;
		GegenstandTyp *item = NULL;
		if (strncasecmp(slot, "RHAND", 5) == 0 && Spieler.rechteHand.KennNummer)
			item = &Spieler.rechteHand;
		else if (strncasecmp(slot, "LHAND", 5) == 0 && Spieler.linkeHand.KennNummer)
			item = &Spieler.linkeHand;
		if (item) {
			fprintf(stderr, "puppet: use equipped %s\n", item->Name);
			Benutze(item);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "DROP ", 5) == 0 && Wegwerfen && LegeGegenstand) {
		unsigned n;
		if (sscanf(cmd + 5, "%u", &n) == 1 && n >= 1 && n <= MaxRuck
		    && Spieler.Rucksack[n].KennNummer != 0) {
			fprintf(stderr, "puppet: drop backpack %u (%s)\n",
				n, Spieler.Rucksack[n].Name);
			LegeGegenstand(Spieler.x, Spieler.y, Spieler.Rucksack[n]);
			Wegwerfen(n);
			*ch = '5';
			return 1;
		}

	} else if (strncasecmp(cmd, "DRAG ", 5) == 0
	        || strncasecmp(cmd, "WHEEL ", 6) == 0) {
		/* Nur auf der Karte bedeutet das etwas (PuppetEingabe). Hier
		   ist es nichts -- aber kein Grund, das Spiel zu beenden, und
		   das taete ein unbekannter Befehl. */
		fprintf(stderr, "puppet: %.5s outside the map is ignored\n", cmd);
		return 1;

	} else if (strncasecmp(cmd, "QUIT", 4) == 0) {
		return 0; /* signal exit */
	}

	/* Strip newline for error message */
	char trimmed[128];
	strncpy(trimmed, cmd, sizeof trimmed - 1);
	trimmed[sizeof trimmed - 1] = '\0';
	for (int i = strlen(trimmed) - 1; i >= 0 && (trimmed[i] == '\n' || trimmed[i] == '\r'); i--)
		trimmed[i] = '\0';
	fprintf(stderr, "puppet: unrecognized command '%s'\n", trimmed);
	snprintf(PuppetFehler, sizeof PuppetFehler,
	         "unrecognized command '%s'", trimmed);
	return -1;
}

/* Einen Befehl holen und deuten. Einen, den der Puppet nicht kennt, hat
   parse_command gemeldet (-1), einer ohne Eingabe ist erledigt (-2,
   KEY F1); dann wird das naechste Bild abgelegt und auf den naechsten
   gewartet. Nur QUIT und der Ablauf beenden (0). Bis
   2026-10-14 beendete jeder unbekannte Befehl das Spiel mit Exit 0. */
static int BefehlHolen(char *out, size_t outsize, int mitLos);

static int BefehlDeuten(unsigned *x, unsigned *y, BITSET *b, char *ch,
                        char *cmd, size_t cmdsize)
{
	for (;;) {
		int r = BefehlHolen(cmd, cmdsize, 0);
		if (r != 1) return r;   /* 0 Ablauf, 2 echte Eingabe */
		r = parse_command(cmd, x, y, b, ch);
		if (r != -1) PuppetFehler[0] = '\0';
		if (r >= 0) return r;
	}
}

/* ------------------------------------------------------------------ */
/* Core puppet WaitInput                                               */
/* ------------------------------------------------------------------ */

/* Ein Bild und den Zustand ablegen, "waiting" setzen und auf cmd.txt
   warten. 1 mit dem Befehl in out, 0 bei Ablauf. Gemeinsam fuer
   PuppetWaitInput und PuppetEingabe. */
static int BefehlHolen(char *out, size_t outsize, int mitLos)
{
	/* Dump frame and state */
	puppet_frame++;
	char frame_path[512];
	snprintf(frame_path, sizeof frame_path, "%s/frame_%04u.png",
	         PuppetDir, puppet_frame);
	dump_screen_png(frame_path);
	WebErstesBild();
	PuppetWriteState();

	/* Create waiting sentinel */
	char waiting_path[512];
	snprintf(waiting_path, sizeof waiting_path, "%s/waiting", PuppetDir);
	FILE *wf = fopen(waiting_path, "w");
	if (wf) {
		fprintf(wf, "%u\n", puppet_frame);
		fclose(wf);
	}

	/* Poll for cmd.txt */
	char cmd_path[512];
	snprintf(cmd_path, sizeof cmd_path, "%s/cmd.txt", PuppetDir);

	unsigned elapsed = 0;
	char gelesen[256] = "";   /* was beim letzten Blick ohne Zeilenende dastand */
	while (1) {
		FILE *cf = fopen(cmd_path, "r");
		if (cf) {
			char cmd[256] = "";
			if (fgets(cmd, sizeof cmd, cf))
				;
			fclose(cf);

			/* Erst nehmen, wenn der Befehl fertig ist.
			 *
			 * `echo ... > cmd.txt` legt die Datei an und schreibt
			 * *danach*. Wer dazwischen liest, sieht eine leere
			 * Datei -- und hier stand frueher: loeschen, weiter
			 * warten. Die Shell schrieb ihren Befehl dann in eine
			 * Datei, die es nicht mehr gab, und das Spiel wartete
			 * fuer immer auf ihn. Im Playtest sah das aus wie ein
			 * Spiel, dessen Namensfeld den Namen nicht annimmt.
			 *
			 * Fertig ist ein Befehl mit seinem Zeilenende, oder --
			 * fuer einen Schreiber, der keines setzt -- wenn er
			 * zweimal hintereinander gleich und nicht leer
			 * gelesen wurde. Vorher bleibt die Datei liegen. */
			if (cmd[0] != '\0'
			 && (strchr(cmd, '\n') || strcmp(cmd, gelesen) == 0)) {
				remove(cmd_path);
				remove(waiting_path);
				snprintf(out, outsize, "%s", cmd);
				return 1;
			}
			snprintf(gelesen, sizeof gelesen, "%s", cmd);
		}

		/* Ein Neuzeichnen, waehrend auf cmd.txt gewartet wird: ein
		   Finger wischt durch ein Gespraech (WebWischen), und das Bild
		   soll ihm folgen wie ohne Puppe. */
		{
			SDL_Event ev;
			int neu = 0;
			while (SDL_PeepEvents(&ev, 1, SDL_GETEVENT, SDL_EVENT_WINDOW_EXPOSED,
			                      SDL_EVENT_WINDOW_EXPOSED) == 1)
				neu = 1;
			if (neu) FensterNeuZeichnen();
		}

		/* Echte Eingabe, waehrend auf cmd.txt gewartet wird -- eine
		   Taste oder ein Klick. Im Browser kommt sie vom Finger und
		   von der Bildschirmtastatur (web/shell.html), und der
		   Webtest bedient beide, wie ein Handy es tut. Sie geht vor:
		   der Aufrufer nimmt sie wie ohne Puppe. Fuer Eingabe()
		   (mitLos) auch das Loslassen allein: die Spielwahl waehlt erst
		   dabei. WaitInput nicht -- dort ist ein einzelnes Loslassen der
		   Rest eines genommenen Klicks, und mit ihm wartete es blockierend
		   auf den naechsten. Am Desktop kommt keine. */
		{
			SDL_Event ev;
			if (SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT,
			                   SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN) == 1
			 || SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT,
			                   SDL_EVENT_MOUSE_BUTTON_DOWN,
			                   mitLos ? SDL_EVENT_MOUSE_BUTTON_UP
			                          : SDL_EVENT_MOUSE_BUTTON_DOWN) == 1
			 /* Und fuer Eingabe() das Rad: zwei Finger auf der Karte
			    (WebKarteZoom). WaitInput nicht -- dort weckt das Rad
			    nur, wer scrollt, und sonst wartete es echt weiter,
			    taub fuer cmd.txt. */
			 || (mitLos && SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT,
			                              SDL_EVENT_MOUSE_WHEEL,
			                              SDL_EVENT_MOUSE_WHEEL) == 1)) {
				remove(waiting_path);
				if (outsize) out[0] = '\0';
				return 2;
			}
		}

		SDL_Delay(50);
		elapsed += 50;

		if (PuppetTimeout > 0 && elapsed >= PuppetTimeout * 1000) {
			fprintf(stderr, "puppet: timeout after %u seconds "
			        "(no cmd.txt received)\n", PuppetTimeout);
			remove(waiting_path);
			return 0;
		}
	}
}

int PuppetWaitInput(unsigned *x, unsigned *y, BITSET *b, char *ch,
                    int WarteZeit)
{
	*x = 0; *y = 0; *b = 0; *ch = '\0';

	/* Timer/animation calls: auto-advance immediately */
	if (WarteZeit >= 0)
		return 1;

	/* Ein echter Klick, der kam, waehrend die Engine nicht wartete
	   (ein Gang, eine Animation): unten wuerde er weggeworfen. */
	SDL_Event ev;
	if (SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT, SDL_EVENT_MOUSE_BUTTON_DOWN,
	                   SDL_EVENT_MOUSE_BUTTON_DOWN) == 1)
		return 2;

	/* Drain non-keyboard SDL events (window, display, etc.) that
	 * the dummy driver may generate.  Only KEY_DOWN events from
	 * TYPE command pre-pushing should be returned immediately.
	 * Echte Mausereignisse bleiben liegen: das Loslassen eines Klicks,
	 * den WaitInput schon genommen hat, gehoert noch zu ihm. Weggeworfen
	 * hielt WaitInput den Knopf fuer gedrueckt, und am Handy kam jeder
	 * Rechtsklick danach als links und rechts an -- links gewann. */
	while (SDL_PeepEvents(&ev, 1, SDL_GETEVENT,
	                       SDL_EVENT_FIRST, SDL_EVENT_MOUSE_MOTION - 1) == 1
	    || SDL_PeepEvents(&ev, 1, SDL_GETEVENT,
	                       SDL_EVENT_MOUSE_REMOVED + 1, SDL_EVENT_LAST) == 1) {
		if (ev.type == SDL_EVENT_KEY_DOWN) {
			SDL_Keycode sym = ev.key.key;
			WaitInputCodepoint = 0;
			if (sym < 128)
				*ch = (char)sym;
			else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER)
				*ch = '\r';
			else if (sym == SDLK_AC_BACK)
				*ch = ZurueckTaste;
			else {
				/* Wie Keyboard() in System.c: das Atari-Byte,
				   und der Codepoint daneben -- ein Umlaut der
				   Bildschirmtastatur kommt als Codepoint. */
				unsigned char a = AtariByteFor(sym);
				if (a) {
					*ch = (char)a;
					WaitInputCodepoint = AtariCodepoint(a);
				} else if (!(sym & SDLK_SCANCODE_MASK) && sym < 0x110000) {
					*ch = (char)FremdesZeichen;
					WaitInputCodepoint = (unsigned)sym;
				} else
					*ch = '\0';
			}
			/* Kein Bild fuer eine vorgelegte Taste: es gibt eins,
			   wenn das Spiel wieder auf einen Befehl wartet. Neun
			   Bilder fuer "TYPE PRUEFLING" kosteten unter Last mehr
			   als die Frist eines Playtest-Schritts (2026-10-31). */
			return 1;
		}
		/* Ein Neuzeichnen (das Wischen im Gespraech, WebWischen) wie
		   WaitInput; sonst verwerfen (Groesse, Fokus ...). */
		if (ev.type == SDL_EVENT_WINDOW_EXPOSED) FensterNeuZeichnen();
	}

	char cmd[256];
	return BefehlDeuten(x, y, b, ch, cmd, sizeof cmd);
}

/* Die Ereignisse eines Befehls, der mehr als eines ergibt (ein Klick,
   ein Ziehen), werden hier der Reihe nach abgegeben. */
static EingabeTyp Anstehend[4];
static int AnstehendN, AnstehendI;

int PuppetEingabe(EingabeTyp *e)
{
	char cmd[256];
	unsigned x, y;
	BITSET b;
	char ch;
	memset(e, 0, sizeof *e);
	if (AnstehendI < AnstehendN) {
		*e = Anstehend[AnstehendI++];
		return 1;
	}
	AnstehendN = AnstehendI = 0;
	for (;;) {
		int x1, y1, x2, y2, r;
		float n;
		r = BefehlHolen(cmd, sizeof cmd, 1);
		if (r != 1) return r;   /* 0 Ablauf, 2 echte Eingabe */
		if (strncasecmp(cmd, "DRAG ", 5) == 0
		 && sscanf(cmd + 5, "%d %d %d %d", &x1, &y1, &x2, &y2) == 4) {
			Anstehend[0].Art = EingabeDruck;
			Anstehend[0].Knopf = EingabeLinks;
			Anstehend[0].x = x1; Anstehend[0].y = y1;
			Anstehend[1].Art = EingabeBewegung;
			Anstehend[1].x = x2; Anstehend[1].y = y2;
			Anstehend[2].Art = EingabeLos;
			Anstehend[2].Knopf = EingabeLinks;
			Anstehend[2].x = x2; Anstehend[2].y = y2;
			AnstehendN = 3;
		} else if (strncasecmp(cmd, "WHEEL ", 6) == 0
		        && sscanf(cmd + 6, "%f %d %d", &n, &x1, &y1) == 3) {
			Anstehend[0].Art = EingabeRad;
			Anstehend[0].Rad = n;
			Anstehend[0].x = x1; Anstehend[0].y = y1;
			AnstehendN = 1;
		} else {
			r = parse_command(cmd, &x, &y, &b, &ch);
			if (r != -1) PuppetFehler[0] = '\0';
			if (r < 0) continue;   /* gemeldet oder erledigt: der naechste */
			if (r == 0) return 0;
			if (ch) {
				Anstehend[0].Art = EingabeTaste;
				Anstehend[0].Taste = (unsigned char)ch;
				AnstehendN = 1;
			} else if (b) {
				int k = (MausRechts & b) ? EingabeRechts : EingabeLinks;
				Anstehend[0].Art = EingabeDruck;
				Anstehend[1].Art = EingabeLos;
				Anstehend[0].Knopf = Anstehend[1].Knopf = k;
				Anstehend[0].x = Anstehend[1].x = (int)x;
				Anstehend[0].y = Anstehend[1].y = (int)y;
				AnstehendN = 2;
			} else
				return 1;   /* ein Befehl ohne Eingabe */
		}
		break;
	}
	*e = Anstehend[AnstehendI++];
	return 1;
}

/* ------------------------------------------------------------------ */
/* Init / Shutdown                                                     */
/* ------------------------------------------------------------------ */

void PuppetInit(const char *dir)
{
	strncpy(PuppetDir, dir, sizeof PuppetDir - 1);
	PuppetDir[sizeof PuppetDir - 1] = '\0';

	/* Remove trailing slash */
	int len = strlen(PuppetDir);
	if (len > 1 && PuppetDir[len - 1] == '/')
		PuppetDir[len - 1] = '\0';

	puppet_mkdir_p(PuppetDir);

	/* Clean up any stale files from a previous run */
	char path[512];
	snprintf(path, sizeof path, "%s/cmd.txt", PuppetDir);
	remove(path);
	snprintf(path, sizeof path, "%s/waiting", PuppetDir);
	remove(path);
	snprintf(path, sizeof path, "%s/state.txt", PuppetDir);
	remove(path);

	PuppetMode = 1;
	puppet_frame = 0;
	/* Ein Bild der Puppe zeigt die gerechneten Flaechen, nicht das, was
	   ein Faden bis zu diesem Augenblick geschafft hat. Mit
	   HASCS_PUPPE_FAEDEN=1 rechnen sie in Faeden wie ohne Puppe -- so
	   prueft der Webtest, dass der Browser welche hat (?faeden=1); was
	   sichtbar ist, wartet die Engine ohnehin ab. */
	SceneFlaechenSofort = !(getenv("HASCS_PUPPE_FAEDEN")
	                        && atoi(getenv("HASCS_PUPPE_FAEDEN")));
	/* Und ohne Aufblenden: ein Bild der Puppe entsteht, sobald das Spiel
	   wartet, und nach einem Levelwechsel waere das der schwarze erste
	   Augenblick. */
	SceneUebergang = 0;

	fprintf(stderr, "puppet: initialized in %s (timeout=%us)\n",
	        PuppetDir, PuppetTimeout);
}

void puppet_frame_reset(void)
{
	puppet_frame = 0;
}

void PuppetShutdown(void)
{
	if (!PuppetMode) return;

	char path[512];
	snprintf(path, sizeof path, "%s/waiting", PuppetDir);
	remove(path);

	PuppetMode = 0;
	fprintf(stderr, "puppet: shutdown\n");
}

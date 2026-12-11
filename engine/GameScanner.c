/* GameScanner module — scans games/ directory and classifies adventures. */

/* strcasestr ist eine GNU-Erweiterung: glibc zeigt sie auch so, musl
   (Emscripten, die Web-Fassung) erst damit. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include "Charset.h"
#include "GameScanner.h"
#include "Global.h"   /* RulesTyp Rules */
#include "Disk.h"
#include "Output.h"   /* TextKorrekturen */
#include "System.h"  /* CacheNewGeneration */
#include "Dialog.h"  /* ClearGeneratedDialogs */
#include "RulesDialog.h"
#include <cjson/cJSON.h>
#include "Native.h"
#include "Sound.h"
#include "Graphics.h" /* GegenSprite */
#include "Output.h"   /* Assign */

/* Definitions of the globals GameScanner.h declares.
 * Every header declares these extern; this is where they live. */
char ActiveGameTitle[80];
int ActiveGameEnglisch;
char ActiveGameDir[128];
char ActiveGameVerzeichnis[128];


HASCSVersion ActiveGameVersion = HASCS_VERSION_UNKNOWN;

/* --- Der Katalog: Titel, Autor, Jahr ---------------------------------
 *
 * games/ ist ein Haufen Fundstuecke, und wer ein Spiel gemacht hat, steht
 * nur in dessen Beilegetext. games.json macht das maschinenlesbar und legt
 * es ueber das, was der Scanner findet -- ohne eine Spieldatei anzufassen.
 * Belege stehen in AUTOREN.md.
 */
static int CreditsUnmatched;

int GameCreditsUnmatched(void) { return CreditsUnmatched; }

/* Titel und Autor stehen im Katalog als UTF-8, und so kommen sie auch in
   den GameEntry: die Engine spricht UTF-8.

   Hier stand die Uebersetzung in die Codepage des ST, weil sie einmal die
   Sprache der Engine war. Nach der Umstellung war sie die falsche
   Richtung und niemandem faellt so etwas von selbst auf -- das
   Launcher-Menue zeigte "Alien - Die R?ckkehr", weil ein rohes 0x81 in
   keiner Tabelle steht und GlyphFor daraus ein Fragezeichen macht. Das
   zweite Feld title_utf8, das es fuers Terminal gab, ist damit ueberfluessig
   geworden und weg: ein Titel, eine Kodierung. */

/* Ob ein Schluessel aus games.json dieses Verzeichnis meint: genau, oder
   in der Form einer nativen Kopie (hascs4 --convert, die Werkstatt), die
   "/" durch "_" ersetzt -- Agent des Herzogs/AGENT wird
   HASCS_II_Agent_des_Herzogs_AGENT. */
static int KatalogSchluesselPasst(const char *verzeichnis, const char *schluessel)
{
	size_t k;
	if (strcmp(verzeichnis, schluessel) == 0) return 1;
	for (k = 0; schluessel[k] && verzeichnis[k]; k++)
		if (verzeichnis[k] != (schluessel[k] == '/' ? '_' : schluessel[k]))
			return 0;
	return schluessel[k] == 0 && verzeichnis[k] == 0;
}

/* Ein Text aus dem Katalog in ein Feld; was nicht passt, wird gemeldet,
   nicht still abgeschnitten -- ein halber Kurztext stuende sonst so in
   der Spielauswahl. */
static void KatalogText(char *ziel, size_t groesse, const cJSON *e,
                        const char *name, const char *spiel)
{
	const cJSON *v = cJSON_GetObjectItem(e, name);
	if (!v || !cJSON_IsString(v)) return;
	if (snprintf(ziel, groesse, "%s", v->valuestring) >= (int)groesse)
		fprintf(stderr, "FEHLER: games.json: %s von %s ist zu lang\n",
		        name, spiel);
}

/* Was die Spielauswahl braucht (Lew Palm, 2026-10-20): Gruppe, Rang,
   Einstieg, Etiketten, Kurztext, Starthilfe, Tipps -- oder, statt einer
   eigenen Zeile, das Spiel, unter dem es steht. */
static void AuswahlLesen(GameEntry *g, const cJSON *e)
{
	const cJSON *v;
	v = cJSON_GetObjectItem(e, "gruppe");
	if (v && cJSON_IsString(v)) {
		if (strcmp(v->valuestring, "gross") == 0) g->gruppe = SpielGruppeGross;
		else if (strcmp(v->valuestring, "weitere") == 0) g->gruppe = SpielGruppeWeitere;
		else if (strcmp(v->valuestring, "fund") == 0) g->gruppe = SpielGruppeFund;
		else fprintf(stderr, "FEHLER: games.json: unbekannte Gruppe '%s' bei %s\n",
		             v->valuestring, g->dir_name);
	}
	v = cJSON_GetObjectItem(e, "rang");
	if (v && cJSON_IsNumber(v)) g->rang = v->valueint;
	v = cJSON_GetObjectItem(e, "einstieg");
	g->einstieg = v && cJSON_IsTrue(v);
	v = cJSON_GetObjectItem(e, "etiketten");
	if (v && cJSON_IsArray(v)) {
		const cJSON *t;
		size_t n = 0;
		g->etiketten[0] = 0;
		cJSON_ArrayForEach(t, v) {
			if (!cJSON_IsString(t)) continue;
			n += (size_t)snprintf(g->etiketten + n, n < sizeof g->etiketten
			                      ? sizeof g->etiketten - n : 0, "%s%s",
			                      n ? " · " : "", t->valuestring);
		}
		if (n >= sizeof g->etiketten)
			fprintf(stderr, "FEHLER: games.json: etiketten von %s sind zu lang\n",
			        g->dir_name);
	}
	KatalogText(g->kuerzel, sizeof g->kuerzel, e, "kuerzel", g->dir_name);
	KatalogText(g->kurztext, sizeof g->kurztext, e, "kurztext", g->dir_name);
	KatalogText(g->hinweise, sizeof g->hinweise, e, "hinweise", g->dir_name);
	KatalogText(g->tipps, sizeof g->tipps, e, "tipps", g->dir_name);
	KatalogText(g->notiz, sizeof g->notiz, e, "notiz", g->dir_name);
	KatalogText(g->unter, sizeof g->unter, e, "unter", g->dir_name);
	KatalogText(g->unter_text, sizeof g->unter_text, e, "unter_text", g->dir_name);
	/* Eigene Namen fuer Klassen und Startausruestung, in der Folge der
	   Klassen (Krieger, Abenteurer, Magier, Priester, Amazone) und ihrer
	   Stuecke im Rucksack. */
	v = cJSON_GetObjectItem(e, "klassen");
	if (v && cJSON_IsArray(v)) {
		int k = 0;
		const cJSON *kl;
		cJSON_ArrayForEach(kl, v) {
			const cJSON *aus = cJSON_GetObjectItem(kl, "ausruestung"), *t;
			int i = 0;
			if (k >= 5) {
				fprintf(stderr, "FEHLER: games.json: mehr als fuenf Klassen bei %s\n",
				        g->dir_name);
				break;
			}
			KatalogText(g->klasse[k], sizeof g->klasse[k], kl, "name", g->dir_name);
			if (aus && cJSON_IsArray(aus))
				cJSON_ArrayForEach(t, aus) {
					if (i >= 4 || !cJSON_IsString(t)) break;
					if (snprintf(g->klasseAus[k][i], sizeof g->klasseAus[k][i], "%s",
					             t->valuestring) >= (int)sizeof g->klasseAus[k][i])
						fprintf(stderr, "FEHLER: games.json: %s ist zu lang\n",
						        t->valuestring);
					i++;
				}
			k++;
		}
	}
	/* Berichtigte Texte: ein Tippfehler des Autors in seiner Tabelle,
	   Nummer und Text (Rhodùns "Dein Nameö", 2026-10-26). */
	v = cJSON_GetObjectItem(e, "texte");
	g->texteZahl = 0;
	if (v && cJSON_IsObject(v)) {
		const cJSON *t;
		cJSON_ArrayForEach(t, v) {
			char *ende;
			unsigned long nr = strtoul(t->string, &ende, 10);
			if (!cJSON_IsString(t) || *ende || ende == t->string
			    || g->texteZahl >= (int)(sizeof g->texte / sizeof g->texte[0])) {
				fprintf(stderr, "FEHLER: games.json: texte \"%s\" von %s\n",
				        t->string, g->dir_name);
				continue;
			}
			g->texte[g->texteZahl].nr = (unsigned)nr;
			if (snprintf(g->texte[g->texteZahl].text,
			             sizeof g->texte[g->texteZahl].text, "%s",
			             t->valuestring)
			    >= (int)sizeof g->texte[g->texteZahl].text) {
				fprintf(stderr, "FEHLER: games.json: Text %lu von %s ist zu lang\n",
				        nr, g->dir_name);
				continue;
			}
			g->texteZahl++;
		}
	}
}

/* Was games.json an Regeln ueber ein Spiel legt: eigene Namen fuer seine
   Klassen und deren Startausruestung (2026-10-20). Nur Namen -- die Werte
   bleiben die des Originals. Was der Katalog nicht nennt, bleibt, wie es
   ist; ein natives Spiel bringt die Namen ohnehin in rules.json mit. */
static void KatalogRegeln(const GameEntry *e)
{
	int k, i;
	TextKorrekturZahl = 0;
	for (k = 0; k < e->texteZahl && k < TextKorrekturMax; k++) {
		TextKorrekturen[k].Nummer = e->texte[k].nr;
		snprintf(TextKorrekturen[k].String, sizeof TextKorrekturen[k].String,
		         "%s", e->texte[k].text);
		TextKorrekturZahl++;
	}
	for (k = 0; k < MaxClasses && k < 5; k++) {
		if (e->klasse[k][0])
			snprintf(Rules.ClassName[k], sizeof Rules.ClassName[k], "%s",
			         e->klasse[k]);
		for (i = 0; i < MaxStartItems && i < 4; i++)
			if (e->klasseAus[k][i][0])
				snprintf(Rules.ClassStart[k].Item[i].Name,
				         sizeof Rules.ClassStart[k].Item[i].Name, "%s",
				         e->klasseAus[k][i]);
	}
}

int LoadGameCredits(GameCatalog *catalog, const char *path)
{
	FILE *f = fopen(path, "rb");
	char *text;
	long size;
	cJSON *j, *spiele, *e;
	int getroffen = 0;

	CreditsUnmatched = 0;
	if (!f) return -1;
	fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
	if (size <= 0) { fclose(f); return -1; }
	text = malloc((size_t)size + 1);
	if (!text) { fclose(f); return -1; }
	if (fread(text, 1, (size_t)size, f) != (size_t)size) {
		fclose(f); free(text); return -1;
	}
	fclose(f);
	text[size] = 0;

	j = cJSON_Parse(text);
	free(text);
	if (!j) return -1;
	spiele = cJSON_GetObjectItem(j, "spiele");
	if (!spiele) { cJSON_Delete(j); return -1; }

	for (e = spiele->child; e; e = e->next) {
		cJSON *v;
		int i, passt = 0;
		if (!e->string) continue;
		for (i = 0; i < catalog->count; i++) {
			if (!KatalogSchluesselPasst(catalog->games[i].dir_name, e->string))
				continue;
			passt = 1;
			v = cJSON_GetObjectItem(e, "titel");
			if (v && cJSON_IsString(v) && v->valuestring[0])
				snprintf(catalog->games[i].title,
					 sizeof catalog->games[i].title,
					 "%s", v->valuestring);
			v = cJSON_GetObjectItem(e, "autor");
			if (v && cJSON_IsString(v))
				snprintf(catalog->games[i].author,
					 sizeof catalog->games[i].author,
					 "%s", v->valuestring);
			v = cJSON_GetObjectItem(e, "jahr");
			if (v && cJSON_IsString(v))
				snprintf(catalog->games[i].year,
					 sizeof catalog->games[i].year,
					 "%s", v->valuestring);
			AuswahlLesen(&catalog->games[i], e);
			getroffen++;
		}
		if (!passt) CreditsUnmatched++;
	}
	cJSON_Delete(j);
	/* Ein Unterpunkt nennt sein Spiel nach dem Original; in einer Kopie
	   heisst es mit "_" statt "/". */
	for (int i = 0; i < catalog->count; i++) {
		GameEntry *g = &catalog->games[i];
		int k, da = 0;
		if (!g->unter[0]) continue;
		for (k = 0; k < catalog->count; k++)
			if (strcmp(catalog->games[k].dir_name, g->unter) == 0) da = 1;
		for (k = 0; k < catalog->count && !da; k++)
			if (KatalogSchluesselPasst(catalog->games[k].dir_name, g->unter)) {
				char name[sizeof g->unter];
				snprintf(name, sizeof name, "%s", catalog->games[k].dir_name);
				memcpy(g->unter, name, sizeof name);
				da = 1;
			}
	}
	return getroffen;
}

char DialogPrefix[20] = "DIALOG";

/* ---- helpers --------------------------------------------------------- */

/* Ein Pfad, der nicht in seinen Puffer passte. Die Helfer unten kuerzen
   nicht -- ein gekuerzter Pfad nennt ein anderes Verzeichnis --, sondern
   lassen das Ziel leer und setzen dies. Wer einen Eintrag fuellt
   (add_entry) oder Pfade setzt (ActivateGame), loescht es vorher und
   fragt es danach: so meldet ein Spiel, das zu tief liegt, sich selbst,
   statt still mit fehlenden Verzeichnissen in der Liste zu stehen
   (Editor-Befund 4, 2026-10-10). */
static int PfadZuLang;

/* Path concatenation. A result that does not fit is not shortened: dst is
   left empty and PfadZuLang set. a may be dst itself (a slash appended to
   a path in place): memmove, never snprintf onto its own source. */
static void path_join(char *dst, int dst_size, const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    if (dst_size <= 0 || la + lb >= (size_t)dst_size) {
        if (dst_size > 0) dst[0] = '\0';
        PfadZuLang = 1;
        return;
    }
    memmove(dst, a, la);
    memmove(dst + la, b, lb + 1);
}

/* Ein Datei- oder Verzeichnisname, ganz oder gar nicht: 0 und dst leer,
   wenn er nicht passt -- gekuerzt nennt er eine andere Datei. */
static int NameKopieren(char *dst, int dst_size, const char *src)
{
    size_t l = strlen(src);
    if (dst_size <= 0 || l >= (size_t)dst_size) {
        if (dst_size > 0) dst[0] = '\0';
        return 0;
    }
    memcpy(dst, src, l + 1);
    return 1;
}

static void path_join_slash(char *dst, int dst_size, const char *a, const char *b)
{
    int n = snprintf(dst, dst_size, "%s/%s", a, b);
    if (n >= dst_size) { dst[0] = '\0'; PfadZuLang = 1; }
}

/* An Verzeichnis dir ein '/', wenn es noch keins traegt. */
static void path_with_slash(char *dst, int dst_size, const char *dir)
{
    size_t l = strlen(dir);
    path_join(dst, dst_size, dir, (l && dir[l - 1] == '/') ? "" : "/");
}

int FindFileCI(const char *dir, const char *name, char *result)
{
    DIR *d = opendir(dir);
    if (!d) return 0;

    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        /* result fasst 256 (die Aufrufer); ein laengerer Name ist nicht
           gefunden, statt gekuerzt eine andere Datei zu nennen. */
        if (strcasecmp(e->d_name, name) == 0 && NameKopieren(result, 256, e->d_name)) {
            closedir(d);
            return 1;
        }
    }
    closedir(d);
    return 0;
}

/* Check if a file/directory exists under dir (case-insensitive). */
static int has_entry_ci(const char *dir, const char *name)
{
    char buf[256];
    return FindFileCI(dir, name, buf);
}

/* Check if dir/name is a directory (case-insensitive).
 * If found, writes the actual path into fullpath, which holds size bytes.
 * A path that does not fit is not found: a shortened path names another
 * directory. Until the review of 2026-10-09 (N10) this wrote up to 1024
 * bytes into the 512 its callers give it. */
static int is_subdir_ci(const char *dir, const char *name, char *fullpath,
                        size_t size)
{
    char actual[256];
    if (!FindFileCI(dir, name, actual))
        return 0;
    if ((size_t)snprintf(fullpath, size, "%s/%s", dir, actual) >= size) {
        fullpath[0] = '\0';
        PfadZuLang = 1;
        return 0;
    }
    struct stat st;
    return stat(fullpath, &st) == 0 && S_ISDIR(st.st_mode);
}

/* Find first file matching a suffix (case-insensitive) in dir.
 * Writes the filename (not path) into result. Returns 1 if found. */
static int find_file_with_suffix(const char *dir, const char *suffix,
                                 char *result, int result_size)
{
    DIR *d = opendir(dir);
    if (!d) return 0;

    struct dirent *e;
    int slen = strlen(suffix);
    while ((e = readdir(d)) != NULL) {
        int nlen = strlen(e->d_name);
        if (nlen > slen &&
            strcasecmp(e->d_name + nlen - slen, suffix) == 0
            && NameKopieren(result, result_size, e->d_name)) {
            closedir(d);
            return 1;
        }
    }
    closedir(d);
    return 0;
}

/* Eine .SPR-Datei in dir: die alphabetisch erste, nicht die erste, die readdir liefert: an ihr
   haengt, welche Systembank und Schrift HASCS I und II von einem
   HASCS-III-Spiel leihen (SchriftBereitstellen). Beim glaesernen Schwert
   war das am Desktop welt.spr und im Browser tomb.spr -- 114 Systembilder
   und 128 Zeichen anders (2026-10-21). Dieselbe Regel wie find_satz. */
static int find_spr(const char *dir, char *result, int size)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char bester[256] = "";
    if (!d) return 0;
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        /* Nur was ganz ins Ziel passt. */
        if (n <= 4 || n >= (size_t)size
         || strcasecmp(e->d_name + n - 4, ".SPR") != 0)
            continue;
        if (!bester[0] || strcasecmp(e->d_name, bester) < 0)
            NameKopieren(bester, sizeof bester, e->d_name);
    }
    closedir(d);
    if (!bester[0]) return 0;
    return NameKopieren(result, size, bester);
}

/* Find a .DAT file in dir. Returns 1 if found, stores filename in result. */
static int find_dat(const char *dir, char *result, int size)
{
    return find_file_with_suffix(dir, ".DAT", result, size);
}

/* Muster und Daten eines Satzes: X.SPR mit X.DAT.
 *
 * Bis 2026-10-11 suchte der Scanner beide getrennt und nahm, was readdir
 * zuerst lieferte -- in Ueber Nedimor SF.SPR mit FANTASY.DAT, in Schatten
 * ueber Rhoden FINAL.SPR mit HASCS_II.DAT, in drei weiteren Spielen
 * passte es nur, weil das Dateisystem die Dateien zufaellig in der
 * richtigen Folge lieferte. Ein Satz ist ein Paar; das Original laedt
 * beide immer zusammen (HASCS_II.204/HASCSDIS.MOD:459-465).
 *
 * Unter mehreren Paaren gilt das, das das Original ohne Angabe laedt
 * (HASCS_II, HASCSDIS.MOD:456-458), sonst das alphabetisch erste --
 * nicht das, das readdir zufaellig zuerst nennt. Ohne ein Paar bleibt es
 * beim Alten: die erste SPR und die erste DAT. 1, wenn ein Paar
 * gefunden wurde. */
static int find_satz(const char *dir, char *spr, int ssize, char *dat, int dsize)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char bester[256] = "";
    int bester_vorgabe = 0;
    if (!d) return 0;
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        char stamm[256], datname[256 + 8];
        int vorgabe;
        /* Nur ein Paar, dessen Namen ganz in ihre Ziele passen. */
        if (n <= 4 || n >= sizeof stamm || n >= (size_t)ssize || n >= (size_t)dsize
         || strcasecmp(e->d_name + n - 4, ".SPR") != 0)
            continue;
        memcpy(stamm, e->d_name, n - 4);
        stamm[n - 4] = '\0';
        memcpy(datname, stamm, n - 4);
        memcpy(datname + n - 4, ".DAT", 5);
        if (!FindFileCI(dir, datname, datname)) continue;
        vorgabe = strcasecmp(stamm, "HASCS_II") == 0;
        if (bester[0] && (bester_vorgabe > vorgabe
                          || (bester_vorgabe == vorgabe
                              && strcasecmp(bester, e->d_name) <= 0)))
            continue;
        NameKopieren(bester, sizeof bester, e->d_name);
        bester_vorgabe = vorgabe;
        NameKopieren(dat, dsize, datname);   /* passt: so lang wie die SPR */
    }
    closedir(d);
    if (!bester[0]) return 0;
    return NameKopieren(spr, ssize, bester);
}

/* Find a .CFG file in dir. Returns 1 if found, stores filename in result. */
static int find_cfg(const char *dir, char *result, int size)
{
    return find_file_with_suffix(dir, ".CFG", result, size);
}

/* Find a directory matching name (case-insensitive) under dir.
 * Writes the actual directory name into actual_name. */
static int find_dir_ci(const char *dir, const char *name,
                       char *actual_name, int name_size)
{
    char actual[256];
    if (!FindFileCI(dir, name, actual))
        return 0;
    char fullpath[DateiPfadLaenge];
    if (snprintf(fullpath, sizeof fullpath, "%s/%s", dir, actual) >= (int)sizeof fullpath) {
        PfadZuLang = 1;
        return 0;
    }
    struct stat st;
    if (stat(fullpath, &st) != 0 || !S_ISDIR(st.st_mode))
        return 0;
    return NameKopieren(actual_name, name_size, actual);
}

/* ---- title extraction ------------------------------------------------ */

void TitleFromDirName(const char *dir_name, char *title, int title_size)
{
    const char *p = dir_name;

    /* Strip known prefixes (longest first) */
    if (strncmp(p, "HASCS_III_", 10) == 0)
        p += 10;
    else if (strncmp(p, "HASCS_II_", 9) == 0)
        p += 9;
    else if (strncmp(p, "HASCS_", 6) == 0)
        p += 6;

    /* Copy, replacing underscores with spaces */
    int i = 0;
    while (*p && i < title_size - 1) {
        title[i++] = (*p == '_') ? ' ' : *p;
        p++;
    }
    title[i] = '\0';
}

const char *VersionName(HASCSVersion v)
{
    switch (v) {
    case HASCS_VERSION_I:   return "HASCS I";
    case HASCS_VERSION_II:  return "HASCS II";
    case HASCS_VERSION_III: return "HASCS III";
    /* Im Katalog steht ein Spiel ohne Generation nur, wenn es ein game.json
       traegt (add_native_entry): ein Spiel im Format von HASCS IV, etwa
       eines, das der Editor geschrieben hat. */
    case HASCS_VERSION_UNKNOWN: return "HASCS IV";
    default:                return "Unknown";
    }
}

/* ---- version detection ----------------------------------------------- */

/* HASCS I stores 3 sprite banks of 80 sprites at 32 bytes each; HASCS II
 * stores 4 banks of 120. The sprite file therefore states the data format
 * outright — and the format is what the engine has to follow, because a
 * HASCS I item record is 14 bytes and a HASCS II one is 42.
 *
 * A program filename says nothing about that. Vartoria ships HASCS I data
 * (9400-byte DAT, 7680-byte SPR, an inscriptions directory) next to a file
 * called hascs_ii.prg, and was detected as HASCS II on the strength of that
 * name alone. Its 14-byte item records were then read as 42-byte ones, so
 * every item arrived with an empty name, KennNummer 0 and a sprite index
 * lifted out of the middle of a neighbouring record. */
#define V1_SPR_BYTES (3 * 80 * 32)

static int has_v1_sprite_file(const char *dir_path)
{
    static const char *candidates[] = { "hascs.spr", "hascs_ii.spr", NULL };
    for (int i = 0; candidates[i]; i++) {
        char found[256], full[DateiPfadLaenge];
        struct stat st;
        if (!FindFileCI(dir_path, candidates[i], found))
            continue;
        snprintf(full, sizeof full, "%s%s%s", dir_path,
                 (dir_path[0] && dir_path[strlen(dir_path) - 1] == '/')
                     ? "" : "/",
                 found);
        if (stat(full, &st) == 0)
            return st.st_size == V1_SPR_BYTES;
    }
    return 0;
}

/* Detect version for a single game directory. Returns HASCS_VERSION_UNKNOWN
 * if no recognizable game files are found (directory may contain sub-scenarios). */
static HASCSVersion detect_version(const char *dir_path)
{
    /* Priority 1: HASCSIII.PRG → HASCS III */
    if (has_entry_ci(dir_path, "hascsiii.prg"))
        return HASCS_VERSION_III;

    /* Priority 2: HASCS.CFG (without HASCS_II.PRG) → HASCS III */
    if (has_entry_ci(dir_path, "hascs.cfg") &&
        !has_entry_ci(dir_path, "hascs_ii.prg"))
        return HASCS_VERSION_III;

    /* Priority 3: HASCS_II.PRG or HASCS_II.CFG → HASCS II,
     * unless the sprite file says the data is HASCS I. */
    if (has_entry_ci(dir_path, "hascs_ii.prg") ||
        has_entry_ci(dir_path, "hascs_ii.cfg"))
        return has_v1_sprite_file(dir_path) ? HASCS_VERSION_I
                                            : HASCS_VERSION_II;

    /* Priority 4: HASCS.PRG → HASCS I */
    if (has_entry_ci(dir_path, "hascs.prg"))
        return HASCS_VERSION_I;

    return HASCS_VERSION_UNKNOWN;
}

/* ---- language detection (HASCS III) ---------------------------------- */

static const char *known_languages[] = {
    "deutsch", "english", "francais", "italiano", NULL
};

static const char *display_names[] = {
    "Deutsch", "English", "Francais", "Italiano"
};

static void detect_languages(GameEntry *entry)
{
    entry->num_languages = 0;

    /* Check for language subdirectories (e.g. DEUTSCH/, ENGLISH/) */
    for (int i = 0; known_languages[i]; i++) {
        char subpath[DateiPfadLaenge];
        int l = entry->num_languages;
        if (l >= MAX_LANGUAGES) break;
        /* Gleich ins Feld: es passt, oder es ist nicht diese Sprache. */
        if (find_dir_ci(entry->dir_path, known_languages[i],
                        entry->languages[l].lang_code,
                        sizeof entry->languages[l].lang_code)) {
            /* Verify it has a SYSTEM/ subdirectory (hallmark of HASCS III) */
            path_join_slash(subpath, sizeof subpath, entry->dir_path,
                            entry->languages[l].lang_code);
            char sys_actual[256];
            if (subpath[0] && find_dir_ci(subpath, "system", sys_actual, sizeof sys_actual)) {
                NameKopieren(entry->languages[l].display_name,
                             sizeof entry->languages[l].display_name, display_names[i]);

                /* Look for a language-specific CFG file.
                 * Convention: HASCS.CFG = default (first language),
                 * ENGLISH.CFG = English variant, etc. */
                entry->languages[l].cfg_file[0] = '\0';
                entry->num_languages++;
            } else
                entry->languages[l].lang_code[0] = '\0';  /* keine Sprache */
        }
    }

    /* If no language subdirs found, check for flat layout (SYSTEM/ at root) */
    if (entry->num_languages == 0) {
        char sys_actual[256];
        if (find_dir_ci(entry->dir_path, "system", sys_actual, sizeof sys_actual)) {
            entry->num_languages = 1;
            entry->languages[0].lang_code[0] = '\0';  /* flat, no lang subdir */
            strncpy(entry->languages[0].display_name, "Deutsch",
                    sizeof entry->languages[0].display_name - 1);
        }
    }

    /* Now find CFG files and assign them to languages */
    DIR *d = opendir(entry->dir_path);
    if (!d) return;

    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        int nlen = strlen(e->d_name);
        if (nlen < 5) continue;
        if (strcasecmp(e->d_name + nlen - 4, ".CFG") != 0) continue;

        /* HASCS.CFG → assign to first language (usually Deutsch) */
        if (strcasecmp(e->d_name, "hascs.cfg") == 0) {
            if (entry->num_languages > 0)
                path_join(entry->languages[0].cfg_file,
                          sizeof entry->languages[0].cfg_file,
                          entry->dir_path, e->d_name);
        }
        /* ENGLISH.CFG → find the English language entry */
        else if (strcasecmp(e->d_name, "english.cfg") == 0) {
            for (int l = 0; l < entry->num_languages; l++) {
                if (strcasecmp(entry->languages[l].display_name, "English") == 0) {
                    path_join(entry->languages[l].cfg_file,
                              sizeof entry->languages[l].cfg_file,
                              entry->dir_path, e->d_name);
                    break;
                }
            }
        }
    }
    closedir(d);
}

/* ---- populate HASCS I/II entry fields -------------------------------- */

static void populate_hascs12_paths(GameEntry *entry, const char *base_dir)
{
    /* Default prg_path = base_dir (where SPR/DAT are expected) */
    path_with_slash(entry->prg_path, sizeof entry->prg_path, base_dir);

    /* Find SPR and DAT, as a pair where there is one */
    if (!find_satz(base_dir, entry->spr_file, sizeof entry->spr_file,
                   entry->dat_file, sizeof entry->dat_file)) {
        find_spr(base_dir, entry->spr_file, sizeof entry->spr_file);
        find_dat(base_dir, entry->dat_file, sizeof entry->dat_file);
    }

    /* Find MAP directory (HASCS.MAP/ or MAP/ or KARTEN/) */
    char subpath[PfadLaenge];
    if (is_subdir_ci(base_dir, "hascs.map", subpath, sizeof subpath)
     || is_subdir_ci(base_dir, "karten", subpath, sizeof subpath))
        path_with_slash(entry->map_path, sizeof entry->map_path, subpath);

    /* Find DIA directory (HASCS.DIA/ or DIALOGE/ or DIALOG/) */
    if (is_subdir_ci(base_dir, "hascs.dia", subpath, sizeof subpath)
     || is_subdir_ci(base_dir, "dialoge", subpath, sizeof subpath)) {
        path_with_slash(entry->dia_path, sizeof entry->dia_path, subpath);
    } else {
        /* Fallback: scan subdirectories for dialog files (DIALOG.NNN).
         * Handles games like Jenseits des Flusses where dialogs live
         * in chapter subdirectories (HASCS1/, HASCS3/). */
        DIR *dd = opendir(base_dir);
        if (dd) {
            struct dirent *de;
            while ((de = readdir(dd)) != NULL) {
                if (de->d_name[0] == '.') continue;
                char candidate[PfadLaenge];
                path_join_slash(candidate, sizeof candidate, base_dir, de->d_name);
                if (!candidate[0]) continue;
                struct stat dst;
                if (stat(candidate, &dst) != 0 || !S_ISDIR(dst.st_mode))
                    continue;
                char dummy[256];
                if (find_file_with_suffix(candidate, ".000", dummy, sizeof dummy)) {
                    path_with_slash(entry->dia_path, sizeof entry->dia_path,
                                    candidate);
                    break;
                }
            }
            closedir(dd);
        }
    }

    /* For HASCS II with SYSTEM/ subdir, look for SPR/DAT there too */
    if ((entry->spr_file[0] == '\0' || entry->dat_file[0] == '\0') &&
        is_subdir_ci(base_dir, "system", subpath, sizeof subpath)) {
        int paar = !entry->spr_file[0] && !entry->dat_file[0]
            && find_satz(subpath, entry->spr_file, sizeof entry->spr_file,
                         entry->dat_file, sizeof entry->dat_file);
        if (!paar && entry->spr_file[0] == '\0')
            find_spr(subpath, entry->spr_file, sizeof entry->spr_file);
        if (!paar && entry->dat_file[0] == '\0')
            find_dat(subpath, entry->dat_file, sizeof entry->dat_file);
        /* If SPR/DAT were found in SYSTEM/, update prg_path */
        if (entry->spr_file[0] != '\0')
            path_with_slash(entry->prg_path, sizeof entry->prg_path, subpath);
    }

    /* Single language for HASCS I/II */
    entry->num_languages = 1;
    entry->languages[0].lang_code[0] = '\0';
    strncpy(entry->languages[0].display_name, "Deutsch",
            sizeof entry->languages[0].display_name - 1);
    entry->languages[0].cfg_file[0] = '\0';

    /* Check for a CFG file (some HASCS II games have one) */
    char cfg_name[256];
    if (find_cfg(base_dir, cfg_name, sizeof cfg_name)) {
        path_join(entry->languages[0].cfg_file,
                  sizeof entry->languages[0].cfg_file,
                  entry->dir_path, cfg_name);
    }
}

/* ---- populate HASCS III sprite path (for bootstrap) ----------------- */

/* Find the first .SPR file in a V3 game's SYSTEM directory so that the
 * main() bootstrap loop can load font sprites before the game menu. */
static void populate_hascs3_sprite_path(GameEntry *entry)
{
    for (int l = 0; l < entry->num_languages; l++) {
        char base[PfadLaenge];
        if (entry->languages[l].lang_code[0] != '\0') {
            path_join(base, sizeof base,
                      entry->dir_path, entry->languages[l].lang_code);
        } else {
            strncpy(base, entry->dir_path, sizeof base - 1);
            base[sizeof base - 1] = '\0';
            int len = strlen(base);
            if (len > 0 && base[len - 1] == '/')
                base[len - 1] = '\0';
        }

        char subpath[PfadLaenge];
        if (is_subdir_ci(base, "system", subpath, sizeof subpath)
         && find_spr(subpath, entry->spr_file, sizeof entry->spr_file)) {
            path_join(entry->prg_path, sizeof entry->prg_path, subpath, "/");
            return;
        }
    }
}

/* ---- add a game entry ------------------------------------------------ */

/* Ein Spiel, dessen Pfade der Katalog nicht fassen kann, kommt nicht hinein
   -- aber nicht still: es lag frueher einfach nicht in der Liste, oder
   schlimmer, mit leeren Verzeichnissen darin. */
static int eintrag_zu_lang(const char *dir_path)
{
    char msg[PfadMeldungLaenge];
    snprintf(msg, sizeof msg,
             "Spiel uebergangen, ein Pfad darin waere laenger als %d Zeichen: %s",
             PfadLaenge - 1, dir_path);
    Error(msg, 1);
    return 0;
}

static int add_entry(GameCatalog *catalog, const char *dir_path,
                     const char *dir_name, HASCSVersion version)
{
    if (catalog->count >= MAX_GAMES)
        return 0;

    GameEntry *entry = &catalog->games[catalog->count];
    memset(entry, 0, sizeof *entry);

    PfadZuLang = 0;
    path_with_slash(entry->dir_path, sizeof entry->dir_path, dir_path);
    if (PfadZuLang || !NameKopieren(entry->dir_name, sizeof entry->dir_name, dir_name))
        return eintrag_zu_lang(dir_path);
    entry->version = version;

    TitleFromDirName(dir_name, entry->title, sizeof entry->title);

    if (version == HASCS_VERSION_III) {
        detect_languages(entry);
        /* Try to extract a richer title from the INI file */
        ExtractTitle(entry, 0);
        /* Find SPR file so the bootstrap loop can load font sprites */
        populate_hascs3_sprite_path(entry);
    } else {
        populate_hascs12_paths(entry, dir_path);
    }

    if (PfadZuLang)
        return eintrag_zu_lang(dir_path);
    catalog->count++;
    return 1;
}

/* ---- scan subdirectories for multi-scenario games -------------------- */

static void scan_subdirectories(GameCatalog *catalog, const char *parent_path,
                                const char *parent_name)
{
    DIR *d = opendir(parent_path);
    if (!d) return;

    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;

        char subpath[DateiPfadLaenge];
        if (snprintf(subpath, sizeof subpath, "%s/%s", parent_path, e->d_name)
            >= (int)sizeof subpath) {
            eintrag_zu_lang(parent_path);
            continue;
        }

        struct stat st;
        if (stat(subpath, &st) != 0 || !S_ISDIR(st.st_mode))
            continue;

        HASCSVersion v = detect_version(subpath);
        if (v != HASCS_VERSION_UNKNOWN) {
            /* Build a combined name: "ParentDir/SubDir" */
            char combined[2 * 256];
            path_join_slash(combined, sizeof combined, parent_name, e->d_name);
            add_entry(catalog, subpath, combined, v);
        }
    }
    closedir(d);
}

/* ---- main scan ------------------------------------------------------- */

/* Compare function for qsort — sort GameEntry by dir_name. */
static int compare_entries(const void *a, const void *b)
{
    const GameEntry *ea = (const GameEntry *)a;
    const GameEntry *eb = (const GameEntry *)b;
    return strcasecmp(ea->dir_name, eb->dir_name);
}

/* A native game's pieces sit where the path globals already look for them,
   so the catalogue entry is the same shape as any other -- only the version
   is missing, on purpose. */
static int add_native_entry(GameCatalog *catalog, const char *dir_path,
                            const char *dir_name)
{
    /* So gross wie ihre Felder im Eintrag: NativeGameInfo gibt nur, was
       ganz passt, und kopiert wird es dann ungekuerzt. */
    char title[sizeof ((GameEntry *)0)->title];
    char spr[sizeof ((GameEntry *)0)->spr_file], dat[sizeof ((GameEntry *)0)->dat_file];

    if (catalog->count >= MAX_GAMES) return 0;
    if (!NativeGameInfo(dir_path, title, sizeof title,
                        spr, sizeof spr, dat, sizeof dat)) return 0;

    GameEntry *entry = &catalog->games[catalog->count];
    memset(entry, 0, sizeof *entry);
    PfadZuLang = 0;
    path_with_slash(entry->dir_path, sizeof entry->dir_path, dir_path);
    if (!NameKopieren(entry->dir_name, sizeof entry->dir_name, dir_name))
        PfadZuLang = 1;
    entry->version = HASCS_VERSION_UNKNOWN;
    if (title[0])
        memcpy(entry->title, title, sizeof title);
    else
        TitleFromDirName(dir_name, entry->title, sizeof entry->title);

    path_join(entry->prg_path, sizeof entry->prg_path, dir_path, "/SYSTEM/");
    path_join(entry->map_path, sizeof entry->map_path, dir_path, "/MAPS/");
    path_join(entry->dia_path, sizeof entry->dia_path, dir_path, "/DIALOGE/");
    memcpy(entry->spr_file, spr, sizeof spr);
    memcpy(entry->dat_file, dat, sizeof dat);
    if (PfadZuLang || strlen(dir_name) >= sizeof entry->dir_name) {
        /* Erkannt ist es: kein anderer Leser soll es noch versuchen. */
        eintrag_zu_lang(dir_path);
        return 1;
    }
    catalog->count++;
    return 1;
}

int ScanGames(GameCatalog *catalog, const char *games_dir)
{
    memset(catalog, 0, sizeof *catalog);

    DIR *d = opendir(games_dir);
    if (!d) return 0;

    struct dirent *e;
    while ((e = readdir(d)) != NULL && catalog->count < MAX_GAMES) {
        if (e->d_name[0] == '.') continue;

        char dir_path[DateiPfadLaenge];
        if (snprintf(dir_path, sizeof dir_path, "%s/%s", games_dir, e->d_name)
            >= (int)sizeof dir_path) {
            eintrag_zu_lang(games_dir);
            continue;
        }

        struct stat st;
        if (stat(dir_path, &st) != 0 || !S_ISDIR(st.st_mode))
            continue;

        /* A native HASCS IV game says so itself, and says it first: it has
           no PRG to sniff and no sprite file whose size gives it away. Its
           version stays UNKNOWN, which is the whole point -- nothing it
           does depends on a generation. */
        if (add_native_entry(catalog, dir_path, e->d_name))
            continue;

        HASCSVersion v = detect_version(dir_path);
        if (v != HASCS_VERSION_UNKNOWN) {
            add_entry(catalog, dir_path, e->d_name, v);
        } else {
            /* No version detected at root — scan subdirectories
             * for multi-scenario games (e.g. Agent_des_Herzogs/AGENT). */
            scan_subdirectories(catalog, dir_path, e->d_name);
        }
    }
    closedir(d);

    /* Sort entries alphabetically for consistent ordering */
    qsort(catalog->games, catalog->count, sizeof(GameEntry), compare_entries);

    return catalog->count;
}

/* ---- engine activation ----------------------------------------------- */

/* Try to find a subdirectory matching one of several candidate names
 * (case-insensitive) under base_dir. On success, writes the full path
 * (with trailing /) into dst and returns 1. */
/* Gefunden, aber zu lang fuer dst: das Verzeichnis gibt es, nur ist es
   in dst nicht zu nennen. Gekuerzt wurde bis zum Review (N11) still. */
#define SUBDIR_ZU_LANG (-1)

static int find_subdir_any(const char *base_dir, const char **candidates,
                           char *dst, int dst_size)
{
    /* base_dir ist hoechstens ein Katalogpfad, und ein Verzeichnisname
       hat hoechstens NAME_MAX Bytes: subpath fasst beides immer, erst dst
       kann zu klein sein. */
    char subpath[DateiPfadLaenge];
    for (int i = 0; candidates[i]; i++) {
        if (is_subdir_ci(base_dir, candidates[i], subpath, sizeof subpath)) {
            int n = snprintf(dst, dst_size, "%s/", subpath);
            if (n >= dst_size) {
                dst[0] = '\0';
                return SUBDIR_ZU_LANG;
            }
            return 1;
        }
    }
    return 0;
}

/* Ein Pfad in eine der Pfadglobalen. Was nicht passt, wird nicht gekuerzt
   -- ein gekuerzter Pfad ist ein anderer, und das Spiel laese und
   schriebe dann woanders (Review N11). Liefert 0 und laesst ziel leer. */
static int pfad_setzen(char *ziel, size_t groesse, const char *quelle)
{
    size_t n = strlen(quelle);
    if (n >= groesse) {
        ziel[0] = '\0';
        return 0;
    }
    memcpy(ziel, quelle, n + 1);
    return 1;
}

/* Find an INI text file in a directory. Returns 1 if found.
 * Prefers .INI (binary encrypted), falls back to HASCS_II.TXT (plaintext). */
static int find_ini(const char *dir, char *result, int size)
{
    if (find_file_with_suffix(dir, ".INI", result, size))
        return 1;
    /* Das Taschentuch and other early HASCS II games ship a plaintext
     * HASCS_II.TXT instead of an encrypted .INI file. */
    char actual[256];
    if (FindFileCI(dir, "HASCS_II.TXT", actual))
        return NameKopieren(result, size, actual);
    return 0;
}

/* Detect dialog filename prefix by scanning the DIA directory.
 * HASCS II/III normally uses "DIALOG.NNN" but some games use
 * "T_DIA.NNN" (text dialogs) or "tkom.NNN" etc.
 *
 * HASCS I games have both DIALOG.NNN (binary) and TKOM.NNN (plaintext).
 * We prefer the prefix that has a .000 file (the start dialog).
 * Among candidates, prefer plaintext prefixes (non-"DIALOG") since
 * they are the canonical source for V2 dialogs. */
void detect_dialog_prefix(const char *dia_path, HASCSVersion version)
{
    strcpy(DialogPrefix, "DIALOG"); /* default */
    if (dia_path[0] == '\0') return;

    DIR *d = opendir(dia_path);
    if (!d) return;

    /* Collect unique prefixes and check which has .000 */
    char candidates[8][20];
    int has_000[8];
    int n_candidates = 0;

    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        int len = strlen(e->d_name);
        if (len < 5) continue;
        if (e->d_name[len - 4] != '.') continue;
        int is_digits = 1;
        for (int i = len - 3; i < len; i++)
            if (e->d_name[i] < '0' || e->d_name[i] > '9')
                is_digits = 0;
        if (!is_digits) continue;

        int prefix_len = len - 4;
        if (prefix_len <= 0 || prefix_len >= (int)sizeof(candidates[0]))
            continue;

        char prefix[sizeof candidates[0]];
        memcpy(prefix, e->d_name, prefix_len);   /* passt: oben geprueft */
        prefix[prefix_len] = '\0';

        /* HASCS III coded dialog files are named X + prefix (e.g.
         * XDIALOG.NNN for prefix "DIALOG").  Strip the leading X so
         * we register the base prefix, not the coded filename. */
        char *base = prefix;
        if ((prefix[0] == 'X' || prefix[0] == 'x') && prefix_len > 1)
            base = prefix + 1;

        /* Bilder liegen neben den Dialogen (BILD.NNN in drei HASCS-II-
         * Spielen, PICTURE.NNN in HASCS III) und sind keine. Fuer HASCS
         * I/II, das ein Klartext-Praefix DIALOG vorzieht, haette ein
         * BILD.000 die Dialoge zu Bildern gemacht (Review, Verdacht 9). */
        if (strcasecmp(base, "BILD") == 0 || strcasecmp(base, "PICTURE") == 0)
            continue;

        /* Check if suffix is .000 */
        int is_000 = (strcmp(e->d_name + prefix_len, ".000") == 0);

        /* Find or add candidate (using base, not the raw prefix) */
        int found = -1;
        for (int i = 0; i < n_candidates; i++) {
            if (strcasecmp(candidates[i], base) == 0) {
                found = i;
                break;
            }
        }
        if (found >= 0) {
            has_000[found] |= is_000;
        } else if (n_candidates < 8) {
            strcpy(candidates[n_candidates], base);
            has_000[n_candidates] = is_000;
            n_candidates++;
        }
    }
    closedir(d);

    if (n_candidates == 0) return;

    /* Pick best candidate:
     * 1. Prefer one with .000 file
     * 2. For V1/V2: prefer non-"DIALOG" (plaintext prefix like TKOM/T_DIA)
     *    For V3: prefer "DIALOG" (PICTURE etc. are not dialog prefixes) */
    int best = 0;
    for (int i = 0; i < n_candidates; i++) {
        int i_is_dialog = (strcasecmp(candidates[i], "DIALOG") == 0);
        int b_is_dialog = (strcasecmp(candidates[best], "DIALOG") == 0);

        if (has_000[i] && !has_000[best]) {
            best = i;
        } else if (has_000[i] == has_000[best]) {
            if (version == HASCS_VERSION_III) {
                /* V3: prefer "DIALOG" — other prefixes (PICTURE) are
                 * non-dialog files that share the directory */
                if (i_is_dialog && !b_is_dialog)
                    best = i;
            } else {
                /* V1/V2: prefer plaintext prefixes over binary "DIALOG" */
                if (!i_is_dialog && b_is_dialog)
                    best = i;
            }
            /* Sonst gleichwertig: der Name entscheidet, nicht die
               Reihenfolge, in der readdir sie liefert. */
            if (i_is_dialog == b_is_dialog
             && strcasecmp(candidates[i], candidates[best]) < 0)
                best = i;
        }
    }

    strcpy(DialogPrefix, candidates[best]);
}

/*
 * Fill the Rules record for a generation.
 *
 * Every field is set on every path -- nothing is left to a default the engine
 * would have to guess at. That is the postcondition the whole refactor rests
 * on: after ActivateGame, the running game never has to ask where its data
 * came from.
 */
void RulesInit(HASCSVersion v)
{
	memset(&Rules, 0, sizeof Rules);

	/* This is THE seam. Saying "this is a game of generation v" sets the
	   provenance the catalogue and puppet telemetry read, fills the
	   loaders' format record, and fills the rules the running game plays
	   by -- in that order, and nowhere else. A test that wants "behave
	   like HASCS II" needs this one call. */
	ActiveGameVersion = v;
	FmtInit(v);

	if (v == HASCS_VERSION_I) {
		Rules.StartNahrung = 100;   /* HASCSCHA.MOD:111 */
		Rules.StartGrad    = 1;
		Rules.WMOneHand    = 0;
		Rules.WMTwoHand    = 4;
		Rules.AdventurerMeleeBonus = FALSE;
		Rules.AufsitzenSeiten       = 15;    /* wie HASCS II */
		Rules.AufsitzenAttributWurf = FALSE;
		/* `Typ = 2` (HASCSGLO.MOD:576), und Typ ist dort die
		   0-basierte Zeile der Klassenliste (HASCSCHA.MOD:81, :112):
		   der Magier, nicht der Abenteurer. */
		Rules.IdentifyRerollClasses = SMagier;
		/* EP = Monster.Schaden * dealt / 2 */
		Rules.XP.ToHitWeight  = 0;
		Rules.XP.DamageWeight = 1;
		Rules.XP.BonusWeight  = 0;
		Rules.XP.Divisor      = 2;
		Rules.XP.DivideLast   = TRUE;
		/* Kein Charisma, und deshalb fuenf Zeilen in der Maske und
		   fuenf Punkte weniger (HASCSCHA.MOD:50). */
		Rules.HasCharisma  = FALSE;
		Rules.StartPunkte  = 25;
		/* Zufall(100) = 1, flach (HASCSMON.MOD:272). */
		Rules.FeindlichSeiten       = 100;
		Rules.FeindlichSchwelle     = 1;
		Rules.FeindlichGleich       = TRUE;
		Rules.FeindlichMitCharisma  = FALSE;
	} else {
		Rules.StartNahrung = 0;
		Rules.StartGrad    = 0;
		Rules.WMOneHand    = 1;
		Rules.WMTwoHand    = 4;
		Rules.AdventurerMeleeBonus = TRUE;
		/* HASCS_II.204/HASCSSPI.MOD:423-425 gegen
		   HASCSIII/250295/HASCSSPI.I:462-464 */
		Rules.AufsitzenSeiten       = v == HASCS_VERSION_III ? 20 : 15;
		Rules.AufsitzenAttributWurf = v == HASCS_VERSION_III;
		Rules.IdentifyRerollClasses = SMagier | SPriester;
		/* EP = (Trefferwurf + Schaden*2 + Bonus*3) / 10 * dealt */
		Rules.XP.ToHitWeight  = 1;
		Rules.XP.DamageWeight = 2;
		Rules.XP.BonusWeight  = 3;
		Rules.XP.Divisor      = 10;
		Rules.XP.DivideLast   = FALSE;
		/* Charisma ab HASCS II 5.00 (HASCSGLO.DEF:17), sechs Zeilen
		   und dreissig Punkte (HASCSCHA.MOD:46, HASCSCHA.I:47). */
		Rules.HasCharisma  = TRUE;
		Rules.StartPunkte  = 30;
		/* Zufall(1000) > 980 + Ch (HASCSMON.MOD:519). */
		Rules.FeindlichSeiten       = 1000;
		Rules.FeindlichSchwelle     = 980;
		Rules.FeindlichGleich       = FALSE;
		Rules.FeindlichMitCharisma  = TRUE;
	}

	/* The four HASCS I classes, from HASCSCHA.MOD:87-117, and the
	 * Amazone. The roll order is part of the data: each class throws in
	 * its own sequence, and the PRNG is shared, so reordering changes the
	 * characters. The later generations hand out no kit and no bonus. */
	if (v == HASCS_VERSION_I) {
		static const struct {
			unsigned stat[3]; int base[3];
			unsigned kind[3], p1[3], p2[3];
		} v1class[5] = {
		  /* Krieger  */ {{StatSt, StatGe, StatKo}, {0, -1, 0},
		                  {GWaffe, GRuestung, GWaffe}, {4, 2, 1}, {0, 0, 0}},
		  /* Abenteurer*/{{StatGe, StatSt, StatIn}, {0, -1, 0},
		                  {GWaffe, GRuestung, GWaffe}, {12, 1, 1}, {10, 0, 0}},
		  /* Magier   */ {{StatZt, StatIn, StatGe}, {0, 0, -1},
		                  {GZauberstab, GRuestung, GPhiole}, {3, 1, 2}, {0, 0, 0}},
		  /* Priester */ {{StatZt, StatSt, StatIn}, {0, 0, -1},
		                  {GPhiole, GWaffe, GRuestung}, {1, 21, 2}, {5, 0, 0}},
		  /* Amazone: HASCS I kennt sie nicht, HASCS IV bietet sie jeder
		     Generation an (Lew Palm, 2026-10-15). In HASCS II schiesst
		     sie ohne Abzug (HASCS_II.204/HASCSSPI.MOD:586): ein Speer --
		     eine Wurfwaffe, Index 25 in allen zwoelf HASCS-I-Spielen --,
		     Lederwams und Kurzschwert; Ge, St, Ko-1 wie die anderen
		     zwei auf und einer mit -1. */
		  /* Amazone  */ {{StatGe, StatSt, StatKo}, {0, 0, -1},
		                  {GWaffe, GRuestung, GWaffe}, {25, 2, 2}, {0, 0, 0}},
		};
		unsigned c, k;
		for (c = 0; c < 5; c++) {
			Rules.ClassStart[c].RollCount = 3;
			Rules.ClassStart[c].ItemCount = 3;
			for (k = 0; k < 3; k++) {
				Rules.ClassStart[c].Roll[k].Stat = v1class[c].stat[k];
				Rules.ClassStart[c].Roll[k].Roll.Base  = v1class[c].base[k];
				Rules.ClassStart[c].Roll[k].Roll.Dice  = 1;
				Rules.ClassStart[c].Roll[k].Roll.Sides = 2;
				Rules.ClassStart[c].Item[k].Kind = v1class[c].kind[k];
				Rules.ClassStart[c].Item[k].Par1 = v1class[c].p1[k];
				Rules.ClassStart[c].Item[k].Par2 = v1class[c].p2[k];
			}
		}
		Rules.RerollTPMaxAfterBonus = TRUE;
	}

	/* Narration. HASCS I keeps its intro and its ending in inscriptions
	 * and settles death in C code; the later generations use dialogs 0,
	 * 998 and 999 for all three. */
	if (v == HASCS_VERSION_I) {
		Rules.IntroText.Source   = TextInscription; Rules.IntroText.Nummer = 0;
		Rules.VictoryText.Source = TextInscription; Rules.VictoryText.Nummer = 999;
		/* The rule behind it is generated, not read: HASCS I kept
		   death in engine code and has no file for it. Numbering it
		   999 is what makes the running game's question the same for
		   all three generations. */
		Rules.DeathText.Source   = TextDialog; Rules.DeathText.Nummer = 999;
		Rules.VictoryTextFirst   = FALSE;   /* save first, then speak */

		Rules.Revive.Enabled     = TRUE;
		Rules.Revive.GoldPerGrad = 100;
		Rules.Revive.XPDivisor   = 2;
		Rules.Revive.GradLoss    = 1;
		Rules.Revive.TPMaxLoss.Base  = 3;
		Rules.Revive.TPMaxLoss.Dice  = 1;
		Rules.Revive.TPMaxLoss.Sides = 7;
		Rules.Revive.MinNahrung  = 10;
		Rules.Revive.TargetLevel = 1;
		Rules.Revive.ToStartField  = TRUE;
		Rules.Revive.ClassStatLoss = TRUE;
		Rules.Revive.ReviveText.Source     = TextInscription;
		Rules.Revive.ReviveText.Nummer     = 998;
		Rules.Revive.FinalDeathText.Source = TextInscription;
		Rules.Revive.FinalDeathText.Nummer = 997;
	} else {
		Rules.IntroText.Source   = TextDialog; Rules.IntroText.Nummer = 0;
		Rules.VictoryText.Source = TextDialog; Rules.VictoryText.Nummer = 998;
		Rules.DeathText.Source   = TextDialog; Rules.DeathText.Nummer = 999;
		Rules.VictoryTextFirst   = TRUE;
		Rules.Revive.Enabled     = FALSE;
	}

	/* Der Gradaufstieg, siehe StufeTyp. */
	if (v == HASCS_VERSION_I) {
		/* HASCS_I.2_0/HASCSGLO.MOD:495-518 */
		Rules.Stufe.Frage         = FALSE;
		Rules.Stufe.JeSchwelle    = FALSE;
		Rules.Stufe.Folge[0]      = StufeWurfTP;
		Rules.Stufe.Folge[1]      = StufeWurfBonus;
		Rules.Stufe.Folge[2]      = StufeWurfAttribut;
		Rules.Stufe.TP.Base       = 3;
		Rules.Stufe.TP.Dice       = 1;
		Rules.Stufe.TP.Sides      = 7;
		Rules.Stufe.TPKoTeiler    = 0;
		Rules.Stufe.TPAuchAktuell = FALSE;
		Rules.Stufe.KoHebtTPMax   = TRUE;
	} else {
		/* HASCS_II.204/HASCSGLO.MOD:589-640, HASCSGLO.I:626-671 */
		Rules.Stufe.Frage         = TRUE;
		Rules.Stufe.JeSchwelle    = TRUE;
		Rules.Stufe.Folge[0]      = StufeWurfAttribut;
		Rules.Stufe.Folge[1]      = StufeWurfBonus;
		Rules.Stufe.Folge[2]      = StufeWurfTP;
		Rules.Stufe.TP.Base       = 4;
		Rules.Stufe.TP.Dice       = 0;
		Rules.Stufe.TP.Sides      = 0;
		Rules.Stufe.TPKoTeiler    = 2;
		Rules.Stufe.TPAuchAktuell = TRUE;
		Rules.Stufe.KoHebtTPMax   = FALSE;
	}

	/* How the text table is filled. HASCS III carries its texts in a
	 * dialog script and cannot start without them; HASCS I and II fall
	 * back to the built-in German set and need #100#/#105# synthesised
	 * from the game's title. */
	Rules.IniFromDialog       = (v == HASCS_VERSION_III);
	Rules.RequireIniTexts     = (v == HASCS_VERSION_III);
	Rules.SynthesiseTitleTexts = (v != HASCS_VERSION_III);
	Rules.TextsShipped        = FALSE;   /* only rules.json says otherwise */

	/* HASCS II's dialog 0 checks a checksum over the title picture. */
	if (v == HASCS_VERSION_II)
		snprintf(Rules.ChecksumImage, sizeof Rules.ChecksumImage,
			 "HASCS_II.PIC");

	/* The disk menu. HASCS III games define #130#-#134# for these; in
	 * HASCS I and II those same numbers are save-confirmation prose, so
	 * those generations get literals. #135# is defined by no game at all
	 * -- the sound toggle is this port's own addition. */
	/* What this game's engine called maximum sight, and the scale every
	   sight range in its data is written in. HASCS I and II say 8
	   (HASCSGLO.DEF:62), HASCS III says 11 (HASCSGLO.D:64). */
	Rules.OriginalSightMax =
		(v == HASCS_VERSION_I || v == HASCS_VERSION_II) ? 8 : 11;
	Rules.RingZehrtProzent = (v == HASCS_VERSION_I) ? 1 : 10;
	Rules.RingBrichtProzent = (v == HASCS_VERSION_I) ? 50 : 0;
	Rules.RingBrenntBeimAnlegen = (v == HASCS_VERSION_II);
	Rules.FalleBoden = (v == HASCS_VERSION_I) ? 10 : 0;

	if (v == HASCS_VERSION_III) {
		snprintf(Rules.MenuLoad, sizeof Rules.MenuLoad, "#130#");
		snprintf(Rules.MenuSave, sizeof Rules.MenuSave, "#131#");
		snprintf(Rules.MenuQuit, sizeof Rules.MenuQuit, "#132#");
		snprintf(Rules.MenuBack, sizeof Rules.MenuBack, "#134#");
	} else {
		snprintf(Rules.MenuLoad, sizeof Rules.MenuLoad, "    Spiel laden");
		snprintf(Rules.MenuSave, sizeof Rules.MenuSave, "  Spiel speichern");
		snprintf(Rules.MenuQuit, sizeof Rules.MenuQuit, "   Spiel beenden");
		snprintf(Rules.MenuBack, sizeof Rules.MenuBack, "      Zurück");
	}
	snprintf(Rules.MenuSound, sizeof Rules.MenuSound, "       Sound");

	/* HASCSSPI.MOD:520-537 and :949-954. HASCS III has no Ansprechen at
	   all and defines none of these numbers, so it stays silent. */
	if (v == HASCS_VERSION_III) {
		Rules.TalkNoReaction[0] = '\0';
		Rules.Mood[0][0] = Rules.Mood[1][0] = '\0';
		Rules.Mood[2][0] = Rules.Mood[3][0] = '\0';
	} else {
		snprintf(Rules.TalkNoReaction, sizeof Rules.TalkNoReaction, "#581#");
		snprintf(Rules.Mood[0], sizeof Rules.Mood[0], "#681#");
		snprintf(Rules.Mood[1], sizeof Rules.Mood[1], "#682#");
		snprintf(Rules.Mood[2], sizeof Rules.Mood[2], "#683#");
		snprintf(Rules.Mood[3], sizeof Rules.Mood[3], "#684#");
	}
}

/* Wohin Spielstaende gehen.
 *
 * PlaPath zeigt ins Spielverzeichnis, und dort gehoert er hin: ein Spieler
 * erwartet seinen Charakter beim Spiel. Eine Testsuite nicht. Sie hat dem
 * Korpus ueber die Zeit 114 .sav und 77 Levelkopien hinterlassen, und zwei
 * gleichzeitige Laeufe teilten sich dieselben Dateien -- weshalb CLAUDE.md
 * vorschreibt, `make playtest` allein laufen zu lassen. Mit HASCS_SAVE_DIR
 * ist das kein Vorsatz mehr, den jemand einhalten muss, sondern ein
 * Zustand.
 *
 * Je Spiel ein Unterverzeichnis, damit zwei sich nicht in die Quere kommen;
 * ein Schraegstrich im Verzeichnisnamen wird dabei flach gemacht (Agent des
 * Herzogs liefert zwei Spiele aus einem Baum). Ohne die Variable aendert
 * sich nichts. */
static void RedirectSaves(const GameEntry *entry)
{
	const char *root = getenv("HASCS_SAVE_DIR");
	char sub[160], neu[sizeof PlaPath];
	unsigned k;
	size_t rl;

	if (!root || !*root) return;

	snprintf(sub, sizeof sub, "%s", entry->dir_name);
	for (k = 0; sub[k]; k++)
		if (sub[k] == '/' || sub[k] == '\\') sub[k] = '_';

	rl = strlen(root);
	if (snprintf(neu, sizeof neu, "%s%s%s/", root,
	             (rl && root[rl-1] == '/') ? "" : "/", sub)
	    >= (int)sizeof neu) {
		/* Der volle Name passt nicht. Frueher kehrte diese Funktion
		   hier zurueck -- und dann zeigte PlaPath weiter in das
		   Spielverzeichnis, der Lauf schrieb seine Spielstaende in
		   den Korpus. Gemessen an einem 102 Zeichen langen
		   Arbeitspfad: 19 von 27 Spielen nicht umgeleitet und sieben
		   TESTHELD.sav in fremden Spielverzeichnissen. Auf Error zu
		   bauen reicht nicht: bei abgeschaltetem ShowError beendet
		   auch ein Mode-0-Fehler nicht, und genau das ist in einem
		   Testlauf der Normalfall.
		   Also wird der Name gekuerzt statt aufgegeben, mit einer
		   kurzen Pruefsumme dahinter, damit zwei Spiele nicht im
		   selben Ordner landen. */
		unsigned long h = 5381;
		for (k = 0; sub[k]; k++) h = h * 33 + (unsigned char)sub[k];
		snprintf(sub, sizeof sub, "g%08lx", h & 0xffffffffUL);
		if (snprintf(neu, sizeof neu, "%s%s%s/", root,
		             (rl && root[rl-1] == '/') ? "" : "/", sub)
		    >= (int)sizeof neu) {
			/* Schon der Wurzelpfad passt nicht. PlaPath wird
			   geleert, damit ein Schreibversuch scheitert statt
			   den Korpus zu treffen -- unabhaengig davon, ob
			   Error den Lauf beendet. */
			PlaPath[0] = '\0';
			Error("HASCS_SAVE_DIR ist zu lang fuer PlaPath", 0);
			return;
		}
	}
	/* Die ganze Kette anlegen, nicht nur das letzte Glied: build/ steht
	   in .gitignore und fehlt in einem frischen Baum, und ein einzelnes
	   mkdir("build/saves") scheitert dann mit ENOENT. Die Folge war kein
	   Fehler beim Umleiten, sondern "Level nicht schreibbar" mitten in
	   einem Test, der mit alldem nichts zu tun hat. */
	{
		char *s;
		for (s = neu + 1; *s; s++)
			if (*s == '/') {
				*s = '\0';
				mkdir(neu, 0777);
				*s = '/';
			}
	}
	snprintf(PlaPath, sizeof PlaPath, "%s", neu);
}

char ActivateFehler[512];

/* Ein Unterverzeichnis eines nativen Spiels nach ziel, wenn es da ist,
   sonst leer: ein Spiel ohne Inschriften oder Klaenge hat keine, nicht
   die des Spiels, das zuvor lief. */
static void NativesVerzeichnis(const char *spiel, const char *unter,
                               char *ziel, size_t size)
{
    size_t a = strlen(spiel), b = strlen(unter);
    struct stat st;
    ziel[0] = '\0';
    if (a + b + 1 > size) return;
    memcpy(ziel, spiel, a);
    memcpy(ziel + a, unter, b + 1);
    if (stat(ziel, &st) != 0 || !S_ISDIR(st.st_mode))
        ziel[0] = '\0';
}

/* Ein Pfad des Spiels passt nicht in die Pfadglobalen. Der Starter zeigt
   ActivateFehler, statt das Spiel mit halben Pfaden zu beginnen. */
static int aktivierung_zu_lang(const GameEntry *entry)
{
    snprintf(ActivateFehler, sizeof ActivateFehler,
             "%s: der Pfad zum Spiel ist zu lang (hoechstens %d Zeichen)",
             entry->title, PfadLaenge - 1);
    Error(ActivateFehler, 1);
    return ACTIVATE_FAILED;
}

int ActivateGame(const GameEntry *entry, int lang_idx)
{
    ActivateFehler[0] = '\0';
    if (lang_idx < 0 || lang_idx >= entry->num_languages)
        lang_idx = 0;
    /* Im Browser liegt bis hier nur das Geruest des Spiels. */
    if (!SpielDatenHolen(entry->dir_path, entry->dir_name)) {
        snprintf(ActivateFehler, sizeof ActivateFehler,
                 "%s konnte nicht geladen werden.", entry->title);
        return ACTIVATE_FAILED;
    }

    V1DatLoaded = 0; /* Reset until LoadOrSaveDat detects V1 format */
    /* Was eine Feldnummer bedeutet, sagt die Feldtabelle *eines* Spiels
       (HASCS I). Ein HASCS-III-Level laedt seine Tabelle erst mit seinen
       Bildern, nach dem Abgleich in LoadLevel -- bis dahin muss die alte
       hier schon weg sein, sonst legte er Tueren aus dem vorigen Spiel an. */
    {
        unsigned i;
        for (i = 0; i < MaxSprites; i++)
            Felder[i].ParameterArt = 0;
    }
    /* Everything cached belongs to the game and language that put it there.
       A dialog is cached under `n + 1` and a picture under `n + 1024`, with
       nothing to say which game those numbers belong to. */
    CacheNewGeneration();
    /* A generated dialog states one game's rules. The next game writes its
       own, and until it has there must be none. */
    ClearGeneratedDialogs();
    /* Und der Schluesselbund gehoert der Figur eines Spiels. Ihn in das
       naechste mitzunehmen ist derselbe Fehler, den der Dialogcache mit
       den Sprachen gemacht hat. Ein geladener Spielstand fuellt ihn
       wieder. */
    SchluesselBundLeeren();
    /* Kein Sprite-Satz ist geladen, der zu diesem Spiel gehoert: was da
       liegt, kam aus dem Verzeichnis eines anderen, auch wenn es gleich
       heisst. Das glaeserne Schwert und Das Grab von Manuleos nennen beide
       "tomb", mit verschiedenen Tabellen, und LoadLevelSprites liess den
       Satz des Schwerts liegen -- die Tuer des Grabs hiess "Tor". Das
       Original beginnt genauso leer (HASCS_II.204/HASCSDIS.MOD:1079). */
    *LastSprites = '\0';
    *LastDat = '\0';
    RulesInit(entry->version);   /* sets ActiveGameVersion, Fmt and Rules */
    KatalogRegeln(entry);
    ActiveGameEnglisch = entry->num_languages > 0
        && strcasecmp(entry->languages[lang_idx].display_name, "English") == 0;
    strncpy(ActiveGameTitle, entry->title, sizeof ActiveGameTitle - 1);
    ActiveGameTitle[sizeof ActiveGameTitle - 1] = '\0';
    /* Nur der oberste Teil: Agent des Herzogs ist "…/AGENT" und "…/KREH",
       und beide zeigen dieselben Bilder. */
    snprintf(ActiveGameDir, sizeof ActiveGameDir, "%.*s",
             (int)strcspn(entry->dir_name, "/"), entry->dir_name);
    snprintf(ActiveGameVerzeichnis, sizeof ActiveGameVerzeichnis, "%s", entry->dir_name);

    /* A native game brings what the others have to be asked for. RulesInit
       above filled Rules with the defaults its version implies -- and its
       version is UNKNOWN -- so the file replaces them wholesale, and the
       text table comes out of the game rather than out of an INI file or
       dialog 1000. Nothing here asks which generation it is. */
    if (entry->version == HASCS_VERSION_UNKNOWN) {
        char path[DateiPfadLaenge];

        /* A truncated save directory is a game that writes a player's
           character somewhere else. Say so rather than shorten it. */
        if (!pfad_setzen(PrgPath, sizeof PrgPath, entry->prg_path)
         || !pfad_setzen(MapPath, sizeof MapPath, entry->map_path)
         || !pfad_setzen(DiaPath, sizeof DiaPath, entry->dia_path)
         || snprintf(PlaPath, sizeof PlaPath, "%sSAVE/", entry->dir_path)
            >= (int)sizeof PlaPath) {
            PlaPath[0] = '\0';
            return aktivierung_zu_lang(entry);
        }
        mkdir(PlaPath, 0777);
        InsPath[0] = '\0';
        IniFile[0] = '\0';
        snprintf(DialogPrefix, sizeof DialogPrefix, "DIALOG");

        snprintf(path, sizeof path, "%srules.json", entry->dir_path);
        if (!LoadRulesJSON(path)) {
            /* Der Leser sagt, was fehlt und was zu tun ist; der Starter
               zeigt es dem Spieler, statt das Spiel ohne Regeln zu
               beginnen (Lew Palm, 2026-10-09). */
            snprintf(ActivateFehler, sizeof ActivateFehler, "%s: %s",
                     entry->title, NativeFehlerText());
            Error(ActivateFehler, 1);
            return ACTIVATE_FAILED;
        }
        KatalogRegeln(entry);
        snprintf(path, sizeof path, "%stexts.json", entry->dir_path);
        if (!LoadTextsJSON(path)) {
            snprintf(ActivateFehler, sizeof ActivateFehler,
                     "%s: texts.json ist nicht lesbar -- bitte neu "
                     "konvertieren (hascs4 --convert)", entry->title);
            Error(ActivateFehler, 1);
            return ACTIVATE_FAILED;
        }
        /* Wie seine Dateien geformt sind, sagt das Spiel selbst; Fmt
           beschreibt danach keine alte Generation mehr, sondern dieses
           Spiel. Vor RegisterRulesDialogs: das liest die Inschriften. */
        if (!NativeFormatLesen(entry->dir_path)) {
            snprintf(ActivateFehler, sizeof ActivateFehler,
                     "%s: game.json sagt nicht, wie das Spiel geformt "
                     "ist -- bitte neu konvertieren (hascs4 --convert)",
                     entry->title);
            Error(ActivateFehler, 1);
            return ACTIVATE_FAILED;
        }
        NativesVerzeichnis(entry->dir_path, "INSCHRIFTEN/",
                           InsPath, sizeof InsPath);
        NativesVerzeichnis(entry->dir_path, "SOUNDS/",
                           SoundPath, sizeof SoundPath);
        RegisterRulesDialogs();
        RedirectSaves(entry);
        return ACTIVATE_LOAD_MANUAL;
    }

    if (entry->version == HASCS_VERSION_III) {
        /* Determine the base path for this language variant */
        char base[PfadLaenge];
        PfadZuLang = 0;
        if (entry->languages[lang_idx].lang_code[0] != '\0') {
            /* Language-wrapped: games/GAME/DEUTSCH/ */
            path_join(base, sizeof base,
                      entry->dir_path, entry->languages[lang_idx].lang_code);
        } else {
            /* Flat layout: games/GAME/ */
            strncpy(base, entry->dir_path, sizeof base - 1);
            base[sizeof base - 1] = '\0';
            /* Remove trailing slash for is_subdir_ci */
            int len = strlen(base);
            if (len > 0 && base[len - 1] == '/')
                base[len - 1] = '\0';
        }

        int zu_lang = PfadZuLang, r;

        /* Find DIALOGE/DIALOGS/DIALOG directory → DiaPath */
        const char *dia_names[] = {"dialoge", "dialogs", "dialog", NULL};
        r = find_subdir_any(base, dia_names, DiaPath, sizeof DiaPath);
        if (r == SUBDIR_ZU_LANG) zu_lang = 1;
        else if (!r) DiaPath[0] = '\0';

        /* Find KARTEN/MAPS/MAP directory → MapPath */
        const char *map_names[] = {"karten", "maps", "hascs.map", "map", NULL};
        r = find_subdir_any(base, map_names, MapPath, sizeof MapPath);
        if (r == SUBDIR_ZU_LANG) zu_lang = 1;
        else if (!r) MapPath[0] = '\0';

        /* Find SYSTEM directory → PrgPath */
        const char *sys_names[] = {"system", NULL};
        r = find_subdir_any(base, sys_names, PrgPath, sizeof PrgPath);
        if (r == SUBDIR_ZU_LANG) zu_lang = 1;
        else if (!r) PrgPath[0] = '\0';

        /* Find SOUNDS/SOUND directory → SoundPath */
        const char *snd_names[] = {"sounds", "sound", NULL};
        r = find_subdir_any(entry->dir_path, snd_names,
                            SoundPath, sizeof SoundPath);
        if (r == SUBDIR_ZU_LANG) zu_lang = 1;
        else if (!r) SoundPath[0] = '\0';

        /* Find SAVE directory → PlaPath */
        const char *save_names[] = {"save", NULL};
        r = find_subdir_any(entry->dir_path, save_names,
                            PlaPath, sizeof PlaPath);
        if (r == SUBDIR_ZU_LANG
         || (!r && !pfad_setzen(PlaPath, sizeof PlaPath, entry->dir_path)))
            zu_lang = 1;

        if (zu_lang)
            return aktivierung_zu_lang(entry);

        /* Find INI file in PrgPath → IniFile. Leer, wenn keine da ist:
           find_ini schreibt nur, was es findet. */
        IniFile[0] = '\0';
        if (PrgPath[0] != '\0')
            find_ini(PrgPath, IniFile, sizeof IniFile);

        /* HASCS III has no inscription directory */
        InsPath[0] = '\0';

        detect_dialog_prefix(DiaPath, entry->version);
        RegisterRulesDialogs();
        RedirectSaves(entry);
        return ACTIVATE_LOAD_LEVEL;

    } else {
        /* HASCS I / II: paths already discovered by scanner */
        int zu_lang = 0, r;
        if (!pfad_setzen(PrgPath, sizeof PrgPath, entry->prg_path)
         || !pfad_setzen(MapPath, sizeof MapPath, entry->map_path)
         || !pfad_setzen(DiaPath, sizeof DiaPath, entry->dia_path))
            zu_lang = 1;

        /* Find SOUNDS/SOUND directory → SoundPath */
        const char *snd_names[] = {"sounds", "sound", NULL};
        char base_no_slash[PfadLaenge];
        strncpy(base_no_slash, entry->dir_path, sizeof base_no_slash - 1);
        base_no_slash[sizeof base_no_slash - 1] = '\0';
        int len = strlen(base_no_slash);
        if (len > 0 && base_no_slash[len - 1] == '/')
            base_no_slash[len - 1] = '\0';
        r = find_subdir_any(base_no_slash, snd_names,
                            SoundPath, sizeof SoundPath);
        if (r == SUBDIR_ZU_LANG) zu_lang = 1;
        else if (!r) SoundPath[0] = '\0';

        /* Find SAVE directory → PlaPath */
        const char *save_names[] = {"save", "hascs.pla", NULL};
        r = find_subdir_any(base_no_slash, save_names,
                            PlaPath, sizeof PlaPath);
        if (r == SUBDIR_ZU_LANG
         || (!r && !pfad_setzen(PlaPath, sizeof PlaPath, entry->dir_path)))
            zu_lang = 1;

        /* Find HASCS.INS directory → InsPath (inscriptions, HASCS I/II) */
        const char *ins_names[] = {"hascs.ins", NULL};
        r = find_subdir_any(base_no_slash, ins_names,
                            InsPath, sizeof InsPath);
        if (r == SUBDIR_ZU_LANG) zu_lang = 1;
        else if (!r) InsPath[0] = '\0';

        if (zu_lang)
            return aktivierung_zu_lang(entry);

        /* IniFile from .INI files in prg_path. Leer, wenn keine da ist:
           find_ini schreibt nur, was es findet, und ein Spiel ohne INI
           erbte sonst die des vorigen (Review N11). */
        IniFile[0] = '\0';
        if (entry->prg_path[0] != '\0')
            find_ini(entry->prg_path, IniFile, sizeof IniFile);

        detect_dialog_prefix(DiaPath, entry->version);
        /* Last, because a generated dialog may quote a text file the paths
           above are what finds. */
        RegisterRulesDialogs();
        RedirectSaves(entry);
        return ACTIVATE_LOAD_MANUAL;
    }
}

/* ---- title extraction from INI files --------------------------------- */

/* Lightweight parser: read an INI file and extract the #100# text token.
 * Handles two formats:
 *   T#100#GAME TITLE
 *   #text.string(100) := "Game Title"
 */
/* Der Titel steht in der Datei in der Codepage des ST, das Feld traegt
   UTF-8 (Review N12: bis 2026-10-09 roh kopiert). */
static void titel_aus_atari(GameEntry *entry, const char *roh, size_t len)
{
    AtariToUtf8N(roh, len, entry->title, sizeof entry->title);
}

int ExtractTitle(GameEntry *entry, int lang_idx)
{
    if (lang_idx < 0 || lang_idx >= entry->num_languages)
        lang_idx = 0;

    /* Determine PrgPath for this language */
    char sys_path[PfadLaenge];
    if (entry->version == HASCS_VERSION_III) {
        char base[PfadLaenge];
        if (entry->languages[lang_idx].lang_code[0] != '\0') {
            path_join(base, sizeof base,
                      entry->dir_path, entry->languages[lang_idx].lang_code);
        } else {
            strncpy(base, entry->dir_path, sizeof base - 1);
            base[sizeof base - 1] = '\0';
            int len = strlen(base);
            if (len > 0 && base[len - 1] == '/')
                base[len - 1] = '\0';
        }
        char subpath[PfadLaenge];
        if (!is_subdir_ci(base, "system", subpath, sizeof subpath))
            return 0;
        path_join(sys_path, sizeof sys_path, subpath, "/");
    } else {
        strncpy(sys_path, entry->prg_path, sizeof sys_path - 1);
        sys_path[sizeof sys_path - 1] = '\0';
    }

    /* Find INI file in sys_path */
    char ini_name[64];
    if (!find_ini(sys_path, ini_name, sizeof ini_name))
        return 0;

    /* Build full path and read the file */
    char ini_path[DateiPfadLaenge];
    snprintf(ini_path, sizeof ini_path, "%s%s", sys_path, ini_name);

    FILE *fp = fopen(ini_path, "r");
    if (!fp) return 0;

    char line[512];
    while (fgets(line, sizeof line, fp)) {
        /* Strip trailing newline/CR */
        int len = strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r'))
            line[--len] = '\0';

        /* Format 1: T#100#GAME TITLE */
        if (line[0] == 'T' && line[1] == '#') {
            /* Parse T#NNN#text */
            int num = 0;
            int i = 2;
            while (line[i] >= '0' && line[i] <= '9')
                num = num * 10 + line[i++] - '0';
            if (num == 100 && line[i] == '#') {
                titel_aus_atari(entry, line + i + 1, strlen(line + i + 1));
                fclose(fp);
                return 1;
            }
        }

        /* Format 1 variant: S#100#SOUND#GAME TITLE */
        if (line[0] == 'S' && line[1] == '#') {
            int num = 0;
            int i = 2;
            while (line[i] >= '0' && line[i] <= '9')
                num = num * 10 + line[i++] - '0';
            if (num == 100 && line[i] == '#') {
                i++;
                /* Skip sound number */
                while (line[i] >= '0' && line[i] <= '9') i++;
                if (line[i] == '#') {
                    titel_aus_atari(entry, line + i + 1, strlen(line + i + 1));
                    fclose(fp);
                    return 1;
                }
            }
        }

        /* Format 2: #text.string(100) := "Game Title" */
        if (line[0] == '#') {
            char *ts = strcasestr(line, "text.string");
            if (ts) {
                char *paren = strchr(ts, '(');
                if (paren) {
                    int num = atoi(paren + 1);
                    if (num == 100) {
                        /* Find := "..." */
                        char *eq = strstr(paren, ":=");
                        if (eq) {
                            char *q = strchr(eq, '"');
                            if (q) {
                                q++;
                                char *end = strchr(q, '"');
                                if (end) {
                                    titel_aus_atari(entry, q, end - q);
                                    fclose(fp);
                                    return 1;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    fclose(fp);
    return 0;
}

/* Bis 2026-10-15 ging es ohne Spender still weiter, mit dem, was in der
   Bank lag: in der Web-Fassung, die nur Allein in Eritra trug, stand
   unter Kirchners Grafik "St rke" ohne ae (gemeldet von Lew Palm). */
int SchriftBereitstellen(GameCatalog *catalog)
{
	int i, j, braucht = 0;

	for (i = 0; i < catalog->count; i++) {
		GameEntry *g = &catalog->games[i];
		if (g->version == HASCS_VERSION_I || g->version == HASCS_VERSION_II)
			braucht = 1;
		if (g->version != HASCS_VERSION_III || !g->spr_file[0]
		    || !g->prg_path[0])
			continue;
		Assign(PrgPath, g->prg_path);
		/* Im Format des Spenders gelesen, nicht in dem, das das
		   zuletzt aktivierte Spiel hinterliess: nach einem HASCS-I-
		   Spiel (zwei Baenke zu 80) kam die Schriftbank nie an --
		   --convert ruft das vor jedem Spiel. Danach gilt wieder, was
		   galt; ActivateGame setzt es ohnehin neu. */
		{
			FmtTyp fmt = Fmt;
			int kopf = LevelKopfAlt;
			FmtInit(HASCS_VERSION_III);
			/* Ein Spender, der nicht liest, ist kein Ende: der
			   naechste wird versucht, und findet sich keiner, sagt
			   es das unten. */
			FileError = FALSE;
			LoadOrSaveSprites(TRUE, g->spr_file);
			FileError = FALSE;
			Fmt = fmt;
			LevelKopfAlt = kopf;
		}
		for (j = 0; j < 16; j++)
			if (GegenSprite[33][j]) return 1;
	}
	if (braucht)
		Error("Keine Schrift: kein HASCS-III-Spiel da, das Kirchners "
		      "Zeichensatz und Fensterbilder liefert", 1);
	return 0;
}

/* Ein Spiel nach Kuerzel, Titel oder Verzeichnis, ohne Gross/klein: der
 * Index, oder -1, wenn keines oder mehrere passen. Das Kuerzel gilt zuerst;
 * ein Titel, der genau so heisst, gewinnt vor Teiltreffern -- "Agent des Herzogs" steckt auch in "Agent
 * des Herzogs (KREH-Orakel)" (2026-10-20). */
int SpielFinden(const GameCatalog *catalog, const char *query)
{
	int found = -1;
	int matches = 0;

	/* Das Kuerzel aus games.json zuerst: die kurze Adresse
	   <HASCS-IV-Seite>/rhoden (2026-10-20). */
	for (int i = 0; i < catalog->count; i++)
		if (catalog->games[i].kuerzel[0]
		 && strcasecmp(catalog->games[i].kuerzel, query) == 0)
			return i;

	for (int i = 0; i < catalog->count; i++)
		if (strcasecmp(catalog->games[i].title, query) == 0) {
			found = i;
			matches++;
		}
	if (matches == 1)
		return found;
	found = -1;
	matches = 0;

	for (int i = 0; i < catalog->count; i++) {
		if (strcasestr(catalog->games[i].title, query) ||
		    strcasestr(catalog->games[i].dir_name, query)) {
			found = i;
			matches++;
		}
	}

	if (matches == 0) {
		fprintf(stderr, "Kein Spiel gefunden für '%s'.\n"
		        "Verfügbare Spiele mit --list anzeigen.\n", query);
		return -1;
	}
	if (matches > 1) {
		fprintf(stderr, "Mehrdeutig: '%s' passt auf %d Spiele:\n", query, matches);
		for (int i = 0; i < catalog->count; i++) {
			if (strcasestr(catalog->games[i].title, query) ||
			    strcasestr(catalog->games[i].dir_name, query))
				fprintf(stderr, "  %s\n", catalog->games[i].title);
		}
		fprintf(stderr, "Bitte genauer eingrenzen.\n");
		return -1;
	}
	return found;
}

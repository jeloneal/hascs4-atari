/* Spielstaende exportieren und importieren -- siehe Austausch.h. */

#define MINIZ_NO_STDIO      /* gepackt wird im Speicher; die Datei liest und
                               schreibt der Aufrufer (Makefile: dasselbe) */
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES   /* zlib.h (libpng) im selben Programm */
#include "third_party/miniz/miniz.h"

#include <cjson/cJSON.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#include "Austausch.h"
#include "Disk.h"
#include "GameScanner.h"
#include "Native.h"
#include "Output.h"
#include "Screen.h"
#include "System.h"

static void Melden(char *meldung, size_t n, const char *text, const char *wert)
{
	if (meldung && n) snprintf(meldung, n, "%s%s", text, wert ? wert : "");
}

/* Ist name "STAMM.NNN" mit drei Ziffern 001-999? Liefert die Laenge des
   Stamms, sonst 0. */
static size_t KopieStamm(const char *name)
{
	size_t l = strlen(name);
	if (l < 5 || name[l - 4] != '.') return 0;
	if (name[l - 3] < '0' || name[l - 3] > '9'
	 || name[l - 2] < '0' || name[l - 2] > '9'
	 || name[l - 1] < '0' || name[l - 1] > '9') return 0;
	if (strcmp(name + l - 3, "000") == 0) return 0;
	return l - 4;
}

static void *DateiLesen(const char *pfad, size_t *laenge)
{
	FILE *f = fopen(pfad, "rb");
	long l;
	void *b;
	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) != 0 || (l = ftell(f)) < 0
	 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
	b = malloc(l ? (size_t)l : 1);
	if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
	fclose(f);
	if (b) *laenge = (size_t)l;
	return b;
}

static int DateiSchreiben(const char *pfad, const void *b, size_t l)
{
	FILE *f = fopen(pfad, "wb");
	int ok;
	if (!f) return 0;
	ok = fwrite(b, 1, l, f) == l;
	if (fclose(f) != 0) ok = 0;
	return ok;
}

/* Wie der Held einer .sav heisst; leer, wenn sie keiner ist. */
static void HeldenName(const void *b, size_t l, char *name, size_t n)
{
	char *t = malloc(l + 1);
	cJSON *j, *p, *v;
	name[0] = '\0';
	if (!t) return;
	memcpy(t, b, l); t[l] = '\0';
	j = cJSON_Parse(t);
	free(t);
	if (!j) return;
	p = cJSON_GetObjectItem(j, "player");
	v = p ? cJSON_GetObjectItem(p, "name") : NULL;
	if (cJSON_IsString(v) && v->valuestring) snprintf(name, n, "%s", v->valuestring);
	cJSON_Delete(j);
}

static void DatumJetzt(char *s, size_t n, const char *form)
{
	time_t t = time(NULL);
	struct tm *lt = localtime(&t);
	if (!lt || !strftime(s, n, form, lt)) snprintf(s, n, "0000");
}

void AustauschDateiname(char *s, size_t n)
{
	static const struct { const char *utf8, *ascii; } um[] = {
		{ "\xc3\xa4", "ae" }, { "\xc3\xb6", "oe" }, { "\xc3\xbc", "ue" },
		{ "\xc3\x84", "Ae" }, { "\xc3\x96", "Oe" }, { "\xc3\x9c", "Ue" },
		{ "\xc3\x9f", "ss" },
	};
	char stamm[96], datum[32];
	const unsigned char *t = (const unsigned char *)ActiveGameTitle;
	size_t k = 0;
	unsigned u;

	while (*t && k + 3 < sizeof stamm) {
		for (u = 0; u < sizeof um / sizeof um[0]; u++)
			if (strncmp((const char *)t, um[u].utf8, 2) == 0) break;
		if (u < sizeof um / sizeof um[0]) {
			stamm[k++] = um[u].ascii[0]; stamm[k++] = um[u].ascii[1];
			t += 2;
		} else if ((*t >= 'a' && *t <= 'z') || (*t >= 'A' && *t <= 'Z')
		        || (*t >= '0' && *t <= '9')) {
			stamm[k++] = (char)*t++;
		} else {
			if (k && stamm[k - 1] != '_') stamm[k++] = '_';
			t++;
		}
	}
	while (k && stamm[k - 1] == '_') k--;
	stamm[k] = '\0';
	DatumJetzt(datum, sizeof datum, "%Y-%m-%d_%H%M");
	snprintf(s, n, "%s_%s%s", k ? stamm : "HASCS", datum, AustauschEndung);
}

int SpielstaendePacken(void **daten, size_t *laenge, char *meldung, size_t n)
{
	mz_zip_archive zip;
	DIR *d;
	struct dirent *e;
	cJSON *kopf, *helden;
	char stamm[AustauschMaxHelden][16], pfad[DateiPfadLaenge], datum[32];
	unsigned anzahl = 0, i;
	char *json;
	int ok = 1;

	*daten = NULL; *laenge = 0;
	d = opendir(PlaPath);
	if (!d) return 0;            /* nie gespeichert: kein Held */
	while ((e = readdir(d)) != NULL && anzahl < AustauschMaxHelden) {
		size_t l = strlen(e->d_name);
		if (e->d_name[0] == '.' || l < 5 || l - 4 >= sizeof stamm[0]
		 || strcasecmp(e->d_name + l - 4, ".sav") != 0) continue;
		snprintf(stamm[anzahl], sizeof stamm[0], "%.*s", (int)(l - 4), e->d_name);
		anzahl++;
	}
	closedir(d);
	if (anzahl == 0) return 0;

	memset(&zip, 0, sizeof zip);
	if (!mz_zip_writer_init_heap(&zip, 0, 0)) {
		Melden(meldung, n, "Kein Speicher fuer den Export", NULL);
		return -1;
	}
	kopf = cJSON_CreateObject();
	cJSON_AddStringToObject(kopf, "spiel", ActiveGameVerzeichnis);
	cJSON_AddStringToObject(kopf, "titel", ActiveGameTitle);
	DatumJetzt(datum, sizeof datum, "%Y-%m-%d %H:%M");
	cJSON_AddStringToObject(kopf, "datum", datum);
	helden = cJSON_AddArrayToObject(kopf, "helden");

	for (i = 0; i < anzahl && ok; i++) {
		size_t l;
		void *b;
		char name[64], eintrag[sizeof stamm[0] + 4];
		cJSON *h;
		if (snprintf(pfad, sizeof pfad, "%s%s.sav", PlaPath, stamm[i]) >= (int)sizeof pfad
		 || snprintf(eintrag, sizeof eintrag, "%s.sav", stamm[i]) >= (int)sizeof eintrag) {
			Melden(meldung, n, "Pfad zu lang: ", stamm[i]); ok = 0; break;
		}
		b = DateiLesen(pfad, &l);
		if (!b) { Melden(meldung, n, "Nicht lesbar: ", pfad); ok = 0; break; }
		HeldenName(b, l, name, sizeof name);
		ok = mz_zip_writer_add_mem(&zip, eintrag, b, l, MZ_DEFAULT_COMPRESSION);
		free(b);
		h = cJSON_CreateObject();
		cJSON_AddStringToObject(h, "datei", stamm[i]);
		cJSON_AddStringToObject(h, "name", name);
		cJSON_AddItemToArray(helden, h);

		/* Die Levelkopien: genau die Namen, die MakeLevelName schreibt. */
		d = opendir(PlaPath);
		while (ok && d && (e = readdir(d)) != NULL) {
			size_t sl = KopieStamm(e->d_name);
			if (sl != strlen(stamm[i]) || strncmp(e->d_name, stamm[i], sl) != 0)
				continue;
			snprintf(pfad, sizeof pfad, "%s%s", PlaPath, e->d_name);
			b = DateiLesen(pfad, &l);
			if (!b) { Melden(meldung, n, "Nicht lesbar: ", pfad); ok = 0; break; }
			ok = mz_zip_writer_add_mem(&zip, e->d_name, b, l, MZ_DEFAULT_COMPRESSION);
			free(b);
		}
		if (d) closedir(d);
	}
	json = cJSON_Print(kopf);
	cJSON_Delete(kopf);
	if (ok && json)
		ok = mz_zip_writer_add_mem(&zip, "spielstand.json", json, strlen(json),
		                           MZ_DEFAULT_COMPRESSION);
	free(json);
	if (ok) ok = mz_zip_writer_finalize_heap_archive(&zip, daten, laenge);
	mz_zip_writer_end(&zip);
	if (!ok) {
		if (meldung && n && !meldung[0])
			Melden(meldung, n, "Der Export liess sich nicht packen", NULL);
		free(*daten); *daten = NULL; *laenge = 0;
		return -1;
	}
	return (int)anzahl;
}

/* Liest einen Eintrag des ZIPs; NULL, wenn es ihn nicht gibt. */
static void *Eintrag(const AustauschTyp *a, const char *name, size_t *l)
{
	mz_zip_archive zip;
	void *b;
	memset(&zip, 0, sizeof zip);
	if (!mz_zip_reader_init_mem(&zip, a->zip, a->zipLaenge, 0)) return NULL;
	b = mz_zip_reader_extract_file_to_heap(&zip, name, l, 0);
	mz_zip_reader_end(&zip);
	return b;
}

void AustauschFrei(AustauschTyp *a)
{
	free(a->zip);
	memset(a, 0, sizeof *a);
}

static void JsonText(cJSON *j, const char *k, char *s, size_t n)
{
	cJSON *v = cJSON_GetObjectItem(j, k);
	if (cJSON_IsString(v) && v->valuestring) snprintf(s, n, "%s", v->valuestring);
}

int SpielstaendeLesen(const void *daten, size_t laenge, AustauschTyp *a,
                      char *meldung, size_t n)
{
	mz_zip_archive zip;
	cJSON *kopf;
	char *json, pfad[DateiPfadLaenge];
	size_t l;
	unsigned i, k, dateien;

	memset(a, 0, sizeof *a);
	if (meldung && n) meldung[0] = '\0';
	a->zip = malloc(laenge ? laenge : 1);
	if (!a->zip) { Melden(meldung, n, "Kein Speicher", NULL); return 0; }
	memcpy(a->zip, daten, laenge);
	a->zipLaenge = laenge;

	json = Eintrag(a, "spielstand.json", &l);
	if (!json) {
		Melden(meldung, n, "Das ist keine Spielstanddatei von HASCS IV.", NULL);
		AustauschFrei(a);
		return 0;
	}
	{
		char *t = malloc(l + 1);
		if (t) { memcpy(t, json, l); t[l] = '\0'; }
		mz_free(json);
		kopf = t ? cJSON_Parse(t) : NULL;
		free(t);
	}
	if (kopf) {
		JsonText(kopf, "spiel", a->spiel, sizeof a->spiel);
		JsonText(kopf, "titel", a->titel, sizeof a->titel);
		JsonText(kopf, "datum", a->datum, sizeof a->datum);
		cJSON_Delete(kopf);
	}
	/* Das eine, was abgelehnt wird: ein anderes Spiel, mit seinem Namen.
	   Ohne Angabe gilt die Datei als eine dieses Spiels -- freundlich. */
	if (a->spiel[0] && strcmp(a->spiel, ActiveGameVerzeichnis) != 0) {
		if (meldung && n)
			snprintf(meldung, n, "Diese Spielstaende gehoeren zu \"%.80s\", nicht zu \"%.80s\".",
			         a->titel[0] ? a->titel : a->spiel, ActiveGameTitle);
		AustauschFrei(a);
		return 0;
	}

	/* Die Helden sind, was an .sav im ZIP liegt -- nicht, was die Liste in
	   spielstand.json sagt: die ist ein Inhaltsverzeichnis, kein Vertrag. */
	memset(&zip, 0, sizeof zip);
	if (!mz_zip_reader_init_mem(&zip, a->zip, a->zipLaenge, 0)) {
		Melden(meldung, n, "Die Datei ist beschaedigt.", NULL);
		AustauschFrei(a);
		return 0;
	}
	dateien = mz_zip_reader_get_num_files(&zip);
	for (i = 0; i < dateien && a->anzahl < AustauschMaxHelden; i++) {
		char name[64];
		size_t nl;
		AustauschHeld *h;
		void *b;
		if (!mz_zip_reader_get_filename(&zip, i, name, sizeof name)) continue;
		nl = strlen(name);
		if (nl < 5 || nl - 4 >= sizeof h->datei || strchr(name, '/')
		 || strcasecmp(name + nl - 4, ".sav") != 0) continue;
		h = &a->held[a->anzahl];
		snprintf(h->datei, sizeof h->datei, "%.*s", (int)(nl - 4), name);
		b = mz_zip_reader_extract_to_heap(&zip, i, &l, 0);
		if (!b) continue;
		HeldenName(b, l, h->name, sizeof h->name);
		mz_free(b);
		if (!h->name[0]) continue;   /* keine .sav, die einer lesen kann */
		snprintf(pfad, sizeof pfad, "%s%s.sav", PlaPath, h->datei);
		{ FILE *f = fopen(pfad, "rb"); h->vorhanden = f != NULL; if (f) fclose(f); }
		for (k = 0; k < dateien; k++) {
			char kn[64];
			if (!mz_zip_reader_get_filename(&zip, k, kn, sizeof kn)) continue;
			if (KopieStamm(kn) != strlen(h->datei)
			 || strncmp(kn, h->datei, strlen(h->datei)) != 0) continue;
			b = mz_zip_reader_extract_to_heap(&zip, k, &l, 0);
			if (b && NativeLevelLesbar(b, l)) h->kopien++;
			else h->kopienWeg++;
			mz_free(b);
		}
		a->anzahl++;
	}
	mz_zip_reader_end(&zip);
	if (a->anzahl == 0) {
		Melden(meldung, n, "In der Datei steht kein Held.", NULL);
		AustauschFrei(a);
		return 0;
	}
	return 1;
}

int HeldEinspielen(const AustauschTyp *a, unsigned i, char *meldung, size_t n)
{
	mz_zip_archive zip;
	const AustauschHeld *h;
	char pfad[DateiPfadLaenge], name[32];
	unsigned k, dateien, nr;
	size_t l, sl;
	void *b;
	int ok = 1;

	if (i >= a->anzahl) return 0;
	h = &a->held[i];
	mkdir(PlaPath, 0755);   /* wer nie gespeichert hat, hat keinen Ordner */
	sl = strlen(h->datei);

	/* Die alten Levelkopien dieses Namens zuerst: ein Level, das der neue
	   Stand nie besucht hat, stuende sonst mit dem alten Stand darin. */
	for (nr = 1; nr <= 999; nr++) {
		snprintf(pfad, sizeof pfad, "%s%s.%03u", PlaPath, h->datei, nr);
		remove(pfad);
	}
	memset(&zip, 0, sizeof zip);
	if (!mz_zip_reader_init_mem(&zip, a->zip, a->zipLaenge, 0)) return 0;
	dateien = mz_zip_reader_get_num_files(&zip);
	for (k = 0; k < dateien && ok; k++) {
		int sav;
		if (!mz_zip_reader_get_filename(&zip, k, name, sizeof name)) continue;
		sav = strlen(name) == sl + 4 && strncmp(name, h->datei, sl) == 0
		   && strcasecmp(name + sl, ".sav") == 0;
		if (!sav && (KopieStamm(name) != sl || strncmp(name, h->datei, sl) != 0))
			continue;
		b = mz_zip_reader_extract_to_heap(&zip, k, &l, 0);
		if (!b) continue;
		if (sav || NativeLevelLesbar(b, l)) {
			snprintf(pfad, sizeof pfad, "%s%s", PlaPath, name);
			if (!DateiSchreiben(pfad, b, l)) {
				Melden(meldung, n, "Nicht schreibbar: ", pfad);
				ok = 0;
			}
		}
		mz_free(b);
	}
	mz_zip_reader_end(&zip);
	SpielstaendeBewahren();
	return ok;
}


/* Bedienung ***************************************************************/

/* Ein Held gleichen Namens wird nicht still ersetzt. */
static int Ueberschreiben(const char *name)
{
	char kopf[96];
	unsigned ja, x;
	snprintf(kopf, sizeof kopf, TexteEnglisch ? "%s is here already" : "%s gibt es schon", name);
	NewScreen(8, 7, 24, 9, "");
	(void)AddObject(2, 2, 20, 1, kopf, Centered);
	ja = AddObject(2, 4, 20, 1, TexteEnglisch ? "     Overwrite" : "   \xc3\x9c" "berschreiben",
	               BigText|Outlined|Exit);
	(void)AddObject(2, 6, 20, 1, TexteEnglisch ? "       Keep" : "     Behalten",
	                BigText|Outlined|Exit);
	DrawScreen();
	x = HandleScreen();
	RestoreScreen();
	return x == ja;
}

void SpielstaendeExportieren(void)
{
	void *zip;
	size_t l;
	char meldung[300], name[160], ort[DateiPfadLaenge], t[DateiPfadLaenge + 64];
	int n = SpielstaendePacken(&zip, &l, meldung, sizeof meldung);
	if (n == 0) {
		OutputText(TexteEnglisch ? "There is no saved game to export yet."
		                         : "Noch kein Spielstand zum Exportieren.");
		return;
	}
	if (n < 0) { OutputText(meldung); return; }
	AustauschDateiname(name, sizeof name);
	if (DateiAnbieten(name, zip, l, ort, sizeof ort)) {
		if (TexteEnglisch)
			snprintf(t, sizeof t, "Exported %d %s: %s", n, n == 1 ? "hero" : "heroes", ort);
		else
			snprintf(t, sizeof t, "%d %s exportiert: %s", n, n == 1 ? "Held" : "Helden", ort);
		OutputText(t);
	} else
		OutputText(TexteEnglisch ? "Not exported." : "Nicht exportiert.");
	free(zip);
}

void SpielstaendeImportieren(void)
{
	AustauschTyp a;
	void *daten;
	size_t l;
	char meldung[300], t[400];
	unsigned i, geholt = 0, weg = 0;

	daten = DateiHolen(&l);
	if (!daten) {
		OutputText(TexteEnglisch ? "Nothing imported." : "Nichts importiert.");
		return;
	}
	if (!SpielstaendeLesen(daten, l, &a, meldung, sizeof meldung)) {
		free(daten);
		OutputText(meldung);
		return;
	}
	free(daten);
	for (i = 0; i < a.anzahl; i++) {
		if (a.held[i].vorhanden && !Ueberschreiben(a.held[i].name)) continue;
		if (HeldEinspielen(&a, i, meldung, sizeof meldung)) {
			geholt++;
			weg += a.held[i].kopienWeg;
		} else
			OutputText(meldung);
	}
	AustauschFrei(&a);
	if (TexteEnglisch)
		snprintf(t, sizeof t, "%u %s imported.", geholt, geholt == 1 ? "hero" : "heroes");
	else
		snprintf(t, sizeof t, "%u %s importiert.", geholt, geholt == 1 ? "Held" : "Helden");
	OutputText(t);
	/* Ein Hinweis, kein Fehler: das Level ist dann wie nie besucht. */
	if (weg) {
		snprintf(t, sizeof t, TexteEnglisch
		         ? "%u level(s) from a newer version left out -- they are as if never visited."
		         : "%u Level einer neueren Fassung ausgelassen -- sie sind wie nie besucht.", weg);
		OutputText(t);
	}
}

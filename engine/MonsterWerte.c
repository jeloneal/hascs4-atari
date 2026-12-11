/* Die Werte eines Monsters aus monster/werte.tsv -- siehe MonsterWerte.h. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "MonsterWerte.h"
#include "GameScanner.h"

unsigned long MonsterWerteOhneTabelle;
const char *MonsterWertePfad = "monster/werte.tsv";

#define MaxZeilen 2048

typedef struct {
	char name[sizeof(String20Typ)];
	int eigenes;                       /* Zeile des Spiels, nicht "*" */
	unsigned werte[MonsterWertAnzahl];
} ZeileTyp;

static ZeileTyp Zeilen[MaxZeilen];
static unsigned AnzahlZeilen;
static char GeladenFuer[sizeof ActiveGameDir + 1]; /* "" = nichts geladen */
static char GeladenAus[256];

/* Ohne fuehrende und folgende Leerzeichen: ein Name im Spiel ist ein
   Atari-Datensatz fester Breite, mit Leerzeichen aufgefuellt. */
static void Kern(const char *s, char *out, size_t n)
{
	size_t a = 0, e = strlen(s);
	while (s[a] == ' ') a++;
	while (e > a && (s[e - 1] == ' ' || s[e - 1] == '\r'
	              || s[e - 1] == '\n'))
		e--;
	if (e - a >= n) e = a + n - 1;
	memcpy(out, s + a, e - a);
	out[e - a] = '\0';
}

int MonsterWerteTabelle(const char *pfad)
{
	char zeile[512], spiel[160];
	FILE *f;

	if (GeladenFuer[0] && strcmp(GeladenFuer + 1, ActiveGameDir) == 0
	 && strcmp(GeladenAus, pfad) == 0)
		return (int)AnzahlZeilen;

	AnzahlZeilen = 0;
	GeladenFuer[0] = 1;
	snprintf(GeladenFuer + 1, sizeof GeladenFuer - 1, "%s", ActiveGameDir);
	snprintf(GeladenAus, sizeof GeladenAus, "%s", pfad);

	f = fopen(pfad, "r");
	if (!f) return 0;
	while (fgets(zeile, sizeof zeile, f)) {
		char *feld[2 + MonsterWertAnzahl];
		unsigned n = 0, k;
		char *p = zeile;
		ZeileTyp *z;
		if (zeile[0] == '#' || zeile[0] == '\n') continue;
		while (n < 2 + MonsterWertAnzahl) {
			feld[n++] = p;
			p = strchr(p, '\t');
			if (!p) break;
			*p++ = '\0';
		}
		if (n < 2 + MonsterWertAnzahl) continue;
		Kern(feld[0], spiel, sizeof spiel);
		if (strcmp(spiel, "*") != 0 && strcmp(spiel, ActiveGameDir) != 0)
			continue;
		if (AnzahlZeilen >= MaxZeilen) break;
		z = &Zeilen[AnzahlZeilen++];
		Kern(feld[1], z->name, sizeof z->name);
		z->eigenes = strcmp(spiel, "*") != 0;
		for (k = 0; k < MonsterWertAnzahl; k++)
			z->werte[k] = (unsigned)strtoul(feld[2 + k], NULL, 10);
	}
	fclose(f);
	return (int)AnzahlZeilen;
}

int MonsterWertAusTabelle(const char *name, unsigned wert, unsigned *out)
{
	char kern[sizeof(String20Typ)];
	const ZeileTyp *allgemein = NULL;
	unsigned i;
	if (wert >= MonsterWertAnzahl) return 0;
	MonsterWerteTabelle(MonsterWertePfad);
	Kern(name, kern, sizeof kern);
	for (i = 0; i < AnzahlZeilen; i++) {
		if (strcmp(Zeilen[i].name, kern) != 0) continue;
		if (Zeilen[i].eigenes) { *out = Zeilen[i].werte[wert]; return 1; }
		if (!allgemein) allgemein = &Zeilen[i];
	}
	if (allgemein) { *out = allgemein->werte[wert]; return 1; }
	return 0;
}

static const unsigned Vorgabe[MonsterWertAnzahl] = {
	[MWIntelligenz] = MonsterIntelligenzVorgabe,
};

void MonsterWerteSetzen(MonsterTyp *m)
{
	unsigned k, v;
	for (k = 0; k < MonsterWertAnzahl; k++) {
		if (m->Werte[k] != 0) continue;
		if (MonsterWertAusTabelle(m->Name, k, &v) && v != 0)
			m->Werte[k] = v;
		else {
			m->Werte[k] = Vorgabe[k];
			/* Ein Datensatz ohne Namen ist ein leerer Platz, kein
			   Monster, das die Tabelle vergessen hat. */
			if (m->Name[0]) MonsterWerteOhneTabelle++;
		}
	}
}

/* Namen, die HASCS IV nicht zeigt (monster/namen.tsv: Spiel oder '*',
   alter Name, neuer Name). Eine (fast) wahre Geschichte nennt eine Figur
   mit einem rassistischen Wort; Lew Palm, 2026-10-09: beim Laden
   umbenennen, die Spieldaten bleiben, wie sie sind. Gelesen je Spiel,
   wie die Wertetabelle. */
const char *MonsterNamenPfad = "monster/namen.tsv";

typedef struct { char alt[sizeof(String20Typ)], neu[sizeof(String20Typ)]; } NamePaar;
static NamePaar Namen[64];
static unsigned AnzahlNamen;
static char NamenFuer[sizeof ActiveGameDir + 1];

static void NamenLaden(void)
{
	char zeile[256];
	FILE *f;
	if (NamenFuer[0] && strcmp(NamenFuer + 1, ActiveGameDir) == 0) return;
	NamenFuer[0] = 1;
	snprintf(NamenFuer + 1, sizeof NamenFuer - 1, "%s", ActiveGameDir);
	AnzahlNamen = 0;
	f = fopen(MonsterNamenPfad, "r");
	if (!f) return;
	while (fgets(zeile, sizeof zeile, f) && AnzahlNamen < 64) {
		char *spiel = strtok(zeile, "\t"), *alt = strtok(NULL, "\t"),
		     *neu = strtok(NULL, "\t\r\n");
		if (!spiel || !alt || !neu || spiel[0] == '#') continue;
		if (strcmp(spiel, "*") != 0 && strcmp(spiel, ActiveGameDir) != 0)
			continue;
		Kern(alt, Namen[AnzahlNamen].alt, sizeof Namen[AnzahlNamen].alt);
		Kern(neu, Namen[AnzahlNamen].neu, sizeof Namen[AnzahlNamen].neu);
		AnzahlNamen++;
	}
	fclose(f);
}

static void NamenErsetzen(MonsterTyp *m)
{
	char kern[sizeof(String20Typ)];
	unsigned k;
	Kern(m->Name, kern, sizeof kern);
	for (k = 0; k < AnzahlNamen; k++)
		if (strcmp(kern, Namen[k].alt) == 0) {
			snprintf(m->Name, sizeof m->Name, "%s", Namen[k].neu);
			return;
		}
}

void MonsterWerteAllerSetzen(void)
{
	unsigned i;
	NamenLaden();
	for (i = 1; i <= AnzahlMonster && i <= MaxMonster; i++) {
		NamenErsetzen(&Monster[i]);
		MonsterWerteSetzen(&Monster[i]);
	}
}

/* The native HASCS IV format -- see Native.h for why it exists this early.
 *
 * Written field by field rather than as a block of bytes. A raw dump would
 * round-trip trivially and prove nothing: it would carry this compiler's
 * padding and this machine's word size, and it could not be read by anything
 * that did not happen to be built the same way. Naming every field is also
 * what makes the file diffable, which is the property the dialog text form
 * was chosen for as well.
 */
#include "compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cjson/cJSON.h>

#include "Native.h"
#include "MonsterWerte.h"
#include "Global.h"
#include "System.h"   /* Error */
#include "Disk.h"     /* BenutzerNummer, the level globals it owns */
#include "Output.h"   /* Text[], AnzahlTexte */
#include "Charset.h"  /* Utf8Codepoint -- was ist gueltiges UTF-8? */
#include "GameScanner.h"   /* FindFileCI */
#include <errno.h>
#include <ctype.h>

/* --- small helpers ---------------------------------------------------- */

static void PutNum(cJSON *o, const char *k, double v)
{
	cJSON_AddNumberToObject(o, k, v);
}

/* Reading is where a format earns its keep: a key that is missing or holds
   the wrong kind of value must be a refusal, not a silent zero. Every getter
   records that in *ok, and the caller checks it once at the end rather than
   at every field -- which is what keeps a missing key from being absorbed.

   The first refusal is also *named* (FeldMangel): a native game converted
   by an older HASCS IV lacks a field added since, and the player has to be
   told which one and what to do about it (Lew Palm, 2026-10-09). */
static char FeldFehler[128];

static void FeldMangel(const char *k, const cJSON *v, int *ok)
{
	if (!FeldFehler[0])
		snprintf(FeldFehler, sizeof FeldFehler,
			 v ? "Feld '%s' hat die falsche Form" : "Feld '%s' fehlt",
			 k);
	*ok = 0;
}

static double GetNum(const cJSON *o, const char *k, int *ok)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	if (!cJSON_IsNumber(v)) { FeldMangel(k, v, ok); return 0; }
	return v->valuedouble;
}

/* Ein Feld, das spaeter dazukam: fehlt es, gilt, was vorher galt. */
static double GetNumOder(const cJSON *o, const char *k, double vorgabe)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	return cJSON_IsNumber(v) ? v->valuedouble : vorgabe;
}

/* Wie ein Text in die Datei kommt.
 *
 * Hier stand einmal, die Texte eines Spiels seien "bytes in the Atari ST's
 * encoding, not UTF-8", und darum ging jedes Byte ueber 0x7E als \xNN
 * hinaus. Das war richtig und ist es nicht mehr: seit der UTF-8-Umstellung
 * uebersetzt jeder Lader, was er liest. Herausgekommen ist dabei
 * `Zur\xC3\xBCck` -- gueltiges JSON, aber nicht das, was drinstehen soll.
 * Ein natives HASCS-IV-Spiel *liefert* seine Texte aus; dort gehoert
 * lesbarer Text hin, und cJSON kann UTF-8.
 *
 * Roh hinausschreiben geht trotzdem nicht, und die zwei Gruende sind der
 * ganze Entwurf:
 *
 * **Ein Backslash bleibt verdoppelt.** Sonst waere ein Text, der selbst
 * einen enthaelt, von einem Escape nicht zu unterscheiden -- und ein
 * `C:\x41\Pfad` kaeme als Byte 0x41 zurueck.
 *
 * **Was kein gueltiges UTF-8 ist, bleibt \xNN.** Damit liest *derselbe*
 * Leser alte und neue Dateien, ohne nach einer Version zu fragen. Das ist
 * nicht Bequemlichkeit: dieselbe Kette liegt auf dem Spielstand, und der
 * gehoert dem Spieler -- eine Datei von gestern darf ihn nicht kosten.
 *
 * Gueltiges UTF-8 geht also unveraendert durch, ganze Folge fuer ganze
 * Folge; Utf8Codepoint meldet eine kaputte Folge mit einer Laenge von 1.
 */
static void EscapeBytes(const char *in, char *out, size_t size)
{
	size_t o = 0;
	const char *p = in;

	while (*p && o + 5 < size) {
		unsigned char c = (unsigned char)*p;
		size_t len = 1;

		if (c == '\\') {
			out[o++] = '\\'; out[o++] = '\\'; p++;
			continue;
		}
		if (c >= 0x20 && c < 0x7F) {
			out[o++] = (char)c; p++;
			continue;
		}
		if (c >= 0x80) {
			Utf8Codepoint(p, &len);
			if (len > 1 && o + len + 1 < size) {
				memcpy(out + o, p, len);
				o += len; p += len;
				continue;
			}
			len = 1;      /* keine gueltige Folge -- Byte fuer Byte */
		}
		{
			static const char hex[] = "0123456789ABCDEF";
			out[o++] = '\\'; out[o++] = 'x';
			out[o++] = hex[c >> 4]; out[o++] = hex[c & 15];
			p++;
		}
	}
	out[o] = '\0';
}

static int HexDigit(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	return -1;
}

/* Returns 0 on a malformed escape rather than guessing at it. */
static int UnescapeBytes(const char *in, char *out, size_t size)
{
	size_t o = 0;
	while (*in) {
		if (o + 1 >= size) return 0;
		if (*in != '\\') { out[o++] = *in++; continue; }
		in++;
		if (*in == '\\') { out[o++] = '\\'; in++; continue; }
		if (*in == 'x') {
			int hi, lo;
			in++;
			hi = HexDigit(in[0]);
			lo = hi < 0 ? -1 : HexDigit(in[1]);
			if (lo < 0) return 0;
			out[o++] = (char)(hi * 16 + lo);
			in += 2;
			continue;
		}
		return 0;
	}
	out[o] = '\0';
	return 1;
}

static void PutStr(cJSON *o, const char *k, const char *v)
{
	char esc[4 * 256];
	EscapeBytes(v, esc, sizeof esc);
	cJSON_AddStringToObject(o, k, esc);
}

static void GetStr(const cJSON *o, const char *k, char *out, size_t size,
		   int *ok)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	char plain[4 * 256];
	if (!cJSON_IsString(v) || !v->valuestring) {
		FeldMangel(k, v, ok); return;
	}
	if (strlen(v->valuestring) >= sizeof plain) {
		FeldMangel(k, v, ok); return;
	}
	if (!UnescapeBytes(v->valuestring, plain, sizeof plain)) {
		FeldMangel(k, v, ok); return;
	}
	if (strlen(plain) >= size) { FeldMangel(k, v, ok); return; }
	snprintf(out, size, "%s", plain);
}

static cJSON *GetObj(const cJSON *o, const char *k, int *ok)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	if (!cJSON_IsObject(v)) { FeldMangel(k, v, ok); return NULL; }
	return v;
}

static cJSON *GetArr(const cJSON *o, const char *k, int count, int *ok)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != count) {
		FeldMangel(k, v, ok); return NULL;
	}
	return v;
}

/* --- the pieces Rules is made of -------------------------------------- */

static cJSON *RollToJSON(const RollTyp *r)
{
	cJSON *j = cJSON_CreateObject();
	PutNum(j, "base",  r->Base);
	PutNum(j, "dice",  r->Dice);
	PutNum(j, "sides", r->Sides);
	return j;
}

static void JSONToRoll(const cJSON *j, RollTyp *r, int *ok)
{
	if (!cJSON_IsObject(j)) { *ok = 0; return; }
	r->Base  = (int)GetNum(j, "base",  ok);
	r->Dice  = (unsigned)GetNum(j, "dice",  ok);
	r->Sides = (unsigned)GetNum(j, "sides", ok);
}

static cJSON *TextRefToJSON(const TextRefTyp *t)
{
	cJSON *j = cJSON_CreateObject();
	PutNum(j, "source", t->Source);
	PutNum(j, "nummer", t->Nummer);
	return j;
}

static void JSONToTextRef(const cJSON *j, TextRefTyp *t, int *ok)
{
	if (!cJSON_IsObject(j)) { *ok = 0; return; }
	t->Source = (TextSourceTyp)(int)GetNum(j, "source", ok);
	t->Nummer = (unsigned)GetNum(j, "nummer", ok);
}

/* Ein Text, den aeltere Dateien noch nicht haben: fehlt er, ist er leer
   (die Namen von Klassen und Startausruestung, 2026-10-20 -- eine native
   Kopie von vorher in der Werkstatt muss weiter laden). */
static void GetStrOptional(const cJSON *o, const char *k, char *out,
                           size_t size, int *ok)
{
	if (!cJSON_GetObjectItemCaseSensitive(o, k)) { out[0] = 0; return; }
	GetStr(o, k, out, size, ok);
}

static cJSON *ClassStartToJSON(const ClassStartTyp *c)
{
	cJSON *j = cJSON_CreateObject();
	cJSON *rolls = cJSON_CreateArray();
	cJSON *items = cJSON_CreateArray();
	unsigned i;

	PutNum(j, "rollCount", c->RollCount);
	/* The whole array, not just the used part: RollCount says how many the
	   engine throws, and a value left in an unused slot is still a value
	   that has to come back the same. */
	for (i = 0; i < MaxClassRolls; i++) {
		cJSON *r = cJSON_CreateObject();
		PutNum(r, "stat", c->Roll[i].Stat);
		cJSON_AddItemToObject(r, "roll", RollToJSON(&c->Roll[i].Roll));
		cJSON_AddItemToArray(rolls, r);
	}
	cJSON_AddItemToObject(j, "rolls", rolls);

	PutNum(j, "itemCount", c->ItemCount);
	for (i = 0; i < MaxStartItems; i++) {
		cJSON *it = cJSON_CreateObject();
		PutNum(it, "kind", c->Item[i].Kind);
		PutNum(it, "par1", c->Item[i].Par1);
		PutNum(it, "par2", c->Item[i].Par2);
		PutStr(it, "name", c->Item[i].Name);
		cJSON_AddItemToArray(items, it);
	}
	cJSON_AddItemToObject(j, "items", items);
	return j;
}

static void JSONToClassStart(const cJSON *j, ClassStartTyp *c, int *ok)
{
	cJSON *rolls, *items;
	unsigned i;

	if (!cJSON_IsObject(j)) { *ok = 0; return; }
	c->RollCount = (unsigned)GetNum(j, "rollCount", ok);
	c->ItemCount = (unsigned)GetNum(j, "itemCount", ok);

	rolls = GetArr(j, "rolls", MaxClassRolls, ok);
	for (i = 0; rolls && i < MaxClassRolls; i++) {
		cJSON *r = cJSON_GetArrayItem(rolls, (int)i);
		if (!cJSON_IsObject(r)) { *ok = 0; break; }
		c->Roll[i].Stat = (unsigned)GetNum(r, "stat", ok);
		JSONToRoll(GetObj(r, "roll", ok),
			   &c->Roll[i].Roll, ok);
	}

	items = GetArr(j, "items", MaxStartItems, ok);
	for (i = 0; items && i < MaxStartItems; i++) {
		cJSON *it = cJSON_GetArrayItem(items, (int)i);
		if (!cJSON_IsObject(it)) { *ok = 0; break; }
		c->Item[i].Kind = (unsigned)GetNum(it, "kind", ok);
		c->Item[i].Par1 = (unsigned)GetNum(it, "par1", ok);
		c->Item[i].Par2 = (unsigned)GetNum(it, "par2", ok);
		GetStrOptional(it, "name", c->Item[i].Name, sizeof c->Item[i].Name, ok);
	}
}

static cJSON *ReviveToJSON(const ReviveTyp *r)
{
	cJSON *j = cJSON_CreateObject();
	PutNum(j, "enabled",       r->Enabled);
	PutNum(j, "goldPerGrad",   r->GoldPerGrad);
	PutNum(j, "xpDivisor",     r->XPDivisor);
	PutNum(j, "gradLoss",      r->GradLoss);
	cJSON_AddItemToObject(j, "tpMaxLoss", RollToJSON(&r->TPMaxLoss));
	PutNum(j, "minNahrung",    r->MinNahrung);
	PutNum(j, "targetLevel",   r->TargetLevel);
	PutNum(j, "toStartField",  r->ToStartField);
	PutNum(j, "classStatLoss", r->ClassStatLoss);
	cJSON_AddItemToObject(j, "reviveText",
			      TextRefToJSON(&r->ReviveText));
	cJSON_AddItemToObject(j, "finalDeathText",
			      TextRefToJSON(&r->FinalDeathText));
	return j;
}

static void JSONToRevive(const cJSON *j, ReviveTyp *r, int *ok)
{
	if (!cJSON_IsObject(j)) { *ok = 0; return; }
	r->Enabled       = (int)GetNum(j, "enabled",       ok);
	r->GoldPerGrad   = (unsigned)GetNum(j, "goldPerGrad",   ok);
	r->XPDivisor     = (unsigned)GetNum(j, "xpDivisor",     ok);
	r->GradLoss      = (unsigned)GetNum(j, "gradLoss",      ok);
	JSONToRoll(GetObj(j, "tpMaxLoss", ok),
		   &r->TPMaxLoss, ok);
	r->MinNahrung    = (unsigned)GetNum(j, "minNahrung",    ok);
	r->TargetLevel   = (unsigned)GetNum(j, "targetLevel",   ok);
	r->ToStartField  = (int)GetNum(j, "toStartField",  ok);
	r->ClassStatLoss = (int)GetNum(j, "classStatLoss", ok);
	JSONToTextRef(GetObj(j, "reviveText", ok),
		      &r->ReviveText, ok);
	JSONToTextRef(GetObj(j, "finalDeathText", ok),
		      &r->FinalDeathText, ok);
}

static cJSON *StufeToJSON(const StufeTyp *st)
{
	cJSON *j = cJSON_CreateObject();
	cJSON *folge = cJSON_CreateArray();
	unsigned i;
	PutNum(j, "frage",         st->Frage);
	PutNum(j, "jeSchwelle",    st->JeSchwelle);
	for (i = 0; i < StufeWuerfe; i++)
		cJSON_AddItemToArray(folge, cJSON_CreateNumber(st->Folge[i]));
	cJSON_AddItemToObject(j, "folge", folge);
	cJSON_AddItemToObject(j, "tp", RollToJSON(&st->TP));
	PutNum(j, "tpKoTeiler",    st->TPKoTeiler);
	PutNum(j, "tpAuchAktuell", st->TPAuchAktuell);
	PutNum(j, "koHebtTPMax",   st->KoHebtTPMax);
	return j;
}

static void JSONToStufe(const cJSON *j, StufeTyp *st, int *ok)
{
	cJSON *folge;
	unsigned i;
	if (!cJSON_IsObject(j)) { *ok = 0; return; }
	st->Frage         = (int)GetNum(j, "frage",         ok);
	st->JeSchwelle    = (int)GetNum(j, "jeSchwelle",    ok);
	folge = GetArr(j, "folge", StufeWuerfe, ok);
	for (i = 0; folge && i < StufeWuerfe; i++) {
		cJSON *w = cJSON_GetArrayItem(folge, (int)i);
		if (!cJSON_IsNumber(w) || w->valuedouble < 0
		 || w->valuedouble > StufeWurfTP) { *ok = 0; break; }
		st->Folge[i] = (unsigned)w->valuedouble;
	}
	JSONToRoll(GetObj(j, "tp", ok), &st->TP, ok);
	st->TPKoTeiler    = (unsigned)GetNum(j, "tpKoTeiler",    ok);
	st->TPAuchAktuell = (int)GetNum(j, "tpAuchAktuell", ok);
	st->KoHebtTPMax   = (int)GetNum(j, "koHebtTPMax",   ok);
}

/* --- Rules ------------------------------------------------------------ */

static cJSON *RulesToJSON(const RulesTyp *R)
{
	cJSON *j = cJSON_CreateObject();
	cJSON *classes = cJSON_CreateArray();
	cJSON *xp = cJSON_CreateObject();
	cJSON *menu = cJSON_CreateObject();
	unsigned i;

	cJSON_AddStringToObject(j, "hascs4", "rules");
	PutNum(j, "version", NativeVersion);

	PutNum(j, "startNahrung", R->StartNahrung);
	PutNum(j, "startGrad",    R->StartGrad);
	PutNum(j, "rerollTPMaxAfterBonus", R->RerollTPMaxAfterBonus);

	for (i = 0; i < MaxClasses; i++) {
		cJSON *cs = ClassStartToJSON(&R->ClassStart[i]);
		PutStr(cs, "name", R->ClassName[i]);
		cJSON_AddItemToArray(classes, cs);
	}
	cJSON_AddItemToObject(j, "classStart", classes);

	PutNum(j, "wmOneHand", R->WMOneHand);
	PutNum(j, "wmTwoHand", R->WMTwoHand);
	PutNum(j, "adventurerMeleeBonus", R->AdventurerMeleeBonus);
	PutNum(j, "aufsitzenSeiten", R->AufsitzenSeiten);
	PutNum(j, "aufsitzenAttributWurf", R->AufsitzenAttributWurf);
	PutNum(j, "identifyRerollClasses", R->IdentifyRerollClasses);
	/* Hat dieses Spiel ein Charisma, und wie wird ein friedliches
	   Monster von selbst feindlich -- siehe RulesTyp. */
	PutNum(j, "hasCharisma", R->HasCharisma);
	PutNum(j, "startPunkte", R->StartPunkte);
	PutNum(j, "feindlichSeiten", R->FeindlichSeiten);
	PutNum(j, "feindlichSchwelle", R->FeindlichSchwelle);
	PutNum(j, "feindlichGleich", R->FeindlichGleich);
	PutNum(j, "feindlichMitCharisma", R->FeindlichMitCharisma);
	PutNum(j, "originalSightMax", R->OriginalSightMax);
	PutNum(j, "ringZehrtProzent", R->RingZehrtProzent);
	PutNum(j, "ringBrichtProzent", R->RingBrichtProzent);
	PutNum(j, "ringBrenntBeimAnlegen", R->RingBrenntBeimAnlegen);
	PutNum(j, "falleBoden", R->FalleBoden);

	PutNum(xp, "toHitWeight",  R->XP.ToHitWeight);
	PutNum(xp, "damageWeight", R->XP.DamageWeight);
	PutNum(xp, "bonusWeight",  R->XP.BonusWeight);
	PutNum(xp, "divisor",      R->XP.Divisor);
	PutNum(xp, "divideLast",   R->XP.DivideLast);
	cJSON_AddItemToObject(j, "xp", xp);

	PutStr(menu, "load",  R->MenuLoad);
	PutStr(menu, "save",  R->MenuSave);
	PutStr(menu, "quit",  R->MenuQuit);
	PutStr(menu, "back",  R->MenuBack);
	PutStr(menu, "sound", R->MenuSound);
	cJSON_AddItemToObject(j, "menu", menu);

	{	/* Was das Spiel ueber eine angesprochene Figur sagt. */
		cJSON *an = cJSON_CreateObject();
		char key[8];
		unsigned k;
		PutStr(an, "noReaction", R->TalkNoReaction);
		for (k = 0; k < 4; k++) {
			snprintf(key, sizeof key, "mood%u", k);
			PutStr(an, key, R->Mood[k]);
		}
		cJSON_AddItemToObject(j, "addressing", an);
	}

	cJSON_AddItemToObject(j, "introText",   TextRefToJSON(&R->IntroText));
	cJSON_AddItemToObject(j, "deathText",   TextRefToJSON(&R->DeathText));
	cJSON_AddItemToObject(j, "victoryText", TextRefToJSON(&R->VictoryText));
	PutNum(j, "victoryTextFirst", R->VictoryTextFirst);
	cJSON_AddItemToObject(j, "revive", ReviveToJSON(&R->Revive));
	cJSON_AddItemToObject(j, "stufe", StufeToJSON(&R->Stufe));

	PutNum(j, "iniFromDialog",        R->IniFromDialog);
	PutNum(j, "requireIniTexts",      R->RequireIniTexts);
	PutNum(j, "synthesiseTitleTexts", R->SynthesiseTitleTexts);
	PutNum(j, "textsShipped",         R->TextsShipped);
	PutStr(j, "checksumImage", R->ChecksumImage);
	return j;
}

static int JSONToRules(const cJSON *j, RulesTyp *R)
{
	const cJSON *v;
	cJSON *classes, *xp, *menu;
	int ok = 1;
	unsigned i;

	/* The head first: the wrong file refuses here rather than being
	   half-read into the record the engine plays by. */
	v = cJSON_GetObjectItemCaseSensitive(j, "hascs4");
	if (!cJSON_IsString(v) || !v->valuestring
	 || strcmp(v->valuestring, "rules") != 0) {
		snprintf(FeldFehler, sizeof FeldFehler,
			 "die Datei ist keine Regeldatei von HASCS IV");
		return 0;
	}
	v = cJSON_GetObjectItemCaseSensitive(j, "version");
	if (!cJSON_IsNumber(v) || (int)v->valuedouble != NativeVersion) {
		if (cJSON_IsNumber(v))
			snprintf(FeldFehler, sizeof FeldFehler,
				 "Version %d, diese HASCS IV-Fassung liest %d",
				 (int)v->valuedouble, NativeVersion);
		else
			snprintf(FeldFehler, sizeof FeldFehler,
				 "Feld 'version' fehlt");
		return 0;
	}

	memset(R, 0, sizeof *R);

	R->StartNahrung = (unsigned)GetNum(j, "startNahrung", &ok);
	R->StartGrad    = (unsigned)GetNum(j, "startGrad",    &ok);
	R->RerollTPMaxAfterBonus =
		(int)GetNum(j, "rerollTPMaxAfterBonus", &ok);

	classes = GetArr(j, "classStart", MaxClasses, &ok);
	for (i = 0; classes && i < MaxClasses; i++) {
		const cJSON *cs = cJSON_GetArrayItem(classes, (int)i);
		JSONToClassStart(cs, &R->ClassStart[i], &ok);
		if (cJSON_IsObject(cs))
			GetStrOptional(cs, "name", R->ClassName[i],
			               sizeof R->ClassName[i], &ok);
	}

	R->WMOneHand = (unsigned)GetNum(j, "wmOneHand", &ok);
	R->WMTwoHand = (unsigned)GetNum(j, "wmTwoHand", &ok);
	R->AdventurerMeleeBonus = (int)GetNum(j, "adventurerMeleeBonus", &ok);
	R->AufsitzenSeiten = (unsigned)GetNum(j, "aufsitzenSeiten", &ok);
	R->AufsitzenAttributWurf =
		(int)GetNum(j, "aufsitzenAttributWurf", &ok);
	R->IdentifyRerollClasses =
		(unsigned)GetNum(j, "identifyRerollClasses", &ok);
	R->HasCharisma          = (int)GetNum(j, "hasCharisma", &ok);
	R->StartPunkte          = (unsigned)GetNum(j, "startPunkte", &ok);
	R->FeindlichSeiten      = (unsigned)GetNum(j, "feindlichSeiten", &ok);
	R->FeindlichSchwelle    = (unsigned)GetNum(j, "feindlichSchwelle", &ok);
	R->FeindlichGleich      = (int)GetNum(j, "feindlichGleich", &ok);
	R->FeindlichMitCharisma = (int)GetNum(j, "feindlichMitCharisma", &ok);
	R->OriginalSightMax = (unsigned)GetNum(j, "originalSightMax", &ok);
	/* Seit dem 2026-10-17; eine aeltere Datei hat sie nicht und spielt,
	   wie HASCS IV bis dahin spielte -- HASCS IIIs Ringe. */
	R->RingZehrtProzent = (unsigned)GetNumOder(j, "ringZehrtProzent", 10);
	R->RingBrichtProzent = (unsigned)GetNumOder(j, "ringBrichtProzent", 0);
	R->RingBrenntBeimAnlegen = (int)GetNumOder(j, "ringBrenntBeimAnlegen", 0);
	/* Seit dem 2026-11-17; eine aeltere Kopie laesst das Feld stehen. */
	R->FalleBoden = (unsigned)GetNumOder(j, "falleBoden", 0);

	xp = GetObj(j, "xp", &ok);
	if (xp) {
		R->XP.ToHitWeight  = (unsigned)GetNum(xp, "toHitWeight",  &ok);
		R->XP.DamageWeight = (unsigned)GetNum(xp, "damageWeight", &ok);
		R->XP.BonusWeight  = (unsigned)GetNum(xp, "bonusWeight",  &ok);
		R->XP.Divisor      = (unsigned)GetNum(xp, "divisor",      &ok);
		R->XP.DivideLast   = (int)GetNum(xp, "divideLast",   &ok);
	}

	/* "giveUpKey" steht in Dateien bis 2026-10-17 und wird uebergangen:
	   HASCS IV kennt kein Aufgeben mehr (Lew Palm). */

	menu = GetObj(j, "menu", &ok);
	if (menu) {
		GetStr(menu, "load",  R->MenuLoad,  sizeof R->MenuLoad,  &ok);
		GetStr(menu, "save",  R->MenuSave,  sizeof R->MenuSave,  &ok);
		GetStr(menu, "quit",  R->MenuQuit,  sizeof R->MenuQuit,  &ok);
		GetStr(menu, "back",  R->MenuBack,  sizeof R->MenuBack,  &ok);
		GetStr(menu, "sound", R->MenuSound, sizeof R->MenuSound, &ok);
	}

	{
		cJSON *an = GetObj(j, "addressing", &ok);
		if (an) {
			char key[8];
			unsigned k;
			GetStr(an, "noReaction", R->TalkNoReaction,
			       sizeof R->TalkNoReaction, &ok);
			for (k = 0; k < 4; k++) {
				snprintf(key, sizeof key, "mood%u", k);
				GetStr(an, key, R->Mood[k], sizeof R->Mood[k], &ok);
			}
		}
	}

	JSONToTextRef(GetObj(j, "introText", &ok),
		      &R->IntroText, &ok);
	JSONToTextRef(GetObj(j, "deathText", &ok),
		      &R->DeathText, &ok);
	JSONToTextRef(GetObj(j, "victoryText", &ok),
		      &R->VictoryText, &ok);
	R->VictoryTextFirst = (int)GetNum(j, "victoryTextFirst", &ok);
	JSONToRevive(GetObj(j, "revive", &ok),
		     &R->Revive, &ok);
	JSONToStufe(GetObj(j, "stufe", &ok),
		    &R->Stufe, &ok);

	R->IniFromDialog        = (int)GetNum(j, "iniFromDialog",        &ok);
	R->RequireIniTexts      = (int)GetNum(j, "requireIniTexts",      &ok);
	R->SynthesiseTitleTexts = (int)GetNum(j, "synthesiseTitleTexts", &ok);
	R->TextsShipped         = (int)GetNum(j, "textsShipped",         &ok);
	GetStr(j, "checksumImage", R->ChecksumImage,
	       sizeof R->ChecksumImage, &ok);
	return ok;
}

int SaveRulesJSON(const char *path)
{
	cJSON *j = RulesToJSON(&Rules);
	char *text;
	FILE *f;
	size_t n;

	if (!j) return 0;
	text = cJSON_Print(j);
	cJSON_Delete(j);
	if (!text) return 0;

	f = fopen(path, "wb");
	if (!f) { free(text); Error("Regeln nicht schreibbar", 1); return 0; }
	n = strlen(text);
	if (fwrite(text, 1, n, f) != n) {
		fclose(f); free(text);
		Error("Regeln nicht vollstaendig geschrieben", 1);
		return 0;
	}
	fclose(f);
	free(text);
	return 1;
}

static char NativeFehler[384];

const char *NativeFehlerText(void)
{
	return NativeFehler;
}

/* Was ein Spieler tun kann, haengt jeder Ablehnung an: der native Leser
   faellt auf nichts zurueck und kennt keine Generation, also ist die
   Antwort immer dieselbe -- aus dem alten Spiel neu konvertieren. */
static int RegelnAbgelehnt(const char *warum)
{
	snprintf(NativeFehler, sizeof NativeFehler,
		 "rules.json: %s -- das Spiel wurde mit einer älteren "
		 "HASCS IV-Fassung konvertiert oder ist beschädigt; bitte "
		 "neu konvertieren (hascs4 --convert)", warum);
	return 0;
}

int LoadRulesJSON(const char *path)
{
	FILE *f;
	long size;
	char *text;
	cJSON *j;
	RulesTyp parsed;
	int ok;

	NativeFehler[0] = FeldFehler[0] = '\0';
	f = fopen(path, "rb");
	if (!f) return RegelnAbgelehnt("die Datei fehlt");
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size <= 0 || size > 4 * 1024 * 1024) {
		fclose(f);
		return RegelnAbgelehnt("die Datei ist leer oder zu gross");
	}

	text = malloc((size_t)size + 1);
	if (!text) { fclose(f); Error("Kein Speicher fuer Regeln", 1); return 0; }
	if (fread(text, 1, (size_t)size, f) != (size_t)size) {
		fclose(f); free(text);
		return RegelnAbgelehnt("die Datei ist nicht lesbar");
	}
	fclose(f);
	text[size] = '\0';

	j = cJSON_Parse(text);
	free(text);
	if (!j) return RegelnAbgelehnt("die Datei ist kein JSON");

	/* Into a copy first. A rule set the engine plays by must not be left
	   half-filled by a file that turned out not to be one. */
	ok = JSONToRules(j, &parsed);
	cJSON_Delete(j);
	if (!ok)
		return RegelnAbgelehnt(FeldFehler[0] ? FeldFehler
					: "der Inhalt passt nicht");
	Rules = parsed;
	return 1;
}

/* --- the text table ---------------------------------------------------- */

int SaveTextsJSON(const char *path)
{
	cJSON *j = cJSON_CreateObject();
	cJSON *arr = cJSON_CreateArray();
	char *text;
	FILE *f;
	unsigned i;
	size_t n;

	cJSON_AddStringToObject(j, "hascs4", "texts");
	cJSON_AddNumberToObject(j, "version", NativeVersion);
	/* The whole table up to AnzahlTexte, entry by entry. The count goes
	   out as well: an entry can legitimately be empty, so the array's
	   length is not the same statement. */
	cJSON_AddNumberToObject(j, "count", AnzahlTexte);
	for (i = 0; i <= AnzahlTexte && i <= MaxText; i++) {
		cJSON *t = cJSON_CreateObject();
		PutStr(t, "s", Text[i].String);
		cJSON_AddNumberToObject(t, "nr", Text[i].Nummer);
		cJSON_AddNumberToObject(t, "sample", Text[i].Sample);
		cJSON_AddItemToArray(arr, t);
	}
	cJSON_AddItemToObject(j, "texts", arr);

	text = cJSON_Print(j);
	cJSON_Delete(j);
	if (!text) return 0;
	f = fopen(path, "wb");
	if (!f) { free(text); Error("Texte nicht schreibbar", 1); return 0; }
	n = strlen(text);
	if (fwrite(text, 1, n, f) != n) {
		fclose(f); free(text);
		Error("Texte nicht vollstaendig geschrieben", 1);
		return 0;
	}
	fclose(f);
	free(text);
	return 1;
}

int LoadTextsJSON(const char *path)
{
	FILE *f = fopen(path, "rb");
	long size;
	char *buf;
	cJSON *j, *arr;
	const cJSON *v;
	static TextTyp parsed[MaxText + 1];
	unsigned count, i;
	int ok = 1;

	if (!f) return 0;
	fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
	if (size <= 0 || size > 4 * 1024 * 1024) { fclose(f); return 0; }
	buf = malloc((size_t)size + 1);
	if (!buf) { fclose(f); Error("Kein Speicher fuer Texte", 1); return 0; }
	if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
		fclose(f); free(buf); return 0;
	}
	fclose(f);
	buf[size] = '\0';

	j = cJSON_Parse(buf);
	free(buf);
	if (!j) return 0;

	v = cJSON_GetObjectItemCaseSensitive(j, "hascs4");
	if (!cJSON_IsString(v) || !v->valuestring
	 || strcmp(v->valuestring, "texts") != 0) { cJSON_Delete(j); return 0; }
	v = cJSON_GetObjectItemCaseSensitive(j, "version");
	if (!cJSON_IsNumber(v) || (int)v->valuedouble != NativeVersion) {
		cJSON_Delete(j); return 0;
	}
	count = (unsigned)GetNum(j, "count", &ok);
	if (!ok || count > MaxText) { cJSON_Delete(j); return 0; }

	arr = cJSON_GetObjectItemCaseSensitive(j, "texts");
	if (!cJSON_IsArray(arr)
	 || (unsigned)cJSON_GetArraySize(arr) != count + 1) {
		cJSON_Delete(j); return 0;
	}

	/* Into a copy: a text table half replaced is a game printing half its
	   labels as raw #NNN# tokens. */
	memset(parsed, 0, sizeof parsed);
	for (i = 0; i <= count; i++) {
		cJSON *t = cJSON_GetArrayItem(arr, (int)i);
		if (!cJSON_IsObject(t)) { ok = 0; break; }
		GetStr(t, "s", parsed[i].String, sizeof parsed[i].String, &ok);
		parsed[i].Nummer = (unsigned)GetNum(t, "nr", &ok);
		parsed[i].Sample = (unsigned)GetNum(t, "sample", &ok);
	}
	cJSON_Delete(j);
	if (!ok) return 0;

	memcpy(Text, parsed, sizeof parsed);
	AnzahlTexte = count;
	return 1;
}

/* --- the native level format ------------------------------------------ */

/* Everything is written little-endian, byte by byte, so the file does not
   depend on the machine that wrote it. */
unsigned NativeLevelSchreibVersion = NativeLevelVersion;

static int PutU32(FILE *f, unsigned long v)
{
	unsigned char b[4];
	b[0] = (unsigned char)(v      ); b[1] = (unsigned char)(v >>  8);
	b[2] = (unsigned char)(v >> 16); b[3] = (unsigned char)(v >> 24);
	return fwrite(b, 1, 4, f) == 4;
}

static int GetU32(FILE *f, unsigned long *out)
{
	unsigned char b[4];
	if (fread(b, 1, 4, f) != 4) return 0;
	*out = (unsigned long)b[0] | ((unsigned long)b[1] << 8)
	     | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
	return 1;
}

/* A String20Typ is 21 bytes and they all go out, trailing garbage included:
   the round-trip has to be exact, and what is past the terminator is still
   what the old loader left there. */
/* Ein Name im nativen Level: die volle Breite des Puffers, nicht die des
   Atari-Datensatzes. Das Format hier ist unseres und traegt UTF-8, in dem
   derselbe Name mehr Bytes braucht. */
static int PutName(FILE *f, const char *s)
{
	return fwrite(s, 1, sizeof (String20Typ), f) == sizeof (String20Typ);
}

static int GetName(FILE *f, char *s)
{
	return fread(s, 1, sizeof (String20Typ), f) == sizeof (String20Typ);
}

#define W(x)    do { if (!PutU32(f, (unsigned long)(x))) goto fail; } while (0)
#define WS(x)   do { if (!PutU32(f, (unsigned long)(long)(x))) goto fail; } while (0)
#define WNAME(x) do { if (!PutName(f, (x))) goto fail; } while (0)

static int PutMonster(FILE *f, const MonsterTyp *m, unsigned version)
{
	unsigned k;
	WNAME(m->Name);
	W(m->Trefferwurf); W(m->Schaden); W(m->Bonus);
	W(m->x); W(m->y); W(m->Typ); W(m->Status); W(m->TP);
	W(m->Sprich); W(m->Spezial);
	/* Die Werte als Liste mit ihrer Laenge: ein Wert, der spaeter
	   dazukommt, verlaengert sie, und ein aelterer Leser ueberspringt,
	   was er nicht kennt. */
	if (version >= 6) {
		W(MonsterWertAnzahl);
		for (k = 0; k < MonsterWertAnzahl; k++) W(m->Werte[k]);
	}
	return 1;
fail:
	return 0;
}

static int PutItem(FILE *f, const GegenstandTyp *g)
{
	WNAME(g->Name);
	W(g->x); W(g->y); W(g->Flags); W(g->Dialog); W(g->Sprite);
	W(g->Spezial); W(g->KennNummer); W(g->SpriteBank);
	/* The resolved layer, beside SpriteBank and for the same reason: it
	   is what the running game reads, and it cannot be derived again
	   without knowing which generation wrote the record. */
	W(g->WirkArt); W(g->WirkWert); W(g->WirkText);
	W(g->RingStatus); W(g->RingSonder); W(g->RingWertNr);
	WS(g->RingWertUm);
	/* The union, through the names that do not presume a kind. */
	W(g->Par1); W(g->Par2); W(g->Par3);
	return 1;
fail:
	return 0;
}

static int PutParameter(FILE *f, const ParameterTyp *p)
{
	W(p->x); W(p->y); W(p->Art);
	/* The longest arm of the union covers all of them: they overlay the
	   same six words. */
	W(p->xhoch); W(p->yhoch); W(p->Levelhoch);
	W(p->xrunter); W(p->yrunter); W(p->Levelrunter);
	return 1;
fail:
	return 0;
}
#undef W
#undef WS
#undef WNAME

#define R(x)     do { unsigned long v_; if (!GetU32(f, &v_)) return 0; \
                      (x) = v_; } while (0)
#define RS(x)    do { unsigned long v_; if (!GetU32(f, &v_)) return 0; \
                      (x) = (int)(long)v_; } while (0)
#define RNAME(x) do { if (!GetName(f, (x))) return 0; } while (0)

/* Mehr Werte, als ein Monster je haben wird -- eine Laenge darueber ist
   keine Liste, sondern eine Datei, die etwas anderes sagt. */
#define MaxWerteInDatei 64

static int GetMonster(FILE *f, MonsterTyp *m, unsigned long version)
{
	unsigned long n, k, v;
	RNAME(m->Name);
	R(m->Trefferwurf); R(m->Schaden); R(m->Bonus);
	R(m->x); R(m->y); R(m->Typ); R(m->Status); R(m->TP);
	R(m->Sprich); R(m->Spezial);
	memset(m->Werte, 0, sizeof m->Werte);
	if (version >= 6) {
		if (!GetU32(f, &n) || n > MaxWerteInDatei) return 0;
		for (k = 0; k < n; k++) {
			if (!GetU32(f, &v)) return 0;
			if (k < MonsterWertAnzahl) m->Werte[k] = (unsigned)v;
		}
	}
	return 1;
}

static int GetItem(FILE *f, GegenstandTyp *g)
{
	RNAME(g->Name);
	R(g->x); R(g->y); R(g->Flags); R(g->Dialog); R(g->Sprite);
	R(g->Spezial); R(g->KennNummer); R(g->SpriteBank);
	R(g->WirkArt); R(g->WirkWert); R(g->WirkText);
	R(g->RingStatus); R(g->RingSonder); R(g->RingWertNr);
	RS(g->RingWertUm);
	R(g->Par1); R(g->Par2); R(g->Par3);
	return 1;
}

static int GetParameter(FILE *f, ParameterTyp *p)
{
	R(p->x); R(p->y); R(p->Art);
	R(p->xhoch); R(p->yhoch); R(p->Levelhoch);
	R(p->xrunter); R(p->yrunter); R(p->Levelrunter);
	return 1;
}

int SaveLevelNative(const char *path)
{
	FILE *f = fopen(path, "wb");
	unsigned x, y, i;
	unsigned long runs = 0;
	long runsAt;

	if (!f) { Error("Level nicht schreibbar", 1); return 0; }

#define W(v) do { if (!PutU32(f, (unsigned long)(v))) goto fail; } while (0)
#define WNAME(s) do { if (!PutName(f, (s))) goto fail; } while (0)
	if (fwrite("HL4\n", 1, 4, f) != 4) goto fail;
	W(NativeLevelSchreibVersion);
	W(LevelBreite); W(LevelHoehe);
	for (i = 0; i < 10; i++) W(LevelSpezial[i]);
	W(BenutzerNummer);
	WNAME(LevelName); WNAME(LevelSprites);

	/* The named globals, written rather than re-derived. LevelMaxMonster
	   is the one that cannot be recovered from LevelSpezial at all -- the
	   old loader takes it from a different place depending on the file
	   format -- and a native reader must not have to ask that question. */
	W(LevelFlags); W(LevelSichtweite); W(LevelDialog);
	W(LevelMaxMonster); W(LevelV2AutoDialog);

	/* And the derived layer, for the same reason: a native level is the
	   model, not something to run ComputeLevelFlags() over again. */
	W(LvlCyclic); W(LvlCanSave); W(LvlHasMap);
	W(LvlMonAllAlert); W(LvlMonTypeAlert);
	W(LvlBaseSight); W(LvlAutoDialogNr); W(LvlEdgeDialogNr);
	W(LvlEdgeTeleport);
	W(LvlEdgeTeleportX); W(LvlEdgeTeleportY); W(LvlEdgeTeleportLevel);
	if (NativeLevelSchreibVersion >= 7) W(LevelKopfAlt);

	W(AnzahlGegen); W(AnzahlMonster); W(AnzahlParameter);

	/* The grid, run-length encoded in column-major order -- the order
	   Level[x][y] is laid out in, so a run is a run in memory too. */
	runsAt = ftell(f);
	W(0);                        /* patched once the runs are counted */
	{
		unsigned long count = 0;
		unsigned feld = 0, spezial = 0;
		int have = 0;
		for (x = 0; x <= LevelBreite; x++)
			for (y = 0; y <= LevelHoehe; y++) {
				unsigned tf = Level[x][y].Feld;
				unsigned ts = Level[x][y].Spezial;
				if (have && tf == feld && ts == spezial
				 && count < 0xFFFFFFFFul) {
					count++;
					continue;
				}
				if (have) {
					W(count); W(feld); W(spezial);
					runs++;
				}
				feld = tf; spezial = ts; count = 1; have = 1;
			}
		if (have) { W(count); W(feld); W(spezial); runs++; }
	}
	if (fseek(f, runsAt, SEEK_SET) != 0) goto fail;
	W(runs);
	if (fseek(f, 0, SEEK_END) != 0) goto fail;

	for (i = 1; i <= AnzahlMonster && i <= MaxMonster; i++)
		if (!PutMonster(f, &Monster[i], NativeLevelSchreibVersion)) goto fail;
	for (i = 1; i <= AnzahlGegen && i <= MaxGegen; i++)
		if (!PutItem(f, &Gegenstand[i])) goto fail;
	for (i = 1; i <= AnzahlParameter && i <= MaxPar; i++)
		if (!PutParameter(f, &Parameter[i])) goto fail;
#undef W
#undef WNAME

	if (fclose(f) != 0) { Error("Level nicht vollstaendig geschrieben", 1);
			      return 0; }
	return 1;
fail:
	fclose(f);
	Error("Level nicht vollstaendig geschrieben", 1);
	return 0;
}

unsigned NativeLevelGelesen;

/* Ob ein Kopf einer ist, den LoadLevelNative liest: die eine Stelle, an
   der das entschieden wird -- der Leser fragt sie und der Import von
   Spielstaenden (Austausch.c), der eine Levelkopie, die hier nicht
   gelesen wuerde, gar nicht erst schreibt. */
static int LevelKopfGilt(const unsigned char *magic, unsigned long version)
{
	return memcmp(magic, "HL4\n", 4) == 0
	    && version >= NativeLevelVersionAlt && version <= NativeLevelVersion;
}

int NativeLevelLesbar(const void *daten, size_t laenge)
{
	const unsigned char *b = daten;
	if (laenge < 8) return 0;
	return LevelKopfGilt(b, (unsigned long)b[4] | ((unsigned long)b[5] << 8)
	                        | ((unsigned long)b[6] << 16) | ((unsigned long)b[7] << 24));
}

int LoadLevelNative(const char *path)
{
	FILE *f = fopen(path, "rb");
	unsigned char magic[4];
	unsigned long version, breite, hoehe, runs, nGegen, nMonster, nPar;
	unsigned long spezial[10], benutzer, r;
	unsigned i, x, y;

	if (!f) return 0;

	/* The head decides whether to read the rest at all. */
	if (fread(magic, 1, 4, f) != 4 || !GetU32(f, &version)
	 || !LevelKopfGilt(magic, version)) {
		fclose(f); return 0;
	}
	NativeLevelGelesen = (unsigned)version;
	if (!GetU32(f, &breite) || !GetU32(f, &hoehe)) { fclose(f); return 0; }
	if (breite >= CapBreite || hoehe >= CapHoehe) { fclose(f); return 0; }
	for (i = 0; i < 10; i++)
		if (!GetU32(f, &spezial[i])) { fclose(f); return 0; }
	if (!GetU32(f, &benutzer)) { fclose(f); return 0; }

	{
		String20Typ name, sprites;
		unsigned long flags, sicht, dia, maxmon, autodia;
		unsigned long cyc, cansave, hasmap, monall, montype;
		unsigned long basesight, autonr, edgenr, edge, ex, ey, el, kopfalt;

		if (!GetName(f, name) || !GetName(f, sprites)) {
			fclose(f); return 0;
		}
		if (!GetU32(f, &flags) || !GetU32(f, &sicht)
		 || !GetU32(f, &dia) || !GetU32(f, &maxmon)
		 || !GetU32(f, &autodia)) { fclose(f); return 0; }
		if (!GetU32(f, &cyc) || !GetU32(f, &cansave) || !GetU32(f, &hasmap)
		 || !GetU32(f, &monall) || !GetU32(f, &montype)
		 || !GetU32(f, &basesight) || !GetU32(f, &autonr)
		 || !GetU32(f, &edgenr) || !GetU32(f, &edge)
		 || !GetU32(f, &ex) || !GetU32(f, &ey) || !GetU32(f, &el)) {
			fclose(f); return 0;
		}
		if (version >= 7) {
			if (!GetU32(f, &kopfalt) || kopfalt > 1) {
				fclose(f); return 0;
			}
		} else
			kopfalt = !Fmt.SpezialV3Layout;
		if (!GetU32(f, &nGegen) || !GetU32(f, &nMonster)
		 || !GetU32(f, &nPar)) { fclose(f); return 0; }
		if (nGegen > MaxGegen || nMonster > MaxMonster
		 || nPar > MaxPar) { fclose(f); return 0; }
		if (!GetU32(f, &runs)) { fclose(f); return 0; }

		/* Nothing above touched the world. From here the file has
		   said enough about itself to be believed. */
		LevelBreite = (unsigned)breite;
		LevelHoehe  = (unsigned)hoehe;
		/* Platz schaffen, bevor die Lauflängen geschrieben werden:
		   die Masse stehen in der Datei, die Kapazitaet nicht. */
		WorldEnsure(LevelBreite + 1, LevelHoehe + 1);
		for (i = 0; i < 10; i++) LevelSpezial[i] = (unsigned)spezial[i];
		BenutzerNummer = (unsigned)benutzer;
		memcpy(LevelName, name, sizeof LevelName);
		/* Bis zum 2026-10-07 wandelte der HASCS-I-Lader den Namen
		   nicht um, und eine Levelkopie aus dieser Zeit traegt ihn
		   als Atari-Bytes. Was kein gueltiges UTF-8 ist, kann nur
		   daher stammen; gueltiges bleibt unberuehrt. */
		LevelName[sizeof LevelName - 1] = '\0';
		if (!Utf8Gueltig(LevelName))
			AtariToUtf8InPlace(LevelName, sizeof LevelName);
		memcpy(LevelSprites, sprites, sizeof LevelSprites);
		LevelFlags        = (unsigned)flags;
		LevelSichtweite   = (unsigned)sicht;
		LevelDialog       = (unsigned)dia;
		LevelMaxMonster   = (unsigned)maxmon;
		LevelV2AutoDialog = (unsigned)autodia;
		LvlCyclic       = (int)cyc;
		LvlCanSave      = (int)cansave;
		LvlHasMap       = (int)hasmap;
		LvlMonAllAlert  = (int)monall;
		LvlMonTypeAlert = (int)montype;
		LvlBaseSight    = (unsigned)basesight;
		LvlAutoDialogNr = (unsigned)autonr;
		LvlEdgeDialogNr = (unsigned)edgenr;
		LvlEdgeTeleport = (int)edge;
		LvlEdgeTeleportX     = (unsigned)ex;
		LvlEdgeTeleportY     = (unsigned)ey;
		LvlEdgeTeleportLevel = (unsigned)el;
		LevelKopfAlt = (int)kopfalt;
	}

	AnzahlGegen     = (unsigned)nGegen;
	AnzahlMonster   = (unsigned)nMonster;
	AnzahlParameter = (unsigned)nPar;

	x = 0; y = 0;
	for (r = 0; r < runs; r++) {
		unsigned long count, feld, spz;
		if (!GetU32(f, &count) || !GetU32(f, &feld) || !GetU32(f, &spz)) {
			fclose(f); return 0;
		}
		while (count--) {
			if (x > LevelBreite) { fclose(f); return 0; }
			Level[x][y].Feld = (unsigned)feld;
			Level[x][y].Spezial = (unsigned)spz;
			if (++y > LevelHoehe) { y = 0; x++; }
		}
	}
	/* The runs have to have covered the grid exactly. Fewer would leave
	   tiles from whatever was there before; more is a file that does not
	   describe this level. */
	if (x != LevelBreite + 1 || y != 0) { fclose(f); return 0; }

	for (i = 1; i <= AnzahlMonster; i++)
		if (!GetMonster(f, &Monster[i], version)) { fclose(f); return 0; }
	for (i = 1; i <= AnzahlGegen; i++)
		if (!GetItem(f, &Gegenstand[i])) { fclose(f); return 0; }
	for (i = 1; i <= AnzahlParameter; i++)
		if (!GetParameter(f, &Parameter[i])) { fclose(f); return 0; }

	fclose(f);
	/* Was eine aeltere Datei noch nicht kannte, aus der Tabelle. */
	MonsterWerteAllerSetzen();
	return 1;
}
#undef R
#undef RS
#undef RNAME

/* --- Muster und Datentabellen ------------------------------------------ */

static void PutLE32(unsigned char *p, unsigned long v)
{
	p[0] = (unsigned char)(v      ); p[1] = (unsigned char)(v >>  8);
	p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

static unsigned long GetLE32(const unsigned char *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8)
	     | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

int NativeMusterKopfPruefen(const unsigned char *kopf, size_t n)
{
	if (n < NativeMusterKopfBytes) return 0;
	if (memcmp(kopf, NativeMusterMagic, 4) != 0) return 0;
	return GetLE32(kopf + 4) == NativeMusterVersion
	    && GetLE32(kopf + 8) == 4
	    && GetLE32(kopf + 12) == MaxSprites;
}

void NativeMusterKopfSchreiben(unsigned char *kopf, size_t n)
{
	if (n < NativeMusterKopfBytes) return;
	memcpy(kopf, NativeMusterMagic, 4);
	PutLE32(kopf + 4, NativeMusterVersion);
	PutLE32(kopf + 8, 4);
	PutLE32(kopf + 12, MaxSprites);
}

#define NativeDatMagic   "HD4\n"
#define NativeDatVersion 1

/* Der Dateiname, wie er auf der Platte steht: ein Level nennt seinen
   Satz in Grossbuchstaben, DIM liefert elsub.dat. */
static void DateiImVerzeichnis(const char *dir, const char *name,
			       char *out, size_t size)
{
	char gefunden[256];
	if (FindFileCI(dir, name, gefunden))
		snprintf(out, size, "%s%s", dir, gefunden);
	else
		snprintf(out, size, "%s%s", dir, name);
}

int SaveDatNative(const char *dir, const char *name)
{
	char path[DateiPfadLaenge + 64];
	FILE *f;
	unsigned i;

	DateiImVerzeichnis(dir, name, path, sizeof path);
	f = fopen(path, "wb");
	if (!f) return 0;
#define W(v) do { if (!PutU32(f, (unsigned long)(v))) goto fail; } while (0)
	if (fwrite(NativeDatMagic, 1, 4, f) != 4) goto fail;
	W(NativeDatVersion);
	W(MaxSprites);
	for (i = 0; i < MaxSprites; i++) {
		if (!PutName(f, Felder[i].Name)) goto fail;
		W(Felder[i].Spezial); W(Felder[i].ParameterArt);
	}
	W(MaxSprites);
	for (i = 0; i < MaxSprites; i++)
		if (!PutMonster(f, &MonsterKlasse[i], NativeLevelVersion)) goto fail;
	W(MaxSprites);
	for (i = 0; i < MaxSprites; i++)
		if (!PutItem(f, &GegenKlasse[i])) goto fail;
	W(100);
	for (i = 0; i < 100; i++) {
		if (fwrite(V1Waffen[i].Name, 1, sizeof V1Waffen[i].Name, f)
		    != sizeof V1Waffen[i].Name) goto fail;
		W(V1Waffen[i].Schaden); W(V1Waffen[i].Bonus);
		W(V1Waffen[i].Spezial);
	}
	W(100);
	for (i = 0; i < 100; i++) {
		if (fwrite(V1Ruestungen[i].Name, 1, sizeof V1Ruestungen[i].Name, f)
		    != sizeof V1Ruestungen[i].Name) goto fail;
		W(V1Ruestungen[i].Schutz); W(V1Ruestungen[i].Spezial);
	}
#undef W
	return fclose(f) == 0;
fail:
	fclose(f);
	return 0;
}

int LoadDatNative(const char *dir, const char *name)
{
	char path[DateiPfadLaenge + 64], magic[4];
	FILE *f;
	unsigned long v, n;
	unsigned i;
	/* Erst ganz lesen, dann uebernehmen: eine halb gelesene Tabelle
	   ist schlimmer als die alte. */
	static FeldTyp felder[MaxSprites];
	static MonsterTyp klassen[MaxSprites];
	static GegenstandTyp gegen[MaxSprites];
	static V1WaffenTyp waffen[100];
	static V1RuestTyp ruest[100];

	DateiImVerzeichnis(dir, name, path, sizeof path);
	f = fopen(path, "rb");
	if (!f) return 0;
	if (fread(magic, 1, 4, f) != 4 || memcmp(magic, NativeDatMagic, 4) != 0) {
		fclose(f);
		return 0;
	}
	memset(felder, 0, sizeof felder);
	memset(klassen, 0, sizeof klassen);
	memset(gegen, 0, sizeof gegen);
	memset(waffen, 0, sizeof waffen);
	memset(ruest, 0, sizeof ruest);
#define R(x) do { if (!GetU32(f, &v)) goto kaputt; (x) = v; } while (0)
	if (!GetU32(f, &v) || v != NativeDatVersion) goto kaputt;
	if (!GetU32(f, &n) || n != MaxSprites) goto kaputt;
	for (i = 0; i < MaxSprites; i++) {
		if (!GetName(f, felder[i].Name)) goto kaputt;
		felder[i].Name[sizeof felder[i].Name - 1] = '\0';
		R(felder[i].Spezial); R(felder[i].ParameterArt);
	}
	if (!GetU32(f, &n) || n != MaxSprites) goto kaputt;
	for (i = 0; i < MaxSprites; i++) {
		if (!GetMonster(f, &klassen[i], NativeLevelVersion)) goto kaputt;
		klassen[i].Name[sizeof klassen[i].Name - 1] = '\0';
	}
	if (!GetU32(f, &n) || n != MaxSprites) goto kaputt;
	for (i = 0; i < MaxSprites; i++) {
		if (!GetItem(f, &gegen[i])) goto kaputt;
		gegen[i].Name[sizeof gegen[i].Name - 1] = '\0';
	}
	if (!GetU32(f, &n) || n != 100) goto kaputt;
	for (i = 0; i < 100; i++) {
		if (fread(waffen[i].Name, 1, sizeof waffen[i].Name, f)
		    != sizeof waffen[i].Name) goto kaputt;
		waffen[i].Name[sizeof waffen[i].Name - 1] = '\0';
		R(waffen[i].Schaden); R(waffen[i].Bonus); R(waffen[i].Spezial);
	}
	if (!GetU32(f, &n) || n != 100) goto kaputt;
	for (i = 0; i < 100; i++) {
		if (fread(ruest[i].Name, 1, sizeof ruest[i].Name, f)
		    != sizeof ruest[i].Name) goto kaputt;
		ruest[i].Name[sizeof ruest[i].Name - 1] = '\0';
		R(ruest[i].Schutz); R(ruest[i].Spezial);
	}
#undef R
	fclose(f);
	memcpy(Felder, felder, sizeof felder);
	memcpy(MonsterKlasse, klassen, sizeof klassen);
	memcpy(GegenKlasse, gegen, sizeof gegen);
	memcpy(V1Waffen, waffen, sizeof waffen);
	memcpy(V1Ruestungen, ruest, sizeof ruest);
	/* Die Level eines nativen Spiels sind nativ; "die Karten sind
	   HASCS-I-Klartext" gilt nicht mehr. */
	V1DatLoaded = 0;
	return 1;
kaputt:
	fclose(f);
	return -1;
}

int NativeFormatLesen(const char *dir)
{
	char path[DateiPfadLaenge + 64];
	FILE *f;
	long size;
	char *buf;
	cJSON *j;
	const cJSON *fm;
	int ok = 1;
	double dia, kopf, slot;

	snprintf(path, sizeof path, "%sgame.json", dir);
	f = fopen(path, "rb");
	if (!f) return 0;
	fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
	if (size <= 0 || size > 256 * 1024) { fclose(f); return 0; }
	buf = malloc((size_t)size + 1);
	if (!buf) { fclose(f); return 0; }
	if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
		fclose(f); free(buf); return 0;
	}
	fclose(f);
	buf[size] = '\0';
	j = cJSON_Parse(buf);
	free(buf);
	if (!j) return 0;
	fm = cJSON_GetObjectItemCaseSensitive(j, "format");
	if (!cJSON_IsObject(fm)) { cJSON_Delete(j); return 0; }
	dia  = GetNum(fm, "tokenDialoge", &ok);
	kopf = GetNum(fm, "levelkopfV3", &ok);
	slot = GetNum(fm, "autoDialogSlot", &ok);
	cJSON_Delete(j);
	if (!ok || slot < 0 || slot > 9) return 0;
	Fmt.TokenizedDialogs = dia != 0;
	Fmt.SpezialV3Layout = kopf != 0;
	Fmt.AutoDialogSlot = (unsigned)slot;
	/* Was der Konverter schon uebersetzt hat, uebersetzt hier niemand
	   ein zweites Mal: die Dialoge stehen in HASCS IVs Feldfolge und
	   Bitzaehlung, alle Texte in UTF-8. */
	Fmt.StatusBitsV2 = 0;
	Fmt.V1PlaintextFieldOrder = 0;
	Fmt.Nativ = 1;
	LevelKopfAlt = !Fmt.SpezialV3Layout;
	return 1;
}

/* --- a whole game ------------------------------------------------------ */

#include <sys/stat.h>
#include <dirent.h>
#include "GameScanner.h"   /* FindFileCI */
#include "Dialog.h"        /* RawLoadDialog */
#include "V2Dialog.h"      /* LoadV2Dialog */
#include "Sound.h"         /* SoundPath */

/* Legt auch die Elternverzeichnisse an.
 *
 * mkdir(2) tut das nicht, und ein Konverter, der sein Zielverzeichnis
 * schon vorfinden muss, ist eine Falle: "--convert out/spiele/Agadan"
 * scheitert dann an out/, nicht an Agadan. Gefunden vom Korpuslauf, beim
 * allerersten Spiel. */
static int MakeDir(const char *path)
{
	char buf[DateiPfadLaenge];
	size_t i, n;

	if (mkdir(path, 0777) == 0) return 1;
	if (errno == EEXIST) return 1;
	if (errno != ENOENT) return 0;

	n = strlen(path);
	if (n == 0 || n >= sizeof buf) return 0;
	memcpy(buf, path, n + 1);
	for (i = 1; i < n; i++) {
		if (buf[i] != '/') continue;
		buf[i] = 0;
		if (mkdir(buf, 0777) != 0 && errno != EEXIST) return 0;
		buf[i] = '/';
	}
	if (mkdir(path, 0777) == 0) return 1;
	return errno == EEXIST;
}

static int CopyFile(const char *from, const char *to)
{
	FILE *a = fopen(from, "rb"), *b;
	char buf[8192];
	size_t n;
	if (!a) return 0;
	b = fopen(to, "wb");
	if (!b) { fclose(a); return 0; }
	while ((n = fread(buf, 1, sizeof buf, a)) > 0)
		if (fwrite(buf, 1, n, b) != n) {
			fclose(a); fclose(b); return 0;
		}
	fclose(a);
	return fclose(b) == 0;
}

/* Every level the active game ships, written in the native format. Asks the
   map directory rather than guessing a range -- the same lesson the dialog
   corpus and the level round trip both taught. */
static int WriteNativeLevels(const char *dir, unsigned *written)
{
	DIR *d = opendir(MapPath);
	struct dirent *e;
	char sub[DateiPfadLaenge];
	int ok = 1;

	*written = 0;
	snprintf(sub, sizeof sub, "%s/MAPS", dir);
	if (!MakeDir(sub)) return 0;
	if (!d) return 0;

	while ((e = readdir(d)) != NULL) {
		unsigned n;
		char out[DateiPfadLaenge + 32];
		if (strncasecmp(e->d_name, "MAP.", 4) != 0) continue;
		n = (unsigned)atoi(e->d_name + 4);
		if (n == 0) continue;

		memset(Spieler.OldLevels, 0, sizeof Spieler.OldLevels);
		LoadLevel(n);
		if (FileError) { FileError = FALSE; continue; }

		snprintf(out, sizeof out, "%s/MAP.%03u", sub, n);
		if (!SaveLevelNative(out)) { ok = 0; break; }
		(*written)++;
	}
	closedir(d);
	return ok && *written > 0;
}

/* Ist das der Name einer Dialogdatei dieses Spiels -- DialogPrefix oder
   seine kodierte Form, Punkt, drei Ziffern? *coded sagt, welche. Was im
   Dialogverzeichnis sonst liegt (PICTURE.NNN, BILD.NNN, die TKOM-Klartexte
   neben HASCS-I-Binaerdialogen), ist kein Dialog, den das Spiel liest. */
static int DialogDatei(const char *name, unsigned *n, int *coded)
{
	const char *dot = strrchr(name, '.');
	size_t len, pl = strlen(DialogPrefix);
	if (!dot || strlen(dot + 1) != 3 || !isdigit((unsigned char)dot[1])
	 || !isdigit((unsigned char)dot[2]) || !isdigit((unsigned char)dot[3]))
		return 0;
	len = (size_t)(dot - name);
	*n = (unsigned)atoi(dot + 1);
	if (len == pl && strncasecmp(name, DialogPrefix, pl) == 0) {
		*coded = 0; return 1;
	}
	if (len == pl + 1 && (name[0] == 'X' || name[0] == 'x')
	 && strncasecmp(name + 1, DialogPrefix, pl) == 0) {
		*coded = 1; return 1;
	}
	return 0;
}

/* Irgendeine Dialogdatei, auch die eines anderen Praefixes -- die bleiben
   zurueck, statt als Bild kopiert zu werden. */
static int IrgendeinDialog(const char *name)
{
	static const char *const namen[] = { "DIALOG", "XDIALOG", "T_DIA", "TKOM" };
	const char *dot = strrchr(name, '.');
	size_t len, j;
	if (!dot) return 0;
	len = (size_t)(dot - name);
	for (j = 0; j < sizeof namen / sizeof namen[0]; j++)
		if (strlen(namen[j]) == len && strncasecmp(name, namen[j], len) == 0)
			return 1;
	return 0;
}

/* Ein Dialog aus Zeilen, wie der Ausfuehrer ihn bekommt: nach dem Lesen
   jeder der drei Dateiformen, nach der Feldfolge von HASCS I, nach der
   Bitzaehlung von HASCS II. In HASCS IVs Klartextform hinausgeschrieben,
   liest ihn derselbe Parser wieder, und Fmt hat nichts mehr zu uebersetzen. */
static int ZeilenDialogSchreiben(unsigned n, const char *out)
{
	static V2DialogLine zeilen[V2_MAX_DIALOG];
	int count = 0, z;
	FILE *f;

	if (!LoadV2Dialog(n, zeilen, &count) || count <= 0) return 0;
	f = fopen(out, "wb");
	if (!f) return -1;
	for (z = 0; z < count; z++)
		/* Das '^' haelt fuehrende Leerzeichen (ParseV2Dialog). */
		if (fprintf(f, "%u %u %u %u %u %u ^%s\n", zeilen[z].Nummer,
			    zeilen[z].next, zeilen[z].Aktion, zeilen[z].FeldX,
			    zeilen[z].FeldY, zeilen[z].FeldNummer,
			    zeilen[z].Text) < 0) {
			fclose(f); return -1;
		}
	return fclose(f) == 0 ? 1 : -1;
}

/* Ein Programm in Tokenform: die Quelle, entschluesselt und in UTF-8.
   Eine kodierte XDIALOG ist dasselbe Programm hinter einer Chiffre, die
   am Level haengt; ein natives Spiel hat keinen Grund, sie zu tragen. */
static int QuellDialogSchreiben(unsigned n, int coded, const char *out)
{
	static char buf[256 * 1024];
	unsigned long len;
	size_t platz, neu;
	char *utf8;
	FILE *f;
	int ok;

	ShowError = FALSE;
	len = RawLoadDialog(n, coded, buf, sizeof buf - 1);
	ShowError = TRUE;
	if (len == 0) return 0;
	/* Aus der Codepage des ST in die Sprache der Engine -- hier, an der
	   Dateigrenze des nativen Formats, und nicht in RawLoadDialog: das
	   ist die rohe Lesefunktion, und zwei Tests fuettern mit ihr
	   Kirchners eigenen Tokenizer, der die Original-Bytes erwartet. */
	platz = (size_t)len * Utf8ProZeichen + 16;
	utf8 = Allocate(platz);
	if (!utf8) return -1;
	neu = AtariToUtf8N(buf, (size_t)len, utf8, platz - 1);
	f = fopen(out, "wb");
	ok = f && fwrite(utf8, 1, neu, f) == neu;
	if (f && fclose(f) != 0) ok = 0;
	Deallocate((void **)&utf8);
	return ok ? 1 : -1;
}

/* Jeder Dialog des Spiels, und was sonst im Dialogverzeichnis liegt
   (die Bilder), unveraendert daneben. */
static int WriteNativeDialogs(const char *dir, unsigned *written)
{
	DIR *d = opendir(DiaPath);
	struct dirent *e;
	char sub[DateiPfadLaenge];
	static unsigned char geschrieben[1000];

	*written = 0;
	memset(geschrieben, 0, sizeof geschrieben);
	snprintf(sub, sizeof sub, "%s/DIALOGE", dir);
	if (!MakeDir(sub)) return 0;
	if (!d) return 0;

	while ((e = readdir(d)) != NULL) {
		unsigned n;
		int coded, r;
		char out[DateiPfadLaenge + 288], from[DateiPfadLaenge + 288];

		if (e->d_name[0] == '.') continue;
		if (!DialogDatei(e->d_name, &n, &coded)) {
			struct stat st;
			if (IrgendeinDialog(e->d_name)) continue;
			snprintf(from, sizeof from, "%s%s", DiaPath, e->d_name);
			if (stat(from, &st) != 0 || !S_ISREG(st.st_mode)) continue;
			snprintf(out, sizeof out, "%s/%s", sub, e->d_name);
			if (!CopyFile(from, out)) { closedir(d); return 0; }
			continue;
		}
		if (n >= 1000 || geschrieben[n]) continue;
		snprintf(out, sizeof out, "%s/DIALOG.%03u", sub, n);
		if (Fmt.TokenizedDialogs)
			r = QuellDialogSchreiben(n, coded, out);
		else
			r = ZeilenDialogSchreiben(n, out);
		if (r < 0) { closedir(d); return 0; }
		if (r > 0) { geschrieben[n] = 1; (*written)++; }
	}
	closedir(d);
	return 1;
}

/* Die Baenke eines Mustersatzes, wie sie gerade im Speicher stehen. */
static int MusterSchreiben(const char *path)
{
	static unsigned char buf[MaxSprites * 32];
	unsigned char kopf[NativeMusterKopfBytes];
	SpriteType *const bank[4] = {
		FelderSprite, MonsterSprite, SystemSprite, GegenSprite
	};
	unsigned b, i, j, k;
	FILE *f = fopen(path, "wb");
	if (!f) return 0;
	NativeMusterKopfSchreiben(kopf, sizeof kopf);
	if (fwrite(kopf, 1, sizeof kopf, f) != sizeof kopf) { fclose(f); return 0; }
	for (b = 0; b < 4; b++) {
		for (i = k = 0; i < MaxSprites; i++)
			for (j = 0; j < 16; j++, k += 2) {
				buf[k] = bank[b][i][j] / 256;
				buf[k + 1] = bank[b][i][j] % 256;
			}
		if (fwrite(buf, 1, sizeof buf, f) != sizeof buf) { fclose(f); return 0; }
	}
	return fclose(f) == 0;
}

/* Jeder Mustersatz des Spiels -- eine SPR und ihre DAT --, so geladen,
   wie ein Level ihn laedt, und so hinausgeschrieben, wie er dann im
   Speicher steht. Sechs Spiele bringen mehr als einen mit, und ein Level
   nennt den seinen beim Namen.

   Danach steht der Speicher wieder, wie er war: der Konverter laedt
   fremde Saetze, aber das Spiel, das er konvertiert, laeuft weiter. */
static int WriteNativeMuster(const char *dir, const char *anfang,
			     char *sprName, size_t sprSize,
			     char *datName, size_t datSize)
{
	static SpriteArrayType banks[4];
	static FeldTyp felder[MaxSprites];
	static MonsterTyp klassen[MaxSprites];
	static GegenstandTyp gegen[MaxSprites];
	static V1WaffenTyp waffen[100];
	static V1RuestTyp ruest[100];
	String60Typ last, lastDat;
	int v1 = V1DatLoaded, ok = 1, any = 0;
	char sub[DateiPfadLaenge];
	DIR *d;
	struct dirent *e;

	snprintf(sub, sizeof sub, "%s/SYSTEM/", dir);
	if (!MakeDir(sub)) return 0;
	memcpy(banks[0], FelderSprite, sizeof banks[0]);
	memcpy(banks[1], MonsterSprite, sizeof banks[1]);
	memcpy(banks[2], SystemSprite, sizeof banks[2]);
	memcpy(banks[3], GegenSprite, sizeof banks[3]);
	memcpy(felder, Felder, sizeof felder);
	memcpy(klassen, MonsterKlasse, sizeof klassen);
	memcpy(gegen, GegenKlasse, sizeof gegen);
	memcpy(waffen, V1Waffen, sizeof waffen);
	memcpy(ruest, V1Ruestungen, sizeof ruest);
	memcpy(last, LastSprites, sizeof last);
	/* Und die andere Haelfte des Satzes: wer nur die SPR zurueckstellt,
	   laesst die DAT des zuletzt geschriebenen Satzes als geladen
	   stehen, und LoadLevelSprites haelt den Satz fuer halb. */
	memcpy(lastDat, LastDat, sizeof lastDat);

	d = opendir(PrgPath);
	if (!d) return 0;
	while (ok && (e = readdir(d)) != NULL) {
		const char *dot = strrchr(e->d_name, '.');
		char dat[256], gefunden[256], path[DateiPfadLaenge + 288];
		if (!dot || strcasecmp(dot, ".SPR") != 0) continue;
		FileError = FALSE;
		LoadOrSaveSprites(TRUE, e->d_name);
		if (FileError) { ok = 0; break; }
		snprintf(path, sizeof path, "%s%s", sub, e->d_name);
		if (!MusterSchreiben(path)) { ok = 0; break; }
		snprintf(dat, sizeof dat, "%.*s.DAT", (int)(dot - e->d_name),
			 e->d_name);
		if (FindFileCI(PrgPath, dat, gefunden)) {
			LoadOrSaveDat(TRUE, gefunden);
			if (FileError) { ok = 0; break; }
			if (!SaveDatNative(sub, gefunden)) { ok = 0; break; }
		}
		/* Was game.json nennt: der Satz, mit dem das Spiel begann, als
		   der Konverter es bekam -- den laedt die Aktivierung auch im
		   Original --, sonst der erste. */
		if (!any || strcasecmp(e->d_name, anfang) == 0) {
			snprintf(sprName, sprSize, "%s", e->d_name);
			if (FindFileCI(PrgPath, dat, gefunden))
				snprintf(datName, datSize, "%s", gefunden);
		}
		any = 1;
	}
	closedir(d);

	memcpy(FelderSprite, banks[0], sizeof banks[0]);
	memcpy(MonsterSprite, banks[1], sizeof banks[1]);
	memcpy(SystemSprite, banks[2], sizeof banks[2]);
	memcpy(GegenSprite, banks[3], sizeof banks[3]);
	memcpy(Felder, felder, sizeof felder);
	memcpy(MonsterKlasse, klassen, sizeof klassen);
	memcpy(GegenKlasse, gegen, sizeof gegen);
	memcpy(V1Waffen, waffen, sizeof waffen);
	memcpy(V1Ruestungen, ruest, sizeof ruest);
	memcpy(LastSprites, last, sizeof last);
	memcpy(LastDat, lastDat, sizeof lastDat);
	V1DatLoaded = v1;
	return ok && any && datName[0];
}

/* Jede Inschrift, als Zeilen in UTF-8 (LoadInschrift, nativer Zweig). */
static int WriteNativeInschriften(const char *dir)
{
	char sub[DateiPfadLaenge], out[DateiPfadLaenge + 32];
	unsigned n, z, i;
	FILE *f;

	if (InsPath[0] == '\0') return 1;
	snprintf(sub, sizeof sub, "%s/INSCHRIFTEN", dir);
	if (!MakeDir(sub)) return 0;
	for (n = 0; n < 1000; n++) {
		z = LoadInschrift(n);
		if (z == 0) continue;
		snprintf(out, sizeof out, "%s/INSCHRIFT.%03u", sub, n);
		f = fopen(out, "wb");
		if (!f) return 0;
		for (i = 1; i <= z; i++)
			if (fprintf(f, "%s\n", Inschrift[i]) < 0) { fclose(f); return 0; }
		if (fclose(f) != 0) return 0;
	}
	return 1;
}

/* Was ein Verzeichnis an Dateien hat, unveraendert in ein anderes. */
static int VerzeichnisKopieren(const char *from, const char *to)
{
	DIR *d = opendir(from);
	struct dirent *e;
	if (!d) return 1;
	if (!MakeDir(to)) { closedir(d); return 0; }
	while ((e = readdir(d)) != NULL) {
		char a[DateiPfadLaenge + 64], b[DateiPfadLaenge + 64];
		struct stat st;
		/* Ein Pfad, der nicht passt, ist ein Fehler, keine kuerzere
		   Datei: die Kopie waere unvollstaendig. */
		if (snprintf(a, sizeof a, "%s%s", from, e->d_name) >= (int)sizeof a
		 || snprintf(b, sizeof b, "%s/%s", to, e->d_name) >= (int)sizeof b) {
			fprintf(stderr, "FEHLER: Pfad zu lang: %s%s\n", from, e->d_name);
			closedir(d);
			return 0;
		}
		if (stat(a, &st) != 0 || !S_ISREG(st.st_mode)) continue;
		if (!CopyFile(a, b)) { closedir(d); return 0; }
	}
	closedir(d);
	return 1;
}

/* Das Titelbild, ueber das HASCS II seine Pruefsumme rechnet (Start.c),
   in beiden Endungen, die Start.c sucht. */
static int TitelbildKopieren(const char *dir)
{
	char name[32], gefunden[256], a[DateiPfadLaenge + 64], b[DateiPfadLaenge + 64];
	size_t n;
	int k;
	if (!Rules.ChecksumImage[0]) return 1;
	for (k = 0; k < 2; k++) {
		snprintf(name, sizeof name, "%s", Rules.ChecksumImage);
		n = strlen(name);
		if (k == 1 && n > 4) snprintf(name + n - 4, 5, ".IMG");
		if (!FindFileCI(PrgPath, name, gefunden)) continue;
		snprintf(a, sizeof a, "%s%s", PrgPath, gefunden);
		snprintf(b, sizeof b, "%s/SYSTEM/%s", dir, gefunden);
		if (!CopyFile(a, b)) return 0;
	}
	return 1;
}

int SaveGameNative(const char *dir)
{
	char path[DateiPfadLaenge];
	cJSON *j, *fm;
	char *text;
	FILE *f;
	unsigned levels = 0, dialogs = 0;
	size_t n;
	char sprName[256] = "", datName[256] = "";
	RulesTyp saved = Rules;
	String60Typ anfang;

	/* Vor den Leveln, die laden ihre eigenen Saetze. */
	memcpy(anfang, LastSprites, sizeof anfang);

	/* Was hier zusammengesetzt wird, ist dir und ein Unterverzeichnis
	   und ein Dateiname; ein dir, das kein Pfad der Engine sein kann,
	   wird abgelehnt statt gekuerzt. */
	if (strlen(dir) >= PfadLaenge) {
		Error("Zielverzeichnis zu lang", 1);
		return 0;
	}
	if (!MakeDir(dir)) { Error("Spielverzeichnis nicht anlegbar", 1); return 0; }

	if (!WriteNativeLevels(dir, &levels)) {
		Error("Keine Level geschrieben", 1);
		return 0;
	}
	if (!WriteNativeDialogs(dir, &dialogs)) {
		Error("Dialoge nicht geschrieben", 1);
		return 0;
	}
	/* Nach den Leveln: die laden die Saetze, die sie nennen, und die
	   Muster stellen hinterher den Speicher wieder her. */
	if (!WriteNativeMuster(dir, anfang, sprName, sizeof sprName,
			       datName, sizeof datName)) {
		Error("Muster oder Datentabellen nicht geschrieben", 1);
		return 0;
	}
	if (!WriteNativeInschriften(dir)) {
		Error("Inschriften nicht geschrieben", 1);
		return 0;
	}
	if (SoundPath[0]) {
		snprintf(path, sizeof path, "%s/SOUNDS", dir);
		if (!VerzeichnisKopieren(SoundPath, path)) {
			Error("Klaenge nicht kopiert", 1);
			return 0;
		}
	}
	if (!TitelbildKopieren(dir)) {
		Error("Titelbild nicht kopiert", 1);
		return 0;
	}

	/* The texts are shipped, so the rules no longer say where to go
	   looking for them -- and say instead that there is nowhere to look.
	   That is the difference between a game that carries its own content
	   and one that derives it. */
	Rules.IniFromDialog = 0;
	Rules.RequireIniTexts = 0;
	Rules.SynthesiseTitleTexts = 0;
	Rules.TextsShipped = 1;
	snprintf(path, sizeof path, "%s/rules.json", dir);
	if (!SaveRulesJSON(path)) { Rules = saved; return 0; }
	Rules = saved;

	snprintf(path, sizeof path, "%s/texts.json", dir);
	if (!SaveTextsJSON(path)) return 0;

	j = cJSON_CreateObject();
	cJSON_AddStringToObject(j, "hascs4", "game");
	cJSON_AddNumberToObject(j, "version", NativeVersion);
	PutStr(j, "title", ActiveGameTitle);
	cJSON_AddNumberToObject(j, "levels", levels);
	cJSON_AddNumberToObject(j, "dialogs", dialogs);
	PutStr(j, "spr", sprName);
	PutStr(j, "dat", datName);
	/* Was von Fmt bleibt: die Dialoge sind Zeilen oder Token -- zwei
	   Sprachen, die beide weiterleben --, und die Kopfwoerter der Level
	   liegen in einer der beiden Formen, die ein Dialog noch aendern
	   kann. Alles andere hat der Konverter schon uebersetzt. */
	fm = cJSON_AddObjectToObject(j, "format");
	cJSON_AddNumberToObject(fm, "tokenDialoge", Fmt.TokenizedDialogs ? 1 : 0);
	cJSON_AddNumberToObject(fm, "levelkopfV3", Fmt.SpezialV3Layout ? 1 : 0);
	cJSON_AddNumberToObject(fm, "autoDialogSlot", Fmt.AutoDialogSlot);
	text = cJSON_Print(j);
	cJSON_Delete(j);
	if (!text) return 0;

	snprintf(path, sizeof path, "%s/game.json", dir);
	f = fopen(path, "wb");
	if (!f) { free(text); return 0; }
	n = strlen(text);
	if (fwrite(text, 1, n, f) != n) { fclose(f); free(text); return 0; }
	fclose(f);
	free(text);
	return 1;
}

int NativeGameInfo(const char *dir, char *title, size_t titleSize,
                   char *spr, size_t sprSize, char *dat, size_t datSize)
{
	char path[DateiPfadLaenge];
	FILE *f;
	long size;
	char *buf;
	cJSON *j;
	const cJSON *v;
	int ok = 1;

	snprintf(path, sizeof path, "%s/game.json", dir);
	f = fopen(path, "rb");
	if (!f) return 0;
	fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
	if (size <= 0 || size > 256 * 1024) { fclose(f); return 0; }
	buf = malloc((size_t)size + 1);
	if (!buf) { fclose(f); return 0; }
	if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
		fclose(f); free(buf); return 0;
	}
	fclose(f);
	buf[size] = '\0';

	j = cJSON_Parse(buf);
	free(buf);
	if (!j) return 0;

	v = cJSON_GetObjectItemCaseSensitive(j, "hascs4");
	if (!cJSON_IsString(v) || !v->valuestring
	 || strcmp(v->valuestring, "game") != 0) { cJSON_Delete(j); return 0; }
	v = cJSON_GetObjectItemCaseSensitive(j, "version");
	if (!cJSON_IsNumber(v) || (int)v->valuedouble != NativeVersion) {
		cJSON_Delete(j); return 0;
	}
	if (title && titleSize) GetStr(j, "title", title, titleSize, &ok);
	if (spr && sprSize) GetStr(j, "spr", spr, sprSize, &ok);
	if (dat && datSize) GetStr(j, "dat", dat, datSize, &ok);
	cJSON_Delete(j);
	return ok;
}

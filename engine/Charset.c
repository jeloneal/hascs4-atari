/* Charset — innen UTF-8, an den Raendern die Codepage der Quelle */
#include <stddef.h>
#include <string.h>
#include "compat.h"
#include "Charset.h"

/*
 * Die Zeichentabelle des Atari ST, 0x80..0xFF.
 *
 * Belegt ist, was belegt werden kann. Der Bereich 0xC0..0xDF traegt auf dem
 * ST hebraeische Buchstaben und Rahmenzeichen, deren Zuordnung hier nicht
 * aus einer Quelle stammt, die dieses Projekt pruefen kann -- und in
 * 185 KB Klartext des ganzen Korpus kommt kein einziges Byte daraus vor.
 * Statt zu raten, bleiben sie unzugeordnet.
 *
 * Unzugeordnet heisst nicht verloren: ein solches Byte wird auf den
 * privaten Bereich U+E000 + Byte abgebildet. Der Umlauf ist damit fuer
 * alle 256 Bytes verlustfrei -- bis auf 0xE1, das als Eszett gelesen und
 * als 0x9E geschrieben wird --, auch fuer Zeichen, deren Bedeutung wir nicht
 * kennen -- ein Text behaelt sie, statt sie durch '?' zu ersetzen, und ein
 * spaeterer Fund kann die Zuordnung nachtragen, ohne dass Daten fehlen.
 */
#define AtariPrivat 0xE000u

static const unsigned AtariTab[128] = {
	/* 0x80 */ 0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
	/* 0x88 */ 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
	/* 0x90 */ 0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
	/* 0x98 */ 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x00DF, 0x0192,
	/* 0xA0 */ 0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
	/* 0xA8 */ 0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
	/* 0xB0 */ 0x00E3, 0x00F5, 0x00D8, 0x00F8, 0x0153, 0x0152, 0x00C0, 0x00C3,
	/* 0xB8 */ 0x00D5, 0x00A8, 0x00B4, 0x2020, 0x00B6, 0x00A9, 0x00AE, 0x2122,
	/* 0xC0..0xDF: nicht zugeordnet, siehe oben */
	/* 0xC0 */ 0, 0, 0, 0, 0, 0, 0, 0,
	/* 0xC8 */ 0, 0, 0, 0, 0, 0, 0, 0,
	/* 0xD0 */ 0, 0, 0, 0, 0, 0, 0, 0,
	/* 0xD8 */ 0, 0, 0, 0, 0, 0, 0, 0,
	/* 0xE1 ist im ST-Zeichensatz ein Beta, dessen Glyphe einem Eszett
	   gleicht -- und so haben die Autoren es benutzt: 179 Stellen in
	   fuenf Spielen, jede ein deutsches Eszett (daβ, muβt), keine ein
	   Beta. Es ist deshalb U+00DF wie 0x9E; zurueck wird ein Eszett
	   0x9E, die Taste des ST (AtariByteFor findet 0x9E zuerst). */
	/* 0xE0 */ 0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,
	/* 0xE8 */ 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x222E, 0x03C6, 0x2208, 0x2229,
	/* 0xF0 */ 0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
	/* 0xF8 */ 0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x00B3, 0x00AF
};

unsigned AtariCodepoint(unsigned char b)
{
	unsigned cp;
	if (b < 0x80) return b;
	cp = AtariTab[b - 0x80];
	return cp ? cp : (AtariPrivat + b);
}

unsigned char AtariByteFor(unsigned cp)
{
	unsigned i;
	if (cp < 0x80) return (unsigned char)cp;
	if (cp >= AtariPrivat + 0x80 && cp <= AtariPrivat + 0xFF)
		return (unsigned char)(cp - AtariPrivat);
	/* Die Tabelle ist eindeutig bis auf das Eszett, das 0x9E und 0xE1
	   beide tragen (siehe dort); die Suche nimmt das erste, 0x9E. */
	for (i = 0; i < 128; i++)
		if (AtariTab[i] == cp) return (unsigned char)(0x80 + i);
	return 0;
}

/* Ein Codepoint als UTF-8. Gibt die Zahl der Bytes zurueck, 0 wenn der
   Platz nicht reicht -- dann wird nichts geschrieben, also bricht kein
   Zeichen in der Mitte ab. */
static size_t Utf8Put(unsigned cp, char *out, size_t frei)
{
	if (cp < 0x80) {
		if (frei < 1) return 0;
		out[0] = (char)cp;
		return 1;
	}
	if (cp < 0x800) {
		if (frei < 2) return 0;
		out[0] = (char)(0xC0 | (cp >> 6));
		out[1] = (char)(0x80 | (cp & 0x3F));
		return 2;
	}
	if (frei < 3) return 0;
	out[0] = (char)(0xE0 | (cp >> 12));
	out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
	out[2] = (char)(0x80 | (cp & 0x3F));
	return 3;
}

unsigned Utf8Codepoint(const char *s, size_t *len)
{
	unsigned char c = (unsigned char)s[0];
	unsigned cp;
	size_t n, i;

	if (c < 0x80)                { *len = 1; return c; }
	else if ((c & 0xE0) == 0xC0) { cp = c & 0x1Fu; n = 2; }
	else if ((c & 0xF0) == 0xE0) { cp = c & 0x0Fu; n = 3; }
	else if ((c & 0xF8) == 0xF0) { cp = c & 0x07u; n = 4; }
	else                         { *len = 1; return c; }

	for (i = 1; i < n; i++) {
		if (((unsigned char)s[i] & 0xC0) != 0x80) { *len = 1; return c; }
		cp = (cp << 6) | ((unsigned char)s[i] & 0x3F);
	}
	*len = n;
	return cp;
}

int Utf8Gueltig(const char *s)
{
	while (*s) {
		size_t n;
		unsigned char c = (unsigned char)*s;
		Utf8Codepoint(s, &n);
		/* Utf8Codepoint liefert bei einer kaputten Folge das Byte
		   selbst mit Laenge 1 -- fuer ein Byte ab 0x80 heisst das:
		   kein UTF-8. */
		if (n == 1 && c >= 0x80) return 0;
		s += n;
	}
	return 1;
}

void AtariToUtf8(const char *in, char *out, size_t size)
{
	size_t o = 0;
	if (!out || size == 0) return;
	if (!in) { out[0] = '\0'; return; }
	while (*in) {
		size_t n = Utf8Put(AtariCodepoint((unsigned char)*in),
		                   out + o, size - 1 - o);
		if (n == 0) break;       /* der Rest passt nicht mehr */
		o += n;
		in++;
	}
	out[o] = '\0';
}

void Utf8ToAtari(const char *in, char *out, size_t size)
{
	size_t o = 0;
	if (!out || size == 0) return;
	if (!in) { out[0] = '\0'; return; }
	while (*in && o + 1 < size) {
		size_t len;
		unsigned cp = Utf8Codepoint(in, &len);
		unsigned char b;
		in += len;
		/* Typografisches auf das schlichte Gegenstueck, bevor die
		   Tabelle befragt wird: der Halbgeviertstrich ist kein
		   Zeichen des ST, ein Bindestrich sehr wohl. */
		if (cp == 0x2013 || cp == 0x2014)             { out[o++] = '-'; continue; }
		if (cp == 0x201E || cp == 0x201C || cp == 0x201D) { out[o++] = '"'; continue; }
		if (cp == 0x2018 || cp == 0x2019)             { out[o++] = '\''; continue; }
		b = AtariByteFor(cp);
		out[o++] = b ? (char)b : '?';
	}
	out[o] = '\0';
}

/* Ein Codepoint als UTF-8, mit Abschluss. Liefert die Zahl der Bytes,
   0 wenn der Platz nicht reicht -- dann wird nichts geschrieben. */
size_t Utf8Aus(unsigned cp, char *out, size_t groesse)
{
	size_t n;
	if (!out || groesse < 2) return 0;
	n = Utf8Put(cp, out, groesse - 1);
	if (n == 0) return 0;
	out[n] = '\0';
	return n;
}

/* Wie AtariToUtf8, aber ueber eine Laenge statt bis zum Nullbyte -- fuer
   einen Puffer, der Text ist, ohne eine Zeichenkette zu sein: eine
   eingelesene Dialogquelle etwa hat keinen Abschluss, sondern eine
   Laenge. Gibt zurueck, wie viele Bytes geschrieben wurden. */
size_t AtariToUtf8N(const char *in, size_t inlen, char *out, size_t size)
{
	size_t o = 0, i;
	if (!out || size == 0) return 0;
	if (!in) return 0;
	for (i = 0; i < inlen; i++) {
		size_t n = Utf8Put(AtariCodepoint((unsigned char)in[i]),
		                   out + o, size - o);
		if (n == 0) break;       /* der Rest passt nicht mehr */
		o += n;
	}
	return o;
}

void AtariToUtf8InPlace(char *s, size_t size)
{
	char hilf[1024];
	size_t n;
	if (!s || size == 0) return;
	n = strlen(s);
	if (n == 0) return;
	/* Reines ASCII ist als UTF-8 schon richtig -- der haeufige Fall, und
	   er kostet so nichts. */
	{
		size_t i;
		for (i = 0; i < n; i++)
			if ((unsigned char)s[i] >= 0x80) break;
		if (i == n) return;
	}
	if (n >= sizeof hilf) return;   /* laenger als alles in diesem Baum */
	memcpy(hilf, s, n + 1);
	AtariToUtf8(hilf, s, size);
}

void Utf8CopyChars(char *aus, size_t size, const char *in, size_t zeichen)
{
	size_t o = 0, n = 0;
	if (!aus || size == 0) return;
	if (!in) { aus[0] = '\0'; return; }
	while (*in && n < zeichen) {
		size_t len;
		Utf8Codepoint(in, &len);
		if (o + len + 1 > size) break;
		memcpy(aus + o, in, len);
		o += len;
		in += len;
		n++;
	}
	aus[o] = '\0';
}

unsigned CapCodepoint(unsigned cp)
{
	if (cp >= 'a' && cp <= 'z')   return cp - 'a' + 'A';
	/* Latin-1: a-Gravis bis Thorn, ohne das Geteiltzeichen. Bis
	   2026-10-26 nur ae, oe, ue -- und Rhodùn stand in Kapitaelchen mit
	   kleinem ù im Kopf. */
	if (cp >= 0x00E0 && cp <= 0x00FE && cp != 0x00F7) return cp - 0x20;
	return cp;
}

int Utf8CapEqual(const char *a, const char *b)
{
	if (!a || !b) return a == b;
	for (;;) {
		size_t la, lb;
		unsigned ca, cb;
		if (*a == '\0' || *b == '\0') return *a == *b;
		ca = CapCodepoint(Utf8Codepoint(a, &la));
		cb = CapCodepoint(Utf8Codepoint(b, &lb));
		if (ca != cb) return FALSE;
		a += la; b += lb;
	}
}

unsigned StichwortCodepoint(unsigned cp)
{
	cp = CapCodepoint(cp);
	if (cp < 0x00C0 || cp > 0x00DD) return cp;
	if (cp == 0x00C4 || cp == 0x00D6 || cp == 0x00DC) return cp;  /* Ä Ö Ü */
	if (cp <= 0x00C5) return 'A';
	if (cp == 0x00C7) return 'C';
	if (cp >= 0x00C8 && cp <= 0x00CB) return 'E';
	if (cp >= 0x00CC && cp <= 0x00CF) return 'I';
	if (cp == 0x00D1) return 'N';
	if ((cp >= 0x00D2 && cp <= 0x00D5) || cp == 0x00D8) return 'O';
	if (cp >= 0x00D9 && cp <= 0x00DB) return 'U';
	if (cp == 0x00DD) return 'Y';
	return cp;                                 /* Æ, Ð, × */
}

int Utf8StichwortIn(const char *ganz, const char *teil)
{
	if (!ganz || !teil) return FALSE;
	if (*teil == '\0') return TRUE;
	for (; *ganz; ) {
		const char *a = ganz, *b = teil;
		size_t la, lb;
		while (*b && *a
		    && StichwortCodepoint(Utf8Codepoint(a, &la))
		    == StichwortCodepoint(Utf8Codepoint(b, &lb))) {
			a += la; b += lb;
		}
		if (*b == '\0') return TRUE;
		Utf8Codepoint(ganz, &la);
		ganz += la;
	}
	return FALSE;
}

size_t Utf8Length(const char *s)
{
	size_t n = 0;
	if (!s) return 0;
	while (*s) {
		size_t len;
		Utf8Codepoint(s, &len);
		s += len;
		n++;
	}
	return n;
}

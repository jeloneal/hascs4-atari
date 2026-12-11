#ifndef HASCS4_CHARSET_H
#define HASCS4_CHARSET_H

#include <stddef.h>

/*
 * Zeichensaetze: innen UTF-8, an den Raendern das, was die Datei liefert.
 *
 * HASCS IV spricht intern UTF-8. Die drei Vorgaenger sprachen den
 * Zeichensatz des Atari ST, und jeder Text, der aus ihren Dateien kommt,
 * wird beim Laden uebersetzt -- genauso wie eine Levelgeometrie oder ein
 * Gegenstandssatz uebersetzt wird. Nichts im laufenden Spiel fragt mehr
 * nach Bytes einer fremden Codepage.
 *
 * Die Tabelle ist vollstaendig (0x80..0xFF), nicht nur so weit, wie die
 * heutigen Spiele reichen: sie beschreibt eine Codepage, nicht einen
 * Datenbestand. Was die Spiele tatsaechlich benutzen, ist gemessen --
 * in 185 KB Klartext-Dialog und -Inschrift des ganzen Korpus kommen genau
 * sieben Hochbytes vor, die sieben deutschen Umlaute, und die sind aus
 * ihrem Wortkontext eindeutig ableitbar ("f<81>r", "mu<9E>", "K<94>nig",
 * "<9A>brigens", "<99>l", "<8E>rgern"). Der Rest der Tabelle stammt aus der
 * Zeichentabelle des Atari ST und wird von test_die_codepage_trifft_was_die
 * _spiele_schreiben gegen diese Messung gehalten.
 */

/* Ein Atari-ST-Byte als Unicode-Codepoint. Fuer 0x00..0x7F das Byte selbst. */
unsigned AtariCodepoint(unsigned char b);

/* Der Codepoint als Atari-ST-Byte, oder 0, wenn die Codepage ihn nicht hat.
   Inverse zu AtariCodepoint, soweit die Tabelle eindeutig ist. */
unsigned char AtariByteFor(unsigned cp);

/* Atari-ST-Text nach UTF-8. Schreibt hoechstens `size` Bytes inklusive der
   abschliessenden Null und bricht nie mitten in einem Zeichen ab. */
void AtariToUtf8(const char *in, char *out, size_t size);

/* UTF-8 nach Atari ST. Was die Codepage nicht kennt, wird zu '?'; ein paar
   typografische Zeichen werden vorher auf ihre schlichten Gegenstuecke
   abgebildet. */
void Utf8ToAtari(const char *in, char *out, size_t size);

/* Schreibt einen Puffer, der Atari-Bytes traegt, an Ort und Stelle nach
   UTF-8 um. Der Puffer muss Platz haben -- die Textpuffer der Engine
   rechnen mit Utf8ProZeichen Bytes je Zeichen. Das ist die Form, in der
   die Einleseraender konvertieren: eine Zeile hinter dem Lesen, statt
   jede Lesestelle umzubauen. */
/* Ein Codepoint als UTF-8, mit Abschluss. 0, wenn der Platz nicht reicht. */
size_t Utf8Aus(unsigned cp, char *out, size_t groesse);

/* Wie AtariToUtf8, aber ueber eine Laenge statt bis zum Nullbyte.
   Liefert die Zahl der geschriebenen Bytes. */
size_t AtariToUtf8N(const char *in, size_t inlen, char *out, size_t size);

void AtariToUtf8InPlace(char *s, size_t size);

/* Kopiert hoechstens `zeichen` Zeichen -- nicht Bytes -- und bricht nie
   mitten in einem ab. Fuer Felder, die in fester Spaltenbreite angezeigt
   werden: dort ist die Grenze eine Zahl von Zeichen, und die faellt in
   UTF-8 nicht mehr mit einer Zahl von Bytes zusammen. */
void Utf8CopyChars(char *aus, size_t size, const char *in, size_t zeichen);

/* Der naechste Codepoint und wie viele Bytes er belegt. Ein defektes Byte
   zaehlt als eines und ergibt sich selbst -- so kommt ein Leser immer
   voran und verliert nichts. */
unsigned Utf8Codepoint(const char *s, size_t *len);

/* Ist s bis zum Nullbyte gueltiges UTF-8? Ein Text, der es nicht ist,
   traegt in dieser Engine Atari-Bytes, die eine Einlesestelle nicht
   umgewandelt hat. */
int Utf8Gueltig(const char *s);

/* Ein Codepoint gross geschrieben. Deckt ASCII und die Umlaute ab, die
   die Spiele benutzen -- mehr braucht ein Stichwortvergleich hier nicht,
   und mehr laesst sich ohne Unicode-Tabellen auch nicht ehrlich sagen. */
unsigned CapCodepoint(unsigned cp);

/* Vergleicht zwei UTF-8-Texte zeichenweise ohne Ruecksicht auf Gross- und
   Kleinschreibung. Byteweise ginge das nicht mehr: "ae" und "AE" sind als
   UTF-8 zwei verschiedene Bytepaare, waehrend sie als Atari-Byte noch
   durch dieselbe Tabelle gingen. */
int Utf8CapEqual(const char *a, const char *b);

/* Ein Zeichen, wie ein Stichwort es vergleicht: gross, und ohne Akzent
   -- ù ist u, å ist a, ñ ist n. Ä, Ö und Ü bleiben eigene Buchstaben. */
unsigned StichwortCodepoint(unsigned cp);

/* Steht `teil` irgendwo in `ganz`, ohne Ruecksicht auf Gross- und
   Kleinschreibung und auf Akzente? Das ist der Vergleich, mit dem ein
   Dialog prueft, ob die Antwort des Spielers sein Stichwort enthaelt
   (Lew Palm, 2026-10-26: Rhodùns Bibliothekar wartet auf "Rhodun", und
   wer abschrieb, was er las, bekam die Landkarte nie). */
int Utf8StichwortIn(const char *ganz, const char *teil);

/* Wie viele Zeichen (nicht Bytes) der UTF-8-Text hat. */
size_t Utf8Length(const char *s);

#endif /* HASCS4_CHARSET_H */

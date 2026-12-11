#ifndef HASCS4_SATZ_H
#define HASCS4_SATZ_H
/* Satz -- proportionale Schrift in Fensterpixeln (2026-10-12).
 *
 * Bis dahin setzte HASCS IV jedes Zeichen in eine Zelle, halb so breit wie
 * hoch, aus einer Festbreitenschrift des Systems. Das bleibt fuer alles,
 * was in Zeichenzellen gemessen ist (Dialoge, das Textfenster) und fuer
 * Kirchners Grafik (F1). Die Anzeige, die Titel und Knoepfe setzt seit dem
 * Entwurf "Kirchner" (Lew Palm) dieser Baustein: EB Garamond fuer Text,
 * die Kapitaelchen fuer Titel, und die Ziffern der Werte aus Linux
 * Libertine -- Garamond setzt Mediaevalziffern, und die 1 sieht aus wie
 * ein kleines I. Die Schriften liegen in schrift/ (README dort).
 *
 * Alles nimmt eine Hoehe in Pixeln: die der Schrift, nicht der Zeile.
 * Gesetzt wird an einer Grundlinie, damit Text und Ziffern aus zwei
 * Schriften auf derselben stehen. Ein gesetzter Text wird behalten
 * (weiss, mit Deckung im Alphakanal) und beim Zeichnen eingefaerbt. */

#include <stddef.h>

struct SDL_Renderer;

/* SatzKursiv: die Antwort des Spielers im Gespraech (Lew Palm,
   2026-10-22). */
typedef enum { SatzText = 0, SatzTitel, SatzZiffern, SatzKursiv, SatzSchnitte } SatzSchnitt;

/* Die Schriften aus `verzeichnis` laden; 1, wenn alle da sind.
   Ein zweiter Aufruf mit demselben Verzeichnis kostet nichts. */
int SatzLaden(const char *verzeichnis);
/* Geladen? Ohne Schriften setzt die Anzeige wie vorher in Zellen. */
int SatzBereit(void);
void SatzFrei(void);

/* Breite eines Texts in Pixeln. */
float SatzBreite(SatzSchnitt s, float hoehe, const char *text);
/* Ob der Schnitt jedes Zeichen von text hat (UTF-8). Die Schriften in
   schrift/ sind beschnitten -- SatzZiffern hat nur Ziffern --, und was
   fehlt, steht als leeres Kaestchen da. */
int SatzHatAlle(SatzSchnitt s, const char *text);
/* Die Breite eines Ziffernfelds: die breiteste Ziffer. Jede Ziffer einer
   Zahl steht mittig in einem solchen Feld. */
float SatzZiffernfeld(float hoehe);
float SatzZahlBreite(float hoehe, unsigned long n);

/* `text`, gekuerzt bis er in `max` Pixel passt; ein gekuerzter endet auf
   einen Punkt, wie LabelKuerzen es in Zeichen tut. */
void SatzKuerzen(SatzSchnitt s, float hoehe, const char *text, float max,
                 char *aus, size_t groesse);

/* Text setzen, links an x, auf der Grundlinie y; die Breite zurueck. */
float SatzSetzen(struct SDL_Renderer *r, SatzSchnitt s, float hoehe,
                 float x, float grundlinie, const char *text,
                 unsigned char rot, unsigned char gruen, unsigned char blau,
                 unsigned char alpha);
/* Eine Zahl, rechtsbuendig an `rechts`, jede Ziffer in ihrem Feld. */
void SatzZahl(struct SDL_Renderer *r, float hoehe, float rechts,
              float grundlinie, unsigned long n,
              unsigned char rot, unsigned char gruen, unsigned char blau,
              unsigned char alpha);
/* Wo in einer Zeile von `oben` bis `oben + zeile` die Grundlinie liegt,
   damit eine Schrift der Hoehe `hoehe` mittig darin steht. */
float SatzGrundlinie(float oben, float zeile, float hoehe);

/* Wie viele Texte gesetzt (nicht aus dem Speicher geholt) wurden. */
extern unsigned long SatzGesetzt;
/* Wie oft eine Breite wirklich gemessen wurde (sie wird gemerkt). */
extern unsigned long SatzGemessen;

#endif

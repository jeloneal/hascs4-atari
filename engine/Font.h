#ifndef HASCS4_FONT_H
#define HASCS4_FONT_H

/*
 * Die Schrift, aus der die Engine ihre Zeichen holt.
 *
 * Bis hierher kam jedes Bitmuster aus GegenSprite -- der Sprite-Bank, die
 * das *Spiel* mitbringt. Das hatte zwei Folgen: der eingebaute Satz reicht
 * nur von 32 bis 127, und ein Umlaut erschien allein dort, wo das Spiel
 * ihn selbst mitlieferte. Einundzwanzig der siebenundzwanzig Instanzen tun
 * das nicht (Pitfall 50).
 *
 * Eine TrueType-Schrift kennt jeden Codepoint. Gerendert wird in dieselbe
 * Zelle wie bisher -- acht Pixel breit, sechzehn hoch, ein Bit je Pixel --,
 * damit der ganze Weg dahinter unveraendert bleibt: die Kachelverwaltung,
 * die schmutzigen Rechtecke, die Farbueberlagerung. Der Zeichensatz
 * wechselt, das Rendern nicht.
 */

/* Laedt eine Schrift in der angegebenen Punktgroesse. TRUE bei Erfolg.
   Ein Fehlschlag ist kein Beinbruch: GlyphFor faellt dann auf die
   Sprite-Bank zurueck, und die Engine sieht aus wie vorher. */
int FontLoad(const char *pfad, int punkte);

/* Gibt die Schrift frei und leert den Zwischenspeicher. */
void FontFree(void);

/* Ist eine Schrift geladen? */
int FontAktiv(void);

/* Woher die geladene Schrift kam (leer, wenn keine). Fuer den Test, dass
   sie aus schrift/ kommt und nicht vom System. */
const char *FontPfad(void);

/* Das Bitmuster eines Codepoints, sechzehn Bytes, oder NULL wenn die
   Schrift das Zeichen nicht hat (oder keine geladen ist). */
const unsigned char *FontGlyph(unsigned codepoint);

/* Ein Zeichen in der Zielaufloesung: Graustufen statt eines Bits, in
   einer Zelle von 8*skala mal 16*skala. Damit wird Text nicht mehr aus
   dem Ein-Bit-Bild hochskaliert -- was als Kloetzchen ankommt --, sondern
   fuer die tatsaechliche Aufloesung gesetzt. Liefert NULL, wenn keine
   Schrift geladen ist oder sie das Zeichen nicht hat; die Deckung steht
   als ein Byte je Pixel, zeilenweise. */
const unsigned char *FontGlyphHiRes(unsigned codepoint, unsigned skala,
                                    unsigned *breite, unsigned *hoehe);

/* Wie viele Zeichen der Zwischenspeicher haelt -- fuer Tests, damit sich
   belegen laesst, dass ein zweiter Zugriff nicht neu rendert. */
extern unsigned FontGlyphsGerendert;

#endif /* HASCS4_FONT_H */

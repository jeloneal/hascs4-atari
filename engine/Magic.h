#ifndef HASCS4_MAGIC_H
#define HASCS4_MAGIC_H

#include "Graphics.h"

/* Definitionsmodul fÃ¼r HASCS II

   enthÃ¤lt spezielle Prozeduren fÃ¼r die Magie

   Version 1.00  15.04.88
           1.10  09.05.92 Automapping
*/

/* Zeichnet verkleinerte Karte des Levels */
/* The single sprite Vision() stamps the map out of, one 4x4 patch per
   value of a tile's property bits. `Art` is Vision's own: 0 the magic
   view, 1 the map. The game's own artwork where it drew some, HASCS IV's
   own where it did not. */
void MapLegendSprite(unsigned Art, SpriteType *out);

int Vision(unsigned Weite, unsigned Art, unsigned *lx, unsigned *ly);

void Todeshauch(unsigned Weite, unsigned Wirkung);

void Erweckung(unsigned NeuerStatus);

#endif /* HASCS4_MAGIC_H  */

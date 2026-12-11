#ifndef HASCS4_SPRITE_H
#define HASCS4_SPRITE_H

#include "Graphics.h"

void SpriteEdit(char *s);

/* Die Bank, die der Editor unter "Felder", "Monster", "System" und
   "Zeichen" (art 0 bis 3) zeigt: ein Sprite aus ihr holen und eines
   dorthin zurueckschreiben. Beide gehen durch dieselbe Zuordnung. */
void SpriteEditorHolen(unsigned art, unsigned n, SpriteType s);
void SpriteEditorAblegen(unsigned art, unsigned n, const SpriteType s);

/* Die vergroesserte Ansicht links oben: je Pixel eine Kachel, Kirchners
   Raster ohne Ersatzbild (fuer den Test). */
void SpriteEditorVergroessert(const SpriteType s);

#endif /* HASCS4_SPRITE_H */

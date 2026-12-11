/* Ersatz für SDL3: Global.c und Start.c brauchen daraus nur die Uhr. */
#ifndef ERSATZ_SDL_H
#define ERSATZ_SDL_H
#include <stdint.h>
typedef uint64_t Uint64;
typedef uint32_t Uint32;
typedef uint8_t Uint8;
Uint64 SDL_GetTicks(void);
#endif

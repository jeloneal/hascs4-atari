/* ton.c: Abspielen der Samples (DMA-Ton auf TT und Falcon) */
#ifndef TON_H
#define TON_H
#include <stddef.h>
void TonZustand(char *s, size_t n);     /* was zuletzt gespielt wurde, für den Spielzustand */
void TonAus(void);                       /* DMA anhalten (Programmende) */
#endif

#ifndef SOUND_H
#define SOUND_H

#include "compat.h"   /* PfadLaenge */

/*
   Sound Routinen fÃ¼r HASCS III

   written by A. Kirchner

   Version 0.1  10.06.93
           0.5  04.06.94 WAV
           1.0  19.09.94 Interruptplayer

ACHTUNG: Am Programmende muss unbedingt "PlaySound(SoundOff)" aufgerufen
         werden, wenn der Interruptplayer lÃ¤uft.
*/

#define MaxSounds 50

typedef char* CharPtr;

typedef struct {
    union {
        unsigned char* Buffer; /* Zeiger auf Sample */
        unsigned char b[4];
    };
    size_t Length;
    int Frequency;  /* Frequenz in Herz */
} SoundType;


extern SoundType SoundOff;

extern char SoundPath[PfadLaenge];

extern void (*PlaySound)(SoundType *);

int LoadSound(unsigned n, SoundType *s);

int LoadSoundFile(char *f, unsigned id, SoundType *s);

void PlaySoundN(unsigned n);

void LoopSoundN(unsigned n);

void InitSound(void);

/* Testnaht: holt n Bytes so, wie der Audio-Thread sie holt -- ueber
   denselben Callback und unter derselben Sperre, damit der echte Thread
   nicht dazwischenzaehlt. Liefert die Zahl der gelieferten Bytes. */
int SoundProbe(unsigned char *out, int n);

#endif /* SOUND_H  */

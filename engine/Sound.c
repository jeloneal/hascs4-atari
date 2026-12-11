/* Sound module */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
/* Concat was declared here and never called. Left out rather than kept as a
   second spelling of the helper with the destination in a different place. */
#include <arpa/inet.h> /* byte order htons() ntohs()*/
#include <SDL3/SDL.h>
#include "Sound.h"

#include "System.h"
#include "Global.h"

/* Definitions of the globals Sound.h declares.
 * Every header declares these extern; this is where they live. */
void (*PlaySound)(SoundType *);
SoundType SoundOff;
char SoundPath[PfadLaenge];

static uint16_t *IBuffer;
static int DoLoop;

static SDL_AudioStream *audioStream;

static int InBuffer(unsigned l, char *p, char *s) {
    for (unsigned i = 0; i <= HIGH(s); i++) {
        if (s[i] == '\0')
            return TRUE;
        if (p[l++] != s[i])
            return FALSE;
    }
    return TRUE;
}

static void ChangeVorz(char* Buffer, unsigned long Length) {
    for (unsigned long i = 1; i <= Length; i++) {
        *Buffer = (*Buffer+128) % 256;
        Buffer++;
    }
}

static unsigned GetFreq(unsigned f) {
    if (f < 9388)
        return 0;
    else if (f < 18775)
        return 1;
    else if (f < 37550)
        return 2;
    else
        return 3;
}

/* Was die Ladefunktionen eines Samples teilen: die Datei, ihr Kopf und
   wohin das Sample kommt. */
typedef struct {
    const char *f;
    unsigned id;
    SoundType *s;
    int h;
    char header[128];
    unsigned long dateilaenge;
} SampleLaden;

/* Was ab `ab` wirklich in der Datei steht, hoechstens `laenge`.
 *
 * Der Kopf eines Samples nennt seine Laenge, und Gaias SAMPLE.005
 * nennt ein Byte mehr, als dasteht. Bisher las ReadFile zu kurz,
 * CloseFile loeschte den Fehler, und gespielt wurde die genannte
 * Laenge -- das letzte Byte aus dem, was im Cache zufaellig lag. Seit
 * die Dateiprimitive einen Fehler sammeln, statt ihn zu loeschen,
 * bliebe er stehen und fiele dem Naechsten zu, der nachsieht. Gekappt
 * wird hier, laut, und gelesen nur, was da ist. */
static unsigned long Vorhanden(SampleLaden *L, unsigned long ab, unsigned long laenge) {
    unsigned long da = L->dateilaenge > ab ? L->dateilaenge - ab : 0;
    if (laenge <= da) return laenge;
    fprintf(stderr, "Sample %s: Kopf nennt %lu Bytes, da sind %lu\n",
            L->f, laenge, da);
    return da;
}

static int LoadSMP(SampleLaden *L) {
    unsigned long HeaderLength;
    unsigned i;

    HeaderLength = (long)ntohs(IBuffer[2])+ntohs(IBuffer[3]);
    L->s->Length = Vorhanden(L, HeaderLength + 8,
        65536*(long)ntohs(IBuffer[4])+ntohs(IBuffer[5]));
    i = /*System.*/NewCache(L->id, L->s->Length);
    L->s->Buffer = /*System.*/Cache[i].CacheBuffer;
    /*System.*/FileSeek(L->h, HeaderLength + 8);
    /*System.*/ReadFile(L->h, L->s->Length, /*System.*/Cache[i].CacheBuffer);
    L->s->Frequency = 12500; /* 12500 Hz */
    /*System.*/Cache[i].CacheInfo1 = L->s->Frequency;
    return TRUE;
}

static int LoadWAV(SampleLaden *L) {
    unsigned i;
    L->s->Length = Vorhanden(L, 44, (long)(256*L->header[41]+L->header[40])
        + 65536*(long)(256*L->header[43]+L->header[42]));
    L->s->Frequency = L->header[24] + 256*L->header[25];
    i = /*System.*/NewCache(L->id, L->s->Length);
    L->s->Buffer = /*System.*/Cache[i].CacheBuffer;
    /*System.*/Cache[i].CacheInfo1 = L->s->Frequency;
    /*System.*/FileSeek(L->h, 44);
    /*System.*/ReadFile(L->h, L->s->Length, L->s->Buffer);
    ChangeVorz((char*)L->s->Buffer, L->s->Length);
    return TRUE;
}

static int LoadHSN(SampleLaden *L, unsigned Version) {
    unsigned i;
    L->s->Length = Vorhanden(L, Version == 0 ? 49 : 90,
        65536*(long)ntohs(IBuffer[10])+ntohs(IBuffer[11]));
    L->s->Frequency = ntohs(IBuffer[12]) * 10;
    i = /*System.*/NewCache(L->id, L->s->Length);
    L->s->Buffer = /*System.*/Cache[i].CacheBuffer;
    /*System.*/Cache[i].CacheInfo1 = L->s->Frequency;
    if (Version == 0)
        /*System.*/FileSeek(L->h, 49);
    else
        /*System.*/FileSeek(L->h, 90);
    /*System.*/ReadFile(L->h, L->s->Length, L->s->Buffer);
    return TRUE;
}

static int LoadUnknown(SampleLaden *L) {
    unsigned i;
    L->s->Length = L->dateilaenge;
    i = /*System.*/NewCache(L->id, L->s->Length);
    L->s->Buffer = /*System.*/Cache[i].CacheBuffer;
    /*System.*/ReadFile(L->h, L->s->Length, L->s->Buffer);
    L->s->Frequency = 12500; /* 12500 Hz */
    /*System.*/Cache[i].CacheInfo1 = L->s->Frequency;
    return TRUE;
}

int LoadSoundFile(char *f, unsigned id, SoundType *ref_s) {
    SampleLaden L;
    int ok/*, free*/;
    L.f = f; L.id = id; L.s = ref_s;
    L.dateilaenge = /*System.*/FileLength(f);
    if (/*System.*/FileError) return FALSE; /* File Not Found */
    L.h = /*System.*/OpenFile(f);
    if (/*System.*/FileError) return FALSE; /* File Not Found */
    /* Zum Erkennen bis zu 128 Bytes. Eine kuerzere Datei ist kein
       Lesefehler, sondern ein kurzes Sample unbekannten Formats. */
    memset(L.header, 0, sizeof L.header);
    /*System.*/ReadFile(L.h, L.dateilaenge < sizeof L.header
                            ? L.dateilaenge : sizeof L.header, &L.header);
    /*System.*/FileSeek(L.h, 0);
    IBuffer = (uint16_t *)&L.header;
    if (InBuffer(0, L.header, "\x7e\x81\x7e\x81")) ok = LoadSMP(&L);
    else if (InBuffer(8, L.header, "WAVEfmt")) ok = LoadWAV(&L);
    else if (InBuffer(0, L.header, "HSND1.0")) ok = LoadHSN(&L, 0);
    else if (InBuffer(0, L.header, "HSND1.1")) ok = LoadHSN(&L, 1);
    else ok = LoadUnknown(&L);
    /*System.*/CloseFile(L.h);
    /* Was jetzt noch schiefging, ist ein echter Lesefehler: gemeldet
       durch FileError, und das Sample gilt als nicht geladen. */
    if (ok && !/*System.*/FileError)
        return TRUE;
    /* Der Eintrag, den das Laden schon angelegt hat, ist kein Ton: das
       naechste LoadSound faende ihn und spielte, was halb oder gar nicht
       gelesen wurde (Review N9). Die LRU holt sich den Platz. */
    {
        unsigned c = GetCache(id);
        if (c) Cache[c].CacheId = 0;
    }
    return FALSE;
}

int LoadSound(unsigned n, SoundType* ref_s) {
    char FileName[DateiPfadLaenge];
    unsigned i, id;

    id = 2048 + n;
    i = /*System.*/GetCache(id);
    if (i != 0) {
        ref_s->Buffer = /*System.*/Cache[i].CacheBuffer;
        ref_s->Length = /*System.*/Cache[i].CacheLength;
        ref_s->Frequency = /*System.*/Cache[i].CacheInfo1;
        return TRUE;
    } else { /* neu laden */
        /* SoundPath plus "SAMPLE.NNN": DateiPfadLaenge fasst das immer.
           Es stand in 128 Bytes und schnitt den Pfad dafuer vorn ab. */
        snprintf(FileName, sizeof FileName, "%sSAMPLE.%c%c%c", SoundPath,
                 n / 100 + '0', n / 10 % 10 + '0', n % 10 + '0');
        return LoadSoundFile(FileName, id, ref_s);
    }
}

static struct {
    unsigned char* start;
    unsigned char* b;
    unsigned char* ende;
    int loop;
    int mode;
} SoundCB;

/* SDL 3 audio stream callback:
 * Called when the stream needs more data (get callback).
 * We put audio data into the stream.
 */
void SoundStreamCallback(void *userdata, SDL_AudioStream *stream,
                          int additional_amount, int total_amount)
{
    (void)userdata;
    (void)total_amount;

    if (additional_amount <= 0)
        return;

    if (SoundCB.b == SoundCB.ende) {
        /* Silence: put zeros */
        unsigned char silence[1024];
        int todo = additional_amount;
        memset(silence, 128, sizeof(silence)); /* 128 = silence for unsigned 8-bit */
        while (todo > 0) {
            int chunk = todo < (int)sizeof(silence) ? todo : (int)sizeof(silence);
            SDL_PutAudioStreamData(stream, silence, chunk);
            todo -= chunk;
        }
        return;
    }

    /* In Stuecken von buf: SDL verlangt, was der Geraetepuffer fasst, und
       das sind mit SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES auch mehr als
       4096 Bytes. Gefuellt wurde bis additional_amount, ueber buf hinaus
       auf den Stapel des Audio-Threads (Review N7). */
    unsigned char buf[4096];
    int filled = 0, gesamt = 0, fertig = 0;
    while (gesamt < additional_amount && !fertig) {
        int ziel = additional_amount - gesamt;
        if (ziel > (int)sizeof buf) ziel = (int)sizeof buf;
        filled = 0;
        while (filled < ziel) {
            if (SoundCB.b == SoundCB.ende) {
                if (!SoundCB.loop) { fertig = 1; break; }
                SoundCB.b = SoundCB.start;
            }
            switch (SoundCB.mode) {
            case 0:
                buf[filled++] = *SoundCB.b;
                if (filled < ziel) buf[filled++] = *SoundCB.b;
                if (filled < ziel) buf[filled++] = *SoundCB.b;
                if (filled < ziel) buf[filled++] = *SoundCB.b++;
                break;
            case 1:
                buf[filled++] = *SoundCB.b;
                if (filled < ziel) buf[filled++] = *SoundCB.b++;
                break;
            case 2:
                buf[filled++] = *SoundCB.b++;
                break;
            case 3:
                buf[filled++] = *SoundCB.b++;
                if (SoundCB.b == SoundCB.ende)
                    break;
                SoundCB.b++;
                break;
            }
        }
        /* Convert signed-to-unsigned: original code used ChangeVorz (+128 mod 256) */
        ChangeVorz((char*)buf, filled);
        if (filled > 0)
            SDL_PutAudioStreamData(stream, buf, filled);
        gesamt += filled;
    }
    filled = gesamt;

    /* Pad remaining with silence */
    if (filled < additional_amount) {
        int remaining = additional_amount - filled;
        unsigned char silence[1024];
        memset(silence, 128, sizeof(silence));
        while (remaining > 0) {
            int chunk = remaining < (int)sizeof(silence) ? remaining : (int)sizeof(silence);
            SDL_PutAudioStreamData(stream, silence, chunk);
            remaining -= chunk;
        }
    }
}

/* Was der Audio-Thread spielt, gehoert ihm. ref_s->Buffer ist ein
   Cache-Puffer, und den kann die LRU-Verdraengung in NewCache oder ein
   FreeCache(0) des Editors jederzeit freigeben -- waehrend ein
   #SOUND n 2 fuer immer weiterspielt. Deshalb spielt der Thread aus einer
   eigenen Kopie, die nur hier ersetzt wird, unter der Sperre, unter der
   SDL auch den Callback ruft. */
static unsigned char *SoundKopie;

static void PlaySoundSDL(SoundType* ref_s) {
	unsigned char *neu = NULL, *alt;

	if (!SoundAusgabe)
            return;

	if (ref_s->Buffer != NULL && ref_s->Length > 0) {
		neu = malloc(ref_s->Length);
		if (neu == NULL) {
			Error("Kein Speicher fuer den Ton", 1);
			return;
		}
		memcpy(neu, ref_s->Buffer, ref_s->Length);
	}

	SDL_LockAudioStream(audioStream);
	alt = SoundKopie;
	SoundKopie = neu;
	SoundCB.loop = DoLoop;
	SoundCB.mode = GetFreq(ref_s->Frequency);
	SoundCB.start = SoundCB.b = neu;
	SoundCB.ende = neu ? neu + ref_s->Length : NULL;
	SDL_UnlockAudioStream(audioStream);
	free(alt);
	SDL_ResumeAudioStreamDevice(audioStream);
}

int SoundProbe(unsigned char *out, int n) {
    SDL_AudioSpec spec;
    SDL_AudioStream *probe;
    int got;
    spec.format = SDL_AUDIO_U8;
    spec.freq = 25033;
    spec.channels = 1;
    probe = SDL_CreateAudioStream(&spec, &spec);
    if (probe == NULL)
        return -1;
    if (audioStream) SDL_LockAudioStream(audioStream);
    SoundStreamCallback(NULL, probe, n, n);
    if (audioStream) SDL_UnlockAudioStream(audioStream);
    SDL_FlushAudioStream(probe);
    got = SDL_GetAudioStreamData(probe, out, n);
    SDL_DestroyAudioStream(probe);
    return got;
}

void PlaySoundN(unsigned n) {
    SoundType s;
    if (!SoundAusgabe)
        return;
    if (n == 0)
        PlaySound(&SoundOff);
    else if (LoadSound(n, &s))
        PlaySound(&s);
}

void LoopSoundN(unsigned n) {
    DoLoop = TRUE;
    PlaySoundN(n);
    DoLoop = FALSE;
}

void InitSound(void) {
    SoundOff.Buffer = /*System.*/NULL;
    DoLoop = FALSE;
    SoundAusgabe = TRUE;
    *SoundPath = *"";
    PlaySound = PlaySoundSDL;

    SDL_AudioSpec spec;
    spec.format = SDL_AUDIO_U8;
    spec.freq = /*22050*/ 25033;
    spec.channels = 1; /* Mono */

    audioStream = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
        &spec, SoundStreamCallback, NULL);

    if (audioStream == NULL) {
        fprintf(stderr, "Couldn't open audio: %s\n", SDL_GetError());
        /* Don't exit -- allow headless operation with dummy driver */
        SoundAusgabe = FALSE;
    }
}

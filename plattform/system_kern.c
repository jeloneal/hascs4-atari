/* ERZEUGT von werkzeuge/kern_holen.py aus engine/System.c (HASCS IV, Lew Palm, GPL 3 oder neuer). Nicht von Hand ändern. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <limits.h>
#include <fcntl.h>
#include <unistd.h>
#include <glob.h>
#include <errno.h>
#include <dirent.h>
#include <setjmp.h>
#include <sys/stat.h>
#include "compat.h"
#include "System.h"
#include "plattform.h"

#define StrEqual(p,q) (!strcmp(p,q))
extern void AssignN(char *s, size_t ssize, const char *p);
extern void ConcatN(char *s, size_t ssize, const char *p, const char *r);
#define Concat(x, y, z, a) XConcatN(x, y, z, DESTSIZE(z), &a)
#define Assign(x, y, a)    XAssignN(x, y, DESTSIZE(y), &a)

int ShowError = TRUE, FileError = FALSE;
unsigned AnzCache = 0, CacheCounter = 0;
CacheType Cache[MaxCache+1];
jmp_buf ErrorJmpBuf;
int ErrorJmpActive;
unsigned ErrorAufrufe;
static struct stat StatBuf;
static glob_t DTABuffer;
static int GlobCounter;
static char LastFileName[1024] = "";
static unsigned char *BufferAdr = NULL;
static unsigned long BufferLen = 0;
static unsigned CacheGeneration;
static unsigned long Rand;
unsigned long ZufallStand(void) { return Rand; }
/* Anders als in System.c: Die Entschlüsselung der Dialoge und Level setzt den Generator auf ihren Schlüssel und danach mit 0 auf die Uhrzeit.
   Hier stellt die 0 den Stand von vorher wieder her; sonst hinge das Spiel davon ab, in welcher Reihenfolge das Dateisystem die Dateien nennt. */
static unsigned long RandVorher;
void SetzeZufall(unsigned long n)
{
	if (n) { RandVorher = Rand; Rand = n; }
	else Rand = RandVorher ? RandVorher : GetTime();
}
static void SplitPath(const char *n, char *p, size_t ps, char *f, size_t fs) {
    const char *x = strrchr(n, DIRSEPCHR);
    if (!x) {
        snprintf(f, fs, "%s", n);
        snprintf(p, ps, "./");
    } else {
        snprintf(f, fs, "%s", x + 1);
        snprintf(p, ps, "%.*s", (int)(x - n + 1), n);
    }
}

void XConcatN(const char *s, const char *p, char *r, size_t rsize, int *ok) {
    ConcatN(r, rsize, s, p);
    *ok = 1;
}

void XAssignN(const char *s, char *p, size_t psize, int *ok) {
    AssignN(p, psize, s);
    *ok = 1;
}

void *Allocate(unsigned long Bytes) {
    return Bytes ? malloc(Bytes) : NULL;
}

void *GetBuffer(unsigned long Bytes) {
#ifdef DEBUG_CACHE
    printf("GetBuffer: Bytes = %lu", Bytes);
#endif

    if (Bytes >= BufferLen) {
        BufferLen = Bytes + 1;
        if (BufferAdr != NULL) {
            free(BufferAdr);
            BufferAdr = NULL;
        }
        BufferAdr = malloc(BufferLen);
        if (BufferAdr == NULL)
            Error("Kein Speicher mehr frei!", -1);
        else if (((unsigned long)BufferAdr % 2) != 0)
            Error("Ungerade Pufferadresse!", -1);
    }
    BufferAdr[Bytes] = 0; // Endmarkierung
#ifdef DEBUG_CACHE
    printf("  BufferAdr = %p", BufferAdr);
    printf("\n");
#endif

    return BufferAdr;
}

void CacheNewGeneration(void)
{
	CacheGeneration++;
}

unsigned GetCache(unsigned id)
{
	unsigned i;

#ifdef DEBUG_CACHE
	printf("GetCache: id = %u", id);
#endif

	for (i = 1; i <= AnzCache; i++)
		if (id == Cache[i].CacheId
		 && Cache[i].CacheGeneration == CacheGeneration) {
			CacheCounter++;
			Cache[i].CacheUsed = CacheCounter;
#ifdef DEBUG_CACHE
			printf("  index = %u", i);
			printf("  buffer = %p", Cache[i].CacheBuffer);
			printf("  bytes = %i", Cache[i].CacheLength);
			printf("\n");
#endif

			return i;
		}
#ifdef DEBUG_CACHE
	printf("\n");
#endif
	return 0;
}

void FreeCache(unsigned n)
{
	unsigned i;
	if (n == 0) { /* alles löschen */
		for (i = 1; i <= AnzCache; i++)
			free(Cache[i].CacheBuffer);
		AnzCache = 0;
	} else {
		free(Cache[n].CacheBuffer);
		for (i = n; i <= AnzCache - 1; i++)
			Cache[i] = Cache[i+1];
		--AnzCache;
	}
}

static unsigned LRUCache(void)
{
	unsigned i, j, Min;
	Min = UINT_MAX;
	j = 0;
	for (i = 1; i <= AnzCache; i++)
		if (Cache[i].CacheUsed <= Min) {
			j = i;
			Min = Cache[i].CacheUsed;
		}
	if (j != 0)
		return j;
	else
		Error("Kein Speicher mehr frei!", -1);

	return 0; // Der Rückgabewert wird vom Aufrufer (unten) gar nicht verwendet.
}

unsigned NewCache(unsigned id, unsigned long Bytes)
{
	unsigned i;
	void *adr;

#ifdef DEBUG_CACHE
	printf("NewCache: id = %u", id);
	printf("  Bytes = %lu", Bytes);
	printf("\n");
#endif

	i = GetCache(id);
	if (i != 0)
		FreeCache(i);
	adr = NULL;
	do {
		if (AnzCache < MaxCache)
			adr = malloc(Bytes);
		if (adr == NULL) {
			i = LRUCache();
			FreeCache(i);
		}
	} while (adr == NULL);
	++CacheCounter;
	++AnzCache;
	Cache[AnzCache].CacheId = id;
	Cache[AnzCache].CacheBuffer = adr;
	Cache[AnzCache].CacheLength = Bytes;
	Cache[AnzCache].CachePayload = 0;
	Cache[AnzCache].CacheUsed = CacheCounter;
	Cache[AnzCache].CacheGeneration = CacheGeneration;

	return AnzCache;
}

void Deallocate(void **ref_Ptr)
{
#define Ptr (*ref_Ptr)
	if (Ptr != NULL) {
		free(Ptr);
		Ptr = NULL;
	}
#undef Ptr
}

int FileName(char *Pattern, char *Result, size_t ResultSize)
{
	int result;
	if (ResultSize > 0)
		Result[0] = '\0';   /* never hand back an unwritten buffer */
	if (StrEqual(LastFileName, Pattern)) {
		GlobCounter++;
		result = 0;
	} else {
		if (DTABuffer.gl_pathv)
			globfree(&DTABuffer);
		result = glob(Pattern, 0, NULL, &DTABuffer);
		GlobCounter = 0;
		if (strlen(Pattern) >= sizeof LastFileName)
			Error("Suchmuster zu lang!", -1);
		snprintf(LastFileName, sizeof LastFileName, "%s", Pattern);
	}
	if (!result) {
		char *sep;
		if (GlobCounter >= DTABuffer.gl_pathc)
			result = -1;
		else if ((sep = strrchr(DTABuffer.gl_pathv[GlobCounter],
					DIRSEPCHR)))
			snprintf(Result, ResultSize, "%s", sep + 1);
		else
			snprintf(Result, ResultSize, "%s",
				 DTABuffer.gl_pathv[GlobCounter]);
	}
	return result >= 0;
}

unsigned long FileLength(char *Filename)
{
	int result;

	result = stat(Filename, &StatBuf);

	FileError = result < 0;
	if (FileError) /* nicht gefunden */
		return 0;
	else
		return StatBuf.st_size;
}

static int open_ci(const char *path)
{
	/* Find the last / to split dir from basename */
	const char *slash = strrchr(path, '/');
	if (!slash) return -1;

	int dirlen = slash - path;
	char dir[DateiPfadLaenge];
	if (dirlen >= (int)sizeof dir) return -1;
	memcpy(dir, path, dirlen);
	dir[dirlen] = '\0';

	const char *basename = slash + 1;

	DIR *d = opendir(dir);
	if (!d) return -1;

	struct dirent *e;
	while ((e = readdir(d)) != NULL) {
		if (strcasecmp(e->d_name, basename) == 0) {
			char resolved[DateiPfadLaenge + 256];
			snprintf(resolved, sizeof resolved, "%s/%s", dir, e->d_name);
			closedir(d);
			return open(resolved, 0);
		}
	}
	closedir(d);
	return -1;
}

int OpenFile(char *Name)
{
	int Handle;

	Handle = open(Name, 0);
	if (Handle < 0)
		Handle = open_ci(Name);
	FileError = Handle < 0;
	return Handle;
}

void CloseFile(int Handle)
{
	if (close(Handle) < 0) FileError = TRUE;
}

void DeleteFile(char *Name)
{
	if (strchr(Name, '*') || strchr(Name, '?')) {
		/*
		 * Refused on purpose. The one caller that used to pass a pattern
		 * was DeleteLevels(), clearing a character's saved levels, and a
		 * wildcard delete on a save directory is one careless glob away
		 * from taking somebody's game with it: "NAME.???" matches
		 * NAME.txt and a directory called NAME.dir just as happily as
		 * NAME.001. DeleteLevels() enumerates the exact names the engine
		 * itself writes instead.
		 *
		 * (The remove() here was commented out for years, so nothing was
		 * ever deleted. It would not have worked either: the path came
		 * from FileName(), which returns the basename, so it would have
		 * gone at the current working directory rather than the one the
		 * pattern names.)
		 */
		FileError = TRUE;
		return;
	}
	FileError = remove(Name) < 0;
}

int CreateFile(char *Name)
{
	int Handle;
	char path[DateiPfadLaenge], file[DateiPfadLaenge];
	Handle = creat(Name, 0666);
	if (Handle < 0 && errno == ENOENT) { /* Path not found */
		SplitPath(Name, path, sizeof path, file, sizeof file);
		path[LENGTH(path)-1] = '\0';
		if (mkdir(path, 0777) < 0) {
		}
		Handle = creat(Name, 0666);
	}
	FileError = Handle < 0;
	return Handle;
}

void ReadFile(int Handle, unsigned long Bytes, void *Ptr)
{
	unsigned long Count;
	Count = read(Handle, Ptr, Bytes);
	if (Bytes != Count) FileError = TRUE;   /* sammeln, siehe CloseFile */
}

void WriteFile(int Handle, unsigned long Bytes, void *Ptr)
{
	unsigned long Count;
	Count = write(Handle, Ptr, Bytes);
	if (Bytes != Count) FileError = TRUE;   /* sammeln, siehe CloseFile */
}

void FileSeek(int Handle, unsigned long pos)
{
	unsigned long ret;
	ret = lseek(Handle, pos, SEEK_SET);
	if (ret != pos) FileError = TRUE;       /* sammeln, siehe CloseFile */
}

void RenameFile(char *s, char *d)
{
	rename(s, d);
}

#define RandomCard(x, n) (Rand \
		= ((uint32_t)(Rand * 3141592621UL) + 1) % 0xFFFFFFUL) % n + x
unsigned Zufall(unsigned n)
{
	if (n == 0) return 0;
	return RandomCard(1,n);
}

void Error(char *fehlermeldung, int Mode) {
    /*
     * Mode decides what kind of thing this is. Kirchner's Error shows an
     * alert whose buttons depend on it and leaves the program only for a
     * Mode of 0 or less -- "[ ENDE ]" and "[ ENDE | WEITER ]". Mode 1, 2 and
     * 3 are "[ WEITER ]", "[ ABBRUCH | WEITER ]" and "[ ABBRUCH ]": the
     * player reads them and plays on
     * (vendor/SOURCE/HASCSIII/011195/HASCSSYS.I).
     *
     * This called ExitWorkstation(1) for all of them, so every dialog error
     * -- DialogFehler is Mode 3 -- ended the game.
     *
     * Where the original asks the player, this takes the ENDE branch: there
     * is nobody to ask, and a Mode <= 0 error is a file or memory failure
     * the engine cannot carry on past anyway.
     */
    /* The original suppresses the ALERT here; stderr is not the player's
       screen, and a headless run that says nothing about a failure is how a
       problem reaches a user. So the line is written either way, and only
       the alert -- which is to say the ending -- is suppressed. */
    ErrorAufrufe++;
    fprintf(stderr, "Error(mode=%d%s): %s\n", Mode,
            (Mode >= 0 && !ShowError) ? ", suppressed" : "", fehlermeldung);

    if (Mode >= 0 && !ShowError)
        return;                 /* keine Fehlermeldung */

    if (Mode > 0)
        return;                 /* an alert, not an ending */

    if (ErrorJmpActive) {
        /* Test hook: longjmp back so the test can verify Error was called */
        longjmp(ErrorJmpBuf, 1);
    }

    ExitWorkstation(1);
}

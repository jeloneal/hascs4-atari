#!/usr/bin/env python3
"""kern_holen.py – holt den SDL-freien Teil aus engine/System.c nach plattform/system_kern.c (Speicher, Cache, Dateien, Zufall, Fehler).
Nach jeder Übernahme neuer Quellen von HASCS IV erneut aufrufen; plattform/system_kern.c nie von Hand ändern."""
import os, re, sys
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); s = open(B + "/engine/System.c", "rb").read().decode("utf-8", "surrogateescape")
FUNKTIONEN = """SplitPath XConcatN XAssignN Allocate GetBuffer CacheNewGeneration GetCache FreeCache LRUCache NewCache Deallocate FileName FileLength open_ci OpenFile CloseFile DeleteFile
CreateFile ReadFile WriteFile FileSeek RenameFile Zufall Error""".split()
def funktion(n):
    m = re.search(rf"^(?:static )?[a-z][\w ]*[ *]{n}\([^;{{]*\)\s*\{{.*?^\}}\n", s, re.M | re.S)
    if not m: sys.exit(f"{n} nicht in System.c gefunden")
    return m[0]
kopf = """/* ERZEUGT von werkzeuge/kern_holen.py aus engine/System.c (HASCS IV, Lew Palm, GPL 3 oder neuer). Nicht von Hand ändern. */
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
"""
makros = "".join(re.search(rf"^#define {n}\(.*?(?<!\\)\n", s, re.M | re.S)[0] for n in ("RandomCard",)) + ""
t = kopf + "\n".join((makros if n == "Zufall" else "") + funktion(n) for n in FUNKTIONEN)
open(B + "/plattform/system_kern.c", "wb").write(t.encode("utf-8", "surrogateescape")); print("plattform/system_kern.c:", t.count("\n"), "Zeilen")

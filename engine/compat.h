#ifndef COMPAT_H
#define COMPAT_H

#include <ctype.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#define CAP(c) toupper(c)
/* Modula-2 HIGH(s) returns the last valid index of an open array parameter.
 * In C, arrays decay to pointers so sizeof(s)-1 doesn't work in functions.
 * This constant is safe as an upper bound because all string loops terminate
 * on NUL or control characters before reaching 1024. Prefer explicit buffer
 * sizes in new code. */
/* HIGH(s) in Modula-2 is the last valid index of the actual array. There is no
   way to recover that from a char* in C, so this port has always returned a
   fixed 1024 -- which is why every string helper had to be given the
   destination's real size instead. See DESTSIZE below and OPEN_ISSUES. */
#define HIGH(s) 1024

/* sizeof(a) for an array, and a compile error for a pointer.
   The string helpers write into their destination, so they have to know how
   large it really is; a pointer would silently hand them the size of the
   pointer. A 73-character game path once overflowed a 60-byte buffer this way
   and corrupted the buffer allocator's bookkeeping, and the crash surfaced
   screens later in an unrelated function. */
/* The bit-field must stay unnamed: when the check passes its width is 0, and
   a named zero-width bit-field is an error. A pointer makes the width -1,
   which is the error we want -- "negative width in bit-field" at the offending
   call site. */
#define DESTSIZE(a) \
	(sizeof(a) + 0 * sizeof(struct { \
		int : -!!(__builtin_types_compatible_p(__typeof__(a), \
				__typeof__(&(a)[0]))); }))

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

#define INSet(a,b) ((a) && strchr(b,a))
#define BITSET unsigned
#define LENGTH(s) strlen(s)

#ifndef ABS
#define ABS(x) ((x) < 0 ? -(x) : x)
#endif

typedef char ModeBuf[4000];
#define GetCookie(x, y) (y = 2)
#define EnterSupervisorMode(x) ((void)0)
#define LeaveSupervisorMode(x) ((void)0)
#define DIRSEPCHR '/'
#define DIRSEPSTR "/"

/* Wie viele Bytes ein Zeichen in einem Textpuffer der Engine belegen
   darf. Intern ist alles UTF-8; ein Zeichen der Atari-Codepage, aus
   der die alten Spiele kommen, braucht darin bis zu drei Bytes. */
#define Utf8ProZeichen 3

/* Wie lang ein Pfad sein darf, den die Engine sich merkt: die Pfadglobalen
   (PrgPath, MapPath, DiaPath, PlaPath, InsPath, SoundPath, IniFile,
   TextEditor) und die Pfade im Spielkatalog, jeweils mit dem Nullbyte.
   Sie fassten 129 Bytes, und mit --dir auf einen 142 Zeichen langen Pfad
   schnitt ActivateGame still ab (Editor-Befund 4, 2026-10-10). Was nicht
   hineinpasst, wird abgelehnt und gemeldet, nie gekuerzt: ein gekuerzter
   Pfad nennt ein anderes Verzeichnis. */
#define PfadLaenge 1024
/* Was aus einer Pfadglobalen und einem Dateinamen zusammengesetzt wird
   (MapPath + "MAP.001", PrgPath + "TOMB.SPR"). Ein Dateiname hat hoechstens
   NAME_MAX = 255 Bytes, also passt es immer -- ein Puffer dieser Groesse
   kann nicht abschneiden, und darum muss niemand pruefen, ob er es tat. */
#define DateiPfadLaenge (PfadLaenge + 256)
/* Eine Meldung, die einen solchen Pfad nennt. */
#define PfadMeldungLaenge (DateiPfadLaenge + 128)

#endif

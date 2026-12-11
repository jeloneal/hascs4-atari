/* Version -- welche Fassung von HASCS IV das ist (siehe Version.h) */
#include "Version.h"
/* Vom Makefile geschrieben, und nur, wenn sich die Version aendert --
   sonst baute jeder Lauf von make diese Datei neu. */
#include "build/version.h"

const char *HascsVersion(void)
{
	return HASCS4_VERSION;
}

/* Version -- welche Fassung von HASCS IV das ist */
#ifndef VERSION_H
#define VERSION_H

/* Kalenderversion aus git (tools/version.sh): "2026.10" genau auf einer
   Veroeffentlichung, "2026.10+38ed07e" danach, ein "*" mit
   ungespeicherten Aenderungen, "vorab+..." vor der ersten. Der Name der
   Engine ist "HASCS IV"; die Zahl steht bei --version, im Systemmenue und
   in state.txt, nicht zwischen den Namen der Credits. */
const char *HascsVersion(void);

#endif

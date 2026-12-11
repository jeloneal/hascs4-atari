/* Ersatz für zlib: Graphics.c braucht nur crc32 (plattform/ersatz.c). */
#ifndef ERSATZ_ZLIB_H
#define ERSATZ_ZLIB_H
typedef unsigned char Bytef;
typedef unsigned int uInt;
typedef unsigned long uLong;
#define Z_NULL 0
unsigned long crc32(unsigned long crc, const unsigned char *p, unsigned n);
#endif

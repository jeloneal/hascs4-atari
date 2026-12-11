#ifndef IMAGE_H
#define IMAGE_H

/*
   Version 1.00  22.5.92
           2.00  1.1.93   SaveImage
*/


extern unsigned CheckSum;

/* lÃ¤dt ein Bild im GEM Image Format und liefert Breite und HÃ¶he */
int LoadImageN(unsigned n, unsigned *w, unsigned *h);
/* Ob es Bild n des Dialogverzeichnisses gibt (PICTURE.NNN oder BILD.NNN,
   ohne Ruecksicht auf die Schreibung) -- fuer wer nur fragt: LoadImageN
   meldet ein fehlendes Bild als FEHLER. */
int BildVorhanden(unsigned n);

/* Load a GEM IMG file by path. Computes CheckSum as a side effect. */
int LoadImagePath(char *path);

/* Entpackt die Bilddaten eines GEM-IMG (ohne Kopf) nach dest. Die
   Testnaht zu dem, was LoadImageN und LoadImagePath tun: src hat srclen
   Bytes, dest fasst destsize. Liefert FALSE, wenn die Daten nicht
   aufgehen -- auch, wenn sie ueber einen der beiden Puffer hinaus
   wollten. Rechnet CheckSum mit. */
int ImageDecompress(const unsigned char *src, unsigned long srclen,
                    unsigned char *dest, unsigned long destsize,
                    unsigned patternLength, unsigned lineWidth,
                    unsigned lines);

/* Das Titelbild des aktiven Spiels nach TitelbildPunkte (Anzeige.h):
   HASCS.INT (HASCS I), HASCS_II.PIC oder .IMG (HASCS II), oder was die
   Konfiguration eines HASCS-III-Spiels mit B# nennt. 1, wenn eins da ist;
   sonst ist TitelbildDa 0. */
int TitelbildLaden(void);
/* Dasselbe fuer ein beliebiges Verzeichnis (mit / am Ende), nach
   ziel32000 (640x400, ein Bit je Punkt): die Vorschau der Spielwahl, ohne
   ein Spiel zu aktivieren. 1, wenn eins da ist. */
int TitelbildSuchen(const char *verzeichnis, unsigned char *ziel32000);

/* speichert das aktuelle Level als GEM Image Bild in eine Datei */
int SaveImage(char *Name);


#endif /* IMAGE_H */

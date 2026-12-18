/* Rumpf von SichtAllesSetzen, zweimal eingebunden von sicht.c (SICHT_NAME, SICHT_ERINNERT). */
static void SICHT_NAME(void)
{
	unsigned m = MaxSichtmal2 + 1, r = MaxSichtweite, x, y, k, yokAlle = 1;
	unsigned char xok[m], yok[m];        /* Spalte/Zeile: Feld ohne Wiederholung im Level */
#ifdef SICHT_ERINNERT
	unsigned char xin[m], yin[m];        /* im Level, auch als Wiederholung */
#endif
	int w = (int)LevelBreite + 1, h = (int)LevelHoehe + 1;
	int ox = LvlCyclic && NahtOffenX, oy = LvlCyclic && NahtOffenY;

	SichtAchsenNeu();
	if (!Umgezeichnet || UmgezeichnetM < m * m) {
		free(Umgezeichnet);
		Umgezeichnet = malloc((size_t)m * m * sizeof *Umgezeichnet);
		if (!Umgezeichnet) {
			Error("Kein Speicher für die gezeichneten Kacheln", 0);
			return;   /* Error geht nicht zurück; nur der Analyser halber */
		}
		UmgezeichnetM = m * m;
	}
	for (k = 0; k < m; k++) {
		int d = (int)k - (int)r;
		int wx = (int)Spieler.x + d, wy = (int)Spieler.y + d;
		unsigned fx = (ox && (d < -((w - 1) / 2) || d > w / 2))
		          | (ox || (wx >= 0 && wx <= (int)LevelBreite)) << 1;
		unsigned fy = (oy && (d < -((h - 1) / 2) || d > h / 2))
		          | (oy || (wy >= 0 && wy <= (int)LevelHoehe)) << 1;
		xok[k] = (fx & 3) == 2;   /* Bit 1: im Level, Bit 0: Wiederholung */
		yok[k] = (fy & 3) == 2;
		if (!yok[k]) yokAlle = 0;
#ifdef SICHT_ERINNERT
		xin[k] = fx >> 1; yin[k] = fy >> 1;
#endif
	}
	k = 0;                        /* Zaehler fuer die gemerkten Kacheln */
	for (x = 0; x < m; x++) {
		LevelTyp *spalte = SichtBereich[x];
		unsigned *alt = OldScreen[x];
		unsigned xo = xok[x];
		unsigned okx = xo && yokAlle;   /* Spalte und alle Zeilen im Level */
		unsigned xl = SichtAx[x], xwelt = xo && xl < CapBreite;
		for (y = 0; y < m; y++) {
			if (x == r && y == r) {
				SetNewSprite(x, y);
				continue;
			}
			/* nicht Wiederholung, im Level. okx steht fast immer
			   (zyklische Level laufen immer um, und in der
			   Levelmitte liegt jede Zeile im Level): dann bleibt
			   je Kachel nur ein Test auf okx, und der Lastzugriff
			   auf yok[] entfaellt. Die Nummern stehen in zwei
			   Zweigen: der heiße (unbekannt) vergleicht 513
			   direkt gegen OldScreen, ohne es in ein Register zu
			   laden. */
			if ((okx || (xo && yok[y])) && (LevelBekannt & spalte[y].Spezial)) {
				unsigned yl = SichtAy[y], mo;
				unsigned nr;
				BITSET s = spalte[y].Spezial;
				nr = spalte[y].Feld;
				if (LevelGegenstand & s) {
					nr = GegenSpriteNummer(&Gegenstand[FindGegenstand(xl, yl)]);
				}
				if ((LevelMonster & s) && (mo = FindMonster(xl, yl))) {
					if (MonsterUnsichtbar & ~Monster[mo].Spezial) {
						nr = 256 + Monster[mo].Typ;
					}
				}
				if (xwelt && yl < CapHoehe) {
					/* Der Kopien-Eintrag traegt das Kartenbit vom
					   Level-Stand vor dem Strahlen; das Strahlen
					   setzt nur andere Bits (Spieler, Bekannt),
					   also sagt Bit 5 hier dasselbe wie Level.
					   Hat das Level das Bit schon, entfaellt
					   das Schreiben. */
					if (!(spalte[y].Spezial & LevelKarte)) {
						Level[xl][yl].Spezial |= LevelKarte;
					}
				}
#ifndef __MINT__
				SichtNummerPruefen(x, y, nr);
#endif
				if (nr != alt[y]) {
					Umgezeichnet[k++] = (unsigned short)((x << 8) | y);
					alt[y] = nr;
				}
#ifdef SICHT_ERINNERT
			} else if (xin[x] && yin[y] && xl < CapBreite && SichtAy[y] < CapHoehe
			 && (LevelKarte & Level[xl][SichtAy[y]].Spezial)) {
				/* Bekannt, aber nicht zu sehen: das Gelaende gedaempft, wie SceneCels mit
				   SichtErinnert -- ohne Gegenstaende und Monster. */
				unsigned nr = ErinnertBild + Level[xl][SichtAy[y]].Feld;
#ifndef __MINT__
				SichtNummerPruefen(x, y, nr);
#endif
				if (nr != alt[y]) {
					Umgezeichnet[k++] = (unsigned short)((x << 8) | y);
					alt[y] = nr;
				}
#endif
			} else {
#ifndef __MINT__
				SichtNummerPruefen(x, y, 513);
#endif
				if (alt[y] != 513) {
					Umgezeichnet[k++] = (unsigned short)((x << 8) | y);
					alt[y] = 513;
				}
			}
		}
	}
	/* Erst wenn alle Nummern stehen: die aufgeschobenen Aufrufe von
	   UmgedrehtLoeschen je geaenderter Kachel. BildGeaendert einmal
	   am Schluss: es setzt nur die Schmutzig-Marker, und die sagen
	   dasselbe Bild, ob zwanzigmal oder einmal. */
	if (k) {
		unsigned short *uz = Umgezeichnet;
		for (x = 0; x < k; x++) {
			unsigned v = uz[x];
			SichtUmgedrehtWeg(v >> 8, v & 255);
		}
		BildGeaendert();
	}
}

/* Schnelle Fassungen der zwei Kopierroutinen aus Graphics.c. Diese Datei wird ans Ende von Graphics.c angehängt und sieht daher alles, was dort
   static ist. Die langsamen Originale heißen LeinwandKopierenAlt und ScrollUpAlt.

   Geometrie, die der schnelle Weg ausnutzt (altes Schirm-Koordinaten):
   - Eine Leinwand L deckt die Worte [ox, ox+b) je Zeile [16*oy, 16*(oy+h))
     und damit die Bytes [2*ox, 2*ox+2*b) und die Textzellen [2*ox, 2*ox+2*b)
     -- Bytes und Zellen haben dieselbe Spaltengrenze wie die Worte.
   - text, umgedreht und kachel liegen spaltenweise: Index = Spalte * h +
     Zeile. Ein Lauf fester Spalte ueber aufeinanderfolgende Zeilen ist
     daher im Speicher zusammenhaengend.
   - fuer Byte (bx, py) mit py >= 0 gilt: die Zellenpruefung von
     QuelleFuer (Zelle (bx, py/16)) ist aquivalent mit der Pixelpruefung
     von LwByte; untergeht beides, liesse die alte Fassung 0. */

/* Lies Zeile py der Bytes [bx0, bx0+w) nach z: von L, wo L die Zelle
   traegt, sonst vom Schirm, sonst 0. srow/lrow zeigen auf die Zeilen
   (oder sind NULL, wo sie nicht liegt); der Zeiger wird hochgezaehlt,
   nicht pro Zeile neu multipliziert. */
static void LKNLiesZeile(LeinwandTyp *L, unsigned char *z, int w, int bx0,
                         const unsigned char *srow, const unsigned char *lrow)
{
	int bx1 = bx0 + w;
	int a, b;

	if (!srow) {
		memset(z, 0, (size_t)w);
		return;
	}
	/* Der Schirm traegt die Zeile; was er nicht deckt, bleibt 0. */
	a = bx0 < 0 ? 0 : bx0;
	b = bx1 > (int)(Schirm.b * 2) ? (int)(Schirm.b * 2) : bx1;
	if (a > bx0) memset(z, 0, (size_t)(a - bx0));
	if (bx1 > b) memset(z + (size_t)(b - bx0), 0, (size_t)(bx1 - b));
	if (b > a)
		memcpy(z + (size_t)(a - bx0), srow + a, (size_t)(b - a));
	/* L deckt, wo sie liegt, und das ist immer eine Teilmenge des Schirms.
	   fuer den Schirm selbst ist der Teil oben schon erledigt. */
	if (lrow) {
		a = bx0 > (int)(L->ox * 2) ? bx0 : (int)(L->ox * 2);
		b = bx1 > (int)(L->ox * 2 + L->b * 2) ? (int)(L->ox * 2 + L->b * 2) : bx1;
		if (b > a)
			memcpy(z + (size_t)(a - bx0), lrow + (unsigned)(a - (int)(L->ox * 2)),
			       (size_t)(b - a));
	}
}

/* Schreib die Bytes [bx0, bx0+w) aus z in L, nur wo L liegt. drow zeigt
   auf den Zeilenanfang in L. */
static void LKNSchreibZeile(LeinwandTyp *L, const unsigned char *z, int w,
                            int bx0, unsigned char *drow)
{
	int bx1 = bx0 + w;
	int lx0 = (int)L->ox * 2, lx1 = lx0 + (int)L->b * 2;
	int a = bx0 > lx0 ? bx0 : lx0;
	int b = bx1 < lx1 ? bx1 : lx1;

	if (b <= a) return;
	memcpy(drow + (unsigned)(a - lx0), z + (size_t)(a - bx0), (size_t)(b - a));
}

/* Die Zellen [zx, zx+zw) x [zy, zy+zh) in L auf 0 setzen (TextMapLoeschen). */
static void LKNTextReinigen(LeinwandTyp *L, int zx, int zy, int zw, int zh)
{
	int cx, x1, y1, a, b;
	if (zx < 0) zx = 0;
	if (zy < 0) zy = 0;
	y1 = zy + zh; if (y1 > TextRasterHoehe) y1 = TextRasterHoehe;
	x1 = zx + zw; if (x1 > TextRasterBreite) x1 = TextRasterBreite;
	for (cx = zx; cx < x1; cx++) {
		int lx = cx - (int)L->ox * ZeichenJeKachelX;
		unsigned *t;
		unsigned char *u;
		int n;
		if (lx < 0 || lx >= (int)LeinwandZellenX(L)) continue;
		a = zy > (int)L->oy ? zy : (int)L->oy;
		b = y1 < (int)(L->oy + L->h) ? y1 : (int)(L->oy + L->h);
		if (b <= a) continue;
		/* Direkt loeschen: meist eine Zelle, und der libc-Aufruf
		   kostet hier mehr als das Loeschen selbst. */
		n = b - a;
		t = &L->text[(unsigned)lx * L->h + (unsigned)(a - (int)L->oy)];
		u = &L->umgedreht[(unsigned)lx * L->h + (unsigned)(a - (int)L->oy)];
		while (n--) { *t++ = 0; *u++ = 0; }
	}
}

static unsigned LKNTextTmp[TextRasterBreite * TextRasterHoehe];
static unsigned char LKNTextTmpU[TextRasterBreite * TextRasterHoehe];
/* Fuer Zeilen bis 81 Bytes (Bild bis 640 Pixel) und 400 Zeilen. */
static unsigned char LKNPuffer[81 * 401];

/* TextEbeneKopieren fuer ausgerichtete Rechtecke (sx, sy, dx, dy, width,
   height durch 8 bzw. 16 teilbar); sonst wird im Aufrufer gereinigt.
   Ueberdeckende Quelle und Ziel: erst alles in den Zwischenspeicher lesen,
   dann schreiben. Beruehren sie sich nicht, wird direkt geschrieben --
   das spart ein halbes Dutzend Aufrufe pro Spalte. */
static void LKNTextKopieren(LeinwandTyp *L, int sx, int sy, int w, int h,
                            int dx, int dy)
{
	int zw = w / ZeichenBreite, zh = h / ZeichenHoehe;
	int sxz = sx / ZeichenBreite, syz = sy / ZeichenHoehe;
	int dxz = dx / ZeichenBreite, dyz = dy / ZeichenHoehe;
	int lx0 = (int)L->ox * ZeichenJeKachelX, lx1 = lx0 + (int)LeinwandZellenX(L);
	int ly0 = (int)L->oy * ZeichenJeKachelY, ly1 = ly0 + (int)LeinwandZellenY(L);
	int i, j;

	if (zw > TextRasterBreite) zw = TextRasterBreite;
	if (zh > TextRasterHoehe) zh = TextRasterHoehe;
	if (zw <= 0 || zh <= 0) return;
	if (sxz + zw <= dxz || dxz + zw <= sxz
	 || syz + zh <= dyz || dyz + zh <= syz) {
		/* Kein Ueberdecken: je Zielspalte in L den Lauf schreiben und
		   die Quellzelle aus L oder dem Schirm holen. Die Spaltenbasen
		   wachsen linear mit der Spalte -- nur einmal multiplizieren. */
		size_t sk = (size_t)(sxz - lx0) * L->h;
		size_t sk2 = (size_t)sxz * TextRasterHoehe;
		size_t dk = (size_t)(dxz - lx0) * L->h;
		for (i = 0; i < zw; i++, sk += L->h, sk2 += TextRasterHoehe,
		     dk += L->h) {
			int qx = sxz + i, dqx = dxz + i, da, db;
			int sinL = qx >= lx0 && qx < lx1;
			if (dqx < lx0 || dqx >= lx1) continue;
			da = dyz > ly0 ? dyz : ly0;
			db = dyz + zh < ly1 ? dyz + zh : ly1;
			for (j = da; j < db; j++) {
				int qy = syz + (j - dyz);
				unsigned val = 0;
				unsigned char valu = 0;
				if (sinL && qy >= ly0 && qy < ly1) {
					val = L->text[sk + (unsigned)(qy - ly0)];
					valu = L->umgedreht[sk + (unsigned)(qy - ly0)];
				} else if ((unsigned)qx < TextRasterBreite
					   && (unsigned)qy < TextRasterHoehe) {
					val = Schirm.text[sk2 + qy];
					valu = Schirm.umgedreht[sk2 + qy];
				}
				L->text[dk + (unsigned)(j - ly0)] = val;
				L->umgedreht[dk + (unsigned)(j - ly0)] = valu;
			}
		}
		return;
	}
	/* Ueberdeckend: erst die ganze Quelle fassen, dann schreiben. */
	{
		int ganzInL = sxz >= lx0 && sxz + zw <= lx1
		          && syz >= ly0 && syz + zh <= ly1;
		for (i = 0; i < zw; i++) {
			int qx = sxz + i, a, b;
			unsigned *t = &LKNTextTmp[(size_t)i * TextRasterHoehe];
			unsigned char *u = &LKNTextTmpU[(size_t)i * TextRasterHoehe];
			if (ganzInL) {
				memcpy(t, &L->text[(size_t)(qx - lx0) * L->h
					       + (unsigned)(syz - ly0)],
				       (size_t)zh * sizeof *t);
				memcpy(u, &L->umgedreht[(size_t)(qx - lx0) * L->h
					       + (unsigned)(syz - ly0)],
				       (size_t)zh);
				continue;
			}
			memset(t, 0, (size_t)zh * sizeof *t);
			memset(u, 0, (size_t)zh);
			if (qx >= 0 && qx < TextRasterBreite) {
				a = syz < 0 ? 0 : syz;
				b = syz + zh < TextRasterHoehe ? syz + zh
				    : TextRasterHoehe;
				if (b > a) {
					memcpy(t + (a - syz),
					       &Schirm.text[(size_t)qx * TextRasterHoehe + a],
					       (size_t)(b - a) * sizeof *t);
					memcpy(u + (a - syz),
					       &Schirm.umgedreht[(size_t)qx * TextRasterHoehe + a],
					       (size_t)(b - a));
				}
			}
			if (qx >= lx0 && qx < lx1) {
				a = syz > ly0 ? syz : ly0;
				b = syz + zh < ly1 ? syz + zh : ly1;
				if (b > a) {
					memcpy(t + (a - syz),
					       &L->text[(size_t)(qx - lx0) * L->h
			            		           + (unsigned)(a - ly0)],
					       (size_t)(b - a) * sizeof *t);
					memcpy(u + (a - syz),
					       &L->umgedreht[(size_t)(qx - lx0) * L->h
			            		           + (unsigned)(a - ly0)],
					       (size_t)(b - a));
				}
			}
		}
	}
	for (i = 0; i < zw; i++) {
		int qx = dxz + i, a, b;
		if (qx < lx0 || qx >= lx1) continue;
		a = dyz > ly0 ? dyz : ly0;
		b = dyz + zh < ly1 ? dyz + zh : ly1;
		if (b <= a) continue;
		memcpy(&L->text[(size_t)(qx - lx0) * L->h + (unsigned)(a - ly0)],
		       &LKNTextTmp[(size_t)i * TextRasterHoehe + (a - dyz)],
		       (size_t)(b - a) * sizeof *L->text);
		memcpy(&L->umgedreht[(size_t)(qx - lx0) * L->h + (unsigned)(a - ly0)],
		       &LKNTextTmpU[(size_t)i * TextRasterHoehe + (a - dyz)],
		       (size_t)(b - a));
	}
}
/* KachelnUngueltigPixel ohne den Aufruf pro Kachel. Die Kacheln liegen
   spaltenweise, also laeuft je Spalte ein zusammenhaengender Lauf. */
static void LKNKachelnUngueltig(LeinwandTyp *L, int x, int y, int w, int h)
{
	int tx, ty, tx2, ty2;
	if (w <= 0 || h <= 0) return;
	tx = x / KachelKante; ty = y / KachelKante;
	tx2 = (x + w - 1) / KachelKante; ty2 = (y + h - 1) / KachelKante;
	if (tx < 0) tx = 0;
	if (ty < 0) ty = 0;
	if (ty2 >= RasterHoehe) ty2 = RasterHoehe - 1;
	if (tx2 >= RasterBreite) tx2 = RasterBreite - 1;
	for (; tx <= tx2; tx++) {
		int a = ty > (int)L->oy ? ty : (int)L->oy;
		int b = ty2 + 1 < (int)(L->oy + L->h) ? ty2 + 1 : (int)(L->oy + L->h);
		TileInfo *k;
		if (tx < (int)L->ox || tx >= (int)(L->ox + L->b)) continue;
		if (b <= a) continue;
		k = &L->kachel[(size_t)(tx - (int)L->ox) * L->h + (unsigned)(a - (int)L->oy)];
		for (; a < b; a++, k++) { k->bank = -1; k->index = 0; }
	}
}

void LeinwandKopieren(const unsigned char *quelle, int qpitch,
                      int sx, int sy, int width, int height, int dx, int dy)
{
	int sb = sx / 8, db = dx / 8;
	int sw = (width + sx % 8 + 7) / 8, dw = (width + dx % 8 + 7) / 8;
	int w = sw < dw ? sw : dw;
	unsigned char *zeile;
	LeinwandTyp *ziele[2];
	int n = 0, k, row;

	if (width <= 0 || height <= 0 || w <= 0) return;
	Ziel(dx / KachelKante, dy / KachelKante, (dx + width - 1) / KachelKante,
	     (dy + height - 1) / KachelKante);
	/* Der Zwischenspeicher wird nie verschachtelt gebraucht; statisch
	   spart den malloc-Aufruf, der auf dem TT zaehlt. */
	if ((size_t)w * (size_t)height <= sizeof LKNPuffer) zeile = LKNPuffer;
	else {
		zeile = malloc((size_t)w * (size_t)height);
		if (!zeile) return;
	}
	if (FensterLwOffen) ziele[n++] = &FensterLw;
	ziele[n++] = &Schirm;
	for (k = 0; k < n; k++) {
		LeinwandTyp *L = ziele[k];
		int ly0 = (int)L->oy * KachelKante;
		int ly1 = ly0 + (int)L->h * KachelKante;
		unsigned char *zp = zeile;
		int py;
		const unsigned char *srow, *lrow;
		unsigned char *drow;

		/* Erst die ganze Flaeche lesen, dann schreiben -- Deckung ist
		   erlaubt. Die Zeilenzeiger werden hochgezaehlt statt pro Zeile
		   neu multipliziert: auf dem 68030 ohne Hardware-Multiplikator
		   kostet jedes 32-Bit-Mal eine Routine. */
		if (quelle) {
			if (qpitch == w)
				memcpy(zp, quelle + (size_t)sy * qpitch + sb,
				       (size_t)w * (size_t)height);
			else {
				const unsigned char *qp =
				    quelle + (size_t)sy * qpitch + sb;
				for (row = 0; row < height; row++) {
					memcpy(zp, qp, (size_t)w);
					zp += w;
					qp += qpitch;
				}
			}
		} else {
			py = sy;
			srow = py >= 0 && py < (int)(Schirm.h * KachelKante)
			     ? (const unsigned char *)Schirm.pix
			       + (size_t)py * (Schirm.b * 2)
			     : NULL;
			lrow = L != &Schirm && py >= ly0 && py < ly1
			     ? (const unsigned char *)L->pix
			       + (size_t)(py - ly0) * (L->b * 2)
			     : NULL;
			for (row = 0; row < height; row++) {
				LKNLiesZeile(L, zp, w, sb, srow, lrow);
				zp += w;
				py++;
				if (py >= 0 && py < (int)(Schirm.h * KachelKante)) {
					if (srow) srow += Schirm.b * 2;
					else srow = (const unsigned char *)Schirm.pix
					       + (size_t)py * (Schirm.b * 2);
				} else srow = NULL;
				if (L != &Schirm) {
					if (py >= ly0 && py < ly1) {
						if (lrow) lrow += L->b * 2;
						else lrow = (const unsigned char *)L->pix
						       + (size_t)(py - ly0) * (L->b * 2);
					} else lrow = NULL;
				}
			}
		}
		zp = zeile;
		py = dy;
		drow = py >= ly0 && py < ly1
		     ? (unsigned char *)L->pix + (size_t)(py - ly0) * (L->b * 2)
		     : NULL;
		for (row = 0; row < height; row++) {
			if (drow) LKNSchreibZeile(L, zp, w, db, drow);
			zp += w;
			py++;
			if (py >= ly0 && py < ly1) {
				if (drow) drow += L->b * 2;
				else drow = (unsigned char *)L->pix
				       + (size_t)(py - ly0) * (L->b * 2);
			} else drow = NULL;
		}
		/* Die Textebene bewegt sich mit: was Copy() verschiebt,
		   verschiebt auch den Text, der dort gesetzt wurde. Ein Bild
		   uebermalt ihn -- dort bleibt in der Ebene nichts stehen. */
		if (quelle
		 || (sx % ZeichenBreite) || (dx % ZeichenBreite)
		 || (width % ZeichenBreite) || (sy % ZeichenHoehe)
		 || (dy % ZeichenHoehe) || (height % ZeichenHoehe)) {
			int zx = dx / ZeichenBreite, zy = dy / ZeichenHoehe;
			int zx2 = (dx + width + ZeichenBreite - 1) / ZeichenBreite;
			int zy2 = (dy + height + ZeichenHoehe - 1) / ZeichenHoehe;
			if (zx < 0) zx = 0;
			if (zy < 0) zy = 0;
			if (zx2 > zx && zy2 > zy)
				LKNTextReinigen(L, zx, zy, zx2 - zx, zy2 - zy);
		} else {
			LKNTextKopieren(L, sx, sy, width, height, dx, dy);
		}
		LKNKachelnUngueltig(L, dx, dy, width, height);
	}
	if (zeile != LKNPuffer) free(zeile);
}

void ScrollUp(unsigned x, unsigned y, unsigned w, unsigned h)
{
	assert(x<RasterBreite && y < RasterHoehe
	    && x+w<=RasterBreite && y+h <=RasterHoehe);
	Ziel((int)x, (int)y, (int)(x + w - 1), (int)(y + h - 1));
	JEDE_LEINWAND(L) {
		int ox = (int)L->ox, oy = (int)L->oy;
		int ob = (int)L->b, oh = (int)L->h;
		int cx0 = (int)x > ox ? (int)x : ox;          /* Wortlauf in L */
		int cx1 = (int)(x + w) < ox + ob ? (int)(x + w) : ox + ob;
		int cy0, cy1, cx, k, j;

		/* h - 1 Zeilen hochschieben, die unterste loeschen. Band fuer
		   Band: Zielzeile (y+k) liegt in L, wenn y+k in Ls Zellzeilen
		   liegt; die Quelle (y+k+1) ebenso, sonst der Schirm. */
		for (k = 0; k < (int)h; k++) {
			int zk = (int)(y + k);               /* Ziel-Zellzeile */
			unsigned char *dst;
			if (zk < oy || zk >= oy + oh || cx1 <= cx0) continue;
			dst = (unsigned char *)&L->pix[(size_t)((zk - oy) * KachelKante) * ob
			                            + (unsigned)(cx0 - ox)];
			if (k + 1 == h) {
				for (j = 0; j < KachelKante; j++)
					memset(dst + (size_t)j * ob * 2, 0,
					       (size_t)(cx1 - cx0) * 2);
			} else {
				int qk = zk + 1;                   /* Quelle-Zellzeile */
				const unsigned char *src;
				if (qk >= oy && qk < oy + oh) {
					src = (const unsigned char *)&L->pix
					      [(size_t)((qk - oy) * KachelKante) * ob
					       + (unsigned)(cx0 - ox)];
					for (j = 0; j < KachelKante; j++)
						memcpy(dst + (size_t)j * ob * 2,
						       src + (size_t)j * ob * 2,
						       (size_t)(cx1 - cx0) * 2);
				} else {
					src = (const unsigned char *)&Schirm.pix
					      [(size_t)qk * KachelKante * Schirm.b + cx0];
					for (j = 0; j < KachelKante; j++)
						memcpy(dst + (size_t)j * ob * 2,
						       src + (size_t)j * Schirm.b * 2,
						       (size_t)(cx1 - cx0) * 2);
				}
			}
		}
		/* Die Textebene genauso hochschieben. x und w zaehlen Kacheln
		   zu sechzehn Pixeln, die Ebene Zellen zu acht -- daher das
		   Doppelte. Spaltenweise: je Spalte ein Lauf, Quelle ist die
		   naechste Zeile -- in L per memmove, darueber vom Schirm. */
		{
			int zx = (int)(ZeichenJeKachelX * x);
			int zw = (int)(ZeichenJeKachelX * w);
			cy0 = (int)y;
			cy1 = (int)y + (int)h - 1 < TextRasterHoehe - 1
			    ? (int)y + (int)h - 1 : TextRasterHoehe - 1;
			for (cx = zx > (int)L->ox * ZeichenJeKachelX ? zx : (int)L->ox * ZeichenJeKachelX;
			     cx < (zx + zw < TextRasterBreite ? zx + zw : TextRasterBreite); cx++) {
				int lx = cx - (int)L->ox * ZeichenJeKachelX;
				int a, b, split;
				unsigned *td, *ts;
				unsigned char *ud, *us;
				if (lx < 0 || lx >= (int)LeinwandZellenX(L)) continue;
				a = cy0 > oy ? cy0 : oy;
				b = cy1 < oy + oh ? cy1 : oy + oh;
				if (b <= a) continue;
				split = b < oy + oh - 1 ? b : oy + oh - 1;
				td = &L->text[(size_t)lx * L->h + (unsigned)(a - oy)];
				ud = &L->umgedreht[(size_t)lx * L->h + (unsigned)(a - oy)];
				if (split > a) {
					memmove(td, td + 1, (size_t)(split - a) * sizeof *td);
					memmove(ud, ud + 1, (size_t)(split - a));
				}
				if (b > split) {
					/* Quellezeilen split+1 .. b, alle aus dem Schirm */
					ts = &Schirm.text[(size_t)cx * TextRasterHoehe + split + 1];
					us = &Schirm.umgedreht[(size_t)cx * TextRasterHoehe + split + 1];
					memcpy(td + (split - a), ts, (size_t)(b - split) * sizeof *ts);
					memcpy(ud + (split - a), us, (size_t)(b - split));
				}
			}
			if ((int)y + (int)h - 1 < TextRasterHoehe) {
				int zy = (int)y + (int)h - 1;
				if (zy >= oy && zy < oy + oh) {
					int a = zx > (int)L->ox * ZeichenJeKachelX
					      ? zx : (int)L->ox * ZeichenJeKachelX;
					int b = zx + zw;
					if (b > TextRasterBreite) b = TextRasterBreite;
					if (b > (int)(L->ox + L->b) * ZeichenJeKachelX)
						b = (int)(L->ox + L->b) * ZeichenJeKachelX;
					for (; a < b; a++) {
						unsigned i = (unsigned)(a - (int)L->ox * ZeichenJeKachelX)
						              * L->h + (unsigned)(zy - oy);
						L->text[i] = 0;
						L->umgedreht[i] = 0;
					}
				}
			}
		}
		for (k = (int)x; k < (int)(x + w); k++) {
			int a = (int)y > oy ? (int)y : oy;
			int b = (int)(y + h) < oy + oh ? (int)(y + h) : oy + oh;
			TileInfo *t;
			if (k < ox || k >= ox + ob || b <= a) continue;
			t = &L->kachel[(size_t)(k - ox) * L->h + (unsigned)(a - oy)];
			for (j = 0; a + (int)j < b; j++) { t->bank = -1; t->index = 0; t++; }
		}
	}
	Schmutzig(x, y, x + w - 1, y + h - 1);
}

/* Eine Textzeile ab Zelle (x, y) ins offene Fenster, dasselbe Ergebnis wie SetMonoChar für jedes Zeichen (patches/27). Nur wenn die
   ganze Zeile im Fenster liegt, kein Rückschritt darin vorkommt und der alte Schirm nicht mitgeschrieben wird; sonst 0 und nichts getan.
   Die Zeichen des eingebauten Satzes kommen direkt aus GegenSprite: je Zeile ein Wort, hohes Byte das gerade Zeichen. */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define ZSATZ(ch) ((const unsigned char *)&GegenSprite[(ch) >> 1][0] + ((ch) & 1))
#else
#define ZSATZ(ch) ((const unsigned char *)&GegenSprite[(ch) >> 1][0] + (((ch) & 1) ^ 1))
#endif
int TextZeileSchnell(unsigned x, unsigned y, const char *s, unsigned maxx, unsigned *ende)
{
	LeinwandTyp *L = &FensterLw;
	unsigned n = 0, h, pitch, lx, i, x0 = x; const char *p; unsigned char *ziel;
	if (SetChar != SetMonoChar || !FensterLwOffen || AltschirmBeschreiben || NeueGrafik) return 0;
	for (p = s; *p; n++) { size_t l; if (*p == '\010') return 0; if ((unsigned char)*p < 0x80) p++; else { Utf8Codepoint(p, &l); p += l; } }
	if (x + n > maxx || x + n > TextRasterBreite || p - s > 1024) return 0;
	if (n == 0) return 1;
	if (y < L->oy || y >= L->oy + L->h || x < L->ox * 2 || x + n > (L->ox + L->b) * 2) return 0;
	lx = x - L->ox * 2; pitch = L->b * 2;
	i = lx * L->h + (y - L->oy);
	ziel = (unsigned char *)L->pix + (unsigned long)(y - L->oy) * 16 * pitch + lx;
	for (p = s; *p; x++, ziel++, i += L->h) {
		unsigned cp, ch; const unsigned char *g; unsigned char *b = ziel;
		if ((unsigned char)*p < 0x80) ch = cp = (unsigned char)*p++;
		else { size_t l; cp = Utf8Codepoint(p, &l); p += l; ch = AtariByteFor(cp); if (ch == 0) ch = '?'; }
		L->text[i] = cp; L->umgedreht[i] = 0;
		g = ZSATZ(ch);
		for (h = 0; h < 4; h++, g += 8) {
			*b = g[0]; b += pitch; *b = g[2]; b += pitch; *b = g[4]; b += pitch; *b = g[6]; b += pitch;
		}
	}
	for (h = x0 / 2; h <= (x - 1) / 2; h++) { TileInfo *k = &L->kachel[(h - L->ox) * L->h + (y - L->oy)]; k->bank = -1; k->index = 0; }
	Schmutzig(x0 / 2, y, (x - 1) / 2, y);
	*ende = x;
	return 1;
}

/* Ein Rechteck aus Kacheln mit einem Bild füllen, wie SetMonoSprite je Kachel (patches/27): nur ganz im offenen Fenster, sonst 0. */
int FlaecheSchnell(int x0, int y0, int x1, int y1, SpriteType *sprite)
{
	LeinwandTyp *L = &FensterLw; int x, y, j, b, hoehe; TileInfo t;
	if (SetSprite != SetMonoSprite || !FensterLwOffen || AltschirmBeschreiben) return 0;
	if (x0 > x1 || y0 > y1) return 0;
	if (x0 < (int)L->ox || y0 < (int)L->oy || x1 >= (int)(L->ox + L->b) || y1 >= (int)(L->oy + L->h)) return 0;
	b = x1 - x0 + 1; hoehe = y1 - y0 + 1; t = KachelVon(sprite);
	{
		uint16_t *w = &L->pix[(unsigned long)(y0 - (int)L->oy) * 16 * L->b + (unsigned)(x0 - (int)L->ox)];
		for (y = 0; y < hoehe; y++)
			for (j = 0; j < 16; j++, w += L->b) {
				uint16_t v = htons((*sprite)[j]);
				if (v == 0) memset(w, 0, (size_t)b * 2);
				else for (x = 0; x < b; x++) w[x] = v;
			}
	}
	for (x = x0 - (int)L->ox; x <= x1 - (int)L->ox; x++) {
		unsigned a = (unsigned)x * L->h + (unsigned)(y0 - (int)L->oy), z = (unsigned)x * 2 * L->h + (unsigned)(y0 - (int)L->oy);
		for (j = 0; j < hoehe; j++) L->kachel[a + j] = t;
		for (j = 0; j < hoehe; j++) { L->text[z + j] = 0; L->text[z + L->h + j] = 0; L->umgedreht[z + j] = 0; L->umgedreht[z + L->h + j] = 0; }
	}
	Schmutzig((unsigned)x0, (unsigned)y0, (unsigned)x1, (unsigned)y1);
	return 1;
}

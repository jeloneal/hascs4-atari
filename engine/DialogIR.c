/* DialogIR — the form both dialog systems are translated into. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "DialogIR.h"

/* --- growable arrays --------------------------------------------------- */

/* One helper rather than six hand-written grow loops. Returns 0 when the
   allocation fails, and the caller is expected to notice -- every builder
   below reports its failure by leaving the count where it was.
   Each array needs its OWN capacity: two arrays sharing one means the second
   GROW sees the capacity the first just raised, decides it has room, and
   hands back a pointer that was never allocated. */
static int grow(void **items, unsigned *cap, unsigned need, size_t itemsize)
{
	unsigned want;
	void *bigger;
	if (need <= *cap) return 1;
	want = *cap ? *cap : 16;
	while (want < need) want *= 2;
	bigger = realloc(*items, (size_t)want * itemsize);
	if (!bigger) return 0;
	*items = bigger;
	*cap = want;
	return 1;
}

#define GROW(field, capfield, need) \
	grow((void **)&p->field, &p->capfield, (need), sizeof *p->field)

/* --- lifecycle --------------------------------------------------------- */

DialogProgram *IRNew(void)
{
	return calloc(1, sizeof(DialogProgram));
}

void IRFree(DialogProgram *p)
{
	if (!p) return;
	free(p->code);
	free(p->strings);
	free(p->stringOff);
	free(p->kwWords);
	free(p->kwStart);
	free(p->kwCount);
	free(p->blockNumber);
	free(p->blockIndex);
	free(p);
}

/* --- builders ---------------------------------------------------------- */

unsigned IRAddString(DialogProgram *p, const char *s)
{
	unsigned len = (unsigned)strlen(s);
	if (!GROW(strings, capstrings, p->nstrings + len + 1)) return 0;
	if (!GROW(stringOff, capstringOff, p->nstringOff + 1)) return 0;
	p->stringOff[p->nstringOff] = p->nstrings;
	memcpy(p->strings + p->nstrings, s, len + 1);
	p->nstrings += len + 1;
	return p->nstringOff++;
}

const char *IRString(const DialogProgram *p, unsigned id)
{
	if (!p || id >= p->nstringOff) return "";
	return p->strings + p->stringOff[id];
}

unsigned IRAddKeywordSet(DialogProgram *p, const unsigned *stringIds, unsigned n)
{
	unsigned i;
	if (!GROW(kwWords, capkwWords, p->nkwWords + n)) return 0;
	if (!GROW(kwStart, capkwStart, p->nkw + 1)) return 0;
	if (!GROW(kwCount, capkwCount, p->nkw + 1)) return 0;
	p->kwStart[p->nkw] = p->nkwWords;
	p->kwCount[p->nkw] = n;
	for (i = 0; i < n; i++)
		p->kwWords[p->nkwWords + i] = stringIds[i];
	p->nkwWords += n;
	return p->nkw++;
}

unsigned IRKeywordCount(const DialogProgram *p, unsigned set)
{
	if (!p || set >= p->nkw) return 0;
	return p->kwCount[set];
}

const char *IRKeyword(const DialogProgram *p, unsigned set, unsigned i)
{
	if (!p || set >= p->nkw || i >= p->kwCount[set]) return "";
	return IRString(p, p->kwWords[p->kwStart[set] + i]);
}

unsigned IREmit(DialogProgram *p, IROp op, unsigned a, unsigned b, unsigned c)
{
	IRInstr *in;
	/* An operand is 16 bits. Nothing in the corpus comes close -- the
	   largest translated dialog is a few hundred instructions -- but a
	   silent truncation here would be a jump to the wrong place, so say
	   so rather than wrap. */
	if (a > 0xFFFFu || b > 0xFFFFu || c > 0xFFFFu) {
		p->overflowed = 1;
		return p->ncode;
	}
	if (!GROW(code, capcode, p->ncode + 1)) return p->ncode;
	in = &p->code[p->ncode];
	in->op = (uint8_t)op;
	in->flags = 0;
	in->a = (uint16_t)a;
	in->b = (uint16_t)b;
	in->c = (uint16_t)c;
	return p->ncode++;
}

/* Blocks are kept sorted by number, so IRFindBlock is a binary search and
   the order they are added in does not matter. */
void IRAddBlock(DialogProgram *p, unsigned number, unsigned index)
{
	unsigned i;
	if (!GROW(blockNumber, capblockNumber, p->nblocks + 1)) return;
	if (!GROW(blockIndex, capblockIndex, p->nblocks + 1)) return;
	i = p->nblocks;
	while (i > 0 && p->blockNumber[i - 1] > number) {
		p->blockNumber[i] = p->blockNumber[i - 1];
		p->blockIndex[i]  = p->blockIndex[i - 1];
		i--;
	}
	p->blockNumber[i] = number;
	p->blockIndex[i]  = index;
	p->nblocks++;
}

unsigned IRFindBlock(const DialogProgram *p, unsigned number)
{
	unsigned lo = 0, hi;
	if (!p || p->nblocks == 0) return IR_NO_BLOCK;
	hi = p->nblocks;
	while (lo < hi) {
		unsigned mid = lo + (hi - lo) / 2;
		if (p->blockNumber[mid] == number) return p->blockIndex[mid];
		if (p->blockNumber[mid] < number) lo = mid + 1;
		else hi = mid;
	}
	return IR_NO_BLOCK;
}

/* --- opcode names ------------------------------------------------------ */

static const char *const OpNames[IR_OPCOUNT] = {
	"NOP", "END", "JUMP", "DISPATCH", "TEXT", "INPUT", "MATCH", "HOST"
};

const char *IROpName(unsigned op)
{
	return op < IR_OPCOUNT ? OpNames[op] : "?";
}

unsigned IRInstructionsRun(const DialogProgram *p)
{
	unsigned i, n = 0;
	if (!p) return 0;
	for (i = 0; i < p->ncode; i++)
		if (p->code[i].flags & IR_FLAG_RAN) n++;
	return n;
}

/* How many of a, b, c each opcode uses, and whether a is a string id, a
   keyword-set id, or a plain number. Kept in one table so the assembler and
   the disassembler cannot drift apart. */
typedef enum { AN_NONE, AN_NUM, AN_STR, AN_KW, AN_LABEL } ArgKind;

static const struct { ArgKind a, b, c; } OpArgs[IR_OPCOUNT] = {
	/* NOP      */ { AN_NONE,  AN_NONE,  AN_NONE },
	/* END      */ { AN_NONE,  AN_NONE,  AN_NONE },
	/* JUMP     */ { AN_LABEL, AN_NONE,  AN_NONE },
	/* DISPATCH */ { AN_NONE,  AN_NONE,  AN_NONE },
	/* TEXT     */ { AN_STR,   AN_NONE,  AN_NONE },
	/* INPUT    */ { AN_NONE,  AN_NONE,  AN_NONE },
	/* MATCH    */ { AN_KW,    AN_LABEL, AN_NONE },
	/* HOST     */ { AN_NUM,   AN_NUM,   AN_NUM }
};

/* --- text form: out ---------------------------------------------------- */

typedef struct { char *s; size_t len, cap; } Buf;

static int bufput(Buf *b, const char *s)
{
	size_t n = strlen(s);
	if (b->len + n + 1 > b->cap) {
		size_t want = b->cap ? b->cap : 256;
		char *bigger;
		while (want < b->len + n + 1) want *= 2;
		bigger = realloc(b->s, want);
		if (!bigger) return 0;
		b->s = bigger; b->cap = want;
	}
	memcpy(b->s + b->len, s, n + 1);
	b->len += n;
	return 1;
}

static int bufputf(Buf *b, const char *fmt, ...)
{
	char tmp[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof tmp, fmt, ap);
	va_end(ap);
	return bufput(b, tmp);
}

/* Quote a string the way the assembler reads it back: \" and \\ escaped,
   control bytes as \xNN, everything else as itself. Atari high bytes are
   left alone -- they are text, and escaping them would make a German dialog
   unreadable in the very form meant to be read. */
static int bufputq(Buf *b, const char *s)
{
	char tmp[8];
	if (!bufput(b, "\"")) return 0;
	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;
		if (c == '"' || c == '\\') {
			tmp[0] = '\\'; tmp[1] = (char)c; tmp[2] = '\0';
		} else if (c < 0x20 || c == 0x7F) {
			snprintf(tmp, sizeof tmp, "\\x%02X", c);
		} else {
			tmp[0] = (char)c; tmp[1] = '\0';
		}
		if (!bufput(b, tmp)) return 0;
	}
	return bufput(b, "\"");
}

char *IRDisassemble(const DialogProgram *p)
{
	Buf b;
	unsigned i, j;
	unsigned char *isTarget;

	if (!p) return NULL;
	memset(&b, 0, sizeof b);

	/* Anything a JUMP or MATCH points at gets a label, and nothing else
	   does -- a label per instruction would read like a listing rather
	   than a program. */
	isTarget = calloc(p->ncode + 1, 1);
	if (!isTarget) return NULL;
	for (i = 0; i < p->ncode; i++) {
		const IRInstr *in = &p->code[i];
		if (in->op == IR_JUMP && in->a <= p->ncode) isTarget[in->a] = 1;
		if (in->op == IR_MATCH && in->b <= p->ncode) isTarget[in->b] = 1;
	}
	for (i = 0; i < p->nblocks; i++)
		if (p->blockIndex[i] <= p->ncode) isTarget[p->blockIndex[i]] = 1;

	if (!bufputf(&b, ".dialog %u\n", p->dialogNumber)) goto fail;

	for (i = 0; i < p->nstringOff; i++) {
		if (!bufputf(&b, ".string %u ", i)) goto fail;
		if (!bufputq(&b, IRString(p, i))) goto fail;
		if (!bufput(&b, "\n")) goto fail;
	}
	for (i = 0; i < p->nkw; i++) {
		if (!bufputf(&b, ".keywords %u", i)) goto fail;
		for (j = 0; j < p->kwCount[i]; j++)
			if (!bufputf(&b, " %u", p->kwWords[p->kwStart[i] + j]))
				goto fail;
		if (!bufput(&b, "\n")) goto fail;
	}
	for (i = 0; i < p->nblocks; i++)
		if (!bufputf(&b, ".block %u @%u\n", p->blockNumber[i],
			     p->blockIndex[i])) goto fail;

	for (i = 0; i < p->ncode; i++) {
		const IRInstr *in = &p->code[i];
		const ArgKind *k;
		if (isTarget[i] && !bufputf(&b, "@%u:\n", i)) goto fail;
		if (in->op >= IR_OPCOUNT) goto fail;
		k = &OpArgs[in->op].a;
		if (!bufputf(&b, "\t%s", IROpName(in->op))) goto fail;
		if (k[0] != AN_NONE) {
			if (k[0] == AN_LABEL) {
				if (!bufputf(&b, " @%u", in->a)) goto fail;
			} else if (!bufputf(&b, " %u", in->a)) goto fail;
		}
		if (k[1] != AN_NONE) {
			if (k[1] == AN_LABEL) {
				if (!bufputf(&b, ", @%u", in->b)) goto fail;
			} else if (!bufputf(&b, ", %u", in->b)) goto fail;
		}
		if (k[2] != AN_NONE && !bufputf(&b, ", %u", in->c)) goto fail;
		if (!bufput(&b, "\n")) goto fail;
	}
	/* A label on the instruction one past the end still has to be said,
	   or a jump to "the end" comes back as a jump to nowhere. */
	if (isTarget[p->ncode] && !bufputf(&b, "@%u:\n", p->ncode)) goto fail;

	free(isTarget);
	if (!b.s) { b.s = calloc(1, 1); }
	return b.s;
fail:
	free(isTarget);
	free(b.s);
	return NULL;
}

/* --- text form: in ----------------------------------------------------- */

#define FAIL(...) do { \
	if (err && errsize) snprintf(err, errsize, __VA_ARGS__); \
	free(labelAt); IRFree(p); return NULL; \
} while (0)

static const char *skipws(const char *s)
{
	while (*s == ' ' || *s == '\t') s++;
	return s;
}

/* Read a quoted string into out. Returns the position after the closing
   quote, or NULL when there is none. */
static const char *readq(const char *s, char *out, size_t outsize)
{
	size_t n = 0;
	if (*s != '"') return NULL;
	s++;
	while (*s && *s != '"') {
		unsigned char c = (unsigned char)*s++;
		if (c == '\\') {
			if (*s == 'x' || *s == 'X') {
				unsigned v;
				if (sscanf(s + 1, "%2x", &v) != 1) return NULL;
				c = (unsigned char)v;
				s += 3;
			} else if (*s) {
				c = (unsigned char)*s++;
			} else return NULL;
		}
		if (n + 1 < outsize) out[n++] = (char)c;
	}
	if (*s != '"') return NULL;
	out[n] = '\0';
	return s + 1;
}

DialogProgram *IRAssemble(const char *text, char *err, size_t errsize)
{
	DialogProgram *p = IRNew();
	const char *s = text;
	unsigned line = 0;
	unsigned *labelAt = NULL, nlabel = 0, caplabel = 0;

	if (err && errsize) err[0] = '\0';
	if (!p) { if (err && errsize) snprintf(err, errsize, "out of memory"); return NULL; }
	if (!text) return p;

	/* Two passes: the first records where each @n label lands, because a
	   JUMP may point forward. The labels are already instruction indices,
	   so the second pass only has to check that they exist. */
	while (*s) {
		const char *e = strchr(s, '\n');
		size_t len = e ? (size_t)(e - s) : strlen(s);
		char buf[1024];
		const char *q;
		line++;
		if (len >= sizeof buf) {
			if (err && errsize) snprintf(err, errsize, "line %u too long", line);
			free(labelAt); IRFree(p); return NULL;
		}
		memcpy(buf, s, len); buf[len] = '\0';
		q = skipws(buf);
		if (*q == '@' && strchr(q, ':')) {
			unsigned n = (unsigned)strtoul(q + 1, NULL, 10);
			if (!grow((void **)&labelAt, &caplabel, nlabel + 1, sizeof *labelAt)) {
				free(labelAt); IRFree(p);
				if (err && errsize) snprintf(err, errsize, "out of memory");
				return NULL;
			}
			labelAt[nlabel++] = n;
		}
		s = e ? e + 1 : s + len;
	}

	s = text;
	line = 0;
	while (*s) {
		const char *e = strchr(s, '\n');
		size_t len = e ? (size_t)(e - s) : strlen(s);
		char buf[1024], word[64];
		const char *q;
		line++;
		memcpy(buf, s, len); buf[len] = '\0';
		s = e ? e + 1 : s + len;
		q = skipws(buf);
		if (*q == '\0' || *q == ';' || *q == '#') continue;

		if (*q == '@') {                       /* a label, already read */
			unsigned at;
			if (!strchr(q, ':'))
				FAIL("line %u: label without ':'", line);
			/* A label names the instruction that follows it, so it
			   has to be the one about to be emitted. Without this
			   an edit that inserts an instruction and leaves the
			   numbers alone assembles quietly into a program whose
			   jumps land one short. */
			at = (unsigned)strtoul(q + 1, NULL, 10);
			if (at != p->ncode)
				FAIL("line %u: label @%u sits at instruction %u",
				     line, at, p->ncode);
			continue;
		}
		if (*q == '.') {                       /* a directive */
			if (sscanf(q, ".%63s", word) != 1)
				FAIL("line %u: empty directive", line);
			q = skipws(q + 1 + strlen(word));
			if (strcmp(word, "dialog") == 0) {
				p->dialogNumber = (unsigned)strtoul(q, NULL, 10);
			} else if (strcmp(word, "string") == 0) {
				char sbuf[1024];
				unsigned id = (unsigned)strtoul(q, (char **)&q, 10);
				q = skipws(q);
				if (!readq(q, sbuf, sizeof sbuf))
					FAIL("line %u: unterminated string", line);
				if (id != p->nstringOff)
					FAIL("line %u: string id %u out of order", line, id);
				IRAddString(p, sbuf);
			} else if (strcmp(word, "keywords") == 0) {
				unsigned ids[64], n = 0;
				unsigned id = (unsigned)strtoul(q, (char **)&q, 10);
				if (id != p->nkw)
					FAIL("line %u: keyword set %u out of order", line, id);
				for (;;) {
					const char *before;
					q = skipws(q);
					if (*q < '0' || *q > '9') break;
					before = q;
					if (n >= 64) FAIL("line %u: too many keywords", line);
					ids[n++] = (unsigned)strtoul(q, (char **)&q, 10);
					if (q == before) break;
				}
				IRAddKeywordSet(p, ids, n);
			} else if (strcmp(word, "block") == 0) {
				unsigned number = (unsigned)strtoul(q, (char **)&q, 10);
				unsigned at, j, found = 0;
				q = skipws(q);
				if (*q != '@') FAIL("line %u: block without a target", line);
				at = (unsigned)strtoul(q + 1, NULL, 10);
				for (j = 0; j < nlabel; j++)
					if (labelAt[j] == at) { found = 1; break; }
				if (!found)
					FAIL("line %u: block %u starts at @%u, "
					     "which is not a label here", line, number, at);
				IRAddBlock(p, number, at);
			} else {
				FAIL("line %u: unknown directive .%s", line, word);
			}
			continue;
		}

		{                                       /* an instruction */
			unsigned op, args[3] = {0, 0, 0}, i;
			if (sscanf(q, "%63s", word) != 1)
				FAIL("line %u: empty instruction", line);
			for (op = 0; op < IR_OPCOUNT; op++)
				if (strcmp(word, OpNames[op]) == 0) break;
			if (op >= IR_OPCOUNT)
				FAIL("line %u: unknown opcode %s", line, word);
			q = skipws(q + strlen(word));
			for (i = 0; i < 3; i++) {
				const ArgKind *k = &OpArgs[op].a;
				if (k[i] == AN_NONE) break;
				if (i > 0) {
					q = skipws(q);
					if (*q != ',') FAIL("line %u: %s wants %u arguments",
							    line, word, i + 1);
					q = skipws(q + 1);
				}
				if (k[i] == AN_LABEL) {
					unsigned target, j, found = 0;
					if (*q != '@') FAIL("line %u: %s wants a label", line, word);
					target = (unsigned)strtoul(q + 1, (char **)&q, 10);
					for (j = 0; j < nlabel; j++)
						if (labelAt[j] == target) { found = 1; break; }
					if (!found)
						FAIL("line %u: jump to @%u, which is not a label here",
						     line, target);
					args[i] = target;
				} else {
					const char *before = q;
					args[i] = (unsigned)strtoul(q, (char **)&q, 10);
					if (q == before) FAIL("line %u: %s wants a number",
							      line, word);
				}
			}
			IREmit(p, (IROp)op, args[0], args[1], args[2]);
		}
	}
	free(labelAt);
	return p;
}

#undef FAIL

/* --- equality ---------------------------------------------------------- */

int IREqual(const DialogProgram *a, const DialogProgram *b)
{
	unsigned i;
	if (!a || !b) return a == b;
	if (a->dialogNumber != b->dialogNumber) return 0;
	if (a->overflowed != b->overflowed) return 0;
	if (a->ncode != b->ncode || a->nstringOff != b->nstringOff
	 || a->nkw != b->nkw || a->nblocks != b->nblocks
	 || a->nkwWords != b->nkwWords) return 0;
	for (i = 0; i < a->ncode; i++) {
		const IRInstr *x = &a->code[i], *y = &b->code[i];
		/* flags are runtime state, not what the program says. */
		if (x->op != y->op
		 || x->a != y->a || x->b != y->b || x->c != y->c) return 0;
	}
	for (i = 0; i < a->nstringOff; i++)
		if (strcmp(IRString(a, i), IRString(b, i)) != 0) return 0;
	for (i = 0; i < a->nkwWords; i++)
		if (a->kwWords[i] != b->kwWords[i]) return 0;
	for (i = 0; i < a->nkw; i++)
		if (a->kwStart[i] != b->kwStart[i] || a->kwCount[i] != b->kwCount[i])
			return 0;
	for (i = 0; i < a->nblocks; i++)
		if (a->blockNumber[i] != b->blockNumber[i]
		 || a->blockIndex[i] != b->blockIndex[i]) return 0;
	return 1;
}

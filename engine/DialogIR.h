#ifndef HASCS4_DIALOGIR_H
#define HASCS4_DIALOGIR_H

/*
 * One representation for both dialog systems.
 *
 * HASCS I and II keep a dialog as numbered lines, each carrying an action
 * code and a "next" number; HASCS III keeps it as a token stream with labels
 * and GOTO. The two are the same thing said differently -- a program with
 * control flow -- and this is that program, with the jump targets resolved
 * once instead of searched for at every branch.
 *
 * The shape is deliberately flat: an array of fixed-size instructions, and
 * pools beside it for the things an instruction points at. That makes the
 * whole program one contiguous object, cheap to build, cheap to compare, and
 * writable to a file without a pointer in it.
 *
 * Three things a caller gets from this that the old shapes could not give:
 *   - the jump targets are indices, so FindLabel and the line-number scan go
 *     away along with MaxLabel;
 *   - the keyword sets a dialog will accept are DATA, listed in the program,
 *     so a test can drive a dialog with the words it actually waits for
 *     rather than a stream of RETURNs;
 *   - a program can be written out and read back, which is what the native
 *     dialog format will be.
 */

#include <stddef.h>
#include <stdint.h>

/* --- opcodes --------------------------------------------------------- */

typedef enum {
	IR_NOP = 0,

	/* control flow */
	IR_END,        /* stop the dialog                                   */
	IR_JUMP,       /* a = instruction index                             */
	IR_DISPATCH,   /* jump to the block named by the next-register; the
	                  register holding 0 ends the dialog. HASCS I/II
	                  decide where to go inside the action, so the jump
	                  cannot be resolved when the program is built.      */

	/* output */
	IR_TEXT,       /* a = string id; the dialog's own line of text       */

	/* input */
	IR_INPUT,      /* read a word from the player into the input register */
	IR_MATCH,      /* a = keyword-set id, b = instruction index to take
	                  when the input register matches one of them        */

	/* escape hatch: an engine primitive that is not worth an opcode.
	   a = host operation, b and c are its arguments. For HASCS I/II,
	   a is the action code 1..46 and b is the index of the line record
	   it came from. */
	IR_HOST,

	IR_OPCOUNT
} IROp;

/* An instruction's flags are runtime state, not part of what the program
   says -- IREqual ignores them and the text form does not carry them. */
#define IR_FLAG_RAN 1   /* an executor reached this instruction */

typedef struct {
	uint8_t  op;
	uint8_t  flags;
	uint16_t a, b, c;
} IRInstr;

/* --- a program -------------------------------------------------------- */

typedef struct DialogProgram {
	IRInstr  *code;
	unsigned  ncode, capcode;

	char     *strings;      /* one blob, NUL-separated                   */
	unsigned  nstrings, capstrings;
	unsigned *stringOff;    /* offset of each string into the blob       */
	unsigned  nstringOff, capstringOff;

	/* A keyword set is a run of string ids. Sets are stored end to end
	   in kwWords with one (start, count) pair each. */
	unsigned *kwWords;
	unsigned  nkwWords, capkwWords;
	unsigned *kwStart, *kwCount;
	unsigned  nkw, capkwStart, capkwCount;

	/* Where a source line number lands, so IR_DISPATCH can find it.
	   Sorted by number, so the lookup is a binary search. */
	unsigned *blockNumber, *blockIndex;
	unsigned  nblocks, capblockNumber, capblockIndex;

	unsigned  dialogNumber;
	/* Set when something did not fit: an operand over 16 bits, which
	   would otherwise become a jump to the wrong place. */
	int       overflowed;
} DialogProgram;

DialogProgram *IRNew(void);
void           IRFree(DialogProgram *p);

/* Builders. Each returns the id of what it added. */
unsigned IRAddString(DialogProgram *p, const char *s);
unsigned IRAddKeywordSet(DialogProgram *p, const unsigned *stringIds, unsigned n);
unsigned IREmit(DialogProgram *p, IROp op, unsigned a, unsigned b, unsigned c);
void     IRAddBlock(DialogProgram *p, unsigned number, unsigned index);

const char *IRString(const DialogProgram *p, unsigned id);
unsigned    IRKeywordCount(const DialogProgram *p, unsigned set);
const char *IRKeyword(const DialogProgram *p, unsigned set, unsigned i);
/* Index of the block for a source line number, or IR_NO_BLOCK. */
#define IR_NO_BLOCK 0xFFFFFFFFu
unsigned    IRFindBlock(const DialogProgram *p, unsigned number);

const char *IROpName(unsigned op);

/* How many instructions an executor reached, and how many there are. A green
   differential run over programs that only ever execute their first three
   lines is not the evidence it looks like, which is why this exists. */
unsigned IRInstructionsRun(const DialogProgram *p);

/* --- text form -------------------------------------------------------- */

/* Write the program as text. Returns a malloc'd NUL-terminated buffer the
   caller frees, or NULL. The form is meant to be read and diffed: one
   instruction per line, labels where something jumps. */
char *IRDisassemble(const DialogProgram *p);

/* Read it back. Returns NULL and fills err (when non-NULL) on a syntax
   error. assemble(disassemble(x)) is x -- that is a test, not a hope. */
DialogProgram *IRAssemble(const char *text, char *err, size_t errsize);

/* Structural equality, for that test. */
int IREqual(const DialogProgram *a, const DialogProgram *b);

#endif /* HASCS4_DIALOGIR_H */

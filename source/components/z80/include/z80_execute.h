// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      z80_execute.h
//      Purpose :   The Z80's run loop, included by the machine.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Before including this the machine defines :
//
//          Z80_READ(a)         Read memory (a is a uint16_t)
//          Z80_WRITE(a,d)      Write memory
//          Z80_FETCH(a)        Read an opcode or operand (may be Z80_READ)
//          Z80_M1(a)           Read an opcode, but not its operands (may be Z80_FETCH)
//          Z80_IN(p)           Read an I/O port (p is the 16 bit port, BC or A:n)
//          Z80_OUT(p,d)        Write an I/O port
//          Z80_NEXTREG(r,d)    Write a NextREG (the Z80N's NEXTREG)
//          Z80_RETN()          A RETN (ED 45) has finished, though not the other forms of it
//          Z80_RETI()          The same for RETI
//          Z80_ACKNOWLEDGE()   An interrupt is being taken : the vector, for IM 2
//          Z80_IM()            The interrupt mode has been set (z80.im)
//
//      Z80_NAME can be the function's name, if there is more than one. Z80_CONTEND(time,a) and
//      Z80_CONTEND_PORT(time,p) can give T-states to wait before memory or a port is used, time being
//      the T-states run so far. Without them there is no cost.
//
//      With Z80_PAGES(p) (the memory read by 8K page p, less p * 8K) and Z80_TRAPS (instructions below
//      this address need Z80_M1) code is read through a pointer, which is much faster. Z80_IN, Z80_OUT,
//      Z80_NEXTREG, Z80_M1 and what happens between calls may change the memory ; Z80_WRITE may not.
//
//      With both, code only waits if there are Z80_CODE_WAIT(pc), what is to be kept for its page, and
//      Z80_CONTEND_CODE(time,kept).
//
//      During any of those z80.elapsed is the T-states run before this instruction.
//
//      Written from the Z80's documentation (Zilog's Z80 CPU User Manual, and "The
//      Undocumented Z80 Documented" by Sean Young for the flags' bits 3 and 5 and MEMPTR).
//      The instructions themselves are in z80_main.h etc, made by scripts/z80gen.py.
//

#include "z80_module.h"

#ifndef Z80_NAME
#define Z80_NAME        Z80ExecuteInstructions
#endif

#define FC  0x01
#define FN  0x02
#define FP  0x04
#define FX  0x08
#define FH  0x10
#define FY  0x20
#define FZ  0x40
#define FS  0x80

extern const uint8_t z80SZ[256];                                                    // S, Z, X and Y for a result
extern const uint8_t z80SZP[256];                                                   // and parity
extern const uint8_t z80Inc[256],z80Dec[256];                                       // All but C, for INC and DEC

#define A   (s->a)
#define F   (s->f)
#define B   z80.bc.b.h
#define C   z80.bc.b.l
#define D   z80.de.b.h
#define E   z80.de.b.l
#define H   z80.hl.b.h
#define L   z80.hl.b.l
#define BC  z80.bc.w
#define DE  z80.de.w
#define HL  z80.hl.w
#define SP  z80.sp.w
#ifdef Z80_PAGES
#define PC  ((uint16_t)(s->p - s->base))                                            // (To read : JUMP() changes it)
#else
#define PC  (s->pc)
#endif
#define AF  ((A << 8) | F)                                                          // (To read)
#define WZ  z80.wz.w

//
//      While it runs, PC, R, A and F are kept in processor registers : they are in a structure that is
//      never anywhere but in Z80ExecuteInstructions(), and everything is inlined into that. So each
//      function here has it as a first argument, s, which these macros add.
//
typedef struct {
    #ifdef Z80_PAGES
    const uint8_t *p;                                                               // The next byte of code
    const uint8_t *base;                                                            // Where address 0 would be
    const uint8_t *start;                                                           // Its page
    const uint8_t *end;                                                             // From here take care : it may cross
    #else                                                                           // the page's end. (NULL : always)
    uint16_t pc;
    #endif
    uint8_t a,f;
    unsigned r;
    int count;                                                                      // T-states run
    int limit;                                                                      // Stop when there are this many
    int waits;                                                                      // -1 if a read takes one more, else 0
    #ifdef Z80_CONTEND
    int held;                                                                       // Waited in this instruction
    int into;                                                                       // T-states into it, but for those
    #ifdef Z80_CONTEND_CODE
    uint32_t kept;                                                                  // Of the code's page
    #endif
    #endif
} Z80LOCAL;

//
//      With contention, the next memory access of an instruction is taken to be straight after the last.
//      So any time an instruction spends between them isn't seen until it has finished.
//
#ifdef Z80_CONTEND
#define NOW             (s->count + s->held)
#define BEGIN()         { s->count += s->held;s->held = 0;s->into = 0; }
#define WAIT(a,t)       { s->held += Z80_CONTEND(NOW + s->into,a);s->into += (t); }
#define WAITPORT(p)     { s->held += Z80_CONTEND_PORT(NOW + s->into,p);s->into += 4; }
#else
#define NOW             (s->count)
#define BEGIN()         { }
#define WAIT(a,t)       { }
#define WAITPORT(p)     { }
#endif

#ifdef Z80_CONTEND_CODE
#define WAITCODE(t)     { s->held += Z80_CONTEND_CODE(NOW + s->into,s->kept);s->into += (t); }
#define KEEPWAIT(pc)    { s->kept = Z80_CODE_WAIT(pc); }
#else
#define WAITCODE(t)     { }
#define KEEPWAIT(pc)    { }
#endif

#define cycles          (s->count)
#define TS(t,reads)     ((t) + (s->waits & (reads)))                                // An instruction's T-states

#define INLINE static inline __attribute__((always_inline))

#define FETCH(...)       Z_FETCH(s,##__VA_ARGS__)
#define OPCODE(...)      Z_OPCODE(s,##__VA_ARGS__)
#define READ(...)        Z_READ(s,##__VA_ARGS__)
#define WRITE(...)       Z_WRITE(s,##__VA_ARGS__)
#define READ16(...)      Z_READ16(s,##__VA_ARGS__)
#define WRITE16(...)     Z_WRITE16(s,##__VA_ARGS__)
#define INPORT(...)      Z_INPORT(s,##__VA_ARGS__)
#define OUTPORT(...)     Z_OUTPORT(s,##__VA_ARGS__)
#define NEXTREG(...)     Z_NEXTREG(s,##__VA_ARGS__)
#define _Attention(...)  Z__Attention(s,##__VA_ARGS__)
#define PUSH(...)        Z_PUSH(s,##__VA_ARGS__)
#define POP(...)         Z_POP(s,##__VA_ARGS__)
#define ADD8(...)        Z_ADD8(s,##__VA_ARGS__)
#define ADC8(...)        Z_ADC8(s,##__VA_ARGS__)
#define SUB8(...)        Z_SUB8(s,##__VA_ARGS__)
#define SBC8(...)        Z_SBC8(s,##__VA_ARGS__)
#define CP8(...)         Z_CP8(s,##__VA_ARGS__)
#define AND8(...)        Z_AND8(s,##__VA_ARGS__)
#define XOR8(...)        Z_XOR8(s,##__VA_ARGS__)
#define OR8(...)         Z_OR8(s,##__VA_ARGS__)
#define INC8(...)        Z_INC8(s,##__VA_ARGS__)
#define DEC8(...)        Z_DEC8(s,##__VA_ARGS__)
#define ADD16(...)       Z_ADD16(s,##__VA_ARGS__)
#define ADC16(...)       Z_ADC16(s,##__VA_ARGS__)
#define SBC16(...)       Z_SBC16(s,##__VA_ARGS__)
#define NEG(...)         Z_NEG(s,##__VA_ARGS__)
#define DAA(...)         Z_DAA(s,##__VA_ARGS__)
#define CPL(...)         Z_CPL(s,##__VA_ARGS__)
#define SCF(...)         Z_SCF(s,##__VA_ARGS__)
#define CCF(...)         Z_CCF(s,##__VA_ARGS__)
#define RLCA(...)        Z_RLCA(s,##__VA_ARGS__)
#define RRCA(...)        Z_RRCA(s,##__VA_ARGS__)
#define RLA(...)         Z_RLA(s,##__VA_ARGS__)
#define RRA(...)         Z_RRA(s,##__VA_ARGS__)
#define RLC8(...)        Z_RLC8(s,##__VA_ARGS__)
#define RRC8(...)        Z_RRC8(s,##__VA_ARGS__)
#define RL8(...)         Z_RL8(s,##__VA_ARGS__)
#define RR8(...)         Z_RR8(s,##__VA_ARGS__)
#define SLA8(...)        Z_SLA8(s,##__VA_ARGS__)
#define SRA8(...)        Z_SRA8(s,##__VA_ARGS__)
#define SLL8(...)        Z_SLL8(s,##__VA_ARGS__)
#define SRL8(...)        Z_SRL8(s,##__VA_ARGS__)
#define _BITFlags(...)   Z__BITFlags(s,##__VA_ARGS__)
#define LDAIR(...)       Z_LDAIR(s,##__VA_ARGS__)
#define INC_FLAGS(...)   Z_INC_FLAGS(s,##__VA_ARGS__)
#define RRD(...)         Z_RRD(s,##__VA_ARGS__)
#define RLD(...)         Z_RLD(s,##__VA_ARGS__)
#define EXAFAF(...)      Z_EXAFAF(s,##__VA_ARGS__)
#define POPAF(...)       Z_POPAF(s,##__VA_ARGS__)
#define EXX(...)         Z_EXX(s,##__VA_ARGS__)
#define HALT(...)        Z_HALT(s,##__VA_ARGS__)
#define IM(...)          Z_IM(s,##__VA_ARGS__)
#define EI(...)          Z_EI(s,##__VA_ARGS__)
#define RETN(...)        Z_RETN(s,##__VA_ARGS__)
#define RETI(...)        Z_RETI(s,##__VA_ARGS__)
#define LDX(...)         Z_LDX(s,##__VA_ARGS__)
#define LDWS(...)        Z_LDWS(s,##__VA_ARGS__)
#define _LDBlock(...)    Z__LDBlock(s,##__VA_ARGS__)
#define _CPBlock(...)    Z__CPBlock(s,##__VA_ARGS__)
#define _IOFlags(...)    Z__IOFlags(s,##__VA_ARGS__)
#define _INBlock(...)    Z__INBlock(s,##__VA_ARGS__)
#define _OUTBlock(...)   Z__OUTBlock(s,##__VA_ARGS__)
#define LDI(...)         Z_LDI(s,##__VA_ARGS__)
#define LDD(...)         Z_LDD(s,##__VA_ARGS__)
#define LDIR(...)        Z_LDIR(s,##__VA_ARGS__)
#define LDDR(...)        Z_LDDR(s,##__VA_ARGS__)
#define CPI(...)         Z_CPI(s,##__VA_ARGS__)
#define CPD(...)         Z_CPD(s,##__VA_ARGS__)
#define CPIR(...)        Z_CPIR(s,##__VA_ARGS__)
#define CPDR(...)        Z_CPDR(s,##__VA_ARGS__)
#define INI(...)         Z_INI(s,##__VA_ARGS__)
#define IND(...)         Z_IND(s,##__VA_ARGS__)
#define INIR(...)        Z_INIR(s,##__VA_ARGS__)
#define INDR(...)        Z_INDR(s,##__VA_ARGS__)
#define OUTI(...)        Z_OUTI(s,##__VA_ARGS__)
#define OUTD(...)        Z_OUTD(s,##__VA_ARGS__)
#define OTIR(...)        Z_OTIR(s,##__VA_ARGS__)
#define OTDR(...)        Z_OTDR(s,##__VA_ARGS__)

INLINE uint8_t Z_FETCH(Z80LOCAL *s,uint16_t a) { WAIT(a,3);return Z80_FETCH(a); }
INLINE uint8_t Z_OPCODE(Z80LOCAL *s,uint16_t a) { WAIT(a,4);return Z80_M1(a); }
INLINE uint8_t Z_READ(Z80LOCAL *s,uint16_t a) { WAIT(a,3);return Z80_READ(a); }
INLINE void Z_WRITE(Z80LOCAL *s,uint16_t a,uint8_t d) { WAIT(a,3);Z80_WRITE(a,d); }
//
//      Reading the code. When it is through a pointer, an instruction that may cross into the next page,
//      or be trapped, is read by _Z80Careful() : one that may cross is copied, with 4 bytes, and run there.
//      So only that has to look at where it is.
//
#ifdef Z80_PAGES
#ifndef Z80_PAGE_SHIFT
#define Z80_PAGE_SHIFT  (13)                                                        // 8K pages, or smaller (the C128)
#endif
#define PAGE_SIZE       (1 << Z80_PAGE_SHIFT)
#define LONGEST         (4)                                                         // Bytes in an instruction

typedef struct { const uint8_t *p,*base,*start;uint8_t opcode,copy[LONGEST * 2]; } Z80CAREFUL;
static Z80CAREFUL z80Careful;

static __attribute__((noinline)) void _Z80Careful(uint16_t pc) {
    Z80CAREFUL *c = &z80Careful;
    c->opcode = Z80_M1(pc);                                                         // (This can change the memory.)
    if ((pc & (PAGE_SIZE - 1)) <= PAGE_SIZE - LONGEST) {
        c->base = Z80_PAGES(pc >> Z80_PAGE_SHIFT);c->start = c->base + (pc & ~(PAGE_SIZE - 1));
    } else {
        for (int i = 1;i < LONGEST;i++) c->copy[i] = Z80_READ((uint16_t)(pc + i));
        c->base = (const uint8_t *)((uintptr_t)c->copy - pc);
        c->start = (const uint8_t *)((uintptr_t)c->copy + PAGE_SIZE);               // (Every jump is out of it.)
    }
    c->p = c->base + pc + 1;
}
#define CAREFUL(pc,op)  { _Z80Careful(pc);s->p = z80Careful.p;s->base = z80Careful.base;s->start = z80Careful.start; \
                                                                                s->end = NULL;op = z80Careful.opcode;KEEPWAIT(pc); }

INLINE void Z_JUMP(Z80LOCAL *s,uint16_t pc) {
    KEEPWAIT(pc);
    s->base = Z80_PAGES(pc >> Z80_PAGE_SHIFT);
    s->p = s->base + pc;s->start = s->p - (pc & (PAGE_SIZE - 1));
    s->end = __builtin_expect(pc < Z80_TRAPS,0) ? NULL : s->start + PAGE_SIZE - LONGEST + 1;
}
INLINE void Z_JUMPBY(Z80LOCAL *s,int d) {
    s->p += d;
    if (__builtin_expect((uintptr_t)(s->p - s->start) >= PAGE_SIZE,0)) Z_JUMP(s,PC);
}
INLINE uint8_t Z_IMM(Z80LOCAL *s) { WAITCODE(3);return *s->p++; }
INLINE uint16_t Z_IMM16(Z80LOCAL *s) { WAITCODE(3);WAITCODE(3);s->p += 2;return s->p[-2] | (s->p[-1] << 8); }
INLINE uint8_t Z_SECOND(Z80LOCAL *s) {                                              // After a prefix
    uint8_t opcode;
    WAITCODE(4);
    if (__builtin_expect(s->end != NULL || PC >= Z80_TRAPS,1)) return *s->p++;
    CAREFUL(PC,opcode);
    return opcode;
}
#define REMAP(pc)       Z_JUMP(s,pc)                                                // The memory may have changed
#else
INLINE void Z_JUMP(Z80LOCAL *s,uint16_t pc) { s->pc = pc; }
INLINE void Z_JUMPBY(Z80LOCAL *s,int d) { s->pc += d; }
INLINE uint8_t Z_IMM(Z80LOCAL *s) { return FETCH(s->pc++); }
INLINE uint16_t Z_IMM16(Z80LOCAL *s) { uint16_t v = FETCH(s->pc) | (FETCH((uint16_t)(s->pc + 1)) << 8);s->pc += 2;return v; }
INLINE uint8_t Z_SECOND(Z80LOCAL *s) { return OPCODE(s->pc++); }
#define REMAP(pc)       { }
#endif
#define JUMP(a)         Z_JUMP(s,a)
#define JUMPBY(d)       Z_JUMPBY(s,d)
#define IMM()           Z_IMM(s)
#define IMM16()         Z_IMM16(s)

INLINE uint16_t Z_READ16(Z80LOCAL *s,uint16_t a) { return READ(a) | (READ((uint16_t)(a + 1)) << 8); }
INLINE void Z_WRITE16(Z80LOCAL *s,uint16_t a,uint16_t d) { WRITE(a,d & 0xFF);WRITE((uint16_t)(a + 1),d >> 8); }
INLINE void Z__Attention(Z80LOCAL *s) { if (z80.irq | z80.nmi | z80.stop) s->limit = 0; }
INLINE uint8_t Z_INPORT(Z80LOCAL *s,uint16_t p) {
    z80.elapsed = NOW;
    WAITPORT(p);
    const uint16_t pc = PC;
    uint8_t d = Z80_IN(p);
    REMAP(pc);
    _Attention();                                                                   // It might have asked for an interrupt.
    return d;
}
INLINE void Z_OUTPORT(Z80LOCAL *s,uint16_t p,uint8_t d) {
    const uint16_t pc = PC;
    z80.elapsed = NOW;WAITPORT(p);Z80_OUT(p,d);REMAP(pc);_Attention();
}
INLINE void Z_NEXTREG(Z80LOCAL *s,uint8_t r,uint8_t d) {
    const uint16_t pc = PC;
    z80.elapsed = NOW;Z80_NEXTREG(r,d);REMAP(pc);_Attention();
}
INLINE void Z_PUSH(Z80LOCAL *s,uint16_t v) { SP -= 2;WRITE16(SP,v); }
INLINE uint16_t Z_POP(Z80LOCAL *s) { uint16_t v = READ16(SP);SP += 2;return v; }

// *******************************************************************************************
//
//                                      Arithmetic
//
// *******************************************************************************************

//
//      a ^ b ^ result is the carry into each bit : into bit 4 is H, and there is an overflow if those
//      into bits 7 and 8 differ, which adding $80 leaves in bit 8.
//
#define OVERFLOW(c)     ((((c) + 0x80) >> 6) & FP)

INLINE void Z_ADD8(Z80LOCAL *s,uint8_t v) {
    unsigned r = A + v;
    unsigned c = A ^ v ^ r;
    F = z80SZ[r & 0xFF] | (r >> 8) | (c & FH) | OVERFLOW(c);
    A = r;
}

INLINE void Z_ADC8(Z80LOCAL *s,uint8_t v) {
    unsigned r = A + v + (F & FC);
    unsigned c = A ^ v ^ r;
    F = z80SZ[r & 0xFF] | (r >> 8) | (c & FH) | OVERFLOW(c);
    A = r;
}

INLINE void Z_SUB8(Z80LOCAL *s,uint8_t v) {
    unsigned r = A - v;
    unsigned c = A ^ v ^ r;
    F = z80SZ[r & 0xFF] | ((r >> 8) & FC) | FN | (c & FH) | OVERFLOW(c);
    A = r;
}

INLINE void Z_SBC8(Z80LOCAL *s,uint8_t v) {
    unsigned r = A - v - (F & FC);
    unsigned c = A ^ v ^ r;
    F = z80SZ[r & 0xFF] | ((r >> 8) & FC) | FN | (c & FH) | OVERFLOW(c);
    A = r;
}

INLINE void Z_CP8(Z80LOCAL *s,uint8_t v) {                                          // X and Y from the operand
    unsigned r = A - v;
    unsigned c = A ^ v ^ r;
    F = (z80SZ[r & 0xFF] & (FS | FZ)) | (v & (FX | FY)) | ((r >> 8) & FC) | FN | (c & FH) | OVERFLOW(c);
}

INLINE void Z_AND8(Z80LOCAL *s,uint8_t v) { A &= v;F = z80SZP[A] | FH; }
INLINE void Z_XOR8(Z80LOCAL *s,uint8_t v) { A ^= v;F = z80SZP[A]; }
INLINE void Z_OR8(Z80LOCAL *s,uint8_t v) { A |= v;F = z80SZP[A]; }

INLINE uint8_t Z_INC8(Z80LOCAL *s,uint8_t v) {
    uint8_t r = v + 1;
    F = (F & FC) | z80Inc[r];
    return r;
}

INLINE uint8_t Z_DEC8(Z80LOCAL *s,uint8_t v) {
    uint8_t r = v - 1;
    F = (F & FC) | z80Dec[r];
    return r;
}

INLINE uint16_t Z_ADD16(Z80LOCAL *s,uint16_t a,uint16_t b) {
    uint32_t r = a + b;
    F = (F & (FS | FZ | FP)) | ((r >> 16) & FC) | (((a ^ b ^ r) >> 8) & FH) | ((r >> 8) & (FX | FY));
    WZ = a + 1;
    return r;
}

INLINE uint16_t Z_ADC16(Z80LOCAL *s,uint16_t a,uint16_t b) {
    uint32_t r = a + b + (F & FC);
    F = ((r >> 8) & (FS | FX | FY)) | ((r & 0xFFFF) ? 0 : FZ) | ((r >> 16) & FC) |
            (((a ^ b ^ r) >> 8) & FH) | (((a ^ ~b) & (a ^ r) & 0x8000) >> 13);
    WZ = a + 1;
    return r;
}

INLINE uint16_t Z_SBC16(Z80LOCAL *s,uint16_t a,uint16_t b) {
    uint32_t r = a - b - (F & FC);
    F = ((r >> 8) & (FS | FX | FY)) | ((r & 0xFFFF) ? 0 : FZ) | ((r >> 16) & FC) | FN |
            (((a ^ b ^ r) >> 8) & FH) | (((a ^ b) & (a ^ r) & 0x8000) >> 13);
    WZ = a + 1;
    return r;
}

INLINE void Z_NEG(Z80LOCAL *s) { uint8_t v = A;A = 0;SUB8(v); }

INLINE void Z_DAA(Z80LOCAL *s) {
    uint8_t a = A,correct = 0,carry = F & FC,half;
    if ((F & FH) || (a & 0x0F) > 9) correct = 0x06;
    if (carry || a > 0x99) { correct |= 0x60;carry = FC; }
    if (F & FN) {
        half = ((F & FH) && (a & 0x0F) < 6) ? FH : 0;
        A = a - correct;
    } else {
        half = ((a & 0x0F) > 9) ? FH : 0;
        A = a + correct;
    }
    F = z80SZP[A] | half | carry | (F & FN);
}

INLINE void Z_CPL(Z80LOCAL *s) { A ^= 0xFF;F = (F & (FS | FZ | FP | FC)) | FH | FN | (A & (FX | FY)); }
INLINE void Z_SCF(Z80LOCAL *s) { F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | FC; }
INLINE void Z_CCF(Z80LOCAL *s) { F = ((F & (FS | FZ | FP | FC)) | ((F & FC) << 4) | (A & (FX | FY))) ^ FC; }

// *******************************************************************************************
//
//                                  Rotates, shifts and bits
//
// *******************************************************************************************

INLINE void Z_RLCA(Z80LOCAL *s) { A = (A << 1) | (A >> 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY | FC)); }
INLINE void Z_RRCA(Z80LOCAL *s) { uint8_t c = A & 1;A = (A >> 1) | (c << 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }
INLINE void Z_RLA(Z80LOCAL *s) { uint8_t c = A >> 7;A = (A << 1) | (F & FC);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }
INLINE void Z_RRA(Z80LOCAL *s) { uint8_t c = A & 1;A = (A >> 1) | ((F & FC) << 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }

INLINE uint8_t Z_RLC8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v << 1) | (v >> 7);F = z80SZP[r] | (v >> 7);return r; }
INLINE uint8_t Z_RRC8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v >> 1) | (v << 7);F = z80SZP[r] | (v & 1);return r; }
INLINE uint8_t Z_RL8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v << 1) | (F & FC);F = z80SZP[r] | (v >> 7);return r; }
INLINE uint8_t Z_RR8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v >> 1) | ((F & FC) << 7);F = z80SZP[r] | (v & 1);return r; }
INLINE uint8_t Z_SLA8(Z80LOCAL *s,uint8_t v) { uint8_t r = v << 1;F = z80SZP[r] | (v >> 7);return r; }
INLINE uint8_t Z_SRA8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v >> 1) | (v & 0x80);F = z80SZP[r] | (v & 1);return r; }
INLINE uint8_t Z_SLL8(Z80LOCAL *s,uint8_t v) { uint8_t r = (v << 1) | 1;F = z80SZP[r] | (v >> 7);return r; }
INLINE uint8_t Z_SRL8(Z80LOCAL *s,uint8_t v) { uint8_t r = v >> 1;F = z80SZP[r] | (v & 1);return r; }

INLINE void Z__BITFlags(Z80LOCAL *s,int n,uint8_t v,uint8_t xy) {
    uint8_t f = (F & FC) | FH | (xy & (FX | FY));
    if (v & (1 << n)) { if (n == 7) f |= FS; } else f |= FZ | FP;
    F = f;
}
#define BIT(n,v)        _BITFlags(n,v,v)
#define BITMEM(n,v)     _BITFlags(n,v,z80.wz.b.h)                                   // X, Y from MEMPTR

INLINE void Z_LDAIR(Z80LOCAL *s) { F = (F & FC) | z80SZ[A] | (z80.iff2 ? FP : 0); }
INLINE uint8_t Z_INC_FLAGS(Z80LOCAL *s,uint8_t v) { F = (F & FC) | z80SZP[v];return v; }

INLINE void Z_RRD(Z80LOCAL *s) {
    uint8_t v = READ(HL);
    WRITE(HL,(A << 4) | (v >> 4));
    A = (A & 0xF0) | (v & 0x0F);
    F = (F & FC) | z80SZP[A];WZ = HL + 1;
}

INLINE void Z_RLD(Z80LOCAL *s) {
    uint8_t v = READ(HL);
    WRITE(HL,(v << 4) | (A & 0x0F));
    A = (A & 0xF0) | (v >> 4);
    F = (F & FC) | z80SZP[A];WZ = HL + 1;
}

INLINE void Z_EXAFAF(Z80LOCAL *s) {
    uint8_t a = A,f = F;
    A = z80.af_.b.h;F = z80.af_.b.l;
    z80.af_.b.h = a;z80.af_.b.l = f;
}
INLINE void Z_POPAF(Z80LOCAL *s) { uint16_t v = POP();A = v >> 8;F = v; }
INLINE void Z_EXX(Z80LOCAL *s) {
    uint16_t t;
    t = BC;BC = z80.bc_.w;z80.bc_.w = t;
    t = DE;DE = z80.de_.w;z80.de_.w = t;
    t = HL;HL = z80.hl_.w;z80.hl_.w = t;
}
INLINE void Z_HALT(Z80LOCAL *s) { z80.halted = true;s->limit = 0; }
INLINE void Z_IM(Z80LOCAL *s,int mode) { z80.im = mode;Z80_IM();s->limit = 0; }
INLINE void Z_EI(Z80LOCAL *s) { z80.iff1 = z80.iff2 = z80.eiDelay = true;s->limit = 0; }

//
//      After a stackless NMI, RETN has the address that was kept, not the one on the stack. The other
//      hardware only sees ED 45 (seen), not RETN's other opcodes.
//
INLINE void Z_RETN(Z80LOCAL *s,bool seen) {
    uint16_t pc = POP();
    if (z80.stacklessReturn) { pc = z80.nmiReturn;z80.stacklessReturn = false; }
    JUMP(pc);WZ = pc;z80.iff1 = z80.iff2;s->limit = 0;
    z80.elapsed = cycles;
    if (seen) { Z80_RETN(); }
}
INLINE void Z_RETI(Z80LOCAL *s) {
    uint16_t pc = POP();
    JUMP(pc);WZ = pc;z80.iff1 = z80.iff2;s->limit = 0;
    z80.elapsed = cycles;
    Z80_RETI();
}

// *******************************************************************************************
//
//                  Block instructions : they return the extra T-states of a repeat
//
// *******************************************************************************************

INLINE void Z__LDBlock(Z80LOCAL *s,int dir) {
    uint8_t v = READ(HL);
    WRITE(DE,v);
    HL += dir;DE += dir;BC--;
    uint8_t n = v + A;
    F = (F & (FS | FZ | FC)) | (BC ? FP : 0) | (n & FX) | ((n << 4) & FY);
}

INLINE void Z__CPBlock(Z80LOCAL *s,int dir) {
    uint8_t v = READ(HL);
    uint8_t r = A - v;
    HL += dir;BC--;WZ += dir;
    F = (F & FC) | FN | (z80SZ[r] & (FS | FZ)) | ((A ^ v ^ r) & FH) | (BC ? FP : 0);
    uint8_t n = r - ((F & FH) ? 1 : 0);
    F |= (n & FX) | ((n << 4) & FY);
}

INLINE void Z__IOFlags(Z80LOCAL *s,uint8_t v,unsigned k) {
    F = z80SZ[B] | ((v >> 6) & FN) | (k > 0xFF ? (FH | FC) : 0) | (z80SZP[(k & 7) ^ B] & FP);
}

INLINE void Z__INBlock(Z80LOCAL *s,int dir) {
    uint8_t v = INPORT(BC);
    WZ = BC + dir;
    WRITE(HL,v);
    HL += dir;B--;
    _IOFlags(v,v + (uint8_t)(C + dir));
}

INLINE void Z__OUTBlock(Z80LOCAL *s,int dir) {
    uint8_t v = READ(HL);
    B--;
    OUTPORT(BC,v);
    HL += dir;
    WZ = BC + dir;
    _IOFlags(v,v + L);
}

#define REPEAT(cond)    if (cond) { JUMPBY(-2);WZ = PC + 1;return 5; } return 0;

//
//      The Z80N's : LDIX and the rest don't write a byte that is the same as A. DE always goes up.
//
INLINE void Z_LDX(Z80LOCAL *s,uint16_t from,int dir) {
    uint8_t v = READ(from);
    if (v != A) WRITE(DE,v);
    HL += dir;DE++;BC--;
    uint8_t n = v + A;
    F = (F & (FS | FZ | FC)) | (BC ? FP : 0) | (n & FX) | ((n << 4) & FY);
}
#define REPEATBC()      if (BC != 0) { JUMPBY(-2);WZ = PC + 1;cycles += 5; }

INLINE void Z_LDWS(Z80LOCAL *s) {                                                   // Down a column of Layer 2
    WRITE(DE,READ(HL));
    L++;D++;
    F = z80Inc[D] | (D == 0 ? FC : 0);
}

INLINE uint8_t MIRROR(uint8_t v) {
    v = (v << 4) | (v >> 4);
    v = ((v & 0x33) << 2) | ((v >> 2) & 0x33);
    return ((v & 0x55) << 1) | ((v >> 1) & 0x55);
}

INLINE uint16_t PIXELDN(uint16_t a) {                                               // The byte below, on the ULA's screen
    if ((a & 0x0700) != 0x0700) return a + 0x0100;
    if ((a & 0x00E0) != 0x00E0) return (a & 0xF8FF) + 0x0020;
    return (a & 0xE01F) | ((a + 0x0800) & 0x1800);
}

INLINE int Z_LDI(Z80LOCAL *s) { _LDBlock(1);return 0; }
INLINE int Z_LDD(Z80LOCAL *s) { _LDBlock(-1);return 0; }
INLINE int Z_LDIR(Z80LOCAL *s) { _LDBlock(1);REPEAT(BC != 0); }
INLINE int Z_LDDR(Z80LOCAL *s) { _LDBlock(-1);REPEAT(BC != 0); }
INLINE int Z_CPI(Z80LOCAL *s) { _CPBlock(1);return 0; }
INLINE int Z_CPD(Z80LOCAL *s) { _CPBlock(-1);return 0; }
INLINE int Z_CPIR(Z80LOCAL *s) { _CPBlock(1);REPEAT(BC != 0 && !(F & FZ)); }
INLINE int Z_CPDR(Z80LOCAL *s) { _CPBlock(-1);REPEAT(BC != 0 && !(F & FZ)); }
INLINE int Z_INI(Z80LOCAL *s) { _INBlock(1);return 0; }
INLINE int Z_IND(Z80LOCAL *s) { _INBlock(-1);return 0; }
INLINE int Z_INIR(Z80LOCAL *s) { _INBlock(1);REPEAT(B != 0); }
INLINE int Z_INDR(Z80LOCAL *s) { _INBlock(-1);REPEAT(B != 0); }
INLINE int Z_OUTI(Z80LOCAL *s) { _OUTBlock(1);return 0; }
INLINE int Z_OUTD(Z80LOCAL *s) { _OUTBlock(-1);return 0; }
INLINE int Z_OTIR(Z80LOCAL *s) { _OUTBlock(1);REPEAT(B != 0); }
INLINE int Z_OTDR(Z80LOCAL *s) { _OUTBlock(-1);REPEAT(B != 0); }

//
//      Each unprefixed instruction ends by going straight to the next one's code : the processor
//      guesses where a jump goes by where it is, so it is right more often than with one for all.
//
#define OP(n)   op_##n: case n:
#ifdef Z80_PAGES
#define NEXT    { BEGIN();if (cycles >= s->limit) goto stopped; s->r++;WAITCODE(4);if (s->p >= s->end) goto careful; opcode = *s->p++;goto *where[opcode]; }
#else
#define NEXT    { BEGIN();if (cycles >= s->limit) goto stopped; s->r++;opcode = OPCODE(PC++);goto *where[opcode]; }
#endif

// *******************************************************************************************
//
//                                      The run loop
//
// *******************************************************************************************

/**
 * @brief      Take an interrupt, if there is one and it can be.
 *
 * @return     T-states it took, 0 if none.
 */
INLINE int _Z80Interrupt(Z80LOCAL *s) {
    z80.elapsed = cycles;
    if (z80.nmi) {
        z80.nmi = false;
        z80.halted = false;
        z80.iff1 = false;
        s->r++;
        if (z80.stackless) { SP -= 2;z80.stacklessReturn = true; } else PUSH(PC);
        z80.nmiReturn = PC;
        JUMP(0x0066);WZ = 0x0066;
        return 11;
    }
    if (!z80.irq || !z80.iff1 || z80.eiDelay) return 0;
    z80.halted = false;
    z80.iff1 = z80.iff2 = false;
    s->r++;
    uint8_t vector = Z80_ACKNOWLEDGE();
    PUSH(PC);
    if (z80.im == 2) {
        uint16_t pc = READ16((z80.i << 8) | vector);
        JUMP(pc);WZ = pc;
        return TS(19,2);
    }
    JUMP(0x38);WZ = 0x38;                                                           // IM 1, and IM 0 : the bus is $FF, RST 38
    return 13;
}

/**
 * @brief      Run instructions for (at least) a number of T-states.
 *
 * @param[in]  cyclesWanted  T-states to run
 *
 * @return     T-states run.
 */
int Z80_NAME(int cyclesWanted) {
    Z80LOCAL local = { .a = z80.af.b.h,.f = z80.af.b.l,.r = z80.r };
    Z80LOCAL *s = &local;
    uint16_t ea;
    JUMP(z80.pc);
    static const void *const labels[256] = {
        #include "../src/z80_labels.h"
    };
    const void *const *where = labels;
    __asm__("" : "+r"(where));                                                      // (Kept in a register, not made each time.)
    z80.stop = false;
    while (cycles < cyclesWanted && !z80.stop) {
        REMAP(PC);
        if (z80.irq | z80.nmi) cycles += _Z80Interrupt(s);
        s->limit = cyclesWanted;
        s->waits = z80.waits ? -1 : 0;
        if (z80.eiDelay) { z80.eiDelay = false;s->limit = 0; }                      // After EI : just one instruction
        if (z80.halted) {                                                           // HALT : NOPs, to the end
            int t = TS(4,1);                                                        // (an interrupt can only come
            int n = (cyclesWanted - cycles + t - 1) / t;                            // between calls).
            s->r += n;cycles += n * t;
            break;
        }
        #ifdef CPU_DEBUGGER
        if (z80.breakEnabled) {
            if (PC == z80.breakAddress[0] || PC == z80.breakAddress[1]) { z80.breakHit = true;break; }
            s->limit = 0;                                                           // Look before each instruction
        }
        #endif
        //
        //      Whatever needs one of those looked at again sets the limit to 0, so there is nothing
        //      to check in here.
        //
        do {
            BEGIN();
            s->r++;
            uint8_t opcode;
            #ifdef Z80_PAGES
            WAITCODE(4);
            if (s->p < s->end) opcode = *s->p++;
            else { careful: CAREFUL(PC,opcode); }
            #else
            opcode = OPCODE(PC++);
            #endif
            switch (opcode) {
                #include "../src/z80_main.h"
                OP(0xCB)                                                            // CB : bit instructions
                    opcode = Z_SECOND(s);s->r++;
                    ea = HL;
                    switch (opcode) {
                        #include "../src/z80_cb.h"
                    }
                    break;
                OP(0xED)                                                            // ED : the others
                    opcode = Z_SECOND(s);s->r++;
                    switch (opcode) {
                        #include "../src/z80_ed.h"
                        default:
                            cycles += TS(8,2);break;                                // (NOP)
                    }
                    break;
                OP(0xDD)                                                            // DD and FD : IX and IY
                OP(0xFD) {
                    Z80PAIR *xy = (opcode == 0xDD) ? &z80.ix : &z80.iy;
                    #define XY  (*xy)
                    opcode = Z_SECOND(s);s->r++;
                    if (opcode == 0xCB) {                                           // DD CB d op
                        ea = (uint16_t)(XY.w + (int8_t)IMM());WZ = ea;
                        opcode = IMM();
                        switch (opcode) {
                            #include "../src/z80_indexcb.h"
                        }
                        break;
                    }
                    switch (opcode) {
                        #include "../src/z80_index.h"
                        default:                                                    // Not indexed : the prefix is
                            cycles += TS(4,1);                                      // a NOP, the instruction runs
                            JUMPBY(-1);s->r--;                                      // as it is next time round,
                            z80.eiDelay = true;s->limit = 0;                        // before any interrupt.
                            break;
                    }
                    #undef XY
                    break;
                }
            }
        } while (NOW < s->limit);
        stopped: ;
        BEGIN();
    }
    BEGIN();
    z80.pc = PC;z80.af.b.h = A;z80.af.b.l = F;z80.r = s->r;
    z80.totalCycles += cycles;
    return cycles;
}

#undef cycles
#undef A
#undef F
#undef B
#undef C
#undef D
#undef E
#undef H
#undef L
#undef BC
#undef DE
#undef HL
#undef SP
#undef PC
#undef AF
#undef WZ
#undef FETCH
#undef READ
#undef WRITE
#undef READ16
#undef WRITE16
#undef INPORT
#undef OUTPORT
#undef PUSH
#undef POP
#undef ADD8
#undef ADC8
#undef SUB8
#undef SBC8
#undef CP8
#undef AND8
#undef XOR8
#undef OR8
#undef INC8
#undef DEC8
#undef ADD16
#undef ADC16
#undef SBC16
#undef NEG
#undef DAA
#undef CPL
#undef SCF
#undef CCF
#undef RLCA
#undef RRCA
#undef RLA
#undef RRA
#undef RLC8
#undef RRC8
#undef RL8
#undef RR8
#undef SLA8
#undef SRA8
#undef SLL8
#undef SRL8
#undef _BITFlags
#undef LDAIR
#undef INC_FLAGS
#undef RRD
#undef RLD
#undef EXAFAF
#undef EXX
#undef HALT
#undef _LDBlock
#undef _CPBlock
#undef _IOFlags
#undef _INBlock
#undef _OUTBlock
#undef LDI
#undef LDD
#undef LDIR
#undef LDDR
#undef CPI
#undef CPD
#undef CPIR
#undef CPDR
#undef INI
#undef IND
#undef INIR
#undef INDR
#undef OUTI
#undef OUTD
#undef OTIR
#undef OTDR
#undef POPAF
#undef EI
#undef RETN
#undef INLINE
#undef OP
#undef NEXT
#undef OVERFLOW

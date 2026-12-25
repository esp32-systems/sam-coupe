// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      z80_module.h
//      Purpose :   Z80 CPU : its state, and how a machine runs it.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine includes z80_execute.h, having defined how the CPU reads and writes
//      memory and I/O (see there), which gives it Z80Execute(). So the memory access is
//      inlined, with nothing called through a pointer.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef union {                                                                     // A register pair (little endian :
    uint16_t w;                                                                     // the board and the PC both are).
    struct { uint8_t l,h; } b;
} Z80PAIR;

typedef struct _Z80State {
    Z80PAIR     af,bc,de,hl,ix,iy,sp;                                               // The registers
    Z80PAIR     af_,bc_,de_,hl_;                                                    // The other set (EX AF,AF' and EXX)
    Z80PAIR     wz;                                                                 // MEMPTR, for the undocumented flags of BIT
    uint16_t    pc;
    uint8_t     i,r,r7;                                                             // R : bit 7 (r7) only changes by LD R,A
    uint8_t     im;                                                                 // Interrupt mode 0-2
    bool        iff1,iff2;
    bool        halted;
    bool        eiDelay;                                                            // No interrupt after EI, until the next one
    bool        irq;                                                                // The interrupt line (held, level)
    bool        nmi;                                                                // NMI waiting (an edge)
    bool        stop;                                                               // Set by the machine : return after this
                                                                                    // instruction
    bool        waits;                                                              // Each byte read takes one more (28MHz)
    bool        stackless;                                                          // An NMI keeps its return address here :
    bool        stacklessReturn;                                                    // and one has
    uint16_t    nmiReturn;
    int         elapsed;                                                            // T-states run by this call, up to this
                                                                                    // instruction (when the machine is called)
    uint64_t    totalCycles;                                                        // T-states since it started
    int         breakAddress[2];                                                    // Stop before these (the debugger), -1 none
    bool        breakEnabled;                                                       // Check them
    bool        breakHit;                                                           // Stopped at one
} Z80STATE;

extern Z80STATE z80;

void Z80Reset(void);
void Z80SetIRQ(bool on);                                                            // The INT line, level : on until cleared
void Z80NMI(void);
int Z80Disassemble(uint16_t address,char *buffer,uint8_t (*read)(uint16_t a));      // One instruction, returns its length

//
//      Z80Execute(cycles) runs at least that many T-states (whole instructions) and returns
//      how many it ran ; it stops early on a breakpoint (breakHit). It is defined by
//      z80_execute.h, in the machine's file. Under the debugger (CPU_DEBUGGER), it is the
//      debugger's, which calls Z80ExecuteInstructions(), the emulator's.
//
int Z80Execute(int cycles);
int Z80ExecuteInstructions(int cycles);

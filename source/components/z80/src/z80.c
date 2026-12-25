// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      z80.c
//      Purpose :   Z80 CPU : its state, flag tables, reset, interrupts and disassembler.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include "z80_module.h"

Z80STATE z80;

//
//      S, Z, X, Y (bits 7, 6, 5, 3) of a result ; and the same with parity (bit 2, set if
//      the number of bits set is even). Made at compile time, so they are constants.
//
#define _SZ(n)      (((n) & 0xA8) | ((n) == 0 ? 0x40 : 0))
#define _PAR(n)     ((((n) ^ ((n) >> 1) ^ ((n) >> 2) ^ ((n) >> 3) ^ ((n) >> 4) ^ ((n) >> 5) ^ ((n) >> 6) ^ ((n) >> 7)) & 1) ? 0 : 0x04)
#define _R4(f,n)    f(n),f(n+1),f(n+2),f(n+3)
#define _R16(f,n)   _R4(f,n),_R4(f,n+4),_R4(f,n+8),_R4(f,n+12)
#define _R64(f,n)   _R16(f,n),_R16(f,n+16),_R16(f,n+32),_R16(f,n+48)
#define _R256(f)    _R64(f,0),_R64(f,64),_R64(f,128),_R64(f,192)
#define _SZP(n)     (_SZ(n) | _PAR(n))

const uint8_t z80SZ[256] = { _R256(_SZ) };
const uint8_t z80SZP[256] = { _R256(_SZP) };

//
//      The flags for INC and DEC, but C, by the result.
//
#define _INC(n)     (_SZ(n) | (((n) & 15) == 0 ? 0x10 : 0) | ((n) == 0x80 ? 0x04 : 0))
#define _DEC(n)     (_SZ(n) | (((n) & 15) == 15 ? 0x10 : 0) | ((n) == 0x7F ? 0x04 : 0) | 0x02)

const uint8_t z80Inc[256] = { _R256(_INC) };
const uint8_t z80Dec[256] = { _R256(_DEC) };

/**
 * @brief      Reset the Z80 : PC, I, R and the interrupt state are cleared ; the other
 *             registers are $FFFF, as they usually are on a real one.
 */
void Z80Reset(void) {
    uint64_t total = z80.totalCycles;
    int b0 = z80.breakAddress[0],b1 = z80.breakAddress[1];
    bool be = z80.breakEnabled;
    memset(&z80,0,sizeof(z80));
    z80.af.w = z80.bc.w = z80.de.w = z80.hl.w = z80.ix.w = z80.iy.w = z80.sp.w = 0xFFFF;
    z80.af_.w = z80.bc_.w = z80.de_.w = z80.hl_.w = 0xFFFF;
    z80.totalCycles = total;
    z80.breakAddress[0] = b0;z80.breakAddress[1] = b1;z80.breakEnabled = be;
}

/**
 * @brief      The INT line : on (low) until the hardware clears it.
 */
void Z80SetIRQ(bool on) {
    z80.irq = on;
}

/**
 * @brief      An NMI (taken before the next instruction).
 */
void Z80NMI(void) {
    z80.nmi = true;
}

// *******************************************************************************************
//
//                                      Disassembler
//
// *******************************************************************************************

static const char *r8[] = { "B","C","D","E","H","L","(HL)","A" };
static const char *rp[] = { "BC","DE","HL","SP" };
static const char *rp2[] = { "BC","DE","HL","AF" };
static const char *cc[] = { "NZ","Z","NC","C","PO","PE","P","M" };
static const char *alu[] = { "ADD A,","ADC A,","SUB ","SBC A,","AND ","XOR ","OR ","CP " };
static const char *rot[] = { "RLC","RRC","RL","RR","SLA","SRA","SLL","SRL" };
static const char *blk[4][4] = { { "LDI","CPI","INI","OUTI" },{ "LDD","CPD","IND","OUTD" },
                                  { "LDIR","CPIR","INIR","OTIR" },{ "LDDR","CPDR","INDR","OTDR" } };

static uint8_t (*rd)(uint16_t a);
static uint16_t pos;
static const char *ixName;                                                          // "IX", "IY" or NULL
static int disp;                                                                    // The (IX+d) displacement
static bool haveDisp;

static uint8_t _Byte(void) { return rd(pos++); }
static uint16_t _Word(void) { uint16_t v = rd(pos) | (rd(pos + 1) << 8);pos += 2;return v; }

//
//      A register's name, with IX / IY in place of HL : (IX+d) reads its displacement.
//
static const char *_R(int r,char *buf,bool plain) {
    if (ixName == NULL || plain) {
        if (r != 6 || ixName == NULL) return r8[r];
    }
    if (r == 4) { sprintf(buf,"%sH",ixName);return buf; }
    if (r == 5) { sprintf(buf,"%sL",ixName);return buf; }
    if (r == 6) {
        if (!haveDisp) { disp = (int8_t)_Byte();haveDisp = true; }
        sprintf(buf,"(%s%c$%02X)",ixName,disp < 0 ? '-' : '+',disp < 0 ? -disp : disp);
        return buf;
    }
    return r8[r];
}

static const char *_HL(void) { return ixName ? ixName : "HL"; }

static void _Main(uint8_t op,char *out) {
    int x = op >> 6,y = (op >> 3) & 7,z = op & 7,p = y >> 1,q = y & 1;
    char b1[16],b2[16];
    const char *rpn[4] = { rp[0],rp[1],_HL(),rp[3] };
    const char *rp2n[4] = { rp2[0],rp2[1],_HL(),rp2[3] };
    switch (x) {
        case 0:
            switch (z) {
                case 0:
                    if (y == 0) strcpy(out,"NOP");
                    else if (y == 1) strcpy(out,"EX AF,AF'");
                    else {
                        int8_t d = (int8_t)_Byte();
                        uint16_t t = pos + d;
                        if (y == 2) sprintf(out,"DJNZ $%04X",t);
                        else if (y == 3) sprintf(out,"JR $%04X",t);
                        else sprintf(out,"JR %s,$%04X",cc[y-4],t);
                    }
                    break;
                case 1:
                    if (q == 0) sprintf(out,"LD %s,$%04X",rpn[p],_Word());
                    else sprintf(out,"ADD %s,%s",_HL(),rpn[p]);
                    break;
                case 2:
                    if (p == 0) strcpy(out,q ? "LD A,(BC)" : "LD (BC),A");
                    else if (p == 1) strcpy(out,q ? "LD A,(DE)" : "LD (DE),A");
                    else if (p == 2) { uint16_t a = _Word();if (q) sprintf(out,"LD %s,($%04X)",_HL(),a); else sprintf(out,"LD ($%04X),%s",a,_HL()); }
                    else { uint16_t a = _Word();if (q) sprintf(out,"LD A,($%04X)",a); else sprintf(out,"LD ($%04X),A",a); }
                    break;
                case 3: sprintf(out,"%s %s",q ? "DEC" : "INC",rpn[p]);break;
                case 4: sprintf(out,"INC %s",_R(y,b1,false));break;
                case 5: sprintf(out,"DEC %s",_R(y,b1,false));break;
                case 6: { const char *r = _R(y,b1,false);sprintf(out,"LD %s,$%02X",r,_Byte());break; }
                case 7: { static const char *n[] = { "RLCA","RRCA","RLA","RRA","DAA","CPL","SCF","CCF" };strcpy(out,n[y]);break; }
            }
            break;
        case 1:
            if (y == 6 && z == 6) { strcpy(out,"HALT");break; }
            {
                bool mem = (y == 6 || z == 6);
                const char *d = _R(y,b1,mem && y != 6);
                const char *s = _R(z,b2,mem && z != 6);
                sprintf(out,"LD %s,%s",d,s);
            }
            break;
        case 2: sprintf(out,"%s%s",alu[y],_R(z,b1,false));break;
        case 3:
            switch (z) {
                case 0: sprintf(out,"RET %s",cc[y]);break;
                case 1:
                    if (q == 0) sprintf(out,"POP %s",rp2n[p]);
                    else if (p == 0) strcpy(out,"RET");
                    else if (p == 1) strcpy(out,"EXX");
                    else if (p == 2) sprintf(out,"JP (%s)",_HL());
                    else sprintf(out,"LD SP,%s",_HL());
                    break;
                case 2: sprintf(out,"JP %s,$%04X",cc[y],_Word());break;
                case 3:
                    if (y == 0) sprintf(out,"JP $%04X",_Word());
                    else if (y == 2) sprintf(out,"OUT ($%02X),A",_Byte());
                    else if (y == 3) sprintf(out,"IN A,($%02X)",_Byte());
                    else if (y == 4) sprintf(out,"EX (SP),%s",_HL());
                    else if (y == 5) strcpy(out,"EX DE,HL");
                    else if (y == 6) strcpy(out,"DI");
                    else if (y == 7) strcpy(out,"EI");
                    break;
                case 4: sprintf(out,"CALL %s,$%04X",cc[y],_Word());break;
                case 5:
                    if (q == 0) sprintf(out,"PUSH %s",rp2n[p]);
                    else sprintf(out,"CALL $%04X",_Word());
                    break;
                case 6: sprintf(out,"%s$%02X",alu[y],_Byte());break;
                case 7: sprintf(out,"RST $%02X",y * 8);break;
            }
            break;
    }
}

static void _CB(uint8_t op,char *out,const char *target) {
    int x = op >> 6,y = (op >> 3) & 7;
    if (x == 0) sprintf(out,"%s %s",rot[y],target);
    else sprintf(out,"%s %d,%s",x == 1 ? "BIT" : (x == 2 ? "RES" : "SET"),y,target);
}

static void _ED(uint8_t op,char *out) {
    int x = op >> 6,y = (op >> 3) & 7,z = op & 7,p = y >> 1,q = y & 1;
    if (x == 2 && z <= 3 && y >= 4) { strcpy(out,blk[y-4][z]);return; }
    if (x != 1) { strcpy(out,"NOP*");return; }
    switch (z) {
        case 0: if (y == 6) strcpy(out,"IN F,(C)"); else sprintf(out,"IN %s,(C)",r8[y]);break;
        case 1: if (y == 6) strcpy(out,"OUT (C),0"); else sprintf(out,"OUT (C),%s",r8[y]);break;
        case 2: sprintf(out,"%s HL,%s",q ? "ADC" : "SBC",rp[p]);break;
        case 3: { uint16_t a = _Word();if (q) sprintf(out,"LD %s,($%04X)",rp[p],a); else sprintf(out,"LD ($%04X),%s",a,rp[p]);break; }
        case 4: strcpy(out,"NEG");break;
        case 5: strcpy(out,y == 1 ? "RETI" : "RETN");break;
        case 6: sprintf(out,"IM %d",(int)("\0\0\1\2\0\0\1\2"[y]));break;
        case 7: { static const char *n[] = { "LD I,A","LD R,A","LD A,I","LD A,R","RRD","RLD","NOP*","NOP*" };strcpy(out,n[y]);break; }
    }
}

/**
 * @brief      Disassemble one instruction.
 *
 * @param[in]  address  Where it is
 * @param      buffer   Its text (at least 24 characters)
 * @param[in]  read     Reads a byte of memory (with no side effects)
 *
 * @return     Its length in bytes.
 */
int Z80Disassemble(uint16_t address,char *buffer,uint8_t (*read)(uint16_t a)) {
    rd = read;pos = address;ixName = NULL;haveDisp = false;
    uint8_t op = _Byte();
    if (op == 0xDD || op == 0xFD) {
        ixName = (op == 0xDD) ? "IX" : "IY";
        op = _Byte();
        if (op == 0xCB) {                                                           // DD CB d op
            char target[16];
            disp = (int8_t)_Byte();haveDisp = true;
            uint8_t o = _Byte();
            sprintf(target,"(%s%c$%02X)",ixName,disp < 0 ? '-' : '+',disp < 0 ? -disp : disp);
            _CB(o,buffer,target);
            if ((o & 7) != 6 && (o >> 6) != 1) { strcat(buffer,",");strcat(buffer,r8[o & 7]); }
            return (uint16_t)(pos - address);
        }
        if (op == 0xDD || op == 0xFD || op == 0xED) {                               // A prefix on its own
            strcpy(buffer,"NOP*");
            return 1;
        }
    }
    if (op == 0xCB) {                                                               // (The byte is read first : the
        uint8_t cb = _Byte();                                                       // order arguments are worked out
        _CB(cb,buffer,r8[cb & 7]);                                                  // in is not fixed.)
    }
    else if (op == 0xED) _ED(_Byte(),buffer);
    else _Main(op,buffer);
    return (uint16_t)(pos - address);
}

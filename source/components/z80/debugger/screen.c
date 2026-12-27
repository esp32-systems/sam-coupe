// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      screen.c
//      Purpose :   Z80 debugger screen, as a grid of characters.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A grid of GRID_WIDTH x GRID_HEIGHT characters (5 x 7 font in 6 x 8 cells), which
//      platform.c shows. Columns are from 0, after a blank column on the left :
//
//          Rows 0-15, columns 0-21     Disassembly from the code address
//          Rows 0-12, columns 24-32    Registers : AF BC DE HL IX IY SP PC, the other set,
//                                      I, R and IM
//          Rows 0-7, columns 35-37     Flags S Z Y H X P N C, one a line
//          Rows 9-11, columns 34-39    Interrupts (IFF1, halted), the breakpoint
//          Rows 13-15                  The machine's lines 0 and 1 (the banks, the line), and
//                                      cycles. Its lines 2 and 3 are at the right of rows 12 and 8
//          Row 16                      The page the memory is, if it isn't what the Z80 sees
//          Rows 17-24                  Memory from the data address
//

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "z80_module.h"
#include "z80_debugger.h"
#include "debugger_local.h"

#define CODE_LINES      (16)
#define MEMORY_LINES    (8)
#define MEMORY_WIDTH    (38)
#define LEFT_MARGIN     (1)

DBGCELL dbgGrid[GRID_HEIGHT][GRID_WIDTH];
uint8_t dbgRowShift[GRID_HEIGHT];
static DBGCELL work[GRID_HEIGHT][GRID_WIDTH];
static uint8_t workShift[GRID_HEIGHT];
const uint16_t dbgColours[5] = { 0x004,0x0F0,0x0FF,0xFF0,0xF00 };

static __attribute__((noinline)) void _Text(int col,int row,const char *text,int colour,int background) {
    for (col += LEFT_MARGIN;*text != '\0' && col < GRID_WIDTH - LEFT_MARGIN;text++,col++) {
        int c = (uint8_t)*text;
        if (c < 0x20 || c > 0x7F) c = '?';
        work[row][col].character = c;
        work[row][col].colours = (colour << 4) | background;
    }
}

static void _Hex(int col,int row,uint32_t value,int digits,int colour,int background) {
    char buffer[12];
    snprintf(buffer,sizeof(buffer),"%0*X",digits,(unsigned)value);
    _Text(col,row,buffer,colour,background);
}

/**
 * @brief      Make an instruction lower case, but not its hexadecimal numbers.
 */
static void _LowerCase(char *s) {
    bool isNumber = false;
    for (;*s != '\0';s++) {
        if (*s == '$') isNumber = true;
        else if (!isxdigit((uint8_t)*s)) isNumber = false;
        if (!isNumber) *s = tolower((uint8_t)*s);
    }
}

/**
 * @brief      A line of the machine's own : names and values in turn, with a tab between each, "LN\t123\tBK\t4". They go under
 *             the registers, the names and values each in their own columns.
 *
 * @param[in]  row     Where
 * @param[in]  first   0, or 2 to start in the right hand pair of columns
 * @param[in]  end     The column to stop before
 */
static void _Fields(int row,int first,int end,const char *text) {
    static const uint8_t columns[5] = { 23,27,33,36,40 };                           // Name, value, name, value
    for (int i = first;i < 4;i++) {
        const char *tab = strchr(text,'\t');
        int length = (tab != NULL) ? (int)(tab - text) : (int)strlen(text),room = ((tab != NULL) ? columns[i + 1] : end) - columns[i];
        char part[20];
        if (tab != NULL && (i & 1)) room--;                                         // (A space before the next name)
        if (columns[i] + room > end) room = end - columns[i];
        if (length > room) length = room;
        if (length > 0) { memcpy(part,text,length);part[length] = '\0';_Text(columns[i],row,part,(i & 1) ? DBG_DATA : DBG_ADDRESS,DBG_BACKGROUND); }
        if (tab == NULL) return;
        text = tab + 1;
    }
}

static uint64_t frameStart = 0;                                                     // The cycle count when this frame began

/**
 * @brief      The machine calls this when each frame begins.
 */
void DBGNewFrame(void) { frameStart = z80.totalCycles; }

static void _Cycles(int col,int row) {                                              // Since then (a reset can put the count back)
    char buffer[12];
    const uint64_t now = z80.totalCycles;
    snprintf(buffer,sizeof(buffer),"%u",(unsigned)(now < frameStart ? now : now - frameStart));
    _Text(col,row,buffer,DBG_DATA,DBG_BACKGROUND);
}

/**
 * @brief      Fill the grid with the debugger screen.
 */
void DBGDrawScreen(void) {
    for (int row = 0;row < GRID_HEIGHT;row++) {
        workShift[row] = 0;
        for (int col = 0;col < GRID_WIDTH;col++) {
            work[row][col].character = ' ';
            work[row][col].colours = DBG_BACKGROUND;
        }
    }
    char buffer[48];
    uint16_t a = dbg.codeAddress;                                                   // Disassembly
    for (int row = 0;row < CODE_LINES;row++) {
        bool isPC = (a == z80.pc);
        _Hex(0,row,a,4,isPC ? DBG_HIGHLIGHT : DBG_ADDRESS,(a == dbg.breakpoint) ? DBG_BREAKPOINT : DBG_BACKGROUND);
        int size = Z80Disassemble(a,buffer,dbgPeek);
        _LowerCase(buffer);
        buffer[17] = '\0';
        _Text(5,row,buffer,isPC ? DBG_HIGHLIGHT : DBG_DATA,DBG_BACKGROUND);
        a += size;
    }

    struct { const char *name;uint16_t value; } regs[] = {                          // Registers
        { "AF",z80.af.w },{ "BC",z80.bc.w },{ "DE",z80.de.w },{ "HL",z80.hl.w },
        { "IX",z80.ix.w },{ "IY",z80.iy.w },{ "SP",z80.sp.w },{ "PC",z80.pc },
        { "AF'",z80.af_.w },{ "BC'",z80.bc_.w },{ "DE'",z80.de_.w },{ "HL'",z80.hl_.w }
    };
    for (int i = 0;i < 12;i++) {
        _Text(23,i,regs[i].name,DBG_ADDRESS,DBG_BACKGROUND);
        _Hex(27,i,regs[i].value,4,DBG_DATA,DBG_BACKGROUND);
    }
    _Text(23,12,"IR",DBG_ADDRESS,DBG_BACKGROUND);
    _Hex(27,12,(z80.i << 8) | (z80.r & 0x7F) | z80.r7,4,DBG_DATA,DBG_BACKGROUND);

    static const char *flags[8] = { "S","Z","Y","H","X","P","N","C" };              // Flags, 0 or 1
    for (int i = 0;i < 8;i++) {
        _Text(34,i,flags[i],DBG_ADDRESS,DBG_BACKGROUND);
        _Text(36,i,(z80.af.b.l & (0x80 >> i)) ? "1" : "0",DBG_DATA,DBG_BACKGROUND);
    }
    _Text(33,9,"IM",DBG_ADDRESS,DBG_BACKGROUND);
    _Hex(36,9,z80.im,1,DBG_DATA,DBG_BACKGROUND);
    _Text(33,10,z80.iff1 ? "EI" : "DI",DBG_DATA,DBG_BACKGROUND);
    if (z80.halted) _Text(36,10,"HLT",DBG_HIGHLIGHT,DBG_BACKGROUND);
    _Text(33,11,"BP",DBG_ADDRESS,DBG_BACKGROUND);
    if (dbg.breakpoint >= 0) _Hex(36,11,dbg.breakpoint,4,DBG_DATA,DBG_BACKGROUND);
    else _Text(36,11,"----",DBG_DATA,DBG_BACKGROUND);

    if (dbgInfo != NULL) {                                                          // The machine's own lines
        static const uint8_t rows[4] = { 13,14,12,8 };                              // The last two only have a name and a value
        for (int i = 0;i < 4;i++) {
            buffer[0] = '\0';
            dbgInfo(i,buffer);
            _Fields(rows[i],(i < 2) ? 0 : 2,40,buffer);
        }
    }
    _Text(23,15,"CY",DBG_ADDRESS,DBG_BACKGROUND);
    _Cycles(27,15);

    if (dbg.page >= 0) {                                                            // Which page the memory is
        snprintf(buffer,sizeof(buffer),"Page %d",dbg.page);
        _Text(0,CODE_LINES,buffer,DBG_HIGHLIGHT,DBG_BACKGROUND);
    }
    a = dbg.dataAddress;                                                            // Memory, centred.
    for (int row = CODE_LINES+1;row < CODE_LINES+1+MEMORY_LINES;row++) {
        workShift[row] = (GRID_WIDTH - 2 * LEFT_MARGIN - MEMORY_WIDTH) * CELL_WIDTH / 2;
        _Hex(0,row,a,4,DBG_ADDRESS,DBG_BACKGROUND);
        for (int col = 0;col < 8;col++) {
            uint8_t c = DBGReadData(a);
            _Hex(5+col*3,row,c,2,DBG_DATA,DBG_BACKGROUND);
            char ch[2] = { (char)((c >= 0x20 && c < 0x7F) ? c : '.'),'\0' };
            _Text(30+col,row,ch,DBG_DATA,DBG_BACKGROUND);
            a++;
        }
    }

    for (int row = 0;row < GRID_HEIGHT;row++) {                                     // Copy the changes to the screen.
        dbgRowShift[row] = workShift[row];
        for (int col = 0;col < GRID_WIDTH;col++) {
            if (work[row][col].character != dbgGrid[row][col].character ||
                        work[row][col].colours != dbgGrid[row][col].colours) dbgGrid[row][col] = work[row][col];
        }
    }
}

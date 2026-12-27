// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      screen.c
//      Purpose :   2A03 debugger screen, as a grid of characters.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A grid of GRID_WIDTH x GRID_HEIGHT characters (5 x 7 font in 6 x 8 cells), which
//      platform.c shows. Columns are from 0, after a blank column on the left :
//
//          Rows 0-15, columns 0-21     Disassembly from the code address
//          Rows 0-7, columns 24-32     Registers, and the interrupt's address
//          Rows 0-7, columns 35-37     Flags N V - B D I Z C, one a line
//          Rows 9-11, columns 34-39    Interrupt, waiting, the breakpoint
//          Rows 8-15, columns 24-      The machine's lines, then cycles
//          Rows 17-24                  Memory from the data address
//

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "cpu2a03.h"
#include "a03_debugger.h"
#include "debugger_local.h"

#define CODE_LINES      (16)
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
        bool isPC = (a == a03.pc);
        _Hex(0,row,a,4,isPC ? DBG_HIGHLIGHT : DBG_ADDRESS,(a == dbg.breakpoint) ? DBG_BREAKPOINT : DBG_BACKGROUND);
        int size = A03Disassemble(a,dbgPeek,buffer);
        _LowerCase(buffer);
        buffer[17] = '\0';
        _Text(5,row,buffer,isPC ? DBG_HIGHLIGHT : DBG_DATA,DBG_BACKGROUND);
        a += size;
    }

    struct { const char *name;int value,digits; } regs[] = {                        // Registers
        { "A",a03.a,2 },{ "X",a03.x,2 },{ "Y",a03.y,2 },{ "SP",0x100 + a03.s,4 },{ "PC",a03.pc,4 },
        { "IRQ",dbgPeek(0xFFFE) + dbgPeek(0xFFFF) * 256,4 }
    };
    for (int i = 0;i < 6;i++) {
        _Text(23,i,regs[i].name,DBG_ADDRESS,DBG_BACKGROUND);
        _Hex(27,i,regs[i].value,regs[i].digits,DBG_DATA,DBG_BACKGROUND);
    }

    static const char *flags[8] = { "N","V","-","B","D","I","Z","C" };              // Flags, 0 or 1
    for (int i = 0;i < 8;i++) {
        _Text(34,i,flags[i],DBG_ADDRESS,DBG_BACKGROUND);
        _Text(36,i,(a03.p & (0x80 >> i)) ? "1" : "0",DBG_DATA,DBG_BACKGROUND);
    }
    if (A03_PASSED(a03.cycle,a03.irqAt)) _Text(33,9,"IRQ",DBG_HIGHLIGHT,DBG_BACKGROUND);
    if (a03.isJammed) _Text(33,10,"JAM",DBG_HIGHLIGHT,DBG_BACKGROUND);
    _Text(33,11,"BP",DBG_ADDRESS,DBG_BACKGROUND);
    if (dbg.breakpoint >= 0) _Hex(36,11,dbg.breakpoint,4,DBG_DATA,DBG_BACKGROUND);
    else _Text(36,11,"----",DBG_DATA,DBG_BACKGROUND);

    if (dbgInfo != NULL) {                                                          // The machine's own lines
        for (int i = 0;i < 7;i++) {
            buffer[0] = '\0';
            dbgInfo(i,buffer);
            _Fields(8 + i,0,(i >= 1 && i <= 3) ? 32 : 40,buffer);                   // (Not over the breakpoint)
        }
    }
    if (dbg.page >= 0) { _Text(23,6,"PAGE",DBG_HIGHLIGHT,DBG_BACKGROUND);_Hex(28,6,dbg.page,3,DBG_HIGHLIGHT,DBG_BACKGROUND); } // What the memory below is
    _Text(23,15,"CY",DBG_ADDRESS,DBG_BACKGROUND);
    snprintf(buffer,sizeof(buffer),"%u",(unsigned)(a03.cycle - dbgFrameStart));     // In this frame
    _Text(27,15,buffer,DBG_DATA,DBG_BACKGROUND);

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

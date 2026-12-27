// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      a03_disassemble.c
//      Purpose :   6502 disassembler (the 2A03, with its undocumented instructions), for the debugger.
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The undocumented opcodes have the names that most assemblers use. Relative branches show the address they reach. BRK is shown as one byte.
//      Mnemonics are in lower case.
//
// *******************************************************************************************

#include <stdio.h>
#include "cpu2a03.h"

enum { IMP,ACC,IMM,ZP,ZPX,ZPY,IZX,IZY,ABS,ABX,ABY,IND,REL };

static const struct { const char name[4];uint8_t mode; } ops[256] = {
    {"brk",0},{"ora",6},{"jam",0},{"slo",6},{"nop",3},{"ora",3},{"asl",3},{"slo",3},
    {"php",0},{"ora",2},{"asl",1},{"anc",2},{"nop",8},{"ora",8},{"asl",8},{"slo",8},
    {"bpl",12},{"ora",7},{"jam",0},{"slo",7},{"nop",4},{"ora",4},{"asl",4},{"slo",4},
    {"clc",0},{"ora",10},{"nop",0},{"slo",10},{"nop",9},{"ora",9},{"asl",9},{"slo",9},
    {"jsr",8},{"and",6},{"jam",0},{"rla",6},{"bit",3},{"and",3},{"rol",3},{"rla",3},
    {"plp",0},{"and",2},{"rol",1},{"anc",2},{"bit",8},{"and",8},{"rol",8},{"rla",8},
    {"bmi",12},{"and",7},{"jam",0},{"rla",7},{"nop",4},{"and",4},{"rol",4},{"rla",4},
    {"sec",0},{"and",10},{"nop",0},{"rla",10},{"nop",9},{"and",9},{"rol",9},{"rla",9},
    {"rti",0},{"eor",6},{"jam",0},{"sre",6},{"nop",3},{"eor",3},{"lsr",3},{"sre",3},
    {"pha",0},{"eor",2},{"lsr",1},{"alr",2},{"jmp",8},{"eor",8},{"lsr",8},{"sre",8},
    {"bvc",12},{"eor",7},{"jam",0},{"sre",7},{"nop",4},{"eor",4},{"lsr",4},{"sre",4},
    {"cli",0},{"eor",10},{"nop",0},{"sre",10},{"nop",9},{"eor",9},{"lsr",9},{"sre",9},
    {"rts",0},{"adc",6},{"jam",0},{"rra",6},{"nop",3},{"adc",3},{"ror",3},{"rra",3},
    {"pla",0},{"adc",2},{"ror",1},{"arr",2},{"jmp",11},{"adc",8},{"ror",8},{"rra",8},
    {"bvs",12},{"adc",7},{"jam",0},{"rra",7},{"nop",4},{"adc",4},{"ror",4},{"rra",4},
    {"sei",0},{"adc",10},{"nop",0},{"rra",10},{"nop",9},{"adc",9},{"ror",9},{"rra",9},
    {"nop",2},{"sta",6},{"nop",2},{"sax",6},{"sty",3},{"sta",3},{"stx",3},{"sax",3},
    {"dey",0},{"nop",2},{"txa",0},{"xaa",2},{"sty",8},{"sta",8},{"stx",8},{"sax",8},
    {"bcc",12},{"sta",7},{"jam",0},{"sha",7},{"sty",4},{"sta",4},{"stx",5},{"sax",5},
    {"tya",0},{"sta",10},{"txs",0},{"tas",10},{"shy",9},{"sta",9},{"shx",10},{"sha",10},
    {"ldy",2},{"lda",6},{"ldx",2},{"lax",6},{"ldy",3},{"lda",3},{"ldx",3},{"lax",3},
    {"tay",0},{"lda",2},{"tax",0},{"lax",2},{"ldy",8},{"lda",8},{"ldx",8},{"lax",8},
    {"bcs",12},{"lda",7},{"jam",0},{"lax",7},{"ldy",4},{"lda",4},{"ldx",5},{"lax",5},
    {"clv",0},{"lda",10},{"tsx",0},{"las",10},{"ldy",9},{"lda",9},{"ldx",10},{"lax",10},
    {"cpy",2},{"cmp",6},{"nop",2},{"dcp",6},{"cpy",3},{"cmp",3},{"dec",3},{"dcp",3},
    {"iny",0},{"cmp",2},{"dex",0},{"axs",2},{"cpy",8},{"cmp",8},{"dec",8},{"dcp",8},
    {"bne",12},{"cmp",7},{"jam",0},{"dcp",7},{"nop",4},{"cmp",4},{"dec",4},{"dcp",4},
    {"cld",0},{"cmp",10},{"nop",0},{"dcp",10},{"nop",9},{"cmp",9},{"dec",9},{"dcp",9},
    {"cpx",2},{"sbc",6},{"nop",2},{"isc",6},{"cpx",3},{"sbc",3},{"inc",3},{"isc",3},
    {"inx",0},{"sbc",2},{"nop",0},{"sbc",2},{"cpx",8},{"sbc",8},{"inc",8},{"isc",8},
    {"beq",12},{"sbc",7},{"jam",0},{"isc",7},{"nop",4},{"sbc",4},{"inc",4},{"isc",4},
    {"sed",0},{"sbc",10},{"nop",0},{"isc",10},{"nop",9},{"sbc",9},{"inc",9},{"isc",9},
};

static const uint8_t lengths[13] = { 1,1,2,2,2,2,2,2,3,3,3,3,2 };

/**
 * @brief      Disassemble one instruction.
 *
 * @param[in]  address  Where it is
 * @param[in]  read     Reads memory (without side effects)
 * @param      buffer   The text (at least 20 characters)
 *
 * @return     Its length in bytes.
 */
int A03Disassemble(uint16_t address,uint8_t (*read)(uint16_t),char *buffer) {
    uint8_t op = read(address);
    uint8_t b1 = read((uint16_t)(address + 1)),b2 = read((uint16_t)(address + 2));
    uint16_t w = b1 | (b2 << 8);
    const char *n = ops[op].name;
    switch(ops[op].mode) {
        case IMP:   snprintf(buffer,20,"%s",n);break;
        case ACC:   snprintf(buffer,20,"%s a",n);break;
        case IMM:   snprintf(buffer,20,"%s #$%02X",n,b1);break;
        case ZP:    snprintf(buffer,20,"%s $%02X",n,b1);break;
        case ZPX:   snprintf(buffer,20,"%s $%02X,X",n,b1);break;
        case ZPY:   snprintf(buffer,20,"%s $%02X,Y",n,b1);break;
        case IZX:   snprintf(buffer,20,"%s ($%02X,X)",n,b1);break;
        case IZY:   snprintf(buffer,20,"%s ($%02X),Y",n,b1);break;
        case ABS:   snprintf(buffer,20,"%s $%04X",n,w);break;
        case ABX:   snprintf(buffer,20,"%s $%04X,X",n,w);break;
        case ABY:   snprintf(buffer,20,"%s $%04X,Y",n,w);break;
        case IND:   snprintf(buffer,20,"%s ($%04X)",n,w);break;
        case REL:   snprintf(buffer,20,"%s $%04X",n,(uint16_t)(address + 2 + (int8_t)b1));break;
    }
    return lengths[ops[op].mode];
}

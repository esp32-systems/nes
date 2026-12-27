// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      a03_execute.h
//      Purpose :   Ricoh 2A03's processor : a 6502 without decimal mode, exact to the cycle
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      This is included by ONE C file, the machine's, after defining how memory is read and written, so that is compiled into it :
//
//          A03_RAM                     The 2K that has pages 0 and 1
//          A03_PAGE_READ(a)            A pointer to add the address to, for the 2K that it is in, or NULL if it isn't plain memory
//          A03_PAGE_WRITE(a)
//          A03_SLOW_READ(a)            For those. a03.cycle is the time, and a03.bus what was last on the bus
//          A03_SLOW_WRITE(a,d)
//          A03_DMA(a)                  Do the DMA that is due, while this read waits. It moves a03.cycle on
//          A03_EVENT()                 a03.eventAt has come
//
//      Every cycle of a 6502 reads or writes something, and each does here, in the right order, with the ones whose value isn't
//      used : a register may see them. So there is no table of cycles.
//
//      Two of the cycles of every instruction are the same : its opcode, and the byte after it, whether it wants that or not. They are
//      read before the instruction is looked at.
//
//      Interrupts : the 6502 looks at its lines at the end of an instruction's last but one cycle. The machine says when a line
//      went low (it can be told late, as only the time counts), and this works out whether that was soon enough.
//

#pragma once

#include "cpu2a03.h"

#define A03_LIKELY(x)   __builtin_expect(!!(x),1)
#define A03_UNLIKELY(x) __builtin_expect(!!(x),0)

//
//      Reading and writing. cycle and bus are locals of A03Execute().
//
#define WAITDMA(ad)     if (A03_UNLIKELY(A03_PASSED(cycle,a03.dmaAt))) { a03.cycle = cycle;a03.bus = bus;A03_DMA(ad);cycle = a03.cycle;bus = a03.bus; }
#define RD(ad) ({                                                                                           \
    const uint32_t _a = (ad);                                                                               \
    WAITDMA(_a);                                                                                            \
    const uint8_t *_p = A03_PAGE_READ(_a);                                                                  \
    if (A03_LIKELY(_p != NULL)) bus = _p[_a];                                                               \
    else { a03.cycle = cycle;a03.bus = bus;bus = A03_SLOW_READ(_a); }                                       \
    cycle++;                                                                                                \
    bus; })
#define WR(ad,d) {                                                                                          \
    const uint32_t _a = (ad);                                                                               \
    bus = (d);                                                                                              \
    uint8_t *_p = A03_PAGE_WRITE(_a);                                                                       \
    if (A03_LIKELY(_p != NULL)) _p[_a] = bus;                                                               \
    else { a03.cycle = cycle;a03.bus = bus;A03_SLOW_WRITE(_a,bus); }                                        \
    cycle++; }
#define RDZ(ad) ({ const uint32_t _a = (ad);WAITDMA(_a);bus = A03_RAM[_a];cycle++;bus; })                   // Pages 0 and 1
#define WRZ(ad,d)       { bus = (d);A03_RAM[ad] = bus;cycle++; }

//
//      Flags held separately : N is bit 7 of fN, Z is set if fZ is zero, the others 0 or 1.
//
#define GETP()          ((fN & 0x80) | (fV << 6) | A03_P_U | (fD << 3) | (fI << 2) | ((fZ == 0) << 1) | fC)
#define SETP(n)         { const uint32_t _p = (n); fN = _p; fV = (_p >> 6) & 1; fD = (_p >> 3) & 1; \
                          fI = (_p >> 2) & 1; fZ = !(_p & A03_P_Z); fC = _p & 1; }
#define NZ(n)           { fN = fZ = (n); }

//
//      Addressing modes : t has the byte after the opcode. Those that add an index read the wrong page first, if the sum is
//      in another one ; those that write always do.
//
#define NEXT()          { pc = (pc + 1) & 0xFFFF; }
#define EA_ZP           { NEXT();ea = t; }
#define EA_ZPX          { NEXT();RDZ(t);ea = (t + x) & 0xFF; }
#define EA_ZPY          { NEXT();RDZ(t);ea = (t + y) & 0xFF; }
#define EA_ABS          { NEXT();ea = t | (RD(pc) << 8);NEXT(); }
#define INDEXED(b,i)    { ea = ((b) + (i)) & 0xFFFF;if (((b) ^ ea) & 0xFF00) RD(((b) & 0xFF00) | (ea & 0xFF)); }
#define INDEXEDW(b,i)   { ea = ((b) + (i)) & 0xFFFF;RD(((b) & 0xFF00) | (ea & 0xFF)); }
#define BASE_ABS        NEXT();t |= RD(pc) << 8;NEXT();
#define BASE_IZY        NEXT();{ const uint32_t _z = t;t = RDZ(_z);t |= RDZ((_z + 1) & 0xFF) << 8; }
#define EA_ABX          { BASE_ABS;INDEXED(t,x); }
#define EA_ABY          { BASE_ABS;INDEXED(t,y); }
#define EA_ABXW         { BASE_ABS;INDEXEDW(t,x); }
#define EA_ABYW         { BASE_ABS;INDEXEDW(t,y); }
#define EA_IZX          { NEXT();RDZ(t);t += x;ea = RDZ(t & 0xFF);ea |= RDZ((t + 1) & 0xFF) << 8; }
#define EA_IZY          { BASE_IZY;INDEXED(t,y); }
#define EA_IZYW         { BASE_IZY;INDEXEDW(t,y); }

#define PUSH(n)         { WRZ(0x100 | s,(n));s = (s - 1) & 0xFF; }
#define POP(r)          { s = (s + 1) & 0xFF;r = RDZ(0x100 | s); }

//
//      A branch that is taken in the same page looks at the interrupts a cycle early. It only matters if there is something to look at.
//
#define BRANCH(cond) {                                                                                      \
    NEXT();                                                                                                 \
    if (cond) {                                                                                             \
        const uint32_t _t = (pc + (int8_t)t) & 0xFFFF;                                                      \
        RD(pc);                                                                                             \
        if ((pc ^ _t) & 0xFF00) { RD((pc & 0xFF00) | (_t & 0xFF)); }                                        \
        else if (A03_UNLIKELY(A03_PASSED(cycle,a03.attention))) a03.slip = 1;                               \
        pc = _t;                                                                                            \
    }                                                                                                       \
}

#define ADC(n)          { const uint32_t _m = (n),_t = a + _m + fC; fC = _t >> 8; fV = (((a ^ _t) & (_m ^ _t)) >> 7) & 1; a = _t & 0xFF; NZ(a); }
#define SBC(n)          ADC((n) ^ 0xFF)
#define CMP(r,n)        { const uint32_t _t = (r) - (n); fC = (_t >> 31) ^ 1; NZ(_t & 0xFF); }
#define ORA             { a |= m; NZ(a); }
#define AND             { a &= m; NZ(a); }
#define EOR             { a ^= m; NZ(a); }
#define ASL             { fC = m >> 7; m = (m << 1) & 0xFF; }
#define ROL             { m = (m << 1) | fC; fC = m >> 8; m &= 0xFF; }
#define LSR             { fC = m & 1; m >>= 1; }
#define ROR             { m |= fC << 8; fC = m & 1; m >>= 1; }
#define INC             { m = (m + 1) & 0xFF; }
#define DEC             { m = (m - 1) & 0xFF; }
#define ARR             { a = ((a & m) >> 1) | (fC << 7); NZ(a); fC = (a >> 6) & 1; fV = ((a >> 6) ^ (a >> 5)) & 1; }

#define ALU_GROUP(base,OP)                                                                                  \
    case base+0x01: EA_IZX; m = RD(ea); OP; break;                                                          \
    case base+0x05: EA_ZP;  m = RDZ(ea); OP; break;                                                         \
    case base+0x09: NEXT(); m = t; OP; break;                                                               \
    case base+0x0D: EA_ABS; m = RD(ea); OP; break;                                                          \
    case base+0x11: EA_IZY; m = RD(ea); OP; break;                                                          \
    case base+0x15: EA_ZPX; m = RDZ(ea); OP; break;                                                         \
    case base+0x19: EA_ABY; m = RD(ea); OP; break;                                                          \
    case base+0x1D: EA_ABX; m = RD(ea); OP; break;

//
//      Those that change memory write what they read back first.
//
#define CHANGE(OP)      { m = RD(ea); WR(ea,m); OP; WR(ea,m); }
#define CHANGEZ(OP)     { m = RDZ(ea); cycle++; OP; WRZ(ea,m); }
#define CHANGE_GROUP(base,OP)                                                                               \
    case base+0x06: EA_ZP;   CHANGEZ(OP); NZ(m); break;                                                     \
    case base+0x0E: EA_ABS;  CHANGE(OP); NZ(m); break;                                                      \
    case base+0x16: EA_ZPX;  CHANGEZ(OP); NZ(m); break;                                                     \
    case base+0x1E: EA_ABXW; CHANGE(OP); NZ(m); break;
//
//      The undocumented ones that do that, then an ALU instruction.
//
#define BOTH_GROUP(base,OP,THEN)                                                                            \
    case base+0x03: EA_IZX;  CHANGE(OP); THEN; break;                                                       \
    case base+0x07: EA_ZP;   CHANGEZ(OP); THEN; break;                                                      \
    case base+0x0F: EA_ABS;  CHANGE(OP); THEN; break;                                                       \
    case base+0x13: EA_IZYW; CHANGE(OP); THEN; break;                                                       \
    case base+0x17: EA_ZPX;  CHANGEZ(OP); THEN; break;                                                      \
    case base+0x1B: EA_ABYW; CHANGE(OP); THEN; break;                                                       \
    case base+0x1F: EA_ABXW; CHANGE(OP); THEN; break;

//
//      SHA, SHX, SHY, TAS : what is written is anded with the high byte of the address before indexing, plus 1. If the index took
//      it to another page, that is where it is written, too.
//
#define STORE_HIGH(value,i) {                                                                               \
    INDEXEDW(t,i);                                                                                          \
    const uint32_t _d = (value) & (((t >> 8) + 1) & 0xFF);                                                  \
    if ((t ^ ea) & 0xFF00) ea = (ea & 0xFF) | (_d << 8);                                                    \
    WR(ea,_d); }

//
//      ESP-IDF builds with -fno-jump-tables.
//
#define A03_JUMPTABLE   __attribute__((optimize("jump-tables","tree-switch-conversion")))

/**
 * @brief      Something is due. Everything is in a03.
 *
 * @return     0 to go on, 1 for an interrupt (whichever), 2 to stop
 */
static int KEEPINRAM(_A03Attend)(void) {
    A03STATE *c = &a03;
    while (true) {
        while (A03_PASSED(c->cycle,c->eventAt)) A03_EVENT();
        if (c->isStopping) { c->isStopping = false;return 2; }
        if (!c->isJammed) break;
        c->cycle = c->eventAt;                                                      // Nothing but time passes.
    }
    if (c->single == 1) { c->single = 0;return 2; }
    if (c->hasBreaks && (c->pc == c->breakAddress[0] || c->pc == c->breakAddress[1])) { c->breakHit = true;return 2; }
    if (c->single == 2) c->single = 1;
    const int32_t needed = 2 + c->slip;
    const bool isMasked = c->delayed ? (c->delayed & 1) : c->isMasked;
    c->slip = c->delayed = 0;
    const bool isTaken = (int32_t)(c->cycle - c->nmiAt) >= needed || (!isMasked && (int32_t)(c->cycle - c->irqAt) >= needed);
    A03Refresh();
    return isTaken ? 1 : 0;
}

/**
 * @brief      Which vector an interrupt or BRK uses, once two bytes are pushed : an NMI that comes before then has it.
 */
static uint32_t KEEPINRAM(_A03Vector)(uint32_t cycle) {
    if ((int32_t)(cycle - a03.nmiAt) < 1) return 0xFFFE;
    a03.cycle = cycle;a03.nmiAt = cycle + A03_FAR;
    A03Refresh();
    return 0xFFFA;
}

#define MASK(n)         { fI = (n);a03.isMasked = fI;a03.cycle = cycle;A03Refresh(); }
#define DELAYED(n)      { a03.delayed = 2 | fI;MASK(n); }

/**
 * @brief      Run it until A03Stop() is called.
 */
A03_JUMPTABLE KEEPINRAM(void A03Execute(void)) {
    uint32_t a = a03.a,x = a03.x,y = a03.y,s = a03.s,pc = a03.pc;
    uint32_t cycle = a03.cycle,bus = a03.bus;
    uint32_t fN,fZ,fV,fD,fI,fC;
    uint32_t op,ea,m,t;
    SETP(a03.p);a03.isMasked = fI;
    A03Refresh();
    while (true) {
        if (A03_UNLIKELY(A03_PASSED(cycle,a03.attention))) {
            a03.a = a;a03.x = x;a03.y = y;a03.s = s;a03.pc = pc;a03.p = GETP();a03.cycle = cycle;a03.bus = bus;
            const int what = _A03Attend();
            cycle = a03.cycle;
            if (what == 2) return;
            if (what == 1) {
                RD(pc);RD(pc);
                PUSH(pc >> 8);PUSH(pc & 0xFF);
                const uint32_t vector = _A03Vector(cycle);
                PUSH(GETP());
                pc = RD(vector);pc |= RD(vector + 1) << 8;
                MASK(1);
                goto fetch;                                                         // An instruction is always run after it.
            }
        }
        fetch:
        op = RD(pc);NEXT();
        t = RD(pc);
        switch (op) {
            ALU_GROUP(0x00,ORA)
            ALU_GROUP(0x20,AND)
            ALU_GROUP(0x40,EOR)
            ALU_GROUP(0x60,ADC(m))
            ALU_GROUP(0xA0,{ a = m;NZ(a); })                                        // LDA
            ALU_GROUP(0xC0,CMP(a,m))
            ALU_GROUP(0xE0,SBC(m))
            CHANGE_GROUP(0x00,ASL)
            CHANGE_GROUP(0x20,ROL)
            CHANGE_GROUP(0x40,LSR)
            CHANGE_GROUP(0x60,ROR)
            CHANGE_GROUP(0xC0,DEC)
            CHANGE_GROUP(0xE0,INC)
            BOTH_GROUP(0x00,ASL,ORA)                                                // SLO
            BOTH_GROUP(0x20,ROL,AND)                                                // RLA
            BOTH_GROUP(0x40,LSR,EOR)                                                // SRE
            BOTH_GROUP(0x60,ROR,ADC(m))                                             // RRA
            BOTH_GROUP(0xC0,DEC,CMP(a,m))                                           // DCP
            BOTH_GROUP(0xE0,INC,SBC(m))                                             // ISC

            case 0x0A:  m = a;ASL;a = m;NZ(a);break;
            case 0x2A:  m = a;ROL;a = m;NZ(a);break;
            case 0x4A:  m = a;LSR;a = m;NZ(a);break;
            case 0x6A:  m = a;ROR;a = m;NZ(a);break;

            case 0x81:  EA_IZX;WR(ea,a);break;                                      // STA
            case 0x85:  EA_ZP;WRZ(ea,a);break;
            case 0x8D:  EA_ABS;WR(ea,a);break;
            case 0x91:  EA_IZYW;WR(ea,a);break;
            case 0x95:  EA_ZPX;WRZ(ea,a);break;
            case 0x99:  EA_ABYW;WR(ea,a);break;
            case 0x9D:  EA_ABXW;WR(ea,a);break;
            case 0x84:  EA_ZP;WRZ(ea,y);break;                                      // STY
            case 0x8C:  EA_ABS;WR(ea,y);break;
            case 0x94:  EA_ZPX;WRZ(ea,y);break;
            case 0x86:  EA_ZP;WRZ(ea,x);break;                                      // STX
            case 0x8E:  EA_ABS;WR(ea,x);break;
            case 0x96:  EA_ZPY;WRZ(ea,x);break;

            case 0xA2:  NEXT();x = t;NZ(x);break;                                   // LDX
            case 0xA6:  EA_ZP;x = RDZ(ea);NZ(x);break;
            case 0xAE:  EA_ABS;x = RD(ea);NZ(x);break;
            case 0xB6:  EA_ZPY;x = RDZ(ea);NZ(x);break;
            case 0xBE:  EA_ABY;x = RD(ea);NZ(x);break;
            case 0xA0:  NEXT();y = t;NZ(y);break;                                   // LDY
            case 0xA4:  EA_ZP;y = RDZ(ea);NZ(y);break;
            case 0xAC:  EA_ABS;y = RD(ea);NZ(y);break;
            case 0xB4:  EA_ZPX;y = RDZ(ea);NZ(y);break;
            case 0xBC:  EA_ABX;y = RD(ea);NZ(y);break;

            case 0xE0:  NEXT();CMP(x,t);break;                                      // CPX
            case 0xE4:  EA_ZP;m = RDZ(ea);CMP(x,m);break;
            case 0xEC:  EA_ABS;m = RD(ea);CMP(x,m);break;
            case 0xC0:  NEXT();CMP(y,t);break;                                      // CPY
            case 0xC4:  EA_ZP;m = RDZ(ea);CMP(y,m);break;
            case 0xCC:  EA_ABS;m = RD(ea);CMP(y,m);break;
            case 0x24:  EA_ZP;m = RDZ(ea);fV = (m >> 6) & 1;fN = m;fZ = a & m;break; // BIT
            case 0x2C:  EA_ABS;m = RD(ea);fV = (m >> 6) & 1;fN = m;fZ = a & m;break;

            case 0xAA:  x = a;NZ(x);break;                                          // TAX TXA TAY TYA TSX TXS
            case 0x8A:  a = x;NZ(a);break;
            case 0xA8:  y = a;NZ(y);break;
            case 0x98:  a = y;NZ(a);break;
            case 0xBA:  x = s;NZ(x);break;
            case 0x9A:  s = x;break;
            case 0xE8:  x = (x + 1) & 0xFF;NZ(x);break;                             // INX DEX INY DEY
            case 0xCA:  x = (x - 1) & 0xFF;NZ(x);break;
            case 0xC8:  y = (y + 1) & 0xFF;NZ(y);break;
            case 0x88:  y = (y - 1) & 0xFF;NZ(y);break;

            case 0x18:  fC = 0;break;                                               // CLC SEC CLV CLD SED CLI SEI
            case 0x38:  fC = 1;break;
            case 0xB8:  fV = 0;break;
            case 0xD8:  fD = 0;break;
            case 0xF8:  fD = 1;break;
            case 0x58:  DELAYED(0);break;
            case 0x78:  DELAYED(1);break;

            case 0x10:  BRANCH(!(fN & 0x80));break;                                 // BPL BMI BVC BVS BCC BCS BNE BEQ
            case 0x30:  BRANCH(fN & 0x80);break;
            case 0x50:  BRANCH(!fV);break;
            case 0x70:  BRANCH(fV);break;
            case 0x90:  BRANCH(!fC);break;
            case 0xB0:  BRANCH(fC);break;
            case 0xD0:  BRANCH(fZ != 0);break;
            case 0xF0:  BRANCH(fZ == 0);break;

            case 0x4C:  NEXT();pc = t | (RD(pc) << 8);break;                        // JMP
            case 0x6C:  NEXT();t |= RD(pc) << 8;m = RD(t);pc = m | (RD((t & 0xFF00) | ((t + 1) & 0xFF)) << 8);break; // (In the same page)
            case 0x20:                                                              // JSR
                NEXT();RDZ(0x100 | s);
                PUSH(pc >> 8);PUSH(pc & 0xFF);
                pc = t | (RD(pc) << 8);
                break;
            case 0x60:  RDZ(0x100 | s);POP(pc);POP(m);pc |= m << 8;RD(pc);NEXT();break; // RTS
            case 0x40:                                                              // RTI. I is changed at once
                RDZ(0x100 | s);POP(m);SETP(m);
                POP(pc);POP(m);pc |= m << 8;
                MASK(fI);
                break;
            case 0x00: {                                                            // BRK
                NEXT();
                PUSH(pc >> 8);PUSH(pc & 0xFF);
                const uint32_t vector = _A03Vector(cycle);
                PUSH(GETP() | A03_P_B);
                pc = RD(vector);pc |= RD(vector + 1) << 8;
                MASK(1);
                if (A03_PASSED(cycle,a03.attention)) a03.slip = 200;                // (It doesn't look at interrupts at its end.)
                break;
            }
            case 0x48:  PUSH(a);break;                                              // PHA PLA PHP PLP
            case 0x68:  RDZ(0x100 | s);POP(a);NZ(a);break;
            case 0x08:  PUSH(GETP() | A03_P_B);break;
            case 0x28: {
                RDZ(0x100 | s);POP(m);
                const uint32_t was = fI;
                SETP(m);m = fI;fI = was;
                DELAYED(m);
                break;
            }
            //
            //      The undocumented ones
            //
            case 0xEA: case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA: break; // NOP
            case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2: NEXT();break;    // NOP #n
            case 0x04: case 0x44: case 0x64: EA_ZP;RDZ(ea);break;                   // NOP zp
            case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4: EA_ZPX;RDZ(ea);break;
            case 0x0C:  EA_ABS;RD(ea);break;
            case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC: EA_ABX;RD(ea);break;
            case 0xA3:  EA_IZX;a = x = RD(ea);NZ(a);break;                          // LAX
            case 0xA7:  EA_ZP;a = x = RDZ(ea);NZ(a);break;
            case 0xAF:  EA_ABS;a = x = RD(ea);NZ(a);break;
            case 0xB3:  EA_IZY;a = x = RD(ea);NZ(a);break;
            case 0xB7:  EA_ZPY;a = x = RDZ(ea);NZ(a);break;
            case 0xBF:  EA_ABY;a = x = RD(ea);NZ(a);break;
            case 0x83:  EA_IZX;WR(ea,a & x);break;                                  // SAX
            case 0x87:  EA_ZP;WRZ(ea,a & x);break;
            case 0x8F:  EA_ABS;WR(ea,a & x);break;
            case 0x97:  EA_ZPY;WRZ(ea,a & x);break;
            case 0x0B: case 0x2B: NEXT();a &= t;NZ(a);fC = a >> 7;break;            // ANC
            case 0x4B:  NEXT();m = a & t;LSR;a = m;NZ(a);break;                     // ALR
            case 0x6B:  NEXT();m = t;ARR;break;
            case 0xCB:  NEXT();m = a & x;CMP(m,t);x = (m - t) & 0xFF;break;         // AXS
            case 0xEB:  NEXT();SBC(t);break;
            case 0xAB:  NEXT();a = x = t;NZ(a);break;                               // LAX #n and XAA depend on the chip. (This is what
            case 0x8B:  NEXT();a = (a | 0xEE) & x & t;NZ(a);break;                  // tests of an NES want.)
            case 0xBB:  EA_ABY;a = x = s = s & RD(ea);NZ(a);break;                  // LAS
            case 0x9C:  BASE_ABS;STORE_HIGH(y,x);break;                             // SHY
            case 0x9E:  BASE_ABS;STORE_HIGH(x,y);break;                             // SHX
            case 0x9F:  BASE_ABS;STORE_HIGH(a & x,y);break;                         // SHA
            case 0x93:  BASE_IZY;STORE_HIGH(a & x,y);break;
            case 0x9B:  BASE_ABS;s = a & x;STORE_HIGH(s,y);break;                   // TAS
            case 0x02: case 0x12: case 0x22: case 0x32: case 0x42: case 0x52: case 0x62: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
                a03.isJammed = true;a03.cycle = cycle;A03Refresh();                 // It stops.
                break;
        }
    }
}

/**
 * @brief      Reset. The button leaves the registers alone, but S goes down 3, as in an interrupt that can't write.
 */
void A03Reset(bool isPower) {
    if (isPower) { a03.a = a03.x = a03.y = 0;a03.s = 0;a03.p = A03_P_U; }
    a03.s -= 3;
    a03.p |= A03_P_I | A03_P_U;
    a03.isMasked = true;a03.isJammed = a03.isStopping = a03.breakHit = false;
    a03.slip = a03.delayed = a03.single = 0;a03.bus = 0;
    a03.nmiAt = a03.irqAt = a03.dmaAt = a03.cycle + A03_FAR;
    const uint8_t *p = A03_PAGE_READ(0xFFFC);
    const uint8_t low = (p != NULL) ? p[0xFFFC] : A03_SLOW_READ(0xFFFC),high = (p != NULL) ? p[0xFFFD] : A03_SLOW_READ(0xFFFD);
    a03.pc = low | (high << 8);
    a03.cycle += 7;
    A03Refresh();
}

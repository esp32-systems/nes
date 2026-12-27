// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_cartridge.c
//      Purpose :   Reading a cartridge's file, and keeping what it saves
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A .nes file has a header of 16 bytes, then perhaps 512 of a "trainer", then its program and its patterns :
//
//          0-3     "NES" $1A
//          4, 5    The program in 16Ks, the patterns in 8Ks. (None : it has 8K of RAM for them)
//          6       Bit 0 : the name tables are side by side. 1 : a battery. 2 : a trainer. 3 : four name tables. 4-7 : the mapper, low 4 bits
//          7       Bits 4-7 : the mapper's next 4. Bits 2, 3 : 2 if it is NES 2.0
//          8-15    NES 2.0 : the rest of the mapper, sizes of RAM, and the region
//
//      In old files the end of the header may be someone's name, and then byte 7 is as well.
//
//      A UNIF file has named blocks, and the name of its board instead of a mapper.
//
//      What it saves is in a file beside it, .sav : the RAM that has the battery.
//

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "common_module.h"
#include "storage_module.h"
#include "archive_module.h"
#include "nes_mapper.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define HEADER          (16)
#define TRAINER         (512)
#define MOST_WRAM       (0x10000)
#define LOOK_FRAMES     (30)                                                        // How often it looks for what is to be saved
#define READ_SIZE       (65536)
#define MOST_FILE       (8 * 1024 * 1024)

CARTRIDGE cartridge;
static uint8_t *image = NULL;                                                       // Its program, then its patterns
static uint8_t *wram = NULL,*kept = NULL,*chrRAM = NULL;                            // Its RAM, and as it was when last looked at
static char where[FS_MAXFILENAMESIZE+1] = "";
static char problem[96] = "";
static bool isToSave = false;
static int frames = 0;

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return malloc(size);
    #else
    return heap_caps_malloc(size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

bool CARInitialise(void) {
    wram = _Allocate(MOST_WRAM);kept = _Allocate(MOST_WRAM);chrRAM = _Allocate(0x8000);
    image = _Allocate(0x6000);
    if (wram == NULL || kept == NULL || chrRAM == NULL || image == NULL) return false;
    memset(image,0,0x6000);
    cartridge = (CARTRIDGE){ .prg = image,.prgSize = 0x4000,.chr = image + 0x4000,.chrSize = 0x2000,.wram = wram }; // (Something, when there isn't one)
    return true;
}

const char *CARWhere(void) { return where; }
const char *CARProblem(void) { return problem; }

static uint32_t _Check(const uint8_t *data,int size) {
    uint32_t crc = 0xFFFFFFFF,table[16];
    for (uint32_t i = 0;i < 16;i++) { table[i] = i;for (int b = 0;b < 4;b++) table[i] = (table[i] >> 1) ^ ((table[i] & 1) ? 0xEDB88320 : 0); }
    for (int i = 0;i < size;i++) { crc ^= data[i];crc = (crc >> 4) ^ table[crc & 15];crc = (crc >> 4) ^ table[crc & 15]; }
    return ~crc;
}

// *******************************************************************************************
//
//                                            What it saves
//
// *******************************************************************************************

/**
 * @brief      The name of what it saves : as the cartridge's, with another ending.
 */
static bool _SaveName(char *name) {
    strcpy(name,where);
    char *dot = strrchr(name,'.'),*slash = strrchr(name,'/');
    if (dot != NULL && (slash == NULL || dot > slash)) *dot = '\0';
    if (where[0] == '\0' || strlen(name) + 4 > FS_MAXFILENAMESIZE) return false;
    strcat(name,".sav");
    return STGIsAvailable();
}

static void _ReadSaved(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (cartridge.savedSize > 0) {
        const int32_t h = _SaveName(name) ? FSOpenMode(name,FSMODE_READ) : -1;
        if (h >= 0) { FSRead(h,wram,cartridge.savedSize);FSClose(h); }              // (It may be shorter : the rest is 0.)
    }
    memcpy(kept,wram,MOST_WRAM);isToSave = false;
}

bool CARSave(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (cartridge.savedSize == 0) return true;
    if (memcmp(kept,wram,cartridge.savedSize) != 0) { memcpy(kept,wram,cartridge.savedSize);isToSave = true; }
    if (!isToSave) return true;
    isToSave = false;
    int size = cartridge.savedSize;
    if (size > 0x2000) {                                                            // Most have 8K, though the file can't say so
        int last = size;
        while (last > 0 && kept[last - 1] == 0) last--;
        if (last <= 0x2000) size = 0x2000;
    }
    const int32_t h = _SaveName(name) ? FSOpenMode(name,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) { LOG("What it saved can't be kept");return false; }
    STGLoading();                                                                   // Flash the LED
    const bool ok = FSWrite(h,kept,size) == size;
    if (FSClose(h) < 0 || !ok) { LOG("%s can't be written",name);return false; }
    LOG("%s is saved",name);
    return true;
}

/**
 * @brief      It is saved when it has changed, and then hasn't for half a second.
 */
void CARUpdate(void) {
    if (cartridge.savedSize == 0 || ++frames < LOOK_FRAMES) return;
    frames = 0;
    if (memcmp(kept,wram,cartridge.savedSize) != 0) { memcpy(kept,wram,cartridge.savedSize);isToSave = true; }
    else if (isToSave) CARSave();
}

// *******************************************************************************************
//
//                                            Its file
//
// *******************************************************************************************

static bool _Fails(const char *why) { snprintf(problem,sizeof(problem),"%s",why);LOG("%s",problem);return false; }

static bool _IsEuropean(const char *name) {
    static const char *const marks[] = { "(E)","(Europe","(PAL","(Germany","(France","(Spain","(Italy","(Sweden","(Australia","(UK)",NULL };
    for (int i = 0;marks[i] != NULL;i++) if (strstr(name,marks[i]) != NULL) return true;
    return false;
}

static int _Shifted(int n) { return (n == 0) ? 0 : 64 << n; }                       // A size of RAM in NES 2.0

/**
 * @brief      A size of ROM in NES 2.0. If its high part is 15, the low is a multiplier and an exponent.
 */
static int _SizeOf(int low,int high,int unit) {
    if (high != 15) return (low | (high << 8)) * unit;
    const int e = low >> 2;
    return (e > 24) ? MOST_FILE * 2 : (1 << e) * ((low & 3) * 2 + 1);
}

/**
 * @brief      All but the ROMs are known : allocate those, and what else there is.
 */
static bool _Accept(const char *name,CARTRIDGE *c,const uint8_t *prg,int prgThere,const uint8_t *chr,int chrThere,const uint8_t *trainer) {
    if (c->prgSize <= 0 || c->prgSize + c->chrSize > MOST_FILE) return _Fails("It isn't a cartridge that can be used");
    if (MAPName(c->mapper) == NULL) {
        snprintf(problem,sizeof(problem),"Mapper %d isn't one that this has",c->mapper);
        LOG("%s",problem);
        return false;
    }
    const int prgSize = (c->prgSize + 0x1FFF) & ~0x1FFF,chrSize = (c->chrSize + 0x3FF) & ~0x3FF;
    uint8_t *p = _Allocate(prgSize + chrSize);
    if (p == NULL) return _Fails("There isn't enough memory for it");
    if (prgThere > c->prgSize) prgThere = c->prgSize;
    if (chrThere > c->chrSize) chrThere = c->chrSize;
    memset(p,0xFF,prgSize + chrSize);
    memcpy(p,prg,prgThere);
    if (chrThere > 0) memcpy(p + prgSize,chr,chrThere);
    c->prgSize = prgSize;c->chrSize = chrSize;
    CARSave();                                                                      // The last one's
    free(image);image = p;
    memset(wram,0,MOST_WRAM);memset(chrRAM,0,0x8000);
    c->isIn = true;
    c->prg = image;c->chr = image + prgSize;c->wram = wram;
    if (c->wramSize > MOST_WRAM) c->wramSize = MOST_WRAM;
    if (c->savedSize > c->wramSize) c->savedSize = c->wramSize;
    if (c->chrRAMSize > 0x8000) c->chrRAMSize = 0x8000;
    c->isChrRAM = chrSize == 0;
    if (c->isChrRAM) { c->chr = chrRAM;c->chrSize = (c->chrRAMSize == 0) ? 0x2000 : c->chrRAMSize;c->chrRAMSize = 0; }
    c->chrRAM = chrRAM;
    c->check = _Check(image,prgSize + chrSize);
    c->isArcade = ARCIs(c);
    cartridge = *c;
    snprintf(where,sizeof(where),"%s",name);
    problem[0] = '\0';
    _ReadSaved();
    if (trainer != NULL) memcpy(wram + 0x1000,trainer,TRAINER);
    LOG("Mapper %d.%d, %dK and %dK%s",c->mapper,c->submapper,c->prgSize / 1024,c->chrSize / 1024,c->isChrRAM ? " of RAM" : "");
    return true;
}

static bool _ReadINES(const char *name,const uint8_t *d,int size) {
    CARTRIDGE c = { 0 };
    c.isNES2 = (d[7] & 0x0C) == 0x08;
    c.isVertical = d[6] & 1;c.hasFourScreens = (d[6] & 8) != 0;
    const int start = HEADER + ((d[6] & 4) ? TRAINER : 0);
    bool hasBattery = (d[6] & 2) != 0;
    c.mapper = d[6] >> 4;
    c.region = _IsEuropean(name) ? REGION_PAL : REGION_NTSC;
    if (c.isNES2) {
        c.mapper |= (d[7] & 0xF0) | ((d[8] & 15) << 8);c.submapper = d[8] >> 4;
        c.prgSize = _SizeOf(d[4],d[9] & 15,0x4000);c.chrSize = _SizeOf(d[5],d[9] >> 4,0x2000);
        c.savedSize = _Shifted(d[10] >> 4);c.wramSize = _Shifted(d[10] & 15) + c.savedSize;
        c.chrRAMSize = _Shifted(d[11] & 15) + _Shifted(d[11] >> 4);
        const int region = d[12] & 3;
        c.isArcade = (d[7] & 3) == 1;
        c.region = (region == 1) ? REGION_PAL : (region == 3) ? REGION_DENDY : REGION_NTSC;
        if (region == 2 && _IsEuropean(name)) c.region = REGION_PAL;                // (It is for both.)
    } else {
        const bool isClean = d[12] == 0 && d[13] == 0 && d[14] == 0 && d[15] == 0;
        if (isClean) c.mapper |= d[7] & 0xF0;
        if (isClean && (d[9] & 1)) c.region = REGION_PAL;
        c.isArcade = isClean && (d[7] & 3) == 1;
        c.prgSize = ((d[4] == 0) ? 256 : d[4]) * 0x4000;c.chrSize = d[5] * 0x2000;
        if (start + c.prgSize + c.chrSize <= size) {
            const uint32_t check = _Check(d + start,c.prgSize + c.chrSize);
            hasBattery |= CARCorrect(&c,check);
            if (ARCIsDouble(check)) return _Fails("It is for an arcade machine with two processors");
        }
        c.wramSize = (c.mapper == 5) ? MOST_WRAM : (c.mapper == 1 && c.chrSize == 0) ? 0x8000 : 0x2000;
        c.savedSize = hasBattery ? c.wramSize : 0;
        if (c.chrSize == 0 && (c.mapper == 28 || c.mapper == 29 || c.mapper == 30)) c.chrRAMSize = 0x8000;
        if (c.chrSize == 0 && (c.mapper == 13 || c.mapper == 111)) c.chrRAMSize = 0x4000;
        if (c.chrSize != 0) switch (c.mapper) {
            case 74: case 194: case 191: c.chrRAMSize = 0x800;break;
            case 165: case 192: case 195: c.chrRAMSize = 0x1000;break;
            case 77: case 119: case 262: c.chrRAMSize = 0x2000;break;
        }
    }
    if (c.mapper == 16 || c.mapper == 159) {                                        // Its EEPROM
        if (c.wramSize < 0x2000) c.wramSize = 0x2000;
        if (hasBattery) c.savedSize = (c.mapper == 159) ? 128 : 256;
    }
    if (c.mapper == 80 || c.mapper == 207 || c.mapper == 82) c.wramSize = 0x2000;
    const int prgThere = (size - start < c.prgSize) ? size - start : c.prgSize;
    if (prgThere <= 0) return _Fails("There is nothing after its header");
    if ((d[6] & 4) && c.wramSize < 0x2000) c.wramSize = 0x2000;
    return _Accept(name,&c,d + start,prgThere,d + start + prgThere,size - start - prgThere,(d[6] & 4) ? d + HEADER : NULL);
}

// *******************************************************************************************
//
//                                                UNIF
//
// *******************************************************************************************

static const struct { const char *board;int mapper; } boards[] = {
    { "NROM",0 },{ "NROM-128",0 },{ "NROM-256",0 },{ "RROM",0 },{ "RROM-128",0 },{ "SAROM",1 },{ "SBROM",1 },{ "SCROM",1 },{ "SEROM",1 },{ "SGROM",1 },
    { "SKROM",1 },{ "SLROM",1 },{ "SL1ROM",1 },{ "SNROM",1 },{ "SOROM",1 },{ "UNROM",2 },{ "UOROM",2 },{ "CNROM",3 },{ "TFROM",4 },{ "TGROM",4 },
    { "TKROM",4 },{ "TLROM",4 },{ "TSROM",4 },{ "TR1ROM",4 },{ "EKROM",5 },{ "ELROM",5 },{ "ETROM",5 },{ "EWROM",5 },{ "AMROM",7 },{ "ANROM",7 },
    { "AOROM",7 },{ "CPROM",13 },{ "GNROM",66 },{ "MHROM",66 },{ "TLSROM",118 },{ "TKSROM",118 },{ "TQROM",119 },
    { "SA-002",136 },{ "SA-0036",149 },{ "SA-0037",148 },{ "SA-009",160 },{ "SA-016-1M",146 },{ "SA-72007",145 },{ "SA-72008",133 },{ "SA-NROM",143 },
    { "Sachen-8259A",141 },{ "Sachen-8259B",138 },{ "Sachen-8259C",139 },{ "Sachen-8259D",137 },{ "Sachen-74LS374N",150 },{ "Sachen-74LS374NA",243 },
    { "TC-U01-1.5M",147 },{ "NovelDiamond9999999in1",201 },{ "Super24in1SC03",176 },{ "TEK90",90 },{ "42in1ResetSwitch",226 },{ "22211",132 },{ "H2288",123 },
    { "KOF97",263 },{ "DREAMTECH01",521 },{ "8237",215 },{ "SHERO",262 },{ NULL,0 }
};

static bool _ReadUNIF(const char *name,const uint8_t *d,int size) {
    CARTRIDGE c = { 0 };
    char board[48] = "";
    const uint8_t *blocks[2][16] = { { NULL } };
    int sizes[2][16] = { { 0 } },mirror = 0;
    bool hasBattery = false;
    c.region = _IsEuropean(name) ? REGION_PAL : REGION_NTSC;
    for (int at = 32;at + 8 <= size;) {
        const uint8_t *p = d + at;
        const uint32_t length = p[4] | (p[5] << 8) | (p[6] << 16) | ((uint32_t)p[7] << 24);
        if (length > (uint32_t)(size - at - 8)) break;
        const int digit = (p[3] >= '0' && p[3] <= '9') ? p[3] - '0' : (p[3] >= 'A' && p[3] <= 'F') ? p[3] - 'A' + 10 : -1;
        if (memcmp(p,"MAPR",4) == 0) snprintf(board,sizeof(board),"%.*s",(int)length,(const char *)p + 8);
        else if ((memcmp(p,"PRG",3) == 0 || memcmp(p,"CHR",3) == 0) && digit >= 0) { const int k = p[0] == 'C';blocks[k][digit] = p + 8;sizes[k][digit] = length; }
        else if (memcmp(p,"MIRR",4) == 0 && length > 0) mirror = p[8];
        else if (memcmp(p,"BATR",4) == 0) hasBattery = true;
        else if (memcmp(p,"TVCI",4) == 0 && length > 0 && p[8] == 1) c.region = REGION_PAL;
        at += 8 + length;
    }
    for (int i = 0;i < 16;i++) { c.prgSize += sizes[0][i];c.chrSize += sizes[1][i]; }
    const char *b = board;
    static const char *const starts[] = { "NES-","UNL-","BMC-","BTL-","HVC-",NULL };
    for (int i = 0;starts[i] != NULL;i++) if (strncmp(board,starts[i],4) == 0) b = board + 4;
    c.mapper = -1;
    for (int i = 0;boards[i].board != NULL;i++) if (strcasecmp(boards[i].board,b) == 0) c.mapper = boards[i].mapper;
    if (c.mapper < 0) { snprintf(problem,sizeof(problem),"Its board, %s, isn't one that this has",b);LOG("%s",problem);return false; }
    if (c.prgSize <= 0 || c.prgSize + c.chrSize > MOST_FILE) return _Fails("It isn't a cartridge that can be used");
    c.isVertical = mirror == 1;c.hasFourScreens = mirror == 4;
    c.wramSize = 0x2000;c.savedSize = hasBattery ? 0x2000 : 0;
    uint8_t *all = _Allocate(c.prgSize + c.chrSize);
    if (all == NULL) return _Fails("There isn't enough memory for it");
    int to = 0;
    for (int k = 0;k < 2;k++) for (int i = 0;i < 16;i++) if (sizes[k][i] > 0) { memcpy(all + to,blocks[k][i],sizes[k][i]);to += sizes[k][i]; }
    const bool ok = _Accept(name,&c,all,c.prgSize,all + c.prgSize,c.chrSize,NULL);
    free(all);
    return ok;
}

// *******************************************************************************************
//
//                                            Putting it in
//
// *******************************************************************************************

static bool _IsWanted(const char *name,uint32_t size) {
    const char *dot = strrchr(name,'.');
    return dot != NULL && size <= MOST_FILE && (strcasecmp(dot,".nes") == 0 || strcasecmp(dot,".unf") == 0 || strcasecmp(dot,".unif") == 0);
}

bool CARInsertData(const char *name,const uint8_t *data,int size) {
    if (size > HEADER && memcmp(data,"PK\x03\x04",4) == 0) {
        ARCENTRY entry;
        if (!ARCFind(data,size,0,_IsWanted,&entry)) return _Fails("There is no .nes file in the ZIP");
        uint8_t *file = ARCExtract(data,size,&entry);
        if (file == NULL) return _Fails("The ZIP is damaged");
        const bool ok = (entry.size < 4 || memcmp(file,"PK\x03\x04",4) != 0) && CARInsertData(name,file,entry.size);
        free(file);
        return ok;
    }
    if (size > HEADER && memcmp(data,"NES\x1A",4) == 0) return _ReadINES(name,data,size);
    if (size > 32 && memcmp(data,"UNIF",4) == 0) return _ReadUNIF(name,data,size);
    return _Fails("It isn't a .nes file");
}

static void _Remove(void) {
    CARSave();
    cartridge.isIn = false;cartridge.savedSize = 0;where[0] = '\0';isToSave = false;
}

bool CARInsert(const char *name) {
    if (name[0] == '\0') { _Remove();return true; }
    const int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    if (h < 0) return _Fails("It can't be read");
    const int32_t size = FSSize(h);
    uint8_t *data = (size > 0 && size <= MOST_FILE) ? _Allocate(size) : NULL;
    bool ok = data != NULL;
    for (int32_t at = 0;at < size && ok;at += READ_SIZE) {
        const int32_t count = (size - at < READ_SIZE) ? size - at : READ_SIZE;
        STGLoading();                                                               // Flash the LED
        ok = FSRead(h,data + at,count) == count;
    }
    FSClose(h);
    ok = ok ? CARInsertData(name,data,size) : _Fails("It can't be read");
    free(data);
    return ok;
}

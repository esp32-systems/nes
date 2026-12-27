// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ppu2c02.c
//      Purpose :   Ricoh 2C02 and 2C07 picture chips
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It does nothing until something needs it : the processor uses a register, the cartridge changes a bank, or an interrupt is
//      wanted. Then PPURun() brings it up to that time, to the dot. Mostly that is a whole line or many, and the parts of a line are
//      each done at once ; if it stops in the middle of one, that is done in pieces of up to 8 dots, by the same code.
//
//      A line is 341 dots :
//
//          1 to 256        A pixel each. Every 8, a tile is read, for 16 pixels later. From 65, the sprites of the next line are looked for
//          257 to 320      Those sprites' patterns are read
//          321 to 336      The first two tiles of the next line
//
//      The line before the first does all of that, but shows nothing. "v" is the address that tiles are read from, and t the one that is
//      being written to $2005 and $2006 : their bits are yyy NN YYYYY XXXXX, the row in a tile, the name table, and the tile's row and column.
//
//      row[] has the background's pixels as they were read, each 0 to 15 : pixel x is row[x + fineX]. sprites[] has the sprites', which are made
//      when their patterns have been read : bits 0 to 4 are the colour, 5 is set if it is behind the background, and 6 if it is sprite 0.
//

#include <string.h>
#include "common_module.h"
#include "ppu2c02_module.h"

#define FLAG_BEHIND     (0x20)
#define FLAG_ZERO       (0x40)
#define LAST_LINE       (PPU_ROWS - 1)
#define SKIP_DOT        (340)                                                       // Whether a frame is short is decided at this
#define FADES_AFTER     (12800000)                                                  // About 600ms : what was on its bus has gone

PPUSTATE ppu = { .dotTime = 4,.lines = 262,.vblankLine = 241,.skips = true };

static uint8_t row[PPU_WIDTH + 24];
static uint8_t sprites[PPU_WIDTH + 8];
typedef struct { uint8_t y,tile,attributes,x; } SPRITE;
static SPRITE found[PPU_SLOTS];                                                     // For the next line
static struct { uint8_t x;uint8_t low,high,attributes; } shown[PPU_SLOTS];          // On this one, with their patterns
static int foundCount,shownCount,spanCount;                                         // (spanCount : how many are in sprites[])
static uint8_t spans[PPU_SLOTS];                                                    // Where they start
static bool isZeroFound,isZeroShown;                                                // The first is sprite 0
static bool isSearched;                                                             // for this line
static int overflowDot;                                                             // When it will be known. Beyond the line : not in this one
static int flushed;                                                                 // How many of wide[] are done
static uint32_t latchTimes[3];                                                      // When bits 0-4, 5 and 6-7 of its bus were last given a value
static uint32_t spread[16];                                                         // 4 bits to 4 bytes, the top bit first
static uint8_t reversed[256];

static inline bool _IsRendering(void) { return (ppu.mask & PPU_MASK_SHOWN) != 0; }
static inline int _PreLine(void) { return ppu.lines - 1; }
static inline bool _IsReading(void) { return _IsRendering() && (ppu.line < PPU_ROWS || ppu.line == _PreLine()); }
static inline uint32_t _DotAt(int dot) { return ppu.at + (dot - ppu.dot) * ppu.dotTime; }

uint32_t PPUTimeOf(int line,int dot) { return ppu.at + ((line - ppu.line) * PPU_DOTS + dot - ppu.dot) * ppu.dotTime; }

// *******************************************************************************************
//
//                                           Colours
//
// *******************************************************************************************

static uint32_t KEEPINRAM(_Colour)(int i) {
    uint32_t c = ppu.palette[(i & 3) ? i : 0];
    if (ppu.mask & 1) c &= 0x30;                                                    // Shades of grey
    uint32_t emphasis = ppu.mask >> 5;
    if (ppu.isPAL) emphasis = (emphasis & 4) | ((emphasis & 1) << 1) | ((emphasis >> 1) & 1);
    return c | (emphasis << 6);
}

static void KEEPINRAM(_Colours)(void) { for (int i = 0;i < 32;i++) ppu.colours[i] = _Colour(i); }

/**
 * @brief      A colour is about to change, or the line is finished and one did : what is drawn so far keeps those that it had.
 */
static void KEEPINRAM(_Flush)(void) {
    if (ppu.line >= PPU_ROWS || !ppu.isDrawn) return;
    const int to = (ppu.dot <= 1) ? 0 : (ppu.dot > PPU_WIDTH) ? PPU_WIDTH : ppu.dot - 1;
    if (to == 0 || flushed == PPU_WIDTH || (to == PPU_WIDTH && !ppu.isWide)) return;
    ppu.isWide = true;
    for (;flushed < to;flushed++) ppu.wide[flushed] = ppu.colours[ppu.pixels[flushed]];
}

// *******************************************************************************************
//
//                                         The background
//
// *******************************************************************************************

static inline uint32_t _NextColumn(uint32_t v) { return ((v & 0x1F) == 0x1F) ? (v ^ 0x41F) : v + 1; }

static uint32_t KEEPINRAM(_NextRow)(uint32_t v) {
    if ((v & 0x7000) != 0x7000) return v + 0x1000;
    v &= 0xFFF;
    const uint32_t y = v & 0x3E0;
    if (y == 0x3A0) return (v & ~0x3E0) ^ 0x800;                                    // The last row of the 30,
    return (y == 0x3E0) ? v & ~0x3E0 : v + 0x20;                                    // or it was in the attributes : no other name table
}

/**
 * @brief      Read tiles, and make them pixels.
 *
 * @param[in]  slot   Where the first goes : 8 pixels each
 * @param[in]  count  How many
 */
static void KEEPINRAM(_Tiles)(int slot,int count) {
    uint32_t v = ppu.v;
    const uint32_t table = (ppu.ctrl & PPU_CTRL_BACK) ? 4 : 0,line = v >> 12;
    uint8_t *out = &row[slot * 8];
    for (;count > 0;count--,slot++) {
        const uint8_t *nt = ppu.nt[(v >> 10) & 3];
        const uint32_t name = nt[v & 0x3FF];
        uint8_t attribute = nt[0x3C0 | ((v >> 4) & 0x38) | ((v >> 2) & 7)] >> (((v >> 4) & 4) | (v & 2));
        uint8_t pattern[2];
        if (__builtin_expect(ppu.replace != NULL,0)) ppu.replace(v,slot,&attribute,pattern);
        else {
            const uint8_t *p = ppu.chr[table + (name >> 6)] + ((name & 0x3F) << 4) + line;
            pattern[0] = p[0];pattern[1] = p[8];
            if (__builtin_expect(ppu.fetched != NULL,0)) ppu.fetched((table << 10) | (name << 4) | line | 8);
        }
        const uint32_t colour = (attribute & 3) * 0x04040404;
        const uint32_t low = pattern[0],high = pattern[1];
        uint32_t *to = (uint32_t *)out;                                             // (Slots are at multiples of 8.)
        to[0] = colour | spread[low >> 4] | (spread[high >> 4] << 1);
        to[1] = colour | spread[low & 15] | (spread[high & 15] << 1);
        out += 8;
        v = _NextColumn(v);
    }
    ppu.v = v;
}

// *******************************************************************************************
//
//                                           Sprites
//
// *******************************************************************************************

/**
 * @brief      Look for the sprites on the next line. After 8 of them it goes wrong, and looks at each one's next byte as if it were its
 *             Y, so "overflow" may be set when it shouldn't be, or not when it should.
 */
static void KEEPINRAM(_FindSprites)(void) {
    const int height = (ppu.ctrl & PPU_CTRL_TALL) ? 16 : 8,line = ppu.line;
    int n = ppu.oamAddress >> 2,dot = 66;
    foundCount = 0;isZeroFound = false;overflowDot = PPU_DOTS;isSearched = true;
    const int first = n;
    for (;n < 64;n++,dot += 2) {
        const uint8_t *s = &ppu.oam[n * 4];
        if ((uint32_t)(line - s[0]) >= (uint32_t)height) continue;
        found[foundCount++] = (SPRITE){ s[0],s[1],s[2],s[3] };
        if (n == first) isZeroFound = true;
        dot += 6;
        if (foundCount == 8) { n++;dot += 2;break; }
    }
    if (n == 64) return;
    int m = 0;
    for (int at = n;at < 64;at++,dot += 2) {                                        // 8 are found : the wrong way
        if ((uint32_t)(line - ppu.oam[at * 4 + m]) < (uint32_t)height) { overflowDot = dot;break; }
        m = (m + 1) & 3;
    }
    if (ppu.isUnlimited) for (;n < 64;n++) {
        const uint8_t *s = &ppu.oam[n * 4];
        if ((uint32_t)(line - s[0]) < (uint32_t)height) found[foundCount++] = (SPRITE){ s[0],s[1],s[2],s[3] };
    }
}

static inline uint32_t _SpriteAddress(const SPRITE *s) {
    uint32_t line = ppu.line - s->y;
    if (ppu.ctrl & PPU_CTRL_TALL) {
        if (s->attributes & 0x80) line ^= 15;
        return ((s->tile & 1) << 12) | ((s->tile & 0xFE) << 4) | ((line & 8) << 1) | (line & 7);
    }
    if (s->attributes & 0x80) line ^= 7;
    return ((ppu.ctrl & PPU_CTRL_SPRITE) << 9) | (s->tile << 4) | (line & 7);
}

/**
 * @brief      Read the patterns of some of the sprites that were found.
 */
static void KEEPINRAM(_SpritePatterns)(int from,int to) {
    static const SPRITE none = { 0xFF,0xFF,0xFF,0xFF };
    const bool isTall = (ppu.ctrl & PPU_CTRL_TALL) != 0;
    const bool isWatched = ppu.high != NULL || ppu.fetched != NULL;
    for (int i = from;i < to;i++) {
        if (i >= foundCount) {
            if (!isWatched || i >= 8) break;
            const uint32_t address = isTall ? 0x1FE0 : ((ppu.ctrl & PPU_CTRL_SPRITE) << 9) | 0xFF0; // (It reads something.)
            if (ppu.high != NULL && (address & 0x1000)) ppu.high(_DotAt(261 + i * 8),_DotAt(265 + i * 8));
            if (ppu.fetched != NULL) ppu.fetched(address | 8);
            continue;
        }
        const SPRITE *s = &found[i];
        const uint32_t address = _SpriteAddress(s);
        const uint8_t *p = ppu.chrSprites[address >> 10] + (address & 0x3FF);
        const bool isFlipped = (s->attributes & 0x40) != 0;
        shown[i].x = s->x;shown[i].attributes = s->attributes;
        shown[i].low = isFlipped ? reversed[p[0]] : p[0];shown[i].high = isFlipped ? reversed[p[8]] : p[8];
        if (isWatched && i < 8) {
            if (ppu.high != NULL && (address & 0x1000)) ppu.high(_DotAt(261 + i * 8),_DotAt(265 + i * 8));
            if (ppu.fetched != NULL) ppu.fetched(address | 8);
        }
    }
}

/**
 * @brief      Make sprites[] from them. The first has the front, whether it is behind the background or not.
 */
static void KEEPINRAM(_SpriteLine)(void) {
    for (int i = 0;i < spanCount;i++) memset(&sprites[spans[i]],0,8);
    spanCount = 0;
    shownCount = foundCount;isZeroShown = isZeroFound;
    for (int i = shownCount - 1;i >= 0;i--) {
        uint32_t low = shown[i].low,high = shown[i].high;
        if ((low | high) == 0) continue;
        const uint32_t x = shown[i].x;
        const uint8_t colour = 16 | ((shown[i].attributes & 3) << 2) | (shown[i].attributes & FLAG_BEHIND) | ((i == 0 && isZeroShown) ? FLAG_ZERO : 0);
        spans[spanCount++] = x;
        for (uint8_t *p = &sprites[x];(low | high) != 0;p++) {
            const uint32_t bits = ((low >> 7) & 1) | ((high >> 6) & 2);
            if (bits != 0) *p = colour | bits;
            low = (low << 1) & 0xFF;high = (high << 1) & 0xFF;
        }
    }
}

// *******************************************************************************************
//
//                                           Pixels
//
// *******************************************************************************************

/**
 * @brief      Make some of a line's pixels, up to but not including the last.
 */
static void KEEPINRAM(_Pixels)(int from,int to) {
    const uint32_t mask = ppu.mask;
    const bool hasZero = isZeroShown && !ppu.hit;
    if (!ppu.isDrawn && !hasZero) return;
    uint8_t *pixels = ppu.pixels;
    if (mask & 0x08) {
        const uint8_t *p = &row[from + ppu.fineX];
        if (to - from == PPU_WIDTH && ppu.fineX == 0) memcpy(pixels,p,PPU_WIDTH);
        else if (to - from == PPU_WIDTH) {                                          // All of it, from words that aren't at a multiple of 4
            const uint32_t *in = (const uint32_t *)&row[ppu.fineX & 4];
            uint32_t *out = (uint32_t *)pixels;
            const int shift = (ppu.fineX & 3) * 8;
            if (shift == 0) memcpy(pixels,in,PPU_WIDTH);
            else {
                uint32_t was = *in++;
                for (int i = 0;i < PPU_WIDTH / 4;i++) { const uint32_t next = *in++;*out++ = (was >> shift) | (next << (32 - shift));was = next; }
            }
        } else for (int x = from;x < to;x++) pixels[x] = *p++;
        if (!(mask & 0x02)) for (int x = from;x < 8 && x < to;x++) pixels[x] = 0;
    } else memset(&pixels[from],0,to - from);
    if (!(mask & 0x10)) return;
    const int left = (mask & 0x04) ? 0 : 8;
    if (from < left) from = left;
    for (int i = 0;i < spanCount;i++) {
        int x = spans[i],end = x + 8;
        if (x < from) x = from;
        if (end > to) end = to;
        for (;x < end;x++) {
            const uint32_t s = sprites[x],back = pixels[x];
            if (s == 0) continue;
            if ((s & FLAG_ZERO) && (back & 3) && back < 16 && x != 255) ppu.hit = true;
            if (!(s & FLAG_BEHIND) || !(back & 3)) pixels[x] = s & 0x1F;
        }
    }
}

/**
 * @brief      The same, when neither the background nor the sprites are on. If v is in the palette, that colour is shown.
 */
static void KEEPINRAM(_Blank)(int from,int to) {
    if (ppu.isDrawn && to > from) memset(&ppu.pixels[from],((ppu.v & 0x3F00) == 0x3F00) ? ppu.v & 0x1F : 0,to - from);
}

// *******************************************************************************************
//
//                                          Running it
//
// *******************************************************************************************

/**
 * @brief      The pixels' part of a line, dots 1 to 256.
 */
static void KEEPINRAM(_Picture)(int from,int to) {
    const bool isVisible = ppu.line < PPU_ROWS;
    if (from == 1 && to == PPU_WIDTH) {                                             // All of it
        if (isVisible) _FindSprites();
        if (ppu.high != NULL && (ppu.ctrl & PPU_CTRL_BACK)) ppu.high(_DotAt(5),_DotAt(257));
        _Tiles(2,32);
        if (isVisible) _Pixels(0,PPU_WIDTH);
    } else for (int dot = from;dot <= to;) {
        int end = (dot + 7) & ~7;                                                   // The end of this tile
        if (end > to) end = to;
        if (isVisible && dot <= 65 && end >= 65) _FindSprites();
        if (isVisible) _Pixels(dot - 1,end);
        if ((end & 7) == 0) {
            if (ppu.high != NULL && (ppu.ctrl & PPU_CTRL_BACK)) ppu.high(_DotAt(end - 3),_DotAt(end + 1));
            _Tiles(1 + (end >> 3),1);
        }
        dot = end + 1;
    }
    if (isVisible && to >= overflowDot) { ppu.overflow = true;overflowDot = PPU_DOTS; }
    if (to == PPU_WIDTH) {
        if (isVisible && !isSearched) _FindSprites();                               // (It was turned on in the middle.)
        isSearched = false;
        ppu.v = _NextRow(ppu.v);
    }
}

/**
 * @brief      What follows the picture in a line, dots 257 to 340.
 */
static void KEEPINRAM(_AfterPicture)(int from,int to) {
    if (from == 257) {
        ppu.v = (ppu.v & ~0x41F) | (ppu.t & 0x41F);
        if (ppu.line == _PreLine()) { foundCount = 0;isZeroFound = false; }
    }
    if (from <= 320) {
        ppu.oamAddress = 0;
        const int first = (from - 257) >> 3,last = (to >= 320) ? 8 : (to - 256) >> 3; // Each is read by its 8th dot.
        if (last > first) _SpritePatterns(first,(last == 8) ? PPU_SLOTS : last);
        if (to >= 320) _SpriteLine();
        if (ppu.line == _PreLine() && from <= 304 && to >= 280) ppu.v = (ppu.v & 0x41F) | (ppu.t & ~0x41F);
    }
    if (from <= 328 && to >= 328) {
        if (ppu.high != NULL && (ppu.ctrl & PPU_CTRL_BACK)) ppu.high(_DotAt(325),_DotAt(337));
        _Tiles(0,1);
    }
    if (from <= 336 && to >= 336) _Tiles(1,1);
}

/**
 * @brief      Some dots of the line that it is in.
 */
static void KEEPINRAM(_Dots)(int from,int to) {
    const int line = ppu.line;
    if (line >= PPU_ROWS && line != _PreLine()) {
        if (line == ppu.vblankLine && from <= 1 && to >= 1) { ppu.vblank = !ppu.isSuppressed;ppu.isSuppressed = false; }
        return;
    }
    if (line == _PreLine() && from <= 1 && to >= 1) ppu.vblank = ppu.hit = ppu.overflow = false;
    const bool isRendering = _IsRendering();
    if (from == 0) from = 1;
    if (from <= PPU_WIDTH && to >= from) {
        const int end = (to > PPU_WIDTH) ? PPU_WIDTH : to;
        if (isRendering) _Picture(from,end);
        else if (line < PPU_ROWS) _Blank(from - 1,end);
        if (end == PPU_WIDTH && line < PPU_ROWS) {
            if (ppu.isWide) { for (;flushed < PPU_WIDTH;flushed++) ppu.wide[flushed] = ppu.colours[ppu.pixels[flushed]]; }
            PPUShowLine(line);
            ppu.isWide = false;flushed = 0;
        }
        from = end + 1;
    }
    if (from > to) return;
    if (isRendering) _AfterPicture(from,to);
    else if (to >= 320 && from <= 320) { foundCount = 0;isZeroFound = false;_SpriteLine(); }
}

/**
 * @brief      Bring it up to a time.
 */
void KEEPINRAM(PPURun)(uint32_t until) {
    int count = (int32_t)(until - ppu.at) / ppu.dotTime;
    while (count > 0) {
        int most = PPU_DOTS - ppu.dot;
        const bool isPre = ppu.line == _PreLine();
        if (isPre && ppu.dot < SKIP_DOT) most = SKIP_DOT - ppu.dot;
        if (ppu.dot == 0 && ppu.lineStarts != NULL) ppu.lineStarts(ppu.line,_IsReading());
        const int take = (count < most) ? count : most;
        _Dots(ppu.dot,ppu.dot + take - 1);
        ppu.dot += take;count -= take;
        ppu.at += take * ppu.dotTime;
        if (isPre && ppu.dot == SKIP_DOT && ppu.isOdd && ppu.skips && _IsRendering()) ppu.dot++;
        if (ppu.dot == PPU_DOTS) {
            ppu.dot = 0;
            if (isPre) { ppu.line = 0;ppu.isOdd = !ppu.isOdd; } else ppu.line++;
        }
    }
}

// *******************************************************************************************
//
//                                         Its memory
//
// *******************************************************************************************

uint8_t PPUPeek(uint32_t address) {
    address &= 0x3FFF;
    if (address < 0x2000) return ppu.chr[address >> 10][address & 0x3FF];
    if (address < 0x3F00) return ppu.nt[(address >> 10) & 3][address & 0x3FF];
    return ppu.palette[address & 0x1F];
}

void KEEPINRAM(PPUPoke)(uint32_t address,uint8_t data) {
    address &= 0x3FFF;
    if (address < 0x2000) {
        uint8_t *p = ppu.chrWrite[address >> 10];
        if (p != NULL) p[address & 0x3FF] = data;
    } else if (address < 0x3F00) {
        uint8_t *p = ppu.ntWrite[(address >> 10) & 3];
        if (p != NULL) p[address & 0x3FF] = data;
    } else {
        const int i = address & 0x1F;
        _Flush();
        ppu.palette[i] = data & 0x3F;
        if ((i & 3) == 0) ppu.palette[i ^ 0x10] = data & 0x3F;                      // Those of the sprites are the background's.
        _Colours();
    }
}

/**
 * @brief      v has changed. The cartridge sees it, if the picture isn't being read.
 */
static void KEEPINRAM(_Moved)(uint32_t was) {
    if (ppu.high == NULL || _IsReading()) return;
    static uint32_t from = 0;                                                       // When it went high
    if (was & 0x1000) ppu.high(from,ppu.at);                                        // It was high until now.
    else if (ppu.v & 0x1000) { from = ppu.at;ppu.high(from,from); }
}

static void KEEPINRAM(_Step)(void) {                                                // After $2007
    const uint32_t was = ppu.v;
    if (_IsReading()) ppu.v = _NextRow(_NextColumn(ppu.v));                         // Both of the counters, as it is using them
    else ppu.v = (ppu.v + ((ppu.ctrl & 4) ? 32 : 1)) & 0x7FFF;
    _Moved(was);
}

// *******************************************************************************************
//
//                                         Its registers
//
// *******************************************************************************************

static const uint8_t latchBits[3] = { 0x1F,0x20,0xC0 };

static void KEEPINRAM(_SetLatch)(uint8_t data,uint8_t which,uint32_t now) {
    ppu.latch = (ppu.latch & ~which) | (data & which);
    for (int i = 0;i < 3;i++) if (which & latchBits[i]) latchTimes[i] = now;
}

static uint8_t KEEPINRAM(_GetLatch)(uint32_t now) {
    for (int i = 0;i < 3;i++) if (now - latchTimes[i] > FADES_AFTER) { ppu.latch &= ~latchBits[i];latchTimes[i] = now; }
    return ppu.latch;
}

/**
 * @brief      $2004, while it is using the sprites itself : what it is reading.
 */
static uint8_t KEEPINRAM(_BusyOAM)(void) {
    const int dot = ppu.dot;
    if (dot >= 1 && dot <= 64) return 0xFF;
    if (dot >= 257 && dot <= 320) {
        const int i = (dot - 257) >> 3,part = (dot - 257) & 7;
        if (i >= foundCount) return 0xFF;
        const uint8_t bytes[4] = { found[i].y,found[i].tile,found[i].attributes,found[i].x };
        return bytes[(part > 3) ? 3 : part];
    }
    if (dot > 320 || dot == 0) return (foundCount > 0) ? found[0].y : 0xFF;
    return ppu.oam[ppu.oamAddress];
}

uint8_t KEEPINRAM(PPURead)(int reg,uint32_t now) {
    switch (reg) {
        case 2: {
            if (ppu.line == ppu.vblankLine && ppu.dot == 1) ppu.isSuppressed = true; // Just before it would be set
            const uint8_t status = (ppu.vblank ? 0x80 : 0) | (ppu.hit ? 0x40 : 0) | (ppu.overflow ? 0x20 : 0);
            ppu.vblank = false;ppu.isSecond = false;
            _GetLatch(now);
            _SetLatch(status,0xE0,now);
            break;
        }
        case 4: {
            const uint8_t data = _IsReading() ? _BusyOAM() : ((ppu.oamAddress & 3) == 2) ? ppu.oam[ppu.oamAddress] & 0xE3 : ppu.oam[ppu.oamAddress];
            _SetLatch(data,0xFF,now);
            break;
        }
        case 7: {
            const uint32_t address = ppu.v & 0x3FFF;
            if (address >= 0x3F00) {                                                // At once, but the buffer has what is under it
                _GetLatch(now);
                _SetLatch(ppu.palette[address & 0x1F] & ((ppu.mask & 1) ? 0x30 : 0x3F),0x3F,now);
                ppu.buffer = ppu.nt[(address >> 10) & 3][address & 0x3FF];
            } else { _SetLatch(ppu.buffer,0xFF,now);ppu.buffer = PPUPeek(address); }
            if (ppu.fetched != NULL && address < 0x2000) ppu.fetched(address);
            _Step();
            break;
        }
        default: return _GetLatch(now);
    }
    return ppu.latch;
}

void KEEPINRAM(PPUWrite)(int reg,uint8_t data,uint32_t now) {
    _SetLatch(data,0xFF,now);
    switch (reg) {
        case 0:
            ppu.ctrl = data;
            ppu.t = (ppu.t & ~0xC00) | ((data & 3) << 10);
            break;
        case 1:
            if ((ppu.mask ^ data) & 0xE1) _Flush();
            {
                const uint8_t changed = ppu.mask ^ data;
                ppu.mask = data;
                if (changed & 0xE1) _Colours();
            }
            break;
        case 3: ppu.oamAddress = data;break;
        case 4:
            if (_IsReading()) { ppu.oamAddress += 4;break; }                        // It isn't written, and the address goes wrong.
            ppu.oam[ppu.oamAddress] = ((ppu.oamAddress & 3) == 2) ? data & 0xE3 : data;
            ppu.oamAddress++;
            break;
        case 5:
            if (ppu.isSecond) ppu.t = (ppu.t & 0xC1F) | ((data & 0xF8) << 2) | ((data & 7) << 12);
            else { ppu.t = (ppu.t & ~0x1F) | (data >> 3);ppu.fineX = data & 7; }
            ppu.isSecond = !ppu.isSecond;
            break;
        case 6:
            if (ppu.isSecond) {
                const uint32_t was = ppu.v;
                ppu.t = (ppu.t & 0x7F00) | data;
                ppu.v = ppu.t;
                _Moved(was);
            } else ppu.t = (ppu.t & 0xFF) | ((data & 0x3F) << 8);
            ppu.isSecond = !ppu.isSecond;
            break;
        case 7:
            PPUPoke(ppu.v,data);
            _Step();
            break;
    }
}

void PPUReset(void) {
    ppu.ctrl = ppu.mask = ppu.buffer = 0;ppu.isSecond = false;ppu.t = 0;ppu.fineX = 0;ppu.isOdd = false;
    _Colours();
}

void PPUPower(void) {
    for (int i = 0;i < 16;i++) spread[i] = ((i >> 3) & 1) | (((i >> 2) & 1) << 8) | (((i >> 1) & 1) << 16) | ((uint32_t)(i & 1) << 24);
    for (int i = 0;i < 256;i++) { uint8_t r = 0;for (int b = 0;b < 8;b++) if (i & (1 << b)) r |= 0x80 >> b;reversed[i] = r; }
    memset(ppu.palette,0x0F,sizeof(ppu.palette));memset(ppu.oam,0xFF,sizeof(ppu.oam));
    memset(sprites,0,sizeof(sprites));
    ppu.v = 0;ppu.latch = ppu.oamAddress = 0;ppu.vblank = ppu.hit = ppu.overflow = ppu.isSuppressed = false;
    ppu.line = ppu.dot = 0;ppu.isWide = false;flushed = 0;
    foundCount = shownCount = spanCount = 0;isZeroFound = isZeroShown = false;overflowDot = PPU_DOTS;
    PPUReset();
}

# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      run.py
#       Purpose :   Check the processor, picture, sound, cartridges' boards, pads, and what is saved
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 run.py              It needs nothing else : its programs are here, and assembled by assembler.py.
#       python3 run.py <directory>  Then run every cartridge there too, and see that each draws something.
#
#       A test's cartridge is made of 8K banks. Each begins with its number, and has the same program and vectors, so that it runs
#       whichever is at $E000. Bytes $80-$FF of a bank are 0-$7F : a write there is right on a board where the ROM is on the bus too.
#       Each 1K of patterns begins with its number.
#
# *******************************************************************************************
# *******************************************************************************************

import glob,io,os,socket,struct,subprocess,sys,tempfile,time,zipfile
from assembler import Assemble

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = os.path.join(HERE,"../../../build/nes")
sys.path.insert(0,os.path.join(HERE,"../../scripts"))
CLOCK = 1789773
wrong = 0

def Check(name,ok,why = ""):
    global wrong
    wrong += not ok
    print("{0:<56} {1} {2}".format(name,"ok" if ok else "WRONG","" if ok else why))

START = """
start: sei : cld : ldx #$ff : txs : inx : stx $2000 : stx $2001 : lda #$40 : sta $4017
wait1: bit $2002 : bpl wait1
wait2: bit $2002 : bpl wait2
"""
def Cartridge(source,mapper = 0,prg = 4,chr = 8,flags = 1,nmi = "none",irq = "none",header = None):
    """prg is in 8Ks, chr in 1Ks (0 : RAM). A program has none, nmi and irq to use, and stops at its end."""
    code = Assemble(START + source + "\nstop: jmp stop\nnone: rti\n .org $fffa\n .word {0},start,{1}".format(nmi,irq),0xE100)
    rom = b"".join(bytes([ n ]) + bytes(0x7F) + bytes(range(0x80)) + code for n in range(prg))
    patterns = b"".join(bytes([ n ]) + bytes(0x3FF) for n in range(chr))
    return (header or bytes([ 0x4E,0x45,0x53,0x1A,prg // 2,chr // 8,flags | (mapper & 15) << 4,mapper & 0xF0 ]) + bytes(8)) + rom + patterns

class Result: pass

def Run(work,cartridge,frames,*options,name = "t.nes"):
    paths = [ os.path.join(work,n) for n in ("dump","ppu","shot","sound") ]
    if cartridge is not None:
        with open(os.path.join(work,name),"wb") as f: f.write(cartridge)
    subprocess.run([ PROGRAM,"-storage",work,"-headless","-speed","0","-frames",str(frames),"-start","/" + name,"-dump",paths[0],"-dumpppu",paths[1],
                     "-screenshot",paths[2],"-samples",paths[3],*options ],check = True,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    r = Result()
    r.memory,ppu,shot,r.sound = [ open(p,"rb").read() for p in paths ]
    r.ppu,r.sprites,r.shot = ppu[:0x4000],ppu[0x4000:],shot[shot.index(b"255\n") + 4:]
    return r

def Pixel(r,x,y): return r.shot[((y * 3 + 1) * 1280 + 256 + x * 3 + 1) * 3:][:3]            # With square pixels
def Address(a): return "lda #{0} : sta $2006 : lda #{1} : sta $2006".format(a >> 8,a & 255)

# *******************************************************************************************
#
#                                        The processor
#
# *******************************************************************************************

def Processor(work):
    store = "php : sta $300,y : pla : and #$cf : sta $301,y : iny : iny : "
    tests = (                                                                               # What it does, then A and the flags
        ("adc, a carry and overflow","clc : lda #$7f : adc #1",0x80,0xC4),
        ("adc, no decimal mode","sed : sec : lda #$19 : adc #$28 : cld",0x42,0x04),
        ("sbc, a borrow","sec : lda #$10 : sbc #$20",0xF0,0x84),
        ("sbc, overflow","sec : lda #$80 : sbc #1",0x7F,0x45),
        ("cmp, the same","lda #5 : cmp #5",0x05,0x07),
        ("ror, through the carry","sec : lda #1 : ror",0x80,0x85),
        ("bit","lda #$c1 : sta $10 : lda #1 : bit $10",0x01,0xC4),
        ("(zp,x), going round page 0","lda #$34 : sta $ff : lda #3 : sta $00 : lda #$77 : sta $0334 : ldx #$10 : lda ($ef,x)",0x77,0x04),
        ("(zp),y, over a page","lda #$ff : sta $20 : lda #$04 : sta $21 : lda #$66 : sta $0502 : sty $22 : ldy #3 : lda ($20),y : ldy $22",0x66,0x04),
        ("lax, not official","lda #$81 : sta $10 : lda #0 : .byte $a7,$10 : txa",0x81,0x84),
        ("sax","lda #$f0 : ldx #$3c : .byte $87,$10 : lda $10",0x30,0x04),
        ("dcp","lda #6 : sta $10 : lda #5 : .byte $c7,$10 : lda $10",0x05,0x05),
        ("isc","lda #1 : sta $10 : sec : lda #5 : .byte $e7,$10",0x03,0x05),
        ("slo","lda #$81 : sta $10 : lda #0 : .byte $07,$10",0x02,0x05),
        ("rra","lda #2 : sta $10 : clc : lda #1 : .byte $67,$10",0x02,0x04),
        ("jmp (ind), in its page","lda #<here{n} : sta $04ff : lda #>here{n} : sta $0400 : lda #0 : sta $0500 : jmp ($04ff)\nhere{n}: lda #$55 : clc",0x55,0x04))
    code = "ldy #0\n" + "\n".join("clv : clc : " + t[1].format(n = i) + " : " + store.rstrip(" :") for i,t in enumerate(tests))
    r = Run(work,Cartridge(code),10)
    for i,(name,_,a,p) in enumerate(tests):
        got = r.memory[0x300 + i * 2:][:2]
        Check("Processor : " + name,got == bytes([ a,p ]),got.hex() + ", not " + bytes([ a,p ]).hex())
    r = Run(work,Cartridge("jmp main\nirq: tax : pla : pha : sta $302 : txa : inc $300 : rti\nmain: lda #$33 : brk : .byte 0 : sta $301",irq = "irq"),10)
    Check("Processor : brk and rti",r.memory[0x300:0x302] == b"\x01\x33" and (r.memory[0x302] & 0x30) == 0x30,r.memory[0x300:0x303].hex())

def Frames(work):
    #       A loop of 18 cycles is counted from one interrupt to the next. Rendering drops a dot in every other NTSC frame.
    code = """jmp main
nmi: inc $30 : lda $30 : cmp #20 : bne not20 : lda #0 : sta $31 : sta $32 : sta $33
not20: cmp #60 : bne not60 : lda $31 : sta $301 : lda $32 : sta $302 : lda $33 : sta $303
not60: rti
main: lda #$80 : sta $2000
loop: inc $31 : bne loop : inc $32 : bne loop : inc $33 : jmp loop"""
    for region,cycles in (("ntsc",29780.5),("pal",33247.5),("dendy",35464)):
        m = Run(work,Cartridge(code,nmi = "nmi"),80,"-region",region).memory
        count = m[0x301] | m[0x302] << 8 | m[0x303] << 16
        #       8 cycles for each, 7 more and one less in each 256 ; and what the interrupts take, about 37 each
        got = (count * 8 + (count >> 8) * 7 + 40 * 37) / 40
        Check("Frame : its length, " + region,abs(got - cycles) < 25,"{0:.0f}, not {1}".format(got,cycles))

# *******************************************************************************************
#
#                                        The picture
#
# *******************************************************************************************

TILES = Address(0x0010) + " : ldx #8\nfill: lda #$ff : sta $2007 : dex : bne fill\nldx #8\nfill2: lda #0 : sta $2007 : dex : bne fill2\n"   # Tile 1 is colour 1

def Picture(work):
    colours = Address(0x3F00) + " : " + " : ".join("lda #{0} : sta $2007".format(c) for c in (0x0F,0x16,0,0,0x0F,0x2A)) + "\n"
    colours += Address(0x3F11) + " : lda #$12 : sta $2007 : " + Address(0x3F15) + " : lda #$30 : sta $2007\n"
    clear = Address(0x2000) + " : lda #0 : ldy #8 : ldx #0\nclear: sta $2007 : dex : bne clear : dey : bne clear\nldx #0 : lda #$ff\nhide: sta $200,x : inx : bne hide\n"
    names = Address(0x2000 + 2 * 32 + 3) + " : lda #1 : sta $2007 : " + Address(0x23C0) + " : lda #$01 : sta $2007 : " + Address(0x2000 + 1 * 32 + 1) + " : lda #1 : sta $2007\n"
    def Sprites(*sprites): return "\n".join("lda #{0} : sta {1}".format(v,0x200 + i * 4 + j) for i,s in enumerate(sprites) for j,v in enumerate(s)) + "\nlda #0 : sta $2003 : lda #2 : sta $4014\n"
    show = "lda #0 : sta $2006 : sta $2006 : lda #{0} : sta $2005 : lda #{1} : sta $2005 : lda #0 : sta $2000 : lda #$1e : sta $2001\n"
    ready = TILES + clear + colours + names
    r = Run(work,Cartridge(ready + Sprites((99,1,0,50),(149,1,1,60),(149,1,0,56)) + show.format(0,0),chr = 0),20)
    black,red,green,blue,white = [ Pixel(r,*at) for at in ((100,50),(26,18),(10,10),(52,102),(66,152)) ]
    Check("Picture : a tile's place",Pixel(r,24,16) == red == Pixel(r,31,23) and Pixel(r,23,16) == Pixel(r,32,16) == Pixel(r,24,24) == black,"")
    Check("Picture : colours",black == b"\0\0\0" and red[0] > 120 > red[2] and green[1] > 120 > green[2] and blue[2] > 150 > blue[0] and min(white) > 230,
          " ".join(c.hex() for c in (black,red,green,blue,white)))
    Check("Picture : attributes",green != red and green != black)
    Check("Picture : a sprite is a line below its place",Pixel(r,50,100) == blue == Pixel(r,57,107) and Pixel(r,50,99) == black == Pixel(r,58,100) == Pixel(r,50,108))
    Check("Picture : the first sprite is in front",Pixel(r,60,152) == white and Pixel(r,58,152) == blue)
    Check("Picture : sprites are copied by the DMA",r.sprites[:12] == bytes((99,1,0,50,149,1,1,60,149,1,0,56)),r.sprites[:12].hex())
    r = Run(work,Cartridge(ready + Sprites((99,1,0x20,24),(16,1,0x20,24)) + show.format(3,5),chr = 0),20)
    Check("Picture : fine scrolling",Pixel(r,21,11) == red == Pixel(r,28,18) and Pixel(r,20,11) == black == Pixel(r,21,19),"")
    r = Run(work,Cartridge(ready + Sprites(*[ (99,1,0,20 + 16 * i) for i in range(10) ]) + show.format(0,0),chr = 0),20)
    Check("Picture : 8 sprites in a line",Pixel(r,20 + 16 * 7 + 2,102) == blue and Pixel(r,20 + 16 * 8 + 2,102) == black)
    r = Run(work,Cartridge(ready + Sprites(*[ (99,1,0,20 + 16 * i) for i in range(10) ]) + show.format(0,0),chr = 0),20,"-sprites")
    Check("Picture : and all of them, if that is wanted",Pixel(r,20 + 16 * 9 + 2,102) == blue)

    hit = "loop: bit $2002 : bmi loop\nloop2: bit $2002 : bpl loop2 : lda $2002 : ldx #0 : ldy #0\nseek: inx : bne on : iny : beq none2\non: bit $2002 : bvc seek\nnone2: stx $300 : sty $301\n"
    for name,x,y,isHit in (("over the background",26,18,True),("not over it",120,18,False),("in its last column",255,18,False)):
        r = Run(work,Cartridge(ready + Sprites((y,1,0,x)) + show.format(0,0) + hit,chr = 0),40)
        Check("Picture : sprite 0's hit, " + name,(r.memory[0x301] != 0) == isHit,r.memory[0x300:0x302].hex())
    for flags,name,at in ((0,"horizontal",(0,0,1,1)),(1,"vertical",(0,1,0,1)),(8,"four",(0,1,2,3))):
        code = "\n".join(Address(0x2000 + i * 0x400) + " : lda #{0} : sta $2007".format(i + 1) for i in range(4))
        r = Run(work,Cartridge(code,flags = flags),10)
        got = [ r.ppu[0x2000 + i * 0x400] - 1 for i in range(4) ]
        want = [ max(j for j in range(4) if at[j] == at[i]) for i in range(4) ]
        Check("Picture : name tables, " + name,got == want,str(got))
    r = Run(work,Cartridge(Address(0x2000) + " : lda #$11 : sta $2007 : lda #$22 : sta $2007 : " + Address(0x2000) + " : lda $2007 : lda $2007 : sta $300 : lda $2007 : sta $301\n" +
                           Address(0x3F10) + " : lda #$21 : sta $2007 : " + Address(0x3F00) + " : lda $2007 : and #$3f : sta $302"),10)
    Check("Picture : $2007 is read a byte late, but not colours",r.memory[0x300:0x303] == b"\x11\x22\x21",r.memory[0x300:0x303].hex())

# *******************************************************************************************
#
#                                         The sound
#
# *******************************************************************************************

def Hertz(sound,skip = 0.3):
    left = struct.unpack("<{0}h".format(len(sound) // 2),sound)[::2][int(skip * 48000):]
    middle = (max(left) + min(left)) / 2
    ups = [ i for i in range(1,len(left)) if left[i - 1] < middle <= left[i] ]
    return 48000 * (len(ups) - 1) / (ups[-1] - ups[0]) if len(ups) > 1 else 0

def Loud(sound):
    left = struct.unpack("<{0}h".format(len(sound) // 2),sound)[::2][24000:48000]
    return max(left) - min(left)

def Sound(work):
    def Play(code,**more): return Run(work,Cartridge("lda #15 : sta $4015\n" + code,**more),90).sound
    for name,code,want in (("square 1","lda #$bf : sta $4000 : lda #8 : sta $4001 : lda #253 : sta $4002 : lda #0 : sta $4003",CLOCK / (16 * 254)),
                           ("square 2","lda #$bf : sta $4004 : lda #8 : sta $4005 : lda #253 : sta $4006 : lda #1 : sta $4007",CLOCK / (16 * 510)),
                           ("triangle","lda #$ff : sta $4008 : lda #253 : sta $400a : lda #0 : sta $400b",CLOCK / (32 * 254))):
        got = Hertz(Play(code))
        Check("Sound : {0}, {1:.0f} Hz".format(name,want),abs(got - want) < want * 0.01,"{0:.1f}".format(got))
    square = "lda #{0} : sta $4000 : lda #8 : sta $4001 : lda #253 : sta $4002 : lda #0 : sta $4003"
    loud,quiet = Loud(Play(square.format(0xBF))),Loud(Play(square.format(0xB4)))
    Check("Sound : volume",loud > quiet * 2 > 200,"{0}, {1}".format(loud,quiet))
    Check("Sound : a length ends it",Loud(Play(square.format(0x9F))) < loud / 20)
    Check("Sound : noise",Loud(Play("lda #$3f : sta $400c : lda #4 : sta $400e : lda #0 : sta $400f")) > 500)
    Check("Sound : samples",Loud(Play("lda #$4f : sta $4010 : lda #0 : sta $4011 : lda #$84 : sta $4012 : lda #$3f : sta $4013 : lda #$1f : sta $4015")) > 500)
    r = Run(work,Cartridge("jmp main\nirq: bit $4015 : inc $300 : rti\nmain: lda #0 : sta $4017 : cli",irq = "irq"),64)
    Check("Sound : its interrupt is 60 times a second",58 <= r.memory[0x300] <= 63,str(r.memory[0x300]))
    r = Run(work,Cartridge("lda #0 : sta $9002 : lda #$0f : sta $9000 : lda #$7f : sta $9000 : lda #253 : sta $9001 : lda #$80 : sta $9002",mapper = 24,prg = 16,chr = 128),90).sound
    want = CLOCK / (16 * 254)
    Check("Sound : a cartridge's own (VRC6), {0:.0f} Hz".format(want),abs(Hertz(r) - want) < want * 0.01,"{0:.1f}".format(Hertz(r)))

# *******************************************************************************************
#
#                               The boards that are in cartridges
#
# *******************************************************************************************

def Put(*writes): return "\n".join("lda #{0} : sta {1}".format(v,a) for a,v in writes)
def Serial(*writes): return "\n".join("ldy #0 : lda #{0} : jsr s{1:x}".format(v,a) for a,v in writes) + "\njmp over\n" + \
    "\n".join("s{0:x}: ldx #5\nb{0:x}: sta ${0:x} : lsr : dex : bne b{0:x} : rts".format(a) for a in sorted({ a for a,_ in writes })) + "\nover:"
def Pairs(select,data,*writes): return Put(*[ w for r,v in writes for w in ((select,r),(data,v)) ])     # MMC3 and those like it

BOARDS = (          # Its mapper, 8Ks of program, 1Ks of patterns, what is written, the banks at $8000 $A000 $C000 $E000, the eight of patterns
    ("NROM",0,4,8,"",(0,1,2,3),range(8)),
    ("NROM, 16K",0,2,8,"",(0,1,0,1),range(8)),
    ("MMC1",1,32,128,Serial((0x8000,0x1F),(0xA000,4),(0xC000,9),(0xE000,5)),(10,11,30,31),(16,17,18,19,36,37,38,39)),
    ("MMC1, 32K",1,32,128,Serial((0x8000,0x03),(0xA000,6),(0xE000,5)),(8,9,10,11),(24,25,26,27,28,29,30,31)),
    ("UNROM",2,16,0,Put((0xE083,3)),(6,7,14,15),None),
    ("CNROM",3,4,32,Put((0xE082,2)),(0,1,2,3),range(16,24)),
    ("MMC3",4,32,256,Pairs(0x8000,0x8001,(0,8),(1,12),(2,20),(3,21),(4,22),(5,23),(6,5),(7,9)),(5,9,30,31),(8,9,12,13,20,21,22,23)),
    ("MMC3, the other way round",4,32,256,Pairs(0x8000,0x8001,(0xC0,8),(0xC1,12),(0xC2,20),(0xC3,21),(0xC4,22),(0xC5,23),(0xC6,5),(0xC7,9)),(30,9,5,31),(20,21,22,23,8,9,12,13)),
    ("MMC5",5,32,256,Put((0x5100,3),(0x5101,3),(0x5114,0x83),(0x5115,0x86),(0x5116,0x89),(0x5117,0x9E),*[ (0x5120 + i,40 + i) for i in range(8) ],*[ (0x5128 + i,50 + i) for i in range(4) ]),(3,6,9,30),None),
    ("AxROM",7,16,0,Put((0xE082,2)),(8,9,10,11),None),
    ("MMC2",9,16,128,Put((0xA000,5),(0xB000,3),(0xC000,3),(0xD000,6),(0xE000,6)),(5,13,14,15),(12,13,14,15,24,25,26,27)),
    ("Color Dreams",11,16,128,Put((0xE021,0x21)),(4,5,6,7),range(16,24)),
    ("Namco 163",19,32,256,Put((0xE000,5),(0xE800,0xC9),(0xF000,12),*[ (0x8000 + i * 0x800,30 + i) for i in range(8) ]),(5,9,12,31),range(30,38)),
    ("VRC4",23,32,256,Put((0x8000,4),(0xA000,7),(0xB000,5),(0xB001,1)),(4,7,30,31),(21,1,2,3,4,5,6,7)),
    ("VRC6",24,16,128,Put((0x8000,3),(0xC000,9),(0xB003,0),*[ (0xD000 + i,20 + i) for i in range(4) ],*[ (0xE000 + i,30 + i) for i in range(4) ]),(6,7,9,15),(20,21,22,23,30,31,32,33)),
    ("BNROM",34,16,0,Put((0xE082,2)),(8,9,10,11),None),
    ("NINA-001",34,8,64,Put((0x7FFD,1),(0x7FFE,3),(0x7FFF,5)),(4,5,6,7),(12,13,14,15,20,21,22,23)),
    ("RAMBO-1",64,16,128,Pairs(0x8000,0x8001,(6,3),(7,5),(15,9)),(3,5,9,15),None),
    ("GxROM",66,16,32,Put((0xE021,0x21)),(8,9,10,11),range(8,16)),
    ("Sunsoft 4",68,16,128,Put((0x8000,3),(0x9000,5),(0xA000,7),(0xB000,9),(0xF000,3)),(6,7,14,15),(6,7,10,11,14,15,18,19)),
    ("FME-7",69,32,256,Pairs(0x8000,0xA000,*[ (i,60 + i) for i in range(8) ],(9,3),(10,7),(11,11)),(3,7,11,31),range(60,68)),
    ("Codemasters",71,16,0,Put((0xC000,3)),(6,7,14,15),None),
    ("VRC3",73,16,0,Put((0xF000,3)),(6,7,14,15),None),
    ("VRC1",75,16,128,Put((0x8000,3),(0xA000,5),(0xC000,7),(0xE000,2),(0xF000,4)),(3,5,7,15),(8,9,10,11,16,17,18,19)),
    ("VRC7",85,32,256,Put((0x8000,3),(0x8010,5),(0x9000,7)),(3,5,7,31),None),
    ("Jaleco 87",87,4,32,Put((0x6000,1)),(0,1,2,3),range(16,24)),
    ("GTROM",111,32,0,Put((0x5000,2)),(8,9,10,11),None),
    ("Sachen 8259A",141,16,256,Put((0x4100,5),(0x4101,1),(0x4100,0),(0x4101,3)),(4,5,6,7),(12,13,2,3,0,1,2,3)),
    ("Sachen 8259C",139,16,256,Put((0x4100,5),(0x4101,1),(0x4100,0),(0x4101,3)),(4,5,6,7),(24,25,2,3,4,5,6,7)),
    ("Dongda",164,64,0,Put((0x5000,0x12)),(8,9,10,11),None),
    ("DxROM",206,16,64,Pairs(0x8000,0x8001,(0,8),(1,12),(2,20),(3,21),(4,22),(5,23),(6,5),(7,9)),(5,9,14,15),(8,9,12,13,20,21,22,23)),
)

def Boards(work):
    for name,mapper,prg,chr,code,banks,patterns in BOARDS:
        r = Run(work,Cartridge(code,mapper = mapper,prg = prg,chr = chr),10)
        got = tuple(r.memory[0x8000 + i * 0x2000] for i in range(4)),tuple(r.ppu[i * 0x400] for i in range(8))
        Check("Board {0} : {1}".format(mapper,name),got[0] == tuple(banks) and (patterns is None or got[1] == tuple(patterns)),str(got))
    #       An interrupt after so many lines, all the time. Each frame has 241 that are counted
    counter = "jmp main\nirq: sta $e000 : sta $e001 : inc $300 : rti\nmain: lda #$08 : sta $2000 : lda #$1e : sta $2001 : lda #{0} : sta $c000 : sta $c001 : sta $e001 : cli"
    for lines,frames in ((59,30),(119,30)):
        r = Run(work,Cartridge(counter.format(lines),mapper = 4,prg = 32,chr = 256,irq = "irq"),frames + 10)
        want = (frames + 9) * 241 / (lines + 1)
        Check("Board 4 : interrupts, one in {0} lines".format(lines + 1),abs(r.memory[0x300] - want) < 4,"{0}, not {1:.0f}".format(r.memory[0x300],want))
    #       A game sets how long the next wait is as soon as it is interrupted. If that is a line late the counter has begun again, and the
    #       second doesn't come before the frame ends.
    code = """jmp main
nmi:    pha : lda #200 : sta $c000 : sta $c001 : sta $e000 : sta $e001 : lda #0 : sta $302 : pla : rti
irq:    sta $e000 : sta $e001 : pha : lda #10 : sta $c000 : ldx $302 : bne second : inc $302 : inc $300 : pla : rti
second: sta $e000 : inc $301 : pla : rti
main:   lda #$88 : sta $2000 : lda #$1e : sta $2001 : cli"""
    r = Run(work,Cartridge(code,mapper = 4,prg = 32,chr = 256,nmi = "nmi",irq = "irq"),220)
    Check("Board 4 : interrupts are never a line late",r.memory[0x300] > 200 and r.memory[0x300] - r.memory[0x301] < 2,
          "{0}, then {1}".format(r.memory[0x300],r.memory[0x301]))

# *******************************************************************************************
#
#                                    Files, and what is saved
#
# *******************************************************************************************

def Files(work):
    code = "lda $6000 : sta $300 : lda $6001 : sta $301 : lda #$11 : sta $6000 : lda #$22 : sta $6001"
    r = Run(work,Cartridge(code,mapper = 4,flags = 3),60)
    saved = open(os.path.join(work,"t.sav"),"rb").read() if os.path.exists(os.path.join(work,"t.sav")) else b""
    Check("Files : a battery's RAM is saved",len(saved) == 0x2000 and saved[:2] == b"\x11\x22",str(len(saved)))
    r = Run(work,None,10)
    Check("Files : and is there the next time",r.memory[0x300:0x302] == b"\x11\x22",r.memory[0x300:0x302].hex())
    os.remove(os.path.join(work,"t.sav"))
    Run(work,Cartridge(code,mapper = 4),60)
    Check("Files : but not without a battery",not os.path.exists(os.path.join(work,"t.sav")))
    whole = Cartridge(Put((0xE083,3)),mapper = 2,prg = 16,chr = 0)
    data = io.BytesIO()
    with zipfile.ZipFile(data,"w",zipfile.ZIP_DEFLATED) as z: z.writestr("readme.txt","x");z.writestr("game.nes",whole)
    Check("Files : one in a .zip",Run(work,data.getvalue(),10,name = "t.zip").memory[0x8000] == 6)
    header = bytes([ 0x4E,0x45,0x53,0x1A,8,0,0x21,0x08,0,0,0,7,1,0,0,0 ])
    r = Run(work,header + whole[16:],10)
    Check("Files : a NES 2.0 header",r.memory[0x8000] == 6)
    def Block(name,data): return name.encode() + struct.pack("<I",len(data)) + data
    unif = b"UNIF" + bytes(28) + Block("MAPR",b"NES-UNROM\0") + Block("PRG0",whole[16:]) + Block("MIRR",b"\1")
    Check("Files : a UNIF one",Run(work,unif,10,name = "t.unf").memory[0x8000] == 6)
    dirty = bytearray(whole);dirty[7:16] = b"DiskDude!"
    Check("Files : an old header with a name in it",Run(work,bytes(dirty),10).memory[0x8000] == 6)
    big = Cartridge(Pairs(0x8000,0x8001,(6,5)),mapper = 0,prg = 32,chr = 128)
    Check("Files : too big to have no mapper",Run(work,big,10).memory[0x8000] == 5)
    for name,bad in (("an empty file",b""),("rubbish",b"\x55" * 5000),("half a header",whole[:9]),("a mapper that isn't one",Cartridge("",mapper = 255 - 12)[:7] + b"\xc0" + bytes(8) + whole[16:]),
                     ("half of its ROM",whole[:40000]),("a .zip that is cut off",data.getvalue()[:300])):
        try: Run(work,bad,5,name = "bad.zip" if "zip" in name else "bad.nes");ok = True
        except subprocess.CalledProcessError as e: ok = e.returncode >= 0
        Check("Files : it survives " + name,ok)

# *******************************************************************************************
#
#                                  Pads, the gun, and control.py
#
# *******************************************************************************************

READ = "ldx #1 : stx $4016 : dex : stx $4016 : ldy #0\npad: lda $4016 : lsr : rol $10,x : lda $4017 : lsr : rol $20,x : iny : cpy #8 : bne pad : ldy #0 : inx : cpx #3 : bne pad\n"
LOOP = "loop: " + READ + "ldx #2\ncopy: lda $10,x : sta $300,x : lda $20,x : sta $303,x : dex : bpl copy : jmp loop"

def Pads(work):
    for bit,(name,letter) in enumerate((("A","a"),("B","b"),("select","t"),("start","s"),("up","u"),("down","d"),("left","l"),("right","r"))):
        r = Run(work,Cartridge(LOOP),20,"-press","5:{0}/- ".format(letter).strip())
        Check("Pads : " + name,r.memory[0x300] == 0x80 >> bit and r.memory[0x303] == 0 and r.memory[0x301] == 0xFF,r.memory[0x300:0x306].hex())
    r = Run(work,Cartridge(LOOP),20,"-press","5:ar/bl 12:-/bl")
    Check("Pads : the second, and letting go of the first",r.memory[0x300] == 0 and r.memory[0x303] == 0x42,r.memory[0x300:0x306].hex())
    r = Run(work,Cartridge(LOOP),20,"-press","5:lr")
    Check("Pads : not left and right at once",r.memory[0x300] == 0,r.memory[0x300:0x306].hex())
    r = Run(work,Cartridge(LOOP),20,"-four","-press","5:a/b/t/s")
    Check("Pads : four of them",r.memory[0x300:0x306] == bytes((0x80,0x20,0x10,0x40,0x10,0x20)),r.memory[0x300:0x306].hex())
    coin = "ldx #0\nloop: lda $4016 : and #$20 : beq loop : inc $300\nup: lda $4016 : and #$20 : bne up : jmp loop"
    r = Run(work,Cartridge(coin,mapper = 99,prg = 4,chr = 16,flags = 9),40,"-press","10:t 30:-")
    Check("VS. System : select is one coin",r.memory[0x300] == 1,str(r.memory[0x300]))

def Control(work):
    import control
    lit = TILES + Address(0x3F00) + " : lda #$0f : sta $2007 : lda #$30 : sta $2007 : sta $2007 : sta $2007\n" + Address(0x2000) + " : lda #0 : ldx #0\nzero: sta $2007 : dex : bne zero : ldx #0 : lda #1\n" + \
        "one: sta $2007 : dex : bne one : ldy #2 : lda #0\nrest: sta $2007 : dex : bne rest : dey : bne rest\n" + "lda #0 : sta $2006 : sta $2006 : sta $2005 : sta $2005 : lda #$0a : sta $2001 : inc $7f0\n" + \
        "loop: ldx #0 : ldy #0 : stx $300\nlook: lda $4017 : and #$10 : ora $300 : sta $300 : lda $4017 : and #8 : bne dark : lda #1 : sta $30\ndark: dex : bne look : iny : cpy #10 : bne look\n" + \
        "lda $30 : sta $301 : lda $300 : sta $302 : lda #0 : sta $30 : jmp loop"
    with open(os.path.join(work,"t.nes"),"wb") as f: f.write(Cartridge(lit,chr = 0))
    with open(os.path.join(work,"p.nes"),"wb") as f: f.write(Cartridge(LOOP))
    with socket.socket() as s: s.bind(("127.0.0.1",0));port = str(s.getsockname()[1])
    p = subprocess.Popen([ PROGRAM,"-storage",work,"-headless","-control",port ],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    try:
        time.sleep(1.0)
        link = control.Link("tcp:127.0.0.1:" + port)
        link.Command("CART","/p.nes".encode().hex());link.Command("RESUME");time.sleep(0.3)
        for keys,want in (("52",8),("1B",0x80),("1D",0x40),("28",0x10),("4F",1),("",0)):    # Up, X, Z, return, right, none
            link.Command("KEYS","0",*([ keys ] if keys else []));time.sleep(0.15)
            seen = control.ReadMemory(link,0x300,1)[0]
            Check("Key {0}, through control.py".format(keys or "none"),seen == want,hex(seen))
        answer = link.Command("CART").split(" ")
        Check("The cartridge that is in",bytes.fromhex(answer[-1]) == b"/p.nes",str(answer))
        crosses = lambda: sum(tuple(dots[i:i + 3]) == (0xFF,0x40,0x40) for dots in control.Picture(link) for i in range(0,len(dots),3))
        link.Command("GUN","64","64","0");time.sleep(0.3)
        Check("No cross in a game that only reads the pads",crosses() == 0)
        link.Command("CART","/t.nes".encode().hex());time.sleep(0.5)
        for name,y,want in (("light",100,1),("the dark",200,0)):
            link.Command("GUN","64","{0:X}".format(y),"0");time.sleep(0.4)
            Check("The gun sees " + name,control.ReadMemory(link,0x301,1)[0] == want,control.ReadMemory(link,0x300,3).hex())
        Check("A cross in one that reads the gun",crosses() > 0)
        link.Command("GUN","64","64","1");time.sleep(0.4)
        Check("Its trigger",control.ReadMemory(link,0x302,1)[0] == 0x10)
        link.Command("RESET","1");time.sleep(0.4)
        Check("The reset button leaves the RAM",control.ReadMemory(link,0x7F0,1)[0] == 2,control.ReadMemory(link,0x7F0,1).hex())
        link.Command("RESET");time.sleep(0.4)
        Check("Turning it off doesn't",control.ReadMemory(link,0x7F0,1)[0] == 1)
    finally: p.terminate();p.wait()

def Games(where):
    for name in sorted(n for n in glob.glob(os.path.join(glob.escape(where),"*")) if n.lower().endswith((".nes",".unf",".zip"))):
        with tempfile.TemporaryDirectory() as work:
            shot = os.path.join(work,"shot")
            r = subprocess.run([ PROGRAM,"-storage",work,"-headless","-speed","0","-frames","600","-load",name,"-screenshot",shot ],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
            data = open(shot,"rb").read()[15:] if r.returncode == 0 and os.path.exists(shot) else b""
            colours = len({ data[i:i + 3] for i in range(0,len(data),9) })
            Check(os.path.basename(name),r.returncode == 0 and colours > 2,"{0} colours".format(colours))

if __name__ == "__main__":
    os.environ.update(SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
    for part in (Processor,Frames,Picture,Sound,Boards,Files,Pads,Control):
        with tempfile.TemporaryDirectory() as work: part(work)
    if len(sys.argv) > 1: Games(sys.argv[1])
    print("{0} wrong".format(wrong))
    sys.exit(wrong != 0)

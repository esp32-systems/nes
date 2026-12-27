# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      assembler.py
#       Purpose :   A small 6502 assembler, for the tests' own programs
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       An instruction a line, or several with " : " between. "name:" is a label, and ".byte", ".word" and ".org" are known. A number
#       is $hex or decimal, or a label, perhaps with + or - another ; < and > are its low and high byte. An address is zero page if
#       it is a number less than 256.
#
# *******************************************************************************************
# *******************************************************************************************

import re

MODES = ("imp","acc","imm","zp","zpx","zpy","abs","abx","aby","ind","iax","izx","izy","izp","rel")
TABLE = {}

def _Fill():
    for base,name in ((0x00,"ora"),(0x20,"and"),(0x40,"eor"),(0x60,"adc"),(0x80,"sta"),(0xA0,"lda"),(0xC0,"cmp"),(0xE0,"sbc")):
        TABLE[name] = dict(izx = base + 1,zp = base + 5,abs = base + 0xD,izy = base + 0x11,izp = base + 0x12,zpx = base + 0x15,aby = base + 0x19,abx = base + 0x1D)
        if name != "sta": TABLE[name]["imm"] = base + 9
    for name in ("ora","and","eor","adc","sta","lda","cmp","sbc"): del TABLE[name]["izp"]
    for base,name in ((0x00,"asl"),(0x20,"rol"),(0x40,"lsr"),(0x60,"ror")):
        TABLE[name] = dict(zp = base + 6,acc = base + 0xA,abs = base + 0xE,zpx = base + 0x16,abx = base + 0x1E)
    TABLE["dec"] = dict(zp = 0xC6,abs = 0xCE,zpx = 0xD6,abx = 0xDE)
    TABLE["inc"] = dict(zp = 0xE6,abs = 0xEE,zpx = 0xF6,abx = 0xFE)
    TABLE["ldx"] = dict(imm = 0xA2,zp = 0xA6,abs = 0xAE,zpy = 0xB6,aby = 0xBE)
    TABLE["ldy"] = dict(imm = 0xA0,zp = 0xA4,abs = 0xAC,zpx = 0xB4,abx = 0xBC)
    TABLE["stx"] = dict(zp = 0x86,abs = 0x8E,zpy = 0x96)
    TABLE["sty"] = dict(zp = 0x84,abs = 0x8C,zpx = 0x94)
    TABLE["cpx"] = dict(imm = 0xE0,zp = 0xE4,abs = 0xEC)
    TABLE["cpy"] = dict(imm = 0xC0,zp = 0xC4,abs = 0xCC)
    TABLE["bit"] = dict(zp = 0x24,abs = 0x2C)
    TABLE["jmp"] = dict(abs = 0x4C,ind = 0x6C)
    TABLE["jsr"] = dict(abs = 0x20)
    for name,op in dict(bpl = 0x10,bmi = 0x30,bvc = 0x50,bvs = 0x70,bcc = 0x90,bcs = 0xB0,bne = 0xD0,beq = 0xF0).items(): TABLE[name] = dict(rel = op)
    for name,op in dict(brk = 0,php = 8,clc = 0x18,plp = 0x28,sec = 0x38,rti = 0x40,pha = 0x48,cli = 0x58,rts = 0x60,pla = 0x68,sei = 0x78,dey = 0x88,
                        txa = 0x8A,tya = 0x98,txs = 0x9A,tay = 0xA8,tax = 0xAA,clv = 0xB8,tsx = 0xBA,iny = 0xC8,dex = 0xCA,cld = 0xD8,inx = 0xE8,
                        nop = 0xEA,sed = 0xF8).items(): TABLE[name] = dict(imp = op)

_Fill()

FORMS = ((r"\(([^,()]+),x\)$","izx"),(r"\(([^,()]+)\),y$","izy"),(r"\(([^,()]+)\)$","izp"),(r"([^,()]+),x$","x"),(r"([^,()]+),y$","y"),(r"([^,()]+)$",""))

class Assembler:
    def __init__(self,source,origin):
        self.labels = {}
        for self.isLast in (False,True): self._Pass(source,origin)

    def _Value(self,text):
        text = text.strip()
        if text[0] in "<>": n = self._Value(text[1:]);return n & 0xFF if text[0] == "<" else (n >> 8) & 0xFF
        total,sign = 0,1
        for part in re.findall(r"[+-]|[^+-]+",text):
            part = part.strip()
            if part in "+-": sign = 1 if part == "+" else -1;continue
            if part[0] == "$": n = int(part[1:],16)
            elif part.isdigit(): n = int(part)
            elif part in self.labels: n = self.labels[part]
            elif not self.isLast: n = 0x8000
            else: raise ValueError("What is " + part)
            total += sign * n
        return total

    def _Pass(self,source,origin):
        self.origin = self.at = origin
        self.data = bytearray()
        for line in source.split("\n"):
            for text in line.split(";")[0].split(" : "):
                text = text.strip()
                m = re.match(r"(\w+):\s*",text)
                if m: self.labels[m.group(1)] = self.at;text = text[m.end():]
                if text: self._Line(text)

    def _Out(self,*data): self.data += bytes(d & 0xFF for d in data);self.at = self.origin + len(self.data)

    def _Line(self,text):
        word,_,rest = text.partition(" ")
        word,rest = word.lower(),rest.strip()
        if word == ".org": self._Out(*[ 0xFF ] * (self._Value(rest) - self.at));return
        if word == ".byte": self._Out(*[ self._Value(v) for v in rest.split(",") ]);return
        if word == ".word": [ self._Out(self._Value(v),self._Value(v) >> 8) for v in rest.split(",") ];return
        modes = TABLE[word]
        if rest == "": self._Out(modes.get("imp",modes.get("acc")));return
        if rest[0] == "#": self._Out(modes["imm"],self._Value(rest[1:]));return
        if "rel" in modes:
            offset = self._Value(rest) - self.at - 2
            if self.isLast and not -128 <= offset < 128: raise ValueError("Too far : " + text)
            self._Out(modes["rel"],offset);return
        for form,mode in FORMS:
            m = re.match(form,rest,re.I)
            if m: break
        value = self._Value(m.group(1))
        if word == "jmp": self._Out({ "izp":0x6C,"":0x4C }[mode],value,value >> 8);return
        if mode in ("x","y",""):
            isZero = value < 256 and re.match(r"\$|\d",m.group(1)) is not None and "zp" + mode in modes
            mode = "zp" + mode if isZero else { "x":"abx","y":"aby","":"abs" }[mode]
        if mode in ("abs","abx","aby"): self._Out(modes[mode],value,value >> 8)
        else: self._Out(modes[mode],value)

def Assemble(source,origin): return bytes(Assembler(source,origin).data)

#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the NES in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

from control import *

NAME = "the NES"
GREETING = "NESCONTROL"
ROMS = "nes"
ROM_DIRECTORY = "/software/nes"
HAS = "try turbo sound network profile load joy"
REGISTERS = [ "A","X","Y","S","P","PC" ]
FLAGS = ("P","NV-BDIZC")
JOYSTICK = { "a":1,"b":2,"select":4,"start":8,"up":16,"down":32,"left":64,"right":128 }
PLAYERS = { "1":"0","2":"1","3":"2","4":"3" }
MEMORIES = { "ppu":("PEEKPPU",None,"the picture chip's 16K, as it sees it"),"oam":("PEEKOAM",None,"its 256 bytes of sprites") }
START_DIRECTORY = "/software/nes"
REGIONS = [ "ntsc","pal","dendy","auto" ]

@Command("cart [name | -]","what cartridge is in, and its mapper, or change it","media",(0,1))
def Cart(link,storage,words,args):
    mapper,name = (link.Command("CART",*[ Given(w) for w in words ],timeout = 60) + " ").split(" ")[:2]
    ShowIn("cartridge",Text(name) + ", mapper " + str(int(mapper,16)) if name else "")

@Command("start <file>","put in a cartridge that is on the storage, and start it","media",(1,1))
def Start(link,storage,words,args):
    link.Command("CART",Name(words[0]),timeout = 60)

@Command("reset [button]","turn it off and on, or press its reset button",words = (0,1))
def Reset(link,storage,words,args):
    if words not in ([],[ "button" ]): raise ControlError("usage : reset [button]")
    link.Command("RESET",*([ "1" ] if words else []))

@Command("region [ntsc | pal | dendy | auto]","show or set which machine it is (auto : as the cartridge says)",words = (0,1))
def Region(link,storage,words,args):
    if words and words[0].lower() not in REGIONS: raise ControlError("usage : region [ntsc | pal | dendy | auto]")
    wanted,name = link.Command("REGION",*[ str(REGIONS.index(w.lower())) for w in words ]).split(" ",1)
    print(name + (", as the cartridge says" if REGIONS[int(wanted,16)] == "auto" else ""))

@Command("gun <across> <down> [pull]","point the light gun (0-255, 0-239), and pull its trigger","input",(2,3))
def Gun(link,storage,words,args):
    at = [ "{0:X}".format(int(w)) for w in words[:2] ]
    link.Command("GUN",*at,"1" if len(words) > 2 else "0")
    if len(words) > 2:
        time.sleep(0.15)
        link.Command("GUN",*at,"0")

@Command("regs [reg=value ...]","show the registers, or change them (A X Y S P PC)","memory",(0,MANY))
def Registers(link,storage,words,args):
    SetRegisters(link,words)
    ShowRegisters(link,link.Command("REGS").split())

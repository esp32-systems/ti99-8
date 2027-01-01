#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the TI-99/8 in control.py.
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

import os
from control import *

NAME = "the TI-99/8"
GREETING = "TI8CONTROL"
ROMS = "ti99-8"
HAS = "try sound regs type screen menu"
FRAME_RATE = 60
PARTS = [("machine","the TMS9995, the VDP, the sound chip and the speech"),("video","drawing the lines that have changed"),
         ("control","control.py's commands"),
         ("menu","the menu and the special keys"),("update","COMUpdate : USB and keyboard polling")]
REGISTERS = ["PC","WP","ST"] + ["R{0}".format(n) for n in range(16)]
REGISTER_ROW = [3,8,8]
FLAGS = ("ST","LAECVPX         ")
START_DIRECTORY = "/software/ti99-8"
TYPING = None
MEMORIES = { "real":("PPEEK","PPOKE","physical memory, by its 24 bit address") }

ALIASES.update({ "ppeek":"peek real","ppoke":"poke real" }) # Old words for them

FRAME_RATES = [60,50]                                         # 60Hz, 50Hz
def PutAll(storage,local,target):                                               # A directory, and those in it
    parent = target.rpartition("/")[0] or "/"
    if (target.rpartition("/")[2],True) not in [ (n,d) for n,d,_ in storage.List(parent) ]:
        storage.MakeDirectory(target)
    there = { name:size for name,isDirectory,size in storage.List(target) if not isDirectory }
    for leaf in sorted(os.listdir(local)):
        path = os.path.join(local,leaf)
        if os.path.isdir(path):
            PutAll(storage,path,target + "/" + leaf)
        elif there.get(leaf) != os.path.getsize(path):
            with open(path,"rb") as f:
                data = f.read()
            storage.WriteAll(target + "/" + leaf,data,Progress(leaf,len(data)))
            print("{0} : {1} bytes".format(target + "/" + leaf,len(data)))

@Command("cart [name | -]","what cartridge is in, or change it","media",(0,1))
def Cart(link,storage,words,args):
    if words and words[0] != "?":                                               # (? once asked what is in.)
        link.Command("CART",*([] if words[0].lower() in ("-","none") else [ Name(words[0]) ]),timeout = 60)
    ShowIn("cartridge",Text(link.Command("GETCART")))

@Command("start <file>","put in a cartridge that is on the storage, and start it","media",(1,1))
def Start(link,storage,words,args):
    link.Command("CART",Name(words[0]),timeout = 60)

def ScreenLines(link):
    return [ line.rstrip() for line in bytes.fromhex(link.Command("SCREEN")).decode("latin-1").split("\n") ]

def TypeBytes(text):                                                            # (The emulator knows \\n and the others.)
    return text.encode("latin-1")

def RealRate(link):
    return FRAME_RATES[int(link.Command("50HZ"),16)]

Setting("50hz","a TMS9129, or a TMS9118 ; changing it resets")
Setting("expansion","the 128K of expansion RAM ; changing it resets")

@Command("putall <local dir> [dir]","copy a directory, and those in it, skipping files there already at the same size","files",words = (1,2))
def PutallCommand(link,storage,words,args):
    PutAll(storage,words[0],words[1].rstrip("/") if len(words) > 1 else os.path.basename(os.path.abspath(words[0])))

@Command("boot <letter>","reset, and choose from the menu : a TI Extended BASIC II, b the p-System, c set speed, d (and on) the cartridge's programs",words = (1,1))
def BootCommand(link,storage,words,args):
    link.Command("RESET")
    link.Command("BOOT",words[0])
    WaitTyped(link,args.timeout)

#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the SAM in control.py.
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

NAME = "the SAM"
GREETING = "SAMCONTROL"
ROMS = "sam-coupe"
HAS = "turbo sound network profile regs load type joy mouse"
FRAME_RATE = 6000000 / (312 * 384)   # 50.08 frames a second
REGISTERS = [ "AF","BC","DE","HL","IX","IY","SP","PC","AF'","BC'","DE'","HL'","I","R","IM","IFF" ]
FLAGS = ("AF","SZ5H3PNC")
JOYSTICK = { "left":1,"right":2,"up":4,"down":8,"fire":16 }
DRIVES = { "0":"0","1":"1" }

@Command("reset [256 | 512]","turn it off and on, perhaps with that much memory (K)",words = (0,1))
def ResetCommand(link,storage,words,args):
    if words and words[0] not in ("256","512"): raise ControlError("reset [256 | 512]")
    link.Command("RESET",*words)

@Command("resetkey","","input")
def ResetkeyCommand(link,storage,words,args):
    link.Command("RESETKEY")

@Command("breakkey","","input")
def BreakkeyCommand(link,storage,words,args):
    link.Command("BREAKKEY")

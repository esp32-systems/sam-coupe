# The real machine

From MAME's driver, which was read for facts, and from general knowledge. The ROMs, and the programs in `../validation.md`, work with it as it is here.

| | |
| --- | --- |
| Z80B | 6MHz |
| A line | 384 T-states : 128 of borders and the beam going back, then 256 of picture |
| Lines | 312, the picture from 68 to 259. 50.08 frames a second |
| Memory | 256K or 512K, in pages of 16K, and 32K of ROM |
| Colours | 16 of 128 at once |

## Ports

Only the low byte matters, but for the high byte where it says so.

| Port | Read | Written |
| --- | --- | --- |
| `E0-E3` `E4-E7` | Drive 1's WD1772, side 0 and side 1 | The same |
| `F0-F3` `F4-F7` | Drive 2's | The same |
| `F8` | Where the beam is. High byte's bit 0 : across, or down | CLUT : a colour, chosen by the high byte |
| `F9` | Bits 0-4 interrupts, low if waiting : line, mouse, MIDI in, frame, MIDI out. Bits 5-7 : keys | The line to interrupt at, or over 191 for none |
| `FA` LMPR | The same as was written | Bits 0-4 the page at `0000`, and the next at `4000`. 5 : RAM, not ROM, at `0000`. 6 : ROM at `C000`. 7 : `0000` can't be written |
| `FB` HMPR | | Bits 0-4 the page at `8000`, and the next at `C000`. 5-6 : mode 3's colours. 7 : external memory |
| `FC` VMPR | | Bits 0-4 the page that is shown. 5-6 : the mode, less 1 |
| `FE` | Bits 0-4 : keys, chosen by the high byte. `FF` there is the cursor keys and the mouse | Bits 0-2 and 5 the border. 3 MIC. 4 the beeper. 7 no picture, in modes 3 and 4 |
| `FF` | What the ASIC last read | The SAA1099 : a register, with bit 0 of the high byte, or its data |

## Modes

| | |
| --- | --- |
| 1 | As a Spectrum has it |
| 2 | 256 x 192, and a byte of attributes for each 8 x 1. They are `2000` after the pixels |
| 3 | 512 x 192, 4 colours |
| 4 | 256 x 192, 16 colours |

## Interrupts

IRQ is low for 128 T-states. The frame's is at the start of line 0, and the line's at the start of the picture's line that was asked for, before its left border.

## Waiting

Each access to RAM waits until T-state 7 of 8 while the picture is drawn, or 3 of 4 otherwise. Mode 1 also has 8 for every other 64 T-states of the borders. ROM doesn't wait. Ports from `F8` do, for 8.

## The mouse

Each read of `FFFE` has the next four bits : two of nothing, the buttons, then how far it moved, up and then right, in three each. After 50 microseconds without a read, it starts again.

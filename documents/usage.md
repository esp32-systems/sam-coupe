# Using it

It is a SAM Coupé, with 256K or 512K and two disk drives. It needs a ROM : see `roms.md`.

## On a PC

```
make -C source/sam emulator
build/sam -load game.dsk
```

It needs a C compiler, CMake and SDL3. `build/sam --help` lists the options.

| | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-load <file>` | A disk from the PC. It is started too |
| `-1` `-2` `<path>` | A disk in drive 1 or 2, on the storage |
| `-rom <version>` | `3.0` (as it is without this), `3.1`, `2.5`, `2.1` or `1.0` |
| `-memory <k>` | 256, or 512 as it is without this |
| `-turbo` | The Z80 as fast as it will go |
| `-speed <n>` | Times real speed, 1 to 16. 0 is flat out |
| `-type <text>` | Type it when it has started. `\n` is RETURN. The first key only takes the SAM's name away |
| `-frames <n>` `-screenshot <file>` `-dump <file>` | Run for so long, then save the picture, or the 512K of memory |
| `-samples <file>` | Save the sound, instead of playing it |
| `-debug` | Start in the debugger |
| `-storage <dir>` `-headless` `-control [port]` | Where the "SD card" is, no window, and `control.py` |

## Keys

Letters and digits, and the signs over the digits, are where the SAM has them. The PC's other keys give the same signs as on the PC. The others :

| | |
| --- | --- |
| Ctrl | SYMBOL |
| Left Alt | CNTRL |
| Right Alt, Insert | EDIT |
| Home | INV |
| F1 to F10, or the number pad | F1 to F9, and F0 |
| Backspace | DELETE |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl-F12 | Turbo |
| Ctrl-Escape | Restart, as if it was turned off and on |

A mouse is the SAM's mouse. Gamepads are its joysticks, and any of the four buttons fires.

If a program looks for the mouse but you want its keys, choose "Mouse" in the menu, then restart.

## The debugger

| | |
| --- | --- |
| Scroll Lock | Stop, and run again |
| F5, Escape | Run |
| F7, F8 | One instruction, or over a call |
| F9 | A breakpoint at the top line, or none |
| F2 | Back to where it is |
| F3, then F4 and F6 | The memory is a page of the RAM, and the one before or after |
| F1 | Restart |
| 0-9, A-F | The code's address. With Shift, the memory's |
| Up, Down | The memory, a screenful back or on |
| Tab, held | The picture |

## Disks

"Restart, and start drive 1" does it all. By hand : press RETURN, then F9.

| | |
| --- | --- |
| `BOOT` | The same as F9 |
| `BOOT 1` | Load the disk's DOS, but don't start what is on it |
| `DIR 1` | What is on it. It needs the DOS |
| `LOAD "NAME"` `SAVE "NAME"` | A BASIC program |
| `FORMAT "D1"` | Make it empty |

- **"53 No DOS"** : the disk has none. Start another that has, change the disk in the menu, then use `DIR 1`.
- **"101 no AUTO* file"** : it has no program that starts itself. `DIR 1`, then `LOAD` one.

`.dsk` and `.mgt` files (819,200 bytes), `.sad` files, and "extended" `.dsk` files can be used. The last are only read. What is written to a disk is saved soon after the last of it.

To make an empty disk, choose "(make an empty one here)" for a drive in the menu. It is ready to save to, but has no DOS on it.

`.sdf` files can be used too. They have protected games, such as Lemmings, and are only read.

## The menu

It chooses the memory, ROM, disks, speeds, mouse and volume. The memory and ROM change at the next restart. What you choose is kept in `samcoupe.cfg`, which on the board is in `/software/sam-coupe` on the SD card.

- **RESET and BREAK** are the buttons at the back of a real one. RESET keeps what is in memory, and BREAK stops a program.
- **Z80** : "Turbo" gives the processor all the time there is. The picture and the clock stay as they were, but most games are then too fast.

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.

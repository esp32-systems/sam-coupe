# What it doesn't do

## What it hasn't got

- Cassettes, MIDI, the network, the printer and the serial port.
- Things that plug in : the Quazar Surround, the SAMDAC and other sound on the printer port, the Atom hard disk, the clock, and external memory (over 512K).
- `.sdf` disks, which some protected games are on (Lemmings is one).
- The light pen.
- A new empty disk can't be made from the menu : `usage.md` says how to make one.

## What differs

- A line's picture is read from memory all at once, when it begins. A program that changes memory just ahead of the beam isn't followed. Changes to the colours and border in the middle of a line are, to within 8 pixels.
- The Z80 waits for the ASIC by a rule for each part of a line, and not by what the ASIC is reading just then.
- Files don't have a disk's own gaps, or marks between sectors, so a few protected disks won't work.
- The sound chip's envelopes, when a program works them by hand, haven't been compared with a real one.

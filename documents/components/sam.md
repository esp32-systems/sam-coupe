# The machine : `components/sam`

| | |
| --- | --- |
| `sam_machine.c` | Memory, the ASIC's ports, interrupts, reset, and running a frame. The Z80 is built into it |
| `sam_run.c` | Frames at the right speed, turbo's share, and pausing |
| `sam_video.c` | Turning lines into colours, and putting them on the display. On the board this is on core 1 |
| `sam_sound.c` | The SAA1099 and the beeper. What was written is queued with its time, and made into samples on core 1 |
| `sam_keyboard.c` | Keys, joysticks, the mouse, and typing by itself |
| `sam_disk.c` | The two disk controllers, and the kinds of file |

**Memory** is four pointers to read from, and four to write to. What can't be written goes to a page that nobody reads.

**Waiting** : `waits[]` has a mask for each of the four, 7, 3 or 0. RAM waits until the time, plus one, is a multiple of 8 or 4. Which it is only changes at a few places in a line, so `_RunLine()` runs the Z80 in pieces that end at them. In mode 1's borders there are more.

**A line** starts at what is the right border of the one above, as the interrupts do. So a line for the display ends 32 T-states into the next. `_Fetch()` copies its 128 bytes as the picture begins, and `_Change()` notes the border's and colours' changes after that, with where they are.

**Turbo** : `rate` is how many of the Z80's T-states are in each real one. It changes once a frame, to fill 95% of the time. Nothing waits then.

**Disks** are kept as whole tracks, with their marks, as the controller sees them. Tracks that were written are put back in the file when both drives have been quiet for a second.

**Which lines are drawn.** `VIDLine()` keeps a checksum of each line, in memory on the chip, and only queues those that have changed. Copying them all to the queue, which is off the chip, took longer than making the checksums.

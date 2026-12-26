# Where it has got to

**Version 1.1 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

For whoever picks this up. Read it first, then `plans.md`.

**It works** : it starts the disks that MAME does, on the PC and at full speed on the board. `../todo.md` has what is left.

- `../validation.md` has what was tried. Most programs were started, not played, and nobody has listened to the sound.
- `-load` presses RETURN, then F9. The first key only takes the SAM's name away.
- The ROMs are in `build/roms/samcoupe` : `../roms.md`. The programs are in the owner's `~/Downloads/Sam_Coupe_TOSEC_2012_04_23.zip`, about 1,300 disks.
- To compare with MAME : `mame samcoupe -bios 30 -flop1 x.mgt -autoboot_delay 4 -autoboot_command '\nBOOT\n'`. A `.dsk` has to be called `.mgt`. It wants `atom.z5` to be there, but any 32K will do.

## The rules

- `/aux/systems/common/reference.md` is how everything is done here.
- **The board isn't yours.** The owner has to say, each time, and `/aux/systems/board.md` says who has it.
- **Never commit ROMs or games.** They go in `build/` and `disks/`, which git ignores.

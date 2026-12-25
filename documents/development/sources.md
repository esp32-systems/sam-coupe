# Sources

**No code was copied from any source in the first table** : they were read for facts, or run to compare with.

| Source | What was taken from it |
| --- | --- |
| MAME 0.289 : `samcoupe.cpp`, `mouse.cpp`, `floppy.cpp`, `expansion.cpp` | Ports, the keyboard, the frame's timing, and the mouse. It was also run, to compare pictures and sound |

The rest of `hardware.md` is generally known, and was borne out by programs working. What the ROMs are is in `../roms.md`. They are not free to publish, and aren't in the repository. Nor are the programs that it was tried with.

## Code from the owner's other projects

| | From | |
| --- | --- | --- |
| `environment`, `runtime`, `scripts`, `control`, `roms`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `network`, `common`, the menu, settings and turbo | `coco-dragon`, v1.0 | Names changed, and the commands are the SAM's |
| `z80` | `elan-enterprise` | Code waits for memory too |
| `wd1793` | `coco-dragon` | The WD1772's steps added |

`sam` is new, but for its queues for sound and drawing, and `sam_run.c`, which are from `coco-dragon`.

## Code by others

| | |
| --- | --- |
| `display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 |
| `common/src/font.c` | The font, from the Neo6502 firmware, MIT |
| `storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

**The licence is MIT** (`LICENSE`), with the parts by others in `NOTICE`.

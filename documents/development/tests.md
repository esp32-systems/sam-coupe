# The tests

| | Against | |
| --- | --- | --- |
| `make -C source/shared/parts/wd1793/test test` | Worked out | The disk controller. It needs no ROM, and GitHub runs it |

The Z80 is tested in `flare-one` and `amstrad-cpc`, not here.

Not scripts, but done by hand : pictures and sounds beside MAME's (`../validation.md`).

A run that ends by itself, and leaves a picture to look at :

```
build/sam -headless -speed 0 -frames 600 -type '\nPRINT 6*7\n' -screenshot out.ppm
```

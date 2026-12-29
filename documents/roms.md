# ROMs

The TI-99/8 needs its own 27 ROM files. They aren't in the repository, or built in.

## Where they go

**`/systems/roms/ti99-8/` on the SD card**. Make the two directories, and put them there.

- If any are missing, the display lists them, and it starts by itself when they are all there.
- Or send them from the PC to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/ti99-8/` in that. If it isn't there, `build/roms/ti99-8/`, beside the program, is looked in. That is where `getroms.py` puts them.

## Which

They are those of MAME's `ti99_8` set, with its names.

| File | Bytes | CRC32 | What |
| --- | --- | --- | --- |
| `rom0.u4` | 8192 | `901eb8d6` | System ROM |
| `rom1.u25` | 32768 | `b574461a` | Extended BASIC II, and the Hexbus |
| `pascal.u25a` | 16384 | `d7ed6dd6` | p-System |
| `g0_f830.bin` | 6144 | `1026db60` | System GROM |
| `g1_f830.bin` | 6144 | `93a43d65` | System GROM |
| `g2_f830.bin` | 6144 | `06f2b901` | System GROM |
| `g0_f840.bin` | 6144 | `44501071` | p-System GROM, library 0 |
| `g1_f840.bin` | 6144 | `5a271d9e` | p-System GROM, library 0 |
| `g2_f840.bin` | 6144 | `d52502df` | p-System GROM, library 0 |
| `g3_f840.bin` | 6144 | `86c12396` | p-System GROM, library 0 |
| `g4_f840.bin` | 6144 | `f17a2ef8` | p-System GROM, library 0 |
| `g5_f840.bin` | 6144 | `7dc41301` | p-System GROM, library 0 |
| `g6_f840.bin` | 6144 | `7e310a90` | p-System GROM, library 0 |
| `g7_f840.bin` | 6144 | `3a9d20df` | p-System GROM, library 0 |
| `g0_f850.bin` | 6144 | `2d948672` | p-System GROM, library 1 |
| `g1_f850.bin` | 6144 | `7d64a842` | p-System GROM, library 1 |
| `g2_f850.bin` | 6144 | `e5ed8900` | p-System GROM, library 1 |
| `g3_f850.bin` | 6144 | `87aaf19e` | p-System GROM, library 1 |
| `g4_f850.bin` | 6144 | `d3e789a5` | p-System GROM, library 1 |
| `g5_f850.bin` | 6144 | `49fd90bd` | p-System GROM, library 1 |
| `g6_f850.bin` | 6144 | `31bac4ab` | p-System GROM, library 1 |
| `g7_f850.bin` | 6144 | `71534098` | p-System GROM, library 1 |
| `g0_f860.bin` | 6144 | `0ceef210` | p-System GROM, library 2 |
| `g1_f860.bin` | 6144 | `fc87de25` | p-System GROM, library 2 |
| `g2_f860.bin` | 6144 | `e833e350` | p-System GROM, library 2 |
| `cd2325a.vsm` | 16384 | `1f58b571` | Speech |
| `cd2326a.vsm` | 16384 | `65d00401` | Speech |

## Getting them

```
python3 source/scripts/getroms.py <directory or .zip> ...
```

It finds them in what you have, by their SHA-1s, whatever they are called, and puts them in `build/roms/ti99-8` with the right names.

## May they be published?

**No.** They are Texas Instruments', and nothing was found that allows it, so they aren't in the repository, and nor are any cartridges, or the p-System's disks.

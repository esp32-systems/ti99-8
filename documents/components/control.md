# control.py

`source/scripts/control.py` controls the emulator from the PC : the board, over its USB-C port, or the PC's (`-r`), started with `-control`. `python3 source/scripts/control.py` alone lists every command, and so does `../control.md`. The board's log is off while it talks.

```
build/ti99_8 -storage store -control &
python3 source/scripts/control.py -r try "build/cartridges/Parsec (1982)(Texas Instruments)[PHM 3112].ti8"
python3 source/scripts/control.py -r boot d
python3 source/scripts/control.py -r screen
```

`try` copies a cartridge into `ti99_8` on the storage and puts it in. `boot` restarts, gets past the title, and chooses from the menu : `a` is Extended BASIC II, `b` the p-System, `d` a cartridge's first program. `putall build/cartridges ti99_8` sends every cartridge to the SD card.

`type` takes `\n` for ENTER, `\p` for a second's pause, and `\cX` for CTRL and X. `peek` and `poke` are memory as the CPU sees it, and `peek real` and `poke real` physical memory. `bench` runs it flat out, and `cores` shows where the time goes.

The commands on the wire are listed at the top of `source/components/control/src/control.c`.

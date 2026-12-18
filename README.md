# TI-99/8

An emulator of the TI-99/8, the TMS9995 home computer TI designed in 1983 as the TI-99/4A's successor and never released. One source tree builds two versions :

- **Board :** the Olimex ESP32-P4-PC, with HDMI, a USB keyboard and gamepads, sound, and storage on the SD card.
- **PC :** the same emulator on SDL3, which can also run headless for tests.

Work in progress : see documents/plan.md and documents/aistatus.md. documents/hardware.md describes the hardware.

## Building

```
cd machine/apps/ti99_8
make emulator          # the PC version : build/ti99_8 (at the top)
make compile           # the board firmware
make upload            # compile, and write it to the board (/dev/ttyACM0)
```

From the top directory : `make emulators` builds the PC version, and `make test` builds it and runs the checks (scripts/test.py).

The board needs PlatformIO (ESP-IDF). The PC version needs CMake and SDL3.

## Sources

- **ROMs :** documents/roms (MAME's ti99_8 set ; its README.md says what each is).
- **References :** MAME, Ninerpedia and the 1983 TI documents (WHTech, ti99.eu). No code was taken from them.
- **Code :** the board / PC framework and the V9958 come from earlier projects of the same author.

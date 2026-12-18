Sources (use for information, do not copy)

### Primary Technical Documentation & Source Repositories

If you are writing or modifying an emulator, the following archives host the original 1983 TI engineering specs and source code:

1. **MAME Reference Source (`ti99_8.cpp`)**

   Covers the active driver implementation, Hex-Bus integration, and memory/mapper behavior for `ti99_8` and `ti99_8e`.

2. **WHTech Archive & TI-99 Infospot (`ti99.eu`)**

   Hosts the commented TI-99/8 source code and original 1983 specification documents, including:   

   - *99/8 Mapper Specifications / Functional Specification* & *The Mapper and Us*   
   - *99/8 Hombre Logic Diagrams* & *DRAM Controller Logic Diagrams*
   - *Hexbus DSR for TI 99/8 Computer System Source Code* (v1.2, Sept 1983)   
   - *Graphics Programming Language (GPL) Interpreter Source Code* (Aug 1983)   
   - *99/8 I/O Port Specifications*, *Keyboard Scan Routine*, and *XOP Definitions for Armadillo*   
   - *99/8 Memory Map Files* (Basic No Expansion, Editor Assembler, PAD)   

3. **Ninerpedia (`ninerpedia.org/index.php/TI-99/8`)**

   Documents the high-level architecture, OS behavior, and emulation notes derived from MESS/MAME testing.   

Create plan.md aistatus.md ; summarise the learnt hardware. The ROMS are already present

Twin emulator as per others in /aux/claude. A VDP is in eloise6309. Keep the MSX2 standard (e.g. V9958) even though it only supports MSX1

There is a complete download of ti994/a carts in /aux/claude/old/ti994a - ask if you want anything else.
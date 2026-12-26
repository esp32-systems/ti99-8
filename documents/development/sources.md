# Sources

None of these is in the repository. They aren't free to publish, or it isn't known that they are. On the owner's PC they are in `documents/reference`.

| | Used for |
| --- | --- |
| TI's TI-99/8 system source, July 1983, from WHTech : the six disks "998Source Disk1-6.DSK". `source/scripts/ti99disk.py` takes the files out of them | How it all works. Assembled, it is the same as the ROMs |
| TI's specifications and manuals : Armadillo, the Mapper, the I/O ports, XOPs and XMLs, from WHTech | `hardware.md` |
| The chips' data manuals, the TMS9995's and TMS5220's among them | The CPU, sound, video and speech |
| TI's p-System manuals and disks for the TI-99/4A, from pascal.hansotten.com | The p-System |
| MAME's `ti99_8.cpp` and `998board.cpp` | Read, to check the memory and ports. No code was copied |
| Ninerpedia's TI-99/8 page | An overview |

## In the code

Everything was written for this, or comes from the author's other emulators, which have the same licence. TinyUSB and SDL3 are fetched by the build : see `NOTICE`.

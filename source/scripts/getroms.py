#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Finds the TI-99/8's ROMs in your files.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py <directory or .zip> [...]
#
#       They are looked for in what you have, and in zip files, by their SHA-1s, whatever they are called. They are put
#       in build/roms/ti99-8 with their right names, where the PC's emulator looks as well as in /systems/roms/ti99-8 on its
#       storage. "control.py roms" sends them from there to the SD card. Nothing is downloaded : they are Texas
#       Instruments'. See documents/roms.md.
#
import hashlib,os,sys,zipfile

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/ti99-8")
ROMS = [                                                                       # Name, size, SHA-1
    ("rom0.u4",8192,"13190c5e834baa9c0a70066b566cfcef438ed88a"),
    ("rom1.u25",32768,"42c6aed44802cfabdd26b565d6e5ddfcd689f11e"),
    ("pascal.u25a",16384,"32212ce6426ceccbff73d342d4a3ef699c0ae1e4"),
    ("g0_f830.bin",6144,"7327095bf4f390476e69d9fd8424e98ea1f2325a"),
    ("g1_f830.bin",6144,"19be8a07d674bc7554c2bc9c7a5725d81e888e6e"),
    ("g2_f830.bin",6144,"f65e0fcb2c63e230b4a9563c72f91259b94ce955"),
    ("g0_f840.bin",6144,"4b5ef7f1aa43a87e7ae4f02090944be5c39b1f26"),
    ("g1_f840.bin",6144,"bb95befa2ffba2cc17ac437386e069e8ff621248"),
    ("g2_f840.bin",6144,"17063e33ee8709d0df8030f38bb92c4322d55e1e"),
    ("g3_f840.bin",6144,"119b6df9211b5399245e017721fc51b88b60879f"),
    ("g4_f840.bin",6144,"dcb044f71d7f8a165b41f39e35a368d8f2d63b67"),
    ("g5_f840.bin",6144,"dff714da68de352db93fba309db8e5a8ae7cab1a"),
    ("g6_f840.bin",6144,"e927d8b3f8b32aa4fb9f7d080d5262c566a77fc7"),
    ("g7_f840.bin",6144,"1e6f9f8ec7df4b997a7579be742d0a7d54bc8763"),
    ("g0_f850.bin",6144,"cf15912d6dae5a450e0cfd796aa36ea5e521dc56"),
    ("g1_f850.bin",6144,"d5884bb2af21c8027311478ee506beac6f46203d"),
    ("g2_f850.bin",6144,"03826882ce10fb5a6b3a9ccc85d3d1fe51979d0b"),
    ("g3_f850.bin",6144,"fdbe163773b8a30fa6b9508e679be6fa4f99bf7a"),
    ("g4_f850.bin",6144,"5ab06aa75ca694b1035ce5ac0bebacc928721388"),
    ("g5_f850.bin",6144,"44b2cef29c2d5304a0dcfedbdcdf9f21f2201bf9"),
    ("g6_f850.bin",6144,"e29049f0597d5de0bfd5c9c7bfea902abe858010"),
    ("g7_f850.bin",6144,"75e87123efde885e27dd749e07cb189eb2cc45a8"),
    ("g0_f860.bin",6144,"b89957fbff094b758746391a69dea6907c66b950"),
    ("g1_f860.bin",6144,"4695b7f979f59a01ec16c55e4587c3379482b658"),
    ("g2_f860.bin",6144,"6ffe501981a1112be1af596a489d96e287fc6be5"),
    ("cd2325a.vsm",16384,"0ef4f178716b575a1c0c970c56af8a8d97561ffe"),
    ("cd2326a.vsm",16384,"a367242c2c96cebf0e2bf21862f3f6734b2b3020"),
]

def Files(source):                                                              # (where, size, a function to read it) of each
    if os.path.isfile(source): paths = [source]
    else: paths = [os.path.join(base,name) for base,_,names in os.walk(source) for name in sorted(names)]
    for path in paths:
        if path.lower().endswith(".zip") and zipfile.is_zipfile(path):
            with zipfile.ZipFile(path) as z:
                for info in z.infolist(): yield path + " : " + info.filename,info.file_size,lambda: z.read(info)
        else: yield path,os.path.getsize(path),lambda: open(path,"rb").read()

def Main(sources):
    if not sources: sys.exit("getroms.py <directory or .zip> [...]")
    wanted = { sha:name for name,_,sha in ROMS }
    sizes = { size for _,size,_ in ROMS }
    os.makedirs(TARGET,exist_ok = True)
    for source in sources:
        for where,size,read in Files(source):
            if size not in sizes: continue
            data = read();name = wanted.pop(hashlib.sha1(data).hexdigest(),None)
            if name is None: continue
            with open(os.path.join(TARGET,name),"wb") as f: f.write(data)
            print("{0} : {1}".format(name,where))
    print("They are in {0}".format(os.path.normpath(TARGET)))
    if wanted: sys.exit("Not found : " + " ".join(sorted(wanted.values())))

if __name__ == "__main__": Main(sys.argv[1:])

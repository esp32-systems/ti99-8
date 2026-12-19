#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the TI-99/8 emulator (on the board, or on the PC) from the PC.
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       From old/dai-computer's. It talks to machine/apps/ti99_8/control.c over the board's
#       USB-C port, or the PC emulator's TCP port (build/ti99_8 -control). The board's log is
#       off while it does.
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted, the
#       picture saved, keys pressed, text typed, the screen read as text, the TMS9995's
#       registers and memory (logical and physical) looked at and changed, cartridges put in
#       and taken out, and the machine reset, paused and resumed.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,re,socket,sys,time
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

class ControlError(Exception):
    pass

# *******************************************************************************************
#
#                               The link to the board or runtime
#
# *******************************************************************************************

class Link:
    def __init__(self,port,verbose = False):
        self.verbose = verbose
        self.buffer = b""
        if port.startswith("tcp:"):
            host,number = port[4:].rsplit(":",1)
            try:
                self.socket = socket.create_connection((host,int(number)),timeout = 5)
            except OSError as e:
                raise ControlError("Can't connect to {0} : is the runtime running with -control ? ({1})".format(port,e))
            self.socket.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            self.serial = None
        else:
            try:
                import serial
            except ImportError:
                raise ControlError("pyserial is needed for the board : pip install pyserial")
            try:
                self.serial = serial.Serial(port,115200,timeout = 0.1)
            except serial.SerialException as e:
                raise ControlError("Can't open {0} ({1})".format(port,e))
            self.socket = None
        self._Start()

    def _Send(self,data):
        if self.socket is not None:
            self.socket.sendall(data)
        else:
            self.serial.write(data)

    def _Receive(self):
        if self.socket is not None:
            self.socket.settimeout(0.1)
            try:
                data = self.socket.recv(65536)
                if data == b"":
                    raise ControlError("The connection was closed")
                return data
            except socket.timeout:
                return b""
        return self.serial.read(max(1,self.serial.in_waiting))

    def _ReadLine(self,timeout):
        end = time.time() + timeout
        while b"\n" not in self.buffer:
            if time.time() > end:
                raise ControlError("No reply")
            self.buffer += self._Receive()
        line,self.buffer = self.buffer.split(b"\n",1)
        return line.decode("latin-1").strip()

    #
    #       Start : HELLO, until it is answered, skipping any log text before it.
    #
    def _Start(self):
        for attempt in range(5):
            self._Send(b"\nHELLO\n")
            end = time.time() + 2
            while time.time() < end:
                try:
                    line = self._ReadLine(end - time.time())
                except ControlError:
                    break
                if line.startswith("OK TI99CONTROL"):
                    time.sleep(0.05)                                            # Anything after it : discard.
                    self.buffer = b""
                    self._Receive()
                    return
        raise ControlError("The TI-99/8 does not answer : is the emulator running (with -control on the PC) ?")

    #
    #       Send a command, return the reply after OK (or raise its error).
    #
    def Command(self,*words,timeout = 10):
        text = " ".join(str(w) for w in words)
        if self.verbose:
            print(">",text[:100],file = sys.stderr)
        self._Send(text.encode("latin-1") + b"\n")
        reply = self._ReadLine(timeout)
        if self.verbose:
            print("<",reply[:100],file = sys.stderr)
        if reply.startswith("ERR"):
            raise ControlError("{0} : {1}".format(words[0],reply[4:]))
        if not reply.startswith("OK"):
            raise ControlError("{0} : strange reply {1}".format(words[0],reply[:40]))
        return reply[3:]

    def Close(self):
        try:
            self.Command("BYE",timeout = 2)
        except Exception:
            pass
        if self.socket is not None:
            self.socket.close()
        else:
            self.serial.close()

def Hex(data):
    return data.hex().upper() if len(data) > 0 else ""

def Name(name):
    return Hex(name.encode("latin-1"))

# *******************************************************************************************
#
#                                   Files on the storage
#
# *******************************************************************************************

class Storage:
    def __init__(self,link):
        self.link = link

    def List(self,directory = "/"):
        entries,start = [],0
        while True:                                                             # A page at a time.
            reply = self.link.Command("DIR",Name(directory) or "2F","{0:X}".format(start))
            items = reply.split(",") if reply != "" else []
            for item in items:
                kind,size,name = item.split(":",2)
                name = bytes.fromhex(name).decode("latin-1")
                if name not in (".",".."):
                    entries.append((name,kind == "D",int(size,16)))
            if not items:
                break
            start += len(items)
        return sorted(entries,key = lambda e: (not e[1],e[0].lower()))

    def Read(self,name,offset,count):
        return bytes.fromhex(self.link.Command("READ",Name(name),"{0:X}".format(offset),"{0:X}".format(count)))

    def ReadAll(self,name,progress = None):
        data = b""
        while True:
            part = self.Read(name,len(data),CHUNK)
            data += part
            if progress:
                progress(len(data))
            if len(part) < CHUNK:
                return data

    def Write(self,name,offset,data):
        self.link.Command("WRITE",Name(name),"{0:X}".format(offset),Hex(data))

    def WriteAll(self,name,data,progress = None):
        self.link.Command("CREATE",Name(name))
        for offset in range(0,len(data),CHUNK):
            self.Write(name,offset,data[offset:offset+CHUNK])
            if progress:
                progress(offset + len(data[offset:offset+CHUNK]))

    def Delete(self,name):
        self.link.Command("DELETE",Name(name))

    def Rename(self,old,new):
        self.link.Command("RENAME",Name(old),Name(new))

    def MakeDirectory(self,name):
        self.link.Command("MKDIR",Name(name))

    def Exists(self,name):
        directory,_,leaf = name.rstrip("/").rpartition("/")
        return any(e[0] == leaf for e in self.List(directory or "/"))

# *******************************************************************************************
#
#                                   Keys
#
# *******************************************************************************************

#
#       Keys of the keyboard itself, by USB code : the emulator's own, and its menus'.
#
KEYBOARD_KEYS = {
    "enter":0x28,"esc":0x29,"tab":0x2B,"space":0x2C,"pageup":0x4B,"delete":0x4C,"pagedown":0x4E,
    "right":0x4F,"left":0x50,"down":0x51,"up":0x52,"backspace":0x2A,
    "minus":0x2D,"equals":0x2E,"lbracket":0x2F,"rbracket":0x30,"semicolon":0x33,"quote":0x34,
    "comma":0x36,"period":0x37,"slash":0x38,"shift":0xE1
}
KEYBOARD_KEYS.update({"f{0}".format(n):0x39 + n for n in range(1,13)})
KEYBOARD_KEYS.update({chr(ord("a") + n):0x04 + n for n in range(26)})
KEYBOARD_KEYS.update({"1234567890"[n]:0x1E + n for n in range(10)})

KEY_TIME = 0.12                                                                 # A press is 60ms, then up as long.

#
#       What can be typed : the TI-99/8's keyboard's characters ; \n (or a new line) is ENTER,
#       \p a second's pause (as -type).
#
def TypeBytes(text):
    out = bytearray()
    text = text.replace("\\n","\n")
    i = 0
    while i < len(text):
        c = text[i]
        if c == "\\" and text[i+1:i+2] == "p":
            out += b"\\p"
            i += 2
            continue
        if c == "\n":
            out.append(0x0A)
        elif " " <= c <= "~":
            out.append(ord(c))
        else:
            raise ControlError("Can't type {0!r}".format(c))
        i += 1
    return bytes(out)

def ScreenText(reply):
    text = bytes.fromhex(reply.strip()).decode("latin-1")
    return text.rstrip("\n").split("\n") if text else []

def Number(text):
    text = text.strip().lower()
    if text.startswith("$") or text.startswith(">"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

REGISTERS = ["PC","WP","ST"] + ["R{0}".format(n) for n in range(16)]

# *******************************************************************************************
#
#                                           Commands
#
# *******************************************************************************************

def Progress(name,total):
    if total < CHUNK * 4 or not sys.stderr.isatty():
        return None
    def show(done):
        print("\r{0} : {1}%".format(name,done * 100 // max(1,total)),end = "",file = sys.stderr)
        if done >= total:
            print(file = sys.stderr)
    return show

class Controller:
    def __init__(self,link):
        self.link = link
        self.storage = Storage(link)

    def Status(self):                                                           # paused, typing, menu
        return [w == "1" for w in self.link.Command("STATUS").split()]

    def Type(self,text,wait = False,timeout = 30):
        data = TypeBytes(text)
        for start in range(0,len(data),1024):
            end = time.time() + timeout
            while True:                                                         # Room for it : waits for the last.
                try:
                    self.link.Command("TYPE",Hex(data[start:start+1024]))
                    break
                except ControlError:
                    if time.time() > end:
                        raise
                    time.sleep(0.05)
        if wait:
            self.WaitTyped(timeout)

    def WaitTyped(self,timeout = 30):                                           # Until it is all typed.
        end = time.time() + timeout
        while time.time() < end:
            if not self.Status()[1]:
                return
            time.sleep(0.2)
        raise ControlError("Still typing after {0}s".format(timeout))

    def Press(self,keys):                                                       # Keys of the keyboard, in turn
        for key in keys:
            if key.lower() not in KEYBOARD_KEYS:
                raise ControlError("No key {0!r}".format(key))
        for key in keys:
            self.link.Command("KEY","{0:X}".format(KEYBOARD_KEYS[key.lower()]))
            time.sleep(KEY_TIME)

def Main():
    parser = argparse.ArgumentParser(description = "Control the TI-99/8 emulator, on the board or on the PC.",
        formatter_class = argparse.RawDescriptionHelpFormatter,
        epilog = """commands:
  ls [dir]                      list the storage (SD card)
  get <file> [local]            copy a file from the storage
  put <local> [file]            copy a file to the storage (its folders made if need be)
  putall <local dir> [dir]      copy a directory, and those in it, to the storage (made if need
                                be), skipping files there already at the same size
  rm <file>                     delete a file, or an empty directory
  mv <old> <new>                rename a file
  mkdir <dir>                   make a directory

  cart [-f] [-b <letter>] [file]
                                the cartridge in ; with a .ti8 on the storage, put it in and reset.
                                -f (--fastboot) : then start it : past the title screen, and its
                                first program ([D]) chosen from the menu. -b (--boot) <letter> :
                                the same (-f is implied), choosing that letter (e, f ... its others)
  eject                         take the cartridge out and reset
  key <key> ...                 press keys of the keyboard, the emulator's own too : f1-f12
                                up down left right pageup pagedown enter esc tab space
                                delete backspace minus equals lbracket rbracket semicolon
                                quote comma period slash a-z 0-9 (f10 down enter ...)
  type <text>                   type text : \\n is ENTER, \\p a second's pause, \\cX CTRL and X.
                                -w waits until it is all typed
  status                        paused, typing, the menu up
  screen                        show the screen's text (24 lines)
  shot [local]                  the picture, as a PPM file (default shot.ppm)
  regs [reg=value ...]          show the TMS9995's registers, or change them (PC WP ST R0-R15)
  peek <address> [count]        show memory, as the CPU sees it (logical)
  poke <address> <byte> ...     change memory, as the CPU writes
  ppeek <address> [count]       show physical memory (24 bit addresses : RAM and ROM)
  ppoke <address> <byte> ...    change physical RAM
  sound                         the SN76496 : each tone's frequency and attenuation
  reset                         reset the machine (a cartridge stays in)
  boot <letter>                 reset, past the title screen, and choose from the menu : a TI
                                Extended BASIC II, b the p-System, c set speed, d (and on) the
                                cartridge's programs
  pause / resume                stop and start the machine

numbers are hex ($, > or 0x may go before them, # for decimal).
""")
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the emulator on the PC, at " + RUNTIME_PORT)
    parser.add_argument("-w","--wait",action = "store_true",help = "type : wait until it is all typed")
    parser.add_argument("-t","--timeout",type = float,default = 30,help = "seconds to wait for it")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    words = args.command[1:]                                                    # -w and -t after the command too.
    args.command = args.command[:1]
    while words:
        w = words.pop(0)
        if w in ("-w","--wait"):
            args.wait = True
        elif w in ("-t","--timeout") and words:
            args.timeout = float(words.pop(0))
        else:
            args.command.append(w)
    if not args.command:
        parser.print_help()
        return 0
    port = args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT)
    link = Link(port,args.verbose)
    try:
        return Run(Controller(link),args.command,args) or 0
    finally:
        link.Close()

def PutAll(storage,local,target):
    """Copy a directory and the ones in it to the storage, skipping files there at the same size."""
    if not storage.Exists(target):
        storage.MakeDirectory(target)
    there = { name:size for name,isDirectory,size in storage.List(target) if not isDirectory }
    sent = skipped = 0
    for leaf in sorted(os.listdir(local)):
        path = os.path.join(local,leaf)
        if os.path.isdir(path):
            s,k = PutAll(storage,path,target + "/" + leaf)
            sent,skipped = sent + s,skipped + k
            continue
        if there.get(leaf) == os.path.getsize(path):
            skipped += 1
            continue
        data = open(path,"rb").read()
        storage.WriteAll(target + "/" + leaf,data)
        sent += 1
        print("{0} : {1} bytes".format(target + "/" + leaf,len(data)))
    return sent,skipped

def WaitForScreen(c,text,timeout):
    """Wait until the screen shows text : its lines."""
    end = time.time() + timeout
    while time.time() < end:
        lines = ScreenText(c.link.Command("SCREEN"))
        if any(text in line for line in lines):
            return lines
        time.sleep(0.25)
    raise ControlError("The screen never showed " + text)

def FastBoot(c,timeout,letter = "d"):
    """After a reset : past the title screen, and the menu's choice letter ([D] : a cartridge's first)."""
    WaitForScreen(c,"PRESS ANY KEY",timeout)
    c.Press(["space"])
    find = "[{0}] FOR".format(letter.upper())
    lines = WaitForScreen(c,find,timeout)
    time.sleep(1)                                                               # (The menu takes keys a little after.)
    c.Press([letter.lower()])
    print("Started :",[line for line in lines if find in line][0].strip()[8:])

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

def Run(c,words,args):
    command,words = words[0].lower(),words[1:]
    storage = c.storage
    if command == "ls":
        Need(words,0,1,"ls [dir]")
        for name,isDirectory,size in storage.List(words[0] if words else "/"):
            print("{0:>10}  {1}".format("<DIR>" if isDirectory else size,name + ("/" if isDirectory else "")))
    elif command == "get":
        Need(words,1,2,"get <file> [local]")
        local = words[1] if len(words) > 1 else os.path.basename(words[0])
        data = storage.ReadAll(words[0])
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "put":
        Need(words,1,2,"put <local> [file]")
        data = open(words[0],"rb").read()
        name = words[1] if len(words) > 1 else os.path.basename(words[0])
        folder = ""
        for part in name.split("/")[:-1]:                                       # Its folders, made if need be.
            folder = folder + "/" + part if folder else part
            if not storage.Exists(folder):
                storage.MakeDirectory(folder)
        storage.WriteAll(name,data,Progress(name,len(data)))
        print("{0} : {1} bytes".format(name,len(data)))
    elif command == "rm":
        Need(words,1,1,"rm <file>")
        storage.Delete(words[0])
    elif command == "mv":
        Need(words,2,2,"mv <old> <new>")
        storage.Rename(words[0],words[1])
    elif command == "mkdir":
        Need(words,1,1,"mkdir <dir>")
        storage.MakeDirectory(words[0])
    elif command == "putall":
        Need(words,1,2,"putall <local dir> [dir]")
        target = words[1].rstrip("/") if len(words) > 1 else os.path.basename(os.path.abspath(words[0]))
        sent,skipped = PutAll(storage,words[0],target)
        print("{0} sent, {1} there already".format(sent,skipped))
    elif command == "cart":
        fast = any(w in ("-f","--fastboot") for w in words)
        words = [w for w in words if w not in ("-f","--fastboot")]
        letter = "d"
        for flag in ("-b","--boot"):                                            # -b <letter> : -f, choosing that.
            if flag in words:
                i = words.index(flag)
                if i + 1 >= len(words) or len(words[i+1]) != 1 or not words[i+1].isalpha():
                    raise ControlError("cart -b : a letter from the menu")
                letter,fast = words[i+1],True
                del words[i:i+2]
        Need(words,0,1,"cart [-f] [-b <letter>] [file]")
        reply = c.link.Command("CART",Name(words[0])) if words else c.link.Command("CART")
        title = bytes.fromhex(reply.strip()).decode("latin-1") if reply.strip() else ""
        print(title if title else "(no cartridge)")
        if fast and title:
            FastBoot(c,args.timeout,letter)
    elif command == "eject":
        Need(words,0,0,"eject")
        c.link.Command("EJECT")
    elif command == "key":
        Need(words,1,999,"key <key> ...")
        c.Press(words)
    elif command == "type":
        Need(words,1,999,"type <text>")
        c.Type(" ".join(words),args.wait,args.timeout)
    elif command == "status":
        Need(words,0,0,"status")
        paused,typing,menu = c.Status()
        print("{0}{1}{2}".format("paused" if paused else "running",", typing" if typing else "",", the menu up" if menu else ""))
    elif command == "screen":
        Need(words,0,0,"screen")
        for line in ScreenText(c.link.Command("SCREEN")):
            print(line)
    elif command == "regs":
        for setting in words:
            if "=" not in setting:
                raise ControlError("usage : regs [reg=value ...]")
            reg,value = setting.split("=",1)
            if reg.upper() not in REGISTERS:
                raise ControlError("No register {0}".format(reg))
            c.link.Command("SETREG",reg.upper(),"{0:X}".format(Number(value)))
        values = c.link.Command("REGS").split()
        st = int(values[2],16)
        flags = "".join(n if st & b else "-" for n,b in zip(["L>","A>","EQ","C","OV","OP","X"],[0x8000 >> i for i in range(7)]))
        print("PC={0}  WP={1}  ST={2}  {3}  mask {4}  {5} mode".format(values[0],values[1],values[2],flags,st & 15,
              "4A" if values[19] == "1" else "99/8"))
        for row in range(4):
            print("  ".join("R{0:<2}={1}".format(r,values[3 + r]) for r in range(row * 4,row * 4 + 4)))
    elif command in ("peek","ppeek"):
        Need(words,1,2,command + " <address> [count]")
        address = Number(words[0])
        count = Number(words[1]) if len(words) > 1 else 0x40
        data = b""
        while len(data) < count:
            n = min(CHUNK,count - len(data))
            data += bytes.fromhex(c.link.Command(command.upper(),"{0:X}".format(address + len(data)),"{0:X}".format(n)))
        for i in range(0,len(data),16):
            row = data[i:i+16]
            text = "".join(chr(b) if 0x20 <= b < 0x7F else "." for b in row)
            print("{0:0{3}X}  {1:<48} {2}".format(address + i," ".join("{0:02X}".format(b) for b in row),text,
                  6 if command == "ppeek" else 4))
    elif command in ("poke","ppoke"):
        Need(words,2,999,command + " <address> <byte> ...")
        data = bytes(Number(w) & 0xFF for w in words[1:])
        c.link.Command(command.upper(),"{0:X}".format(Number(words[0])),Hex(data))
    elif command == "sound":
        Need(words,0,0,"sound")
        v = [int(x) for x in c.link.Command("SOUND").split()]
        for i in range(3):
            print("tone {0} : {1}, attenuation {2}{3}".format(i,"{0}Hz".format(v[i]) if v[i] else "-",v[3 + i]," (off)" if v[3 + i] == 15 else ""))
        print("noise : attenuation {0}{1}".format(v[6]," (off)" if v[6] == 15 else ""))
    elif command == "shot":
        Need(words,0,1,"shot [local]")
        local = words[0] if words else "shot.ppm"
        c.link.Command("SHOT",Name("shot.ppm"))
        data = storage.ReadAll("shot.ppm")
        storage.Delete("shot.ppm")
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "reset":
        Need(words,0,0,"reset")
        c.link.Command("RESET")
    elif command == "boot":
        Need(words,1,1,"boot <letter>")
        if len(words[0]) != 1 or not words[0].isalpha():
            raise ControlError("boot : a letter from the menu, A-D ...")
        c.link.Command("RESET")
        FastBoot(c,args.timeout,words[0])
    elif command == "pause":
        c.link.Command("PAUSE")
    elif command == "resume":
        c.link.Command("RESUME")
    else:
        raise ControlError("Unknown command {0} (-h for the commands)".format(command))

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except ControlError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
    except (FileNotFoundError,PermissionError) as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)

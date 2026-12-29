#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the emulator, on the board or on the PC, from the PC.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       This file is the same in every one of the emulators. What belongs to one machine, its
#       registers, its joysticks and drives, and its own commands, is in machine.py beside it.
#
#       It talks to the emulator's control part over the board's USB-C port, or the runtime's
#       TCP port (make run ARGS=-control). The board's log is off while it does.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
#       In machine.py : NAME, GREETING, and any of the settings below. A function there replaces
#       the one here with the same name, a command there the one here, and HAS names those of the
#       optional commands that the machine has.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,glob,os,socket,struct,subprocess,sys,textwrap,time,zlib

sys.modules.setdefault("control",sys.modules[__name__])                         # (So that machine.py's "control" is this one.)
HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path: sys.path.insert(0,HERE)

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

class ControlError(Exception):
    pass

# *******************************************************************************************
#
#                                   What a machine may set
#
# *******************************************************************************************

ROMS = ""                                                                       # Its directory in build/roms
SYSTEM_ROMS = "/systems/roms"                                                   # Where every system's are on the storage (storage_module.h)
ROM_DIRECTORY = ""                                                              # Where they go on the storage, if not SYSTEM_ROMS/<ROMS>

FRAME_RATE = 60                                                                 # Frames a second, if the emulator doesn't say
CPU = "The CPU"                                                                 # What its speed is called
PARTS = []                                                                      # What PROFILE times, if it does : [ (name, what it is) ]

REGISTERS = []                                                                  # Their names, as they are sent
REGISTER_ROW = 8                                                                # How many go on a line, or a list of how many on each
FLAGS = None                                                                    # (which register, the letters of its lowest bits)
ADDRESS_DIGITS = 4
MEMORIES = {}                                                                   # Other memory than the CPU's : { "ram":("PEEKRAM","POKERAM",what it is) }
                                                                                # With {0} in the words, a number comes first : peek bank 3 1000

JOYSTICK = { "up":1,"down":2,"left":4,"right":8,"fire":16 }
PLAYERS = { "1":"0","2":"1" }                                                   # Its number here, and as it is sent. Empty for only one
JOYSTICK_WORD = "JOYSTICK"                                                      # Or JOY, which is given the frames

DRIVES = {}                                                                     # The same : { "a":"0","b":"1" }
TYPE_AT_ONCE = 200                                                              # How many characters it takes
TYPING = (8,12)                                                                 # Frames for each key typed, and more for RETURN. None : it says
CART_WORD = "CART"                                                              # What the emulator calls these
START_WORD = "START"
BARE_NONE = False                                                               # If it takes "-" as it is, for nothing
LOAD_AT = "file"                                                                # Where load puts it : its first two bytes say. Or an address, or None
MENU_COLUMNS = 40
START_DIRECTORY = "/"                                                           # Where try puts a file

# *******************************************************************************************
#
#                              The link to the board or runtime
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
                if line.startswith("OK " + machine.GREETING):
                    time.sleep(0.05)                                            # Anything after it : discard.
                    self.buffer = b""
                    self._Receive()
                    self.lastReply = time.time()
                    return
        raise ControlError("{0} does not answer : is the emulator running ?".format(machine.NAME[:1].upper() + machine.NAME[1:]))

    #
    #       Send a command, return the reply after OK (or raise its error).
    #
    def Command(self,*words,timeout = 10):
        text = " ".join(str(w) for w in words)
        if time.time() - self.lastReply > 8:                                    # Gone quiet for 10s, the board ends the link.
            self.buffer = b""
            self._Start()
        if self.verbose:
            print(">",text[:100],file = sys.stderr)
        self._Send(text.encode("latin-1") + b"\n")
        reply = self._ReadLine(timeout)
        self.lastReply = time.time()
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
    return Hex(name.encode("utf-8"))

def Hex(data):
    return data.hex().upper() if len(data) > 0 else ""

def Name(name):                                                                 # As it is sent
    return Hex(name.encode("utf-8"))

def Text(data):                                                                 # And as it comes back
    data = bytes.fromhex(data)
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        return data.decode("latin-1")

# *******************************************************************************************
#
#                                    Files on the storage
#
# *******************************************************************************************

class Storage:
    def __init__(self,link):
        self.link = link

    def List(self,directory = "/"):
        reply = self.link.Command("DIR",Name(directory) or "2F")
        entries = []
        for item in reply.split(",") if reply != "" else []:
            kind,size,name = item.split(":",2)
            name = Text(name)
            if name not in (".",".."):
                entries.append((name,kind == "D",int(size,16)))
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

    def WriteImage(self,name,local):
        """A big file that is mostly empty : its zeros aren't sent, and the empty end is only made."""
        size,runs = os.path.getsize(local),[]                                   # (is it zeros, offset, count)
        with open(local,"rb") as h:
            for offset in range(0,size,CHUNK):
                part = h.read(CHUNK)
                zero = part.count(0) == len(part)
                if zero and runs and runs[-1][0]: runs[-1][2] += len(part)
                else: runs.append([ zero,offset,len(part) ])
        total = sum(r[2] for r in runs if not r[0])
        self.link.Command("CREATE",Name(name))
        self.link.Command("WRITE",Name(name),"{0:X}".format(size - 1),"00",timeout = 300)
        progress,sent = Progress(name,total),0
        with open(local,"rb") as h:
            for n,(zero,offset,count) in enumerate(runs):
                if not zero:
                    h.seek(offset)
                    self.Write(name,offset,h.read(count))
                    sent += count
                    if progress: progress(sent)
                elif n < len(runs) - 1:
                    for at in range(offset,offset + count,65536):
                        self.link.Command("ZERO",Name(name),"{0:X}".format(at),"{0:X}".format(min(65536,offset + count - at)))
        print("{0} : {1} bytes, {2} sent".format(name,size,sent))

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
#                                 Keys, joysticks and typing
#
# *******************************************************************************************

#
#       Keys, by name, as their USB codes. SHIFT, CTRL, ALT and WIN are bits of a byte.
#
KEYS = { "return":0x28,"enter":0x28,"esc":0x29,"backspace":0x2A,"tab":0x2B,"space":0x2C,"-":0x2D,"=":0x2E,
         "[":0x2F,"]":0x30,"\\":0x31,";":0x33,"'":0x34,"`":0x35,",":0x36,".":0x37,"/":0x38,"caps":0x39,
         "print":0x46,"scroll":0x47,"pause":0x48,"insert":0x49,"home":0x4A,"pageup":0x4B,"delete":0x4C,
         "end":0x4D,"pagedown":0x4E,"right":0x4F,"left":0x50,"down":0x51,"up":0x52,"0":0x27 }
KEYS.update({ "kp{0}".format(i):0x59 + (i + 9) % 10 for i in range(10) })
KEYS.update({ "win":0xE3 })
KEYS.update({ chr(97 + i):4 + i for i in range(26) })
KEYS.update({ chr(49 + i):0x1E + i for i in range(9) })
KEYS.update({ "f{0}".format(i + 1):0x3A + i for i in range(12) })
MODIFIERS = { "ctrl":0x01,"shift":0x02,"alt":0x04,"win":0x08,"rctrl":0x10,"rshift":0x20,"altgr":0x40 }

def PressKeys(link,text,seconds):                                               # Joined with +
    modifiers,codes = 0,[]
    for name in text.lower().split("+") if text != "+" else [ "shift","=" ]:
        if name in MODIFIERS:
            modifiers |= MODIFIERS[name]
        elif name in KEYS:
            codes.append(KEYS[name])
        else:
            raise ControlError("No key {0} : {1}".format(name," ".join(list(MODIFIERS) + list(KEYS))))
    link.Command("KEYS","{0:X}".format(modifiers),*([Hex(bytes(codes))] if codes else []))
    time.sleep(seconds)
    link.Command("KEYS","0")

#
#       Text is typed by the emulator. It takes a time for each key, or says how many are left.
#
def TypeBytes(text):                                                            # What is sent for it
    return text.replace("\\n","\n").encode("latin-1")

def TypeText(link,text,timeout = 60):
    data = TypeBytes(text)
    for at in range(0,len(data),TYPE_AT_ONCE):
        part = data[at:at + TYPE_AT_ONCE]
        link.Command("TYPE",Hex(part))
        if TYPING is None:
            WaitTyped(link,timeout)
        else:
            time.sleep((len(part) * TYPING[0] + part.count(b"\n") * TYPING[1]) / FRAME_RATE + 0.2)

def WaitTyped(link,timeout = 60):
    end = time.time() + timeout
    while int(link.Command("TYPE"),16) != 0:
        if time.time() > end:
            raise ControlError("Nothing is taking what is typed")
        time.sleep(0.05)

#
#       The moves of a joystick : names joined with +, and :n to hold them for n frames, or :0 until the next.
#
def Move(text):
    names,_,frames = text.lower().partition(":")
    bits = 0
    for name in names.split("+"):
        if name in ("","none"):
            continue
        if name not in JOYSTICK:
            raise ControlError("No move {0} : {1}".format(name," ".join(JOYSTICK)))
        bits |= JOYSTICK[name]
    return bits,int(frames) if frames != "" else None

def Joystick(link,player,bits):
    link.Command(JOYSTICK_WORD,*([ player ] if player is not None else []),"{0:X}".format(bits),*([ "0" ] if JOYSTICK_WORD == "JOY" else []))

# *******************************************************************************************
#
#                                    Running, and memory
#
# *******************************************************************************************

def WaitFrames(link,timeout):                                                   # Until RUN's frames are done
    end = time.time() + timeout
    while int(link.Command("STATUS").split()[1],16) != 0:
        if time.time() > end:
            raise ControlError("The frames took too long")
        time.sleep(0.02)

#
#       Memory, as the CPU sees it (PEEK), or another kind a machine has.
#
def ReadMemory(link,address,count,command = "PEEK"):
    data = b""
    while len(data) < count:
        n = min(CHUNK,count - len(data))
        data += bytes.fromhex(link.Command(command,"{0:X}".format(address + len(data)),"{0:X}".format(n)))
    return data

def WriteMemory(link,address,data,command = "POKE"):
    for offset in range(0,len(data),CHUNK):
        link.Command(command,"{0:X}".format(address + offset),Hex(data[offset:offset+CHUNK]))

def Dump(address,data):
    for i in range(0,len(data),16):
        row = data[i:i+16]
        text = "".join(chr(b) if 0x20 <= b < 0x7F else "." for b in row)
        print("{0:0{3}X}  {1:<48} {2}".format(address + i," ".join("{0:02X}".format(b) for b in row),text,ADDRESS_DIGITS))

#
#       The registers, from what REGS replies.
#
def Flags(value):
    names = FLAGS[1]
    return "".join(c if value & (1 << (len(names) - 1 - i)) else "." for i,c in enumerate(names))

def ShowRegisters(link,values):
    pairs = [ (n,"{0}={1}".format(n,v)) for n,v in zip(REGISTERS,values) ]
    counts = REGISTER_ROW if isinstance(REGISTER_ROW,list) else [ REGISTER_ROW ] * len(pairs)
    for count in counts:
        row,pairs = pairs[:count],pairs[count:]
        if not row: break
        line = "  ".join(p[1] for p in row)
        if FLAGS is not None and FLAGS[0] in [ p[0] for p in row ]:
            line += "  " + Flags(int(values[REGISTERS.index(FLAGS[0])],16))
        print(line)

#
#       The display, as rows of red, green and blue bytes, and saved as a PNG.
#
def Picture(link):
    running = link.Command("STATUS").split()[0] == "0"
    if running: link.Command("PAUSE")                                           # (It takes a second or two to read.)
    try:
        return Rows(link)
    finally:
        if running: link.Command("RESUME")

def Rows(link):
    rows = []
    while True:                                                                 # (Not every display has 720)
        try:
            reply = link.Command("LINE","{0:X}".format(len(rows)))
        except ControlError:
            if len(rows) < 720: raise
            break
        if reply == "=":
            rows.append(rows[-1])
        else:
            rows.append(b"".join(bytes.fromhex(reply[i+3:i+9]) * int(reply[i:i+3],16) for i in range(0,len(reply),9)))
    return rows

def SavePNG(name,rows):
    def Chunk(kind,data):
        return struct.pack(">I",len(data)) + kind + data + struct.pack(">I",zlib.crc32(kind + data))
    with open(name,"wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + Chunk(b"IHDR",struct.pack(">IIBBBBB",len(rows[0]) // 3,len(rows),8,2,0,0,0)))
        f.write(Chunk(b"IDAT",zlib.compress(b"".join(b"\0" + r for r in rows))) + Chunk(b"IEND",b""))

# *******************************************************************************************
#
#                         How fast it goes, and what takes the time
#
# *******************************************************************************************

def Stats(link):                                                                # us, cycles, us busy, frames, drawn, memory
    values = [int(v,16) for v in link.Command("STATS").split()]
    return values if len(values) > 5 else values[:4] + [ values[3] ] + values[4:] # (Two of them don't say how many were drawn.)

def Tasks(link):                                                                # name : (core, us since the last time)
    reply = link.Command("TASKS")
    tasks = {}
    for item in reply.split(",") if reply != "" else []:
        name,core,us = item.split(":")
        tasks[name] = (int(core),int(us,16))
    return tasks

def RealRate(link):                                                             # Frames a second, where it isn't always the same
    return FRAME_RATE

def Parts(link):                                                                # Ticks a second, then of each part
    return [int(v,16) for v in link.Command("PROFILE").split()] if PARTS else []

def Measure(link,seconds,speed,cores):
    old = int(link.Command("SPEED"),16)
    paused = link.Command("STATUS").split()[0] == "1"
    link.Command("RESUME")
    link.Command("SPEED","{0:X}".format(speed))
    try:
        time.sleep(1)                                                           # (Settle.)
        a,p = Stats(link),Parts(link)
        Tasks(link)
        time.sleep(seconds)
        b,q = Stats(link),Parts(link)
        tasks = Tasks(link)
    finally:
        link.Command("SPEED","{0:X}".format(old))
        if paused:
            link.Command("PAUSE")
    us,cycles,busy,frames,drawn = [b[i] - a[i] for i in range(5)]
    real = 1e6 / b[6] if len(b) > 6 else RealRate(link)
    print("{0} for {1:.1f} seconds".format(SpeedName(speed),us / 1e6))
    print("  Frames          : {0:.1f} a second ({1:.2f} times real speed), {2:.1f} of them drawn".format(
        frames * 1e6 / us,frames * 1e6 / us / real,drawn * 1e6 / us))
    print("  {0:<15} : {1:.3f}MHz".format(CPU,(cycles & 0xFFFFFFFFFFFFFFFF) / us))
    print("  The machine     : {0:.1f}% of core 0, and of the rest, control, USB and waiting".format(busy * 100 / us))
    print("  Memory free     : {0}K on the chip".format(b[5] // 1024))
    if cores:
        for i,(name,what) in enumerate(PARTS):
            print("      {0:<10} {1:6.1f}%   {2}".format(name,(q[i + 1] - p[i + 1]) * 100 / (us * q[0] / 1e6),what))
        ShowCores(us,tasks)

def ShowCores(us,tasks):
    if not tasks:
        print("(The PC has no tasks.)")
    for core in (0,1,-1):
        if core == 0 and tasks:
            print("  Core 0          : main has all but what is shown")
        for n in sorted((n for n in tasks if tasks[n][0] == core and tasks[n][1] * 1000 > us),key = lambda n: -tasks[n][1]):
            if n != "main":
                print("  {0:<15} : {1:<14} {2:5.1f}%".format("Core {0}".format(core) if core >= 0 else "Either core",
                      "idle" if n.startswith("IDLE") else n,tasks[n][1] * 100 / us))

def SpeedName(n):
    return "Flat out" if n == 0 else "{0} times real speed".format(n)

#
#       Where one of the board's cores spends its time : a timer keeps the address being run, 4000 times a
#       second, and the compiler's addr2line says what each is.
#
def Profile(link,core1,lines):
    link.Command("PROFILE","FB","1" if core1 else "0")
    time.sleep(2.1)
    where = []
    while len(where) < 8192:
        some = link.Command("PROFILE","0","{0:X}".format(len(where))).split()
        if not some: break
        where += some
    elf = glob.glob(os.path.join(HERE,"..","*","build","board","p4","firmware.elf"))
    if not elf: raise ControlError("The board's program hasn't been built here")
    tool = os.path.expanduser("~/.platformio/packages/toolchain-riscv32-esp/bin/riscv32-esp-elf-addr2line")
    different = sorted(set(where))
    out = subprocess.run([ tool,"-f","-e",elf[0] ] + different,capture_output = True,text = True).stdout.split("\n")
    names = {}
    for i,a in enumerate(different):
        place = os.path.basename(out[i * 2 + 1].split(" ")[0])
        names[a] = place + "  " + out[i * 2] if lines else out[i * 2]
    counts = {}
    for a in where: counts[names[a]] = counts.get(names[a],0) + 1
    for name,count in sorted(counts.items(),key = lambda c:-c[1])[:40]:
        print("{0:5.1f}%  {1}".format(count * 100 / len(where),name))

def Progress(name,total):
    if total < CHUNK * 4 or not sys.stderr.isatty():
        return None
    def show(done):
        print("\r{0} : {1}%".format(name,done * 100 // max(1,total)),end = "",file = sys.stderr)
        if done >= total:
            print(file = sys.stderr)
    return show

def Number(text):
    try:
        return ReadNumber(text.strip().lower())
    except ValueError:
        raise ControlError("Not a number : {0}".format(text)) from None

def ReadNumber(text):
    if text.startswith("$"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

# *******************************************************************************************
#
#                                           Commands
#
# *******************************************************************************************

GROUPS = [ "files","media","machine","memory","input","picture" ]               # The order of the help
COMMANDS = {}                                                                   # name : (group, usage, help, low, high, function)
OPTIONAL = {}                                                                   # Those only some machines have : in HAS
ALIASES = { "cartridge":"cart","program":"start","play":"try","text":"screen" } # Other words for them

HAS = "regs type load"                                                          # The optional ones that a machine has

#
#       What follows it is a command : how it is used, what it does, and how many words it takes. One that is used
#       in several ways has a line of each for each of them.
#
def Command(usage,text,group = "machine",words = (0,0)):
    def Add(function):
        COMMANDS[usage.split()[0]] = (group,usage,text,words[0],words[1],function)
        return function
    return Add

def Optional(usage,text,group = "machine",words = (0,0)):
    def Add(function):
        OPTIONAL[usage.split()[0]] = (group,usage,text,words[0],words[1],function)
        return function
    return Add

#
#       A setting : shown, or changed to one of its values, which are sent as 0, 1 and so on.
#
def Setting(name,text,values = ("off","on"),group = "machine"):
    @Command("{0} [{1}]".format(name," | ".join(values)),text,group,(0,1))
    def Change(link,storage,words,args):
        if words and words[0].lower() not in values:
            raise ControlError("It can be " + " or ".join(values))
        print(values[int(link.Command(name.upper(),*[ values.index(w.lower()) for w in words ]),16)])

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

MANY = 9999

#
#       Files.
#
@Command("ls [dir]","list the storage (SD card)","files",(0,1))
def List(link,storage,words,args):
    for name,isDirectory,size in storage.List(words[0] if words else "/"):
        print("{0:>10}  {1}".format("<dir>" if isDirectory else size,name))

@Command("get <file> [local]","copy a file from the storage","files",(1,2))
def Get(link,storage,words,args):
    local = words[1] if len(words) > 1 else os.path.basename(words[0])
    data = storage.ReadAll(words[0])
    with open(local,"wb") as f: f.write(data)
    print("{0} : {1} bytes".format(local,len(data)))

@Command("put <local> ... [file|dir/]","copy a file to the storage, or several into a directory","files",(1,MANY))
def PutFiles(link,storage,words,args):
    target = words[-1] if len(words) > 1 else ""
    files = words[:-1] if len(words) > 1 else words
    if len(files) > 1 and not target.endswith("/"):
        raise ControlError("Several files go into a directory : end its name with /")
    for local in files:
        Put(storage,local,target + os.path.basename(local) if target == "" or target.endswith("/") else target)

def Put(storage,local,name):
    with open(local,"rb") as f: data = f.read()
    storage.WriteAll(name,data,Progress(name,len(data)))
    print("{0} : {1} bytes".format(name,len(data)))

@Command("rm <file> ...","delete files, or empty directories","files",(1,MANY))
def Remove(link,storage,words,args):
    for name in words:
        storage.Delete(name)

@Command("mv <old> <new>","rename a file","files",(2,2))
def Rename(link,storage,words,args):
    storage.Rename(words[0],words[1])

@Command("mkdir <dir>","make a directory","files",(1,1))
def MakeDirectory(link,storage,words,args):
    storage.MakeDirectory(words[0])

@Optional("roms [local dir]","put the ROMs in {ROM_DIRECTORY} (from build/roms/{ROMS})","files",(0,1))
def PutROMs(link,storage,words,args):
    source = words[0] if words else os.path.join(HERE,"../../build/roms",ROMS)
    if not os.path.isdir(source) or not os.listdir(source):
        raise ControlError("There are none in {0} : see documents/roms.md".format(source))
    to = ROM_DIRECTORY or SYSTEM_ROMS + "/" + ROMS
    for name in [ to[:i] for i in range(2,len(to) + 1) if to[i:i + 1] in ("/","") ]:
        if not storage.Exists(name): storage.MakeDirectory(name)
    for name in sorted(os.listdir(source)):
        Put(storage,os.path.join(source,name),to + "/" + name)

#
#       What is in the machine. With no name they say what is, and - takes it out.
#
def Given(name):
    return ("-" if BARE_NONE else Name("-")) if TakenOut(name) else Name(name)

def Drive(name):                                                                # As it is sent
    if name.lower() not in DRIVES:
        raise ControlError("The drives are " + " ".join(DRIVES))
    return DRIVES[name.lower()]

def TakenOut(name):                                                             # - or none, for nothing
    return name.lower() in ("-","none")

def ShowIn(place,name):
    print("{0} : {1}".format(place,name or "nothing"))

@Optional("disk [drive] [name | -]","what is in the drives ({DRIVES}), or change it","media",(0,2))
def Disk(link,storage,words,args):
    if len(words) == 1 and words[0].lower() not in DRIVES:                      # Only a name : the first drive
        words = [ list(DRIVES)[0],words[0] ]
    for drive in [ words[0].lower() ] if words else DRIVES:
        ShowIn(drive,InDrive(link,Drive(drive),*words[1:]))

def InDrive(link,drive,name = None):                                            # What is in it, after putting it there if it is given
    return Text(link.Command("DISK",drive,*([ Given(name) ] if name is not None else []),timeout = 60).strip())

@Optional("eject [drive]","take a disk out","media",(0,1))
def Eject(link,storage,words,args):
    InDrive(link,Drive(words[0] if words else list(DRIVES)[0]),"-")

@Optional("tape [name | -]","what tape is in and where it is, or change it","media",(0,1))
def Tape(link,storage,words,args):
    reply = link.Command("TAPE",*[ Given(w) for w in words ],timeout = 60).split(" ") # Where it is, perhaps if it turns, and its name
    name = reply[-1] if len(reply) > 1 and len(reply[-1]) > 1 else ""
    turns = len(reply) > 1 and reply[1] == "1"
    print("nothing" if name == "" else "{0}, at {1}%{2}".format(Text(name),int(reply[0],16),", turning" if turns else ""))

@Optional("rewind","the tape","media")
def Rewind(link,storage,words,args):
    link.Command("REWIND")

@Optional("cart [name | -]","what cartridge is in, or change it","media",(0,1))
def Cart(link,storage,words,args):
    ShowIn("cartridge",Text(link.Command(CART_WORD,*[ Given(w) for w in words ],timeout = 60).split(" ")[0]))

@Optional("start <file>","start a file that is on the storage","media",(1,1))
def Start(link,storage,words,args):
    link.Command(START_WORD,Name(words[0]),timeout = 60)

@Optional("try <local>","copy a file from the PC to the storage, and start it","media",(1,1))
def Try(link,storage,words,args):
    directory = START_DIRECTORY.strip("/")
    if directory and not storage.Exists("/" + directory): storage.MakeDirectory("/" + directory)
    name = "{0}/try{1}".format("/" + directory if directory else "",os.path.splitext(words[0])[1].lower())
    Put(storage,words[0],name)
    COMMANDS["start"][5](link,storage,[ name ],args)

#
#       The machine.
#
@Command("reset","turn it off and on")
def Reset(link,storage,words,args):
    link.Command("RESET")

@Command("pause","stop it")
def Pause(link,storage,words,args):
    link.Command("PAUSE")

@Command("resume","and let it go on")
def Resume(link,storage,words,args):
    link.Command("RESUME")

@Command("run <frames>","run that many frames (in decimal), then pause",words = (1,1))
def RunFrames(link,storage,words,args):
    link.Command("RUN","{0:X}".format(int(words[0])))
    WaitFrames(link,args.timeout)

@Command("status","paused or not, and the frame count")
def Status(link,storage,words,args):
    paused,left,frames = link.Command("STATUS").split()[:3]
    print("{0}, {1} frames run{2}".format("Paused" if paused == "1" else "Running",int(frames,16),
                                          ", {0} to run".format(int(left,16)) if int(left,16) else ""))

@Command("speed [n]","show or set the speed : 1-16 times, 0 flat out",words = (0,1))
def Speed(link,storage,words,args):
    print(SpeedName(int(link.Command("SPEED",*[ "{0:X}".format(int(w)) for w in words ]),16)))

@Optional("turbo [0 | 1]","the CPU faster than the real one",words = (0,1))
def Turbo(link,storage,words,args):
    print("Turbo" if link.Command("TURBO",*[ OnOff(w) for w in words ]) == "1" else "Real speed")

def OnOff(word):
    word = { "on":"1","off":"0" }.get(word.lower(),word)
    if not word.isdigit(): raise ControlError("It is 0 or 1, or on or off")
    return word

@Optional("sound","what was played in the last 10ms")
def Sound(link,storage,words,args):
    data = bytes.fromhex(link.Command("SOUND"))
    left = struct.unpack("<{0}h".format(len(data) // 2),data)[::2]
    middle = (max(left) + min(left)) / 2
    ups = [i for i in range(1,len(left)) if left[i - 1] < middle <= left[i]]
    print("{0} from top to bottom (of 65535)".format(max(left) - min(left)) +
          (", about {0:.0f}Hz".format(48000 * (len(ups) - 1) / (ups[-1] - ups[0])) if len(ups) > 1 else ""))

@Optional("network","its state, and its address")
def Network(link,storage,words,args):
    state,address = (link.Command("NETWORK").split(" ",1) + [""])[:2]
    print(address or ("Off","Not working","No cable","No address yet","Ready")[int(state,16)])

@Command("bench [seconds]","run flat out for a time (default 10) : its speed",words = (0,1))
def Bench(link,storage,words,args):
    Measure(link,float(words[0]) if words else 10,0,False)

@Command("cores [seconds] [speed]","what each core is doing (default : 10 seconds, real speed)",words = (0,2))
def Cores(link,storage,words,args):
    Measure(link,float(words[0]) if words else 10,int(words[1]) if len(words) > 1 else 1,True)

@Optional("profile [core] [lines]","where the board's time goes, by function or line, over 2 seconds",words = (0,2))
def ProfileCore(link,storage,words,args):
    Profile(link,"1" in words,"lines" in words)

#
#       The CPU, and memory.
#
@Optional("regs [reg=value ...]","show the registers, or change them ({REGISTERS})","memory",(0,MANY))
def Registers(link,storage,words,args):
    SetRegisters(link,words)
    ShowRegisters(link,link.Command("REGS").split())

def SetRegisters(link,words):
    for setting in words:
        if "=" not in setting:
            raise ControlError("usage : regs [reg=value ...]")
        reg,value = setting.split("=",1)
        link.Command("SETREG",reg.upper(),"{0:X}".format(Number(value)))

@Command("peek [{MEMORIES}] <address> [count]","show memory, as the CPU sees it{KINDS}","memory",(1,4))
def Peek(link,storage,words,args):
    command,words = Kind(words,0)
    words = words or [ "0" ]
    Need(words,1,2,"peek <address> [count]")
    address = Number(words[0])
    Dump(address,ReadMemory(link,address,Number(words[1]) if len(words) > 1 else 0x40,command))

@Command("poke [{MEMORIES}] <address> <byte> ...","change memory","memory",(2,MANY))
def Poke(link,storage,words,args):
    command,words = Kind(words,1)
    Need(words,2,MANY,"poke <address> <byte> ...")
    WriteMemory(link,Number(words[0]),bytes(Number(w) & 0xFF for w in words[1:]),command)

def Kind(words,write):                                                          # Which memory it is, and what is left
    if words[0].lower() not in MEMORIES:
        return ("PEEK","POKE")[write],words
    command,words = MEMORIES[words[0].lower()][write],words[1:]
    if command is None:
        raise ControlError("That can't be changed")
    if "{0" in command:
        if not words: raise ControlError("Which one ?")
        command,words = command.format("{0:X}".format(Number(words[0]))),words[1:]
    return command,words

@Optional("load <local> [address] [go]","put a program from the PC in memory, and start it there","memory",(1,3))
def Load(link,storage,words,args):
    go = len(words) > 1 and words[-1] == "go"
    if go: words = words[:-1]
    with open(words[0],"rb") as f: data = f.read()
    if len(words) > 1:
        address = Number(words[1])
    elif LOAD_AT == "file":                                                     # Its first two bytes say
        address,data = data[0] | (data[1] << 8),data[2:]
    elif LOAD_AT is None:
        raise ControlError("At which address ?")
    else:
        address = LOAD_AT
    WriteMemory(link,address,data)
    if go: link.Command("SETREG","PC","{0:X}".format(address))
    print("${0:0{2}X}-${1:0{2}X}".format(address,address + len(data) - 1,ADDRESS_DIGITS))

#
#       Keys, joysticks and mouse.
#
@Optional("type <text>","type it ; \\n is RETURN","input",(1,MANY))
def Type(link,storage,words,args):
    TypeText(link," ".join(words),args.timeout)

@Command("key <keys> ...","press keys, one after another. Those joined with + go together (ctrl+shift+a) ; scroll is the debugger's","input",(1,MANY))
def Key(link,storage,words,args):
    for keys in words:
        PressKeys(link,keys,0.08)
        time.sleep(0.04)

@Optional("joy [player] <moves> ...","move a joystick : {JOYSTICK}, one after another. Those joined with + go together (left+fire), "
          "and left:20 holds it for 20 frames, left:0 until the next","input",(1,MANY))
def Joy(link,storage,words,args):
    player = None
    if PLAYERS:
        player = PLAYERS[words[0].lower()] if words[0].lower() in PLAYERS else list(PLAYERS.values())[0]
        if words[0].lower() in PLAYERS: words = words[1:]
    if not words: raise ControlError("usage : joy [player] <moves> ... : " + " ".join(JOYSTICK))
    for bits,frames in [ Move(w) for w in words ]:
        Joystick(link,player,bits)
        if frames != 0:
            time.sleep(0.15 if frames is None else frames / FRAME_RATE)
            Joystick(link,player,0)
            time.sleep(0.03)

@Optional("mouse <across> <down> [buttons]","move the mouse, with buttons down (1 left, 2 right, 4 middle)","input",(2,3))
def Mouse(link,storage,words,args):
    link.Command("MOUSE",*[ "{0:X}".format(int(w) & 0xFFFF) for w in words ])

@Optional("nmi","send the CPU a non maskable interrupt","input")
def NMI(link,storage,words,args):
    link.Command("NMI")

@Optional("menu","the emulator's menu, as text","picture")
def Menu(link,storage,words,args):
    reply = link.Command("MENU").split()
    text = bytes.fromhex(reply[1]).decode("latin-1") if reply else ""
    for row in range(0,len(text),MENU_COLUMNS):
        print((">" if row // MENU_COLUMNS == int(reply[0],16) else " ") + text[row:row + MENU_COLUMNS].rstrip())
    if not reply:
        print("It is shut")

@Optional("screen","the text on the screen","picture")
def Screen(link,storage,words,args):
    print("\n".join(ScreenLines(link)).rstrip())

@Command("shot [local]","save the display, as a PNG file (default shot.png), or a .ppm","picture",(0,1))
def Shot(link,storage,words,args):
    local = words[0] if words else "shot.png"
    rows = Picture(link)
    if local.lower().endswith(".ppm"):
        with open(local,"wb") as f: f.write("P6\n{0} {1}\n255\n".format(len(rows[0]) // 3,len(rows)).encode() + b"".join(rows))
    else:
        SavePNG(local,rows)
    print(local)

# *******************************************************************************************
#
#                                       Running one
#
# *******************************************************************************************

#
#       machine.py's commands were put in COMMANDS as it was read, and what else is in it goes over what is here.
#
import machine
globals().update({ n:v for n,v in vars(machine).items() if not n.startswith("_") })
for name in OPTIONAL:
    if name not in COMMANDS and (name in HAS.split() or (name == "roms" and ROMS) or (name in ("disk","eject") and DRIVES)):
        COMMANDS[name] = OPTIONAL[name]

def HelpGroups():                                                               # The commands, in groups, for this machine
    settings = { "ROMS":ROMS,"ROM_DIRECTORY":ROM_DIRECTORY or SYSTEM_ROMS + "/" + ROMS,"DRIVES":" ".join(DRIVES),"REGISTERS":" ".join(REGISTERS),"JOYSTICK":" ".join(JOYSTICK),
                 "MEMORIES":" | ".join(k + (" <n>" if "{0" in v[0] else "") for k,v in MEMORIES.items()),
                 "KINDS":"".join(" ; {0} : {1}".format(k,v[2]) for k,v in MEMORIES.items()) }
    groups = []
    for group in GROUPS:
        commands = []
        lines = [ pair for c in COMMANDS.values() if c[0] == group for pair in zip(c[1].split("\n"),c[2].split("\n")) ]
        for usage,text in lines:                                                # (Some have several, a line for each.)
            for name,value in settings.items():
                usage = usage.replace("[{" + name + "}] ","[" + value + "] " if value else "")
                text = text.replace("{" + name + "}",value)
            commands.append((usage,text))
        if commands: groups.append((group,commands))
    return groups

def OldWords():
    return sorted((o,n) for o,n in ALIASES.items() if n.split()[0] in COMMANDS and o not in COMMANDS)

def Help():
    lines = [ "commands:" ]
    for _,commands in HelpGroups():
        for usage,text in commands:
            first = "  {0:<29} ".format(usage)
            if len(first) > 32: lines.append(first.rstrip());first = " " * 32
            lines += textwrap.wrap(text,100,initial_indent = first,subsequent_indent = " " * 32) or [ first.rstrip() ]
        lines.append("")
    old = [ "{0} ({1})".format(o,n) for o,n in OldWords() ]
    if old: lines += textwrap.wrap("old words that still work : " + ", ".join(old),100,subsequent_indent = "  ") + [ "" ]
    return "\n".join(lines) + "numbers are hex ($ or 0x may go before them, # for decimal), but counts of frames and seconds are decimal."

def Main():
    parser = argparse.ArgumentParser(description = "Control {0}, on the board or on the PC.".format(NAME + "'s emulator"),
        formatter_class = argparse.RawDescriptionHelpFormatter,epilog = Help())
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the PC version, at " + RUNTIME_PORT)
    parser.add_argument("-t","--timeout",type = float,default = 60,help = "seconds to wait for run")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    if not args.command:
        parser.print_help()
        return 0
    link = Link(args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT),args.verbose)
    try:
        Run(link,args.command,args)
    finally:
        link.Close()
    return 0

def Run(link,words,args = None):
    args = args or argparse.Namespace(timeout = 60,verbose = False)
    command,words = words[0].lower(),list(words[1:])
    if command not in COMMANDS and command in ALIASES:                          # (An old word may be two of the new ones.)
        command,*first = ALIASES[command].split()
        words = first + words
    if command not in COMMANDS:
        raise ControlError("Unknown command {0} (-h for the commands)".format(command))
    _,usage,_,low,high,function = COMMANDS[command]
    Need(words,low,high,usage.replace("[{MEMORIES}] ","").replace("\n","\n        "))
    function(link,Storage(link),words,args)

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except ControlError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
    except ValueError as e:                                                     # (A count, speed or player.)
        print("Error : not a number :",e,file = sys.stderr)
        sys.exit(1)
    except OSError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)

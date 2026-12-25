# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      flash.py
#       Purpose :   Put a ready made version on the board : GitHub's latest, or a file.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 flash.py [file] [port]
#
#       With no file, it is the one from the last build of main that worked, fetched with "gh" (signed in). The
#       port is /dev/ttyACM0, or give it (COM3). It needs esptool : PlatformIO's is used, or "pip install esptool".
#       The SD card isn't touched.
#
import glob,os,shutil,subprocess,sys,tempfile

REPOSITORY = "esp32-systems/sam-coupe"
NAME = "sam-board"

def Esptool():
    found = shutil.which("esptool") or next(iter(glob.glob(os.path.expanduser("~/.platformio/penv/*/esptool*"))),None)
    if found is None: sys.exit("There is no esptool : pip install esptool")
    return found

def Fetch(directory):
    run = subprocess.run(["gh","run","list","-R",REPOSITORY,"-w","build.yml","-b","main","-s","success","-L","1",
                          "--json","databaseId,headSha","-q",'.[0] | "\\(.databaseId) \\(.headSha[0:7])"'],capture_output = True,text = True)
    if run.returncode != 0 or run.stdout.split() == []: sys.exit("There is no build to fetch. " + run.stderr)
    number,commit = run.stdout.split()
    print("Fetching",commit)
    subprocess.run(["gh","run","download",number,"-R",REPOSITORY,"-n",NAME,"-D",directory],check = True)
    return os.path.join(directory,NAME + ".bin")

files = [a for a in sys.argv[1:] if a.endswith(".bin")]
ports = [a for a in sys.argv[1:] if not a.endswith(".bin")]
with tempfile.TemporaryDirectory() as directory:
    name = files[0] if files else Fetch(directory)
    sys.exit(subprocess.run([Esptool(),"--chip","esp32p4","--port",ports[0] if ports else "/dev/ttyACM0","--baud","921600",
                             "write-flash","0x0",name]).returncode)

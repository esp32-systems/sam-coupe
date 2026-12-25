# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      boardlog.py
#       Purpose :   Show the board's log for a time, resetting the board first.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 boardlog.py [seconds] [-n]          -n : don't reset it
#
#       "make serial" is for a person, as picocom waits for keys. This stops by itself, so a
#       script can use it.
#
import serial,sys,time

seconds = float(sys.argv[1]) if len(sys.argv) > 1 and sys.argv[1] != "-n" else 10
port = serial.Serial("/dev/ttyACM0",115200,timeout = 0.2)
if "-n" not in sys.argv:
    port.dtr = False                                                            # The USB Serial/JTAG's RTS is reset.
    port.rts = True
    time.sleep(0.1)
    port.rts = False
end = time.time() + seconds
while time.time() < end:
    try:
        sys.stdout.write(port.read(4096).decode("latin-1"))
        sys.stdout.flush()
    except serial.SerialException:                                              # Gone while it restarts.
        time.sleep(0.2)
        try:
            port = serial.Serial("/dev/ttyACM0",115200,timeout = 0.2)
        except serial.SerialException:
            pass

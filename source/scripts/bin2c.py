# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      bin2c.py
#       Purpose :   Make a C source file of a binary file : a const uint8_t array.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 bin2c.py <binary> <C file> <array name>
#
import sys

data = open(sys.argv[1], "rb").read()
name = sys.argv[3]
with open(sys.argv[2], "w") as f:
    f.write("//\n//      Made from {0} by bin2c.py : do not edit.\n//\n".format(sys.argv[1].replace("\\", "/").split("/")[-1]))
    f.write("#include <stdint.h>\n\n")
    f.write("const uint32_t {0}_size = {1};\n".format(name, len(data)))
    f.write("const uint8_t {0}[{1}] = {{\n".format(name, len(data)))
    for i in range(0, len(data), 16):
        f.write("    " + ",".join("0x{0:02x}".format(b) for b in data[i:i + 16]) + ",\n")
    f.write("};\n")

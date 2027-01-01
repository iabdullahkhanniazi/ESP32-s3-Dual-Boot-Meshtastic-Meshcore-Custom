# Joins the five firmware files into one image for address 0x0: merge.py FOLDER
import os, sys
d = sys.argv[1]; out = bytearray()
for address, name in ((0x0, "bootloader"), (0x8000, "partitions"), (0x10000, "menu"), (0x110000, "meshtastic"), (0x710000, "meshcore")):
    data = open(os.path.join(d, name + ".bin"), "rb").read()
    assert len(out) <= address, name + " overlaps the file before it"
    out += b"\xff" * (address - len(out)) + data
open(os.path.join(d, "all-in-one.bin"), "wb").write(out)

"""Tell the crab who it is for, over the USB cable.  pip install pyserial

    python crab/personalize.py PORT --name Sam --birthday 07-04 --note "Hi!" --wrap

--wrap   show a present that opens to the note
--fresh  back to level 1, with an empty collection
--colors 0 or 1: if the light shows the wrong colours, try the other one
"""
import argparse
import json
import re
import sys
import time

import serial

a = argparse.ArgumentParser()
a.add_argument("port")
a.add_argument("--name")
a.add_argument("--note")
a.add_argument("--birthday", help="MM-DD")
a.add_argument("--colors", type=int, choices=(0, 1))
a.add_argument("--wrap", action="store_true")
a.add_argument("--fresh", action="store_true")
o = a.parse_args()
msg = {"t": "crab", "v": 2}
for key, text, most in (("name", o.name, 23), ("note", o.note, 159)):
    if text is not None:
        if len(text) > most or not text.isascii() or not text.isprintable() or '"' in text or "\\" in text:
            sys.exit(f"The {key} can be up to {most} plain characters, without double quotes or backslashes.")
        msg[key] = text
if o.birthday:
    m = re.fullmatch(r"(\d\d)-(\d\d)", o.birthday)
    if not m or not (1 <= int(m[1]) <= 12 and 1 <= int(m[2]) <= 31):
        sys.exit("Write the birthday as MM-DD, for example 07-04.")
    msg["bday"] = int(m[1]) * 100 + int(m[2])
if o.colors is not None:
    msg["led"] = o.colors
if o.wrap:
    msg["arm"] = 1
if o.fresh:
    msg["reset"] = 1
if len(msg) == 2:
    sys.exit("Nothing to change. Try --help.")
p = serial.Serial()
p.port, p.baudrate, p.timeout, p.dtr, p.rts = o.port, 115200, 0.2, False, False
try:
    p.open()
except serial.SerialException:
    sys.exit(f"{o.port} is busy or missing. Quit Blink first (see crab/README.md).")
time.sleep(4)       # opening the port can restart the board
p.reset_input_buffer()
p.write(json.dumps(msg, separators=(",", ":")).encode() + b"\n")
got, end = b"", time.time() + 4
while time.time() < end and b"[crab] ok" not in got:
    got += p.read(512)
p.close()
print("Saved." if b"[crab] ok" in got else "No answer. Is this a crab, and is it plugged in?")

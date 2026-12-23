"""Put the crab's firmware on the board.  pip install esptool pyserial

    python crab/flash.py [PORT]     e.g. COM3, or /dev/cu.usbserial-110

Uses crab/out/ if you have built it, else the ready-made crab/prebuilt/.
Only the bootloader and the app are written: the screen type, colours, level
and outfits stay.
"""
import hashlib
import os
import sys
import time

import serial
from esptool import cmds as c
from serial.tools import list_ports

here = os.path.dirname(os.path.abspath(__file__))
names = [(0x1000, "bootloader-0x1000.bin"), (0x20000, "app-0x20000.bin")]
src = next((d for d in (os.path.join(here, "out"), os.path.join(here, "prebuilt"))
            if all(os.path.isfile(os.path.join(d, n)) for _, n in names)), None)
if src is None:
    sys.exit("No firmware found.")
data = [(a, os.path.join(src, n), open(os.path.join(src, n), "rb").read()) for a, n in names]

if len(sys.argv) > 1:
    port = sys.argv[1]
else:       # the USB chips these boards come with: CH340 and CP210x
    found = [p.device for p in list_ports.comports() if p.vid in (0x1A86, 0x10C4)]
    if len(found) != 1:
        sys.exit(f"Which port? Found {found or 'no board'}. Run: python crab/flash.py PORT")
    port = found[0]
try:
    serial.Serial(port).close()
except serial.SerialException:
    sys.exit(f"{port} is busy or missing. Quit Blink first (see crab/README.md).")

print(f"Using {os.path.relpath(src)} on {port}.")
print("Hold BOOT, tap RST/EN, and keep holding BOOT for about 10 seconds. Waiting...")
end = time.time() + 900
while time.time() < end:
    try:
        esp = c.detect_chip(port, connect_attempts=5)
    except Exception:
        time.sleep(0.3)
        continue
    try:
        if esp.CHIP_NAME != "ESP32":
            sys.exit(f"This is an {esp.CHIP_NAME}, not the crab's ESP32. Nothing was written.")
        # FLASH_CRYPT_CNT: an odd number of set bits is an encrypted board,
        # which plain writes would stop from starting.
        if bin(esp.read_reg(0x3FF5A000) >> 20 & 0x7F).count("1") % 2:
            sys.exit("This board's flash is encrypted. Nothing was written.")
        esp = c.run_stub(esp)
        c.attach_flash(esp)
        c.write_flash(esp, [(a, p) for a, p, _ in data], no_progress=True)
        for a, _, b in data:
            if esp.flash_md5sum(a, len(b)).lower() != hashlib.md5(b).hexdigest():
                raise RuntimeError("the board did not read back what was written")
        c.reset_chip(esp, "hard-reset")
        print("Done. The crab is starting. Start Blink again to connect it.")
        break
    except Exception as x:
        print("Interrupted:", x, "\nHold BOOT and tap RST/EN to try again.")
    finally:
        try:
            esp._port.close()
        except Exception:
            pass
else:
    sys.exit("Gave up waiting. Nothing more was written.")

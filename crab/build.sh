#!/bin/bash
# Runs inside the container crab/build.py starts. /src is the repo, read-only.
set -euo pipefail
export BLINK_ZEPHYR=/root/zephyrproject LVGL_DIR=/root/zephyrproject/modules/lib/gui/lvgl
mkdir /tmp/r && cd /src && tar cf - --exclude=.git --exclude='build*/' --exclude=crab/out . | tar xf - -C /tmp/r
cd /tmp/r; mkdir -p /out
source tools/lib_zephyr.sh; blink_zephyr_activate

echo "== crab logic test"
gcc -w -fsanitize=address,undefined -Ifirmware/src crab/tests/crab_test.c firmware/src/crab.c -o /tmp/t && /tmp/t

gcc -Wall -fsanitize=address,undefined -Ifirmware/src crab/tests/touch_test.c -o /tmp/tt && /tmp/tt

echo "== preview"
for shots in preview pages shots; do
cp crab/tests/$shots.c tools/panel_render/crab_preview.c
sed -n '1,/-lm -o "\$BUILD\/render"/p' tools/panel_render/render.sh |
    sed -e 's|\$HERE/render_main.c|$HERE/crab_preview.c|' -e 's|\$CC -O1 -w|gcc -O1 -w|' > tools/panel_render/crab.sh
sh tools/panel_render/crab.sh /tmp/o; rm -rf /tmp/f; mkdir -p /tmp/f; /tmp/blink-panel-render/render /tmp/f
if [ $shots = shots ]; then python crab/tests/shots.py /tmp/f /out/img; continue; fi
SHOTS=$shots python - <<'PY'
import glob, os
from PIL import Image
f = sorted(glob.glob("/tmp/f/*.ppm")); sheet = Image.new("RGB", (5 * 324, (len(f) + 4) // 5 * 244))
for n, p in enumerate(f): sheet.paste(Image.open(p).convert("RGB"), (n % 5 * 324, n // 5 * 244))
sheet.save("/out/" + os.environ["SHOTS"] + ".png")
PY
done
[ "${1:-}" = preview ] && exit 0

echo "== firmware"
(cd firmware && west build --sysbuild -d build-crab -b esp32_devkitc/esp32/procpu . -- \
    -DSB_CONFIG_BOOTLOADER_MCUBOOT=y -DUSE_CCACHE=0 -DSB_CONFIG_BOOT_SIGNATURE_TYPE_NONE=y) > /tmp/b.log 2>&1 ||
    { grep -E 'error|Error' /tmp/b.log | head -20; tail -30 /tmp/b.log; exit 1; }
python tools/sign_confirmed.py --build-dir firmware/build-crab --out /out/app-0x20000.bin
cp firmware/build-crab/mcuboot/zephyr/zephyr.bin /out/bootloader-0x1000.bin
python $BLINK_ZEPHYR/bootloader/mcuboot/scripts/imgtool.py verify /out/app-0x20000.bin

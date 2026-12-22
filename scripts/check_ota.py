# After `pio run`: checks both builds (test, real) can update over Bluetooth. The partition
# table needs two app slots and otadata, and the app must fit in a slot.
# Fails the build otherwise. Also notes whether the bootloader has app rollback.
import glob
import os
import struct
import sys

for kind in ("test", "real"):
    build = f".pio/build/{kind}"
    pt = open(os.path.join(build, "partitions.bin"), "rb").read()
    parts = {}
    for i in range(0, len(pt), 32):
        e = pt[i:i + 32]
        if e[:2] != b"\xaa\x50":
            break
        ptype, sub, off, size = e[2], e[3], *struct.unpack("<II", e[4:12])
        parts[e[12:28].rstrip(b"\0").decode()] = (ptype, sub, off, size)

    table = ", ".join(f"{k} {v[3] // 1024} KB @ 0x{v[2]:X}" for k, v in parts.items())
    apps = [v for v in parts.values() if v[0] == 0 and 0x10 <= v[1] < 0x20]   # ota_0, ota_1 ...
    ota_data = [v for v in parts.values() if v[0] == 1 and v[1] == 0]
    app = os.path.getsize(os.path.join(build, "firmware.bin"))
    slot = min((v[3] for v in apps), default=0)

    cfg = glob.glob(os.path.expanduser("~/.platformio/packages/framework-arduinoespressif32-libs/esp32s3/**/sdkconfig.h"), recursive=True)
    rollback = "unknown"
    if cfg:
        txt = open(cfg[0]).read()
        rollback = "on" if "CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE 1" in txt else "off"

    print(f"::notice title=Firmware slots ({kind})::{table}. App {app // 1024} KB of {slot // 1024} KB "
          f"({100 * app // max(slot, 1)} %). Bootloader rollback: {rollback}.")
    if len(apps) < 2 or not ota_data:
        print("::error title=No update slots::the partition table needs ota_0, ota_1 and otadata for Bluetooth updates")
        sys.exit(1)
    if app > slot:
        print(f"::error title=App too big::{app} bytes doesn't fit a {slot}-byte update slot")
        sys.exit(1)

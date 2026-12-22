# Firmware version: stage<N>-<commit date>-<short sha>-<test|real>, e.g. stage2-20261219-694b236-test.
# PlatformIO runs this before each build (extra_scripts in platformio.ini) and
# bakes it into the firmware as FW_VERSION; scripts/build-site.sh runs it as
# `python3 scripts/fw_version.py test` (or real) for the site's manifests, so the app
# can tell whether the unit runs the firmware the site offers.
import os
import re
import subprocess
import sys


def version(root, kind):
    src = open(os.path.join(root, "firmware", "papr_fw", "papr_fw.ino"), encoding="utf-8").read()
    m = re.search(r"^#define FW_STAGE\s+(\d+)", src, re.M)
    stage = m.group(1) if m else "x"

    def git(*args):
        try:
            return subprocess.check_output(["git", *args], cwd=root, stderr=subprocess.DEVNULL, text=True).strip()
        except Exception:
            return ""

    sha = git("rev-parse", "--short=7", "HEAD") or "local"
    day = git("log", "-1", "--format=%cd", "--date=format:%Y%m%d") or "nodate"
    mod = "-mod" if git("status", "--porcelain", "--", "firmware") else ""
    return f"stage{stage}-{day}-{sha}{mod}-{kind}"


try:
    Import("env")  # noqa: F821  (defined when PlatformIO runs this)
except NameError:
    env = None

if env is not None:
    ver = version(env["PROJECT_DIR"], env["PIOENV"])
    env.Append(CPPDEFINES=[("FW_VERSION", env.StringifyMacro(ver))])
    print(f"firmware version {ver}")
elif __name__ == "__main__":
    print(version(os.path.dirname(os.path.dirname(os.path.abspath(sys.argv[0]))), sys.argv[1]))

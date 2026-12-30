#!/usr/bin/env python3
"""Install a P4.17 candidate into Peanuts QA over its normal companion control.

Records save hashes, the host-local persist file and the active pack before and
after.  Does not restart the handheld, touch game memory or edit game saves.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import time
import zipfile
from pathlib import Path

ADB = r"F:\CodeSpace\platform-tools\adb.exe"
SERIAL = "8707947a"
PKG = "dev.nxnative.android.xc2duoqa"
BASE = Path(__file__).resolve().parent.parent
RAW = BASE / "peanuts" / "raw"
SHOTS = BASE / "peanuts" / "shots"
AUX = "4630946897629354131"


def adb(*args, binary=False, timeout=90):
    p = subprocess.run([ADB, "-s", SERIAL, *map(str, args)],
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout)
    return (p.returncode, p.stdout if binary else p.stdout.decode("utf-8", "replace"),
            p.stderr.decode("utf-8", "replace"))


def sh(cmd):
    return adb("shell", cmd)


def write_json(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def read_status():
    rc, out, _ = sh(f"cat /sdcard/Android/data/{PKG}/files/ctl/status.json")
    try:
        return json.loads(out)
    except Exception:
        return {}


def ctl(token, pairs, wait=240):
    args = ["shell", "am", "start", "-n", f"{PKG}/dev.peanuts.ctl.Command"]
    for key, value in pairs:
        args += ["-e", key, str(value)]
    args += ["-e", "id", token]
    rc, out, err = adb(*args)
    print("ctl", token, rc, out.strip(), err.strip())
    t0 = time.time()
    last = {}
    while time.time() - t0 < wait:
        st = read_status()
        for lr in st.get("results") or []:
            if lr.get("id") == token and lr.get("pending") is False:
                last = lr
                break
        if last:
            break
        time.sleep(0.5)
    write_json(RAW / f"{token}.json", {"rc": rc, "stdout": out, "stderr": err, "result": last})
    print("result", json.dumps(last, ensure_ascii=False)[:800])
    return last


def save_hashes():
    _, out, _ = sh(f"find /sdcard/Android/data/{PKG}/files/saves/0100F3400332C000 "
                   "-type f -exec sha256sum {} + 2>/dev/null | sort")
    return out


def persist_text():
    _, out, _ = sh(f"run-as {PKG} cat files/peanuts-rt/dualscreen/persist/"
                   "0100F3400332C000/XC2-Duo_P4_Map_Preview.json 2>/dev/null")
    return out


def module_hash():
    return sh(f"sha256sum /sdcard/Android/data/{PKG}/files/packs/peanuts/XC2JP/"
              "dualscreen/modules/android-arm64-v8a/0100F3400332C000.so")[1]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--zip", required=True, type=Path)
    ap.add_argument("--tag", default="p417")
    args = ap.parse_args()
    zip_path = args.zip.resolve()
    with zipfile.ZipFile(zip_path) as zf:
        local_module_sha = hashlib.sha256(
            zf.read("dualscreen/modules/android-arm64-v8a/0100F3400332C000.so")).hexdigest()
    RAW.mkdir(parents=True, exist_ok=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256(zip_path.read_bytes()).hexdigest()

    (RAW / "saves-before.txt").write_text(save_hashes(), encoding="utf-8")
    persist_before = persist_text()
    (RAW / "persist-before.json").write_text(persist_before, encoding="utf-8")
    write_json(RAW / "device-before.json", {
        "model": sh("getprop ro.product.model")[1].strip(),
        "release": sh("getprop ro.build.version.release")[1].strip(),
        "activity": sh("dumpsys activity activities | grep -E 'topResumedActivity' | head -3")[1],
        "installed": sh(f"cat /sdcard/Android/data/{PKG}/files/packs/peanuts/XC2JP/"
                        "installed.json")[1],
        "active_module": module_hash(),
        "persist": persist_before,
    })

    rc, out, err = adb("push", zip_path, f"/sdcard/Download/{zip_path.name}")
    print("push", rc, out.strip(), err.strip())
    if rc != 0:
        raise SystemExit("push failed")
    _, remote_sha, _ = sh(f"sha256sum /sdcard/Download/{zip_path.name}")
    (RAW / "download-sha256.txt").write_text(remote_sha, encoding="utf-8")
    print(remote_sha.strip())
    if remote_sha.split()[0].lower() != digest:
        raise SystemExit("device download SHA-256 mismatch")

    ctl(f"{args.tag}-peanuts-stop-before-install",
        [("cmd", "game"), ("do", "stop"), ("confirm", "true")])
    time.sleep(2)
    res = ctl(f"{args.tag}-peanuts-install",
              [("cmd", "companion"), ("do", "install"),
               ("path", f"/sdcard/Download/{zip_path.name}"), ("confirm", "true")])
    # The companion installer treats an already-installed equal version as a
    # no-op.  Compare the active module bytes to this candidate and force a
    # remove+install when another .17 build is present.
    if not res.get("ok") or local_module_sha not in module_hash():
        # A stale pack from the prior candidate may have a different version
        # directory. Removing the installed pack is the normal upgrade path;
        # it does not delete the host-local persist file.
        ctl(f"{args.tag}-peanuts-remove",
            [("cmd", "companion"), ("do", "remove"),
             ("title_id", "0100F3400332C000"), ("confirm", "true")])
        res = ctl(f"{args.tag}-peanuts-install-retry",
                  [("cmd", "companion"), ("do", "install"),
                   ("path", f"/sdcard/Download/{zip_path.name}"), ("confirm", "true")])
        if not res.get("ok") or local_module_sha not in module_hash():
            raise SystemExit("Peanuts companion install failed")
    time.sleep(1)
    installed = sh(f"cat /sdcard/Android/data/{PKG}/files/packs/peanuts/XC2JP/"
                   "installed.json")[1]
    active = module_hash()
    write_json(RAW / "installed-after.json", {"installed": installed, "active_module": active})
    print("installed", installed.strip(), active.strip())

    res = ctl(f"{args.tag}-peanuts-play", [("cmd", "play"), ("title_id", "0100F3400332C000")])
    if not res.get("ok"):
        res = ctl(f"{args.tag}-peanuts-play-retry",
                  [("cmd", "play"), ("title_id", "0100F3400332C000")])
        if not res.get("ok"):
            raise SystemExit("play failed")
    t0 = time.time()
    state = ""
    while time.time() - t0 < 180:
        _, state, _ = sh("dumpsys activity activities | grep -E 'topResumedActivity' | head -2")
        if f"{PKG}/dev.nxnative.android.GameActivity" in state:
            break
        time.sleep(3)
    write_json(RAW / "active-after-launch.json",
               {"waited_s": round(time.time() - t0, 1), "state": state})
    time.sleep(8)
    _, png, _ = adb("exec-out", "screencap", "-p", "-d", AUX, binary=True)
    if png:
        (SHOTS / "00-launch.png").write_bytes(png)
    _, processes, _ = sh(f"ps -A | grep '{PKG}'")
    (RAW / "processes.txt").write_text(processes, encoding="utf-8")
    print("launched", state.strip())


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Small ADB-only read/capture helper for P4 device evidence (no game-memory access)."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import struct
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from datetime import datetime
from pathlib import Path

SERIAL = "8707947a"
ADB = Path(r"F:\CodeSpace\platform-tools\adb.exe")
TOKENS = {0: "4630947073007009426", 2: "4630946897629354131"}
PEANUTS = "dev.nxnative.android.xc2duoqa"
EDEN = "dev.igawa6.edenduo"
RUN = Path(os.environ.get(
    "P4_RUN_DIR",
    str(Path(__file__).resolve().parents[1] / "evidence/20261226-1428-p4-resource-integration")))


def now() -> str:
    return datetime.now().astimezone().isoformat(timespec="milliseconds")


def adb(*args, binary=False, timeout=60):
    argv = [str(ADB), "-s", SERIAL, *map(str, args)]
    tmp = Path(RUN) / "tmp"
    tmp.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env["TMP"] = env["TEMP"] = env["TMPDIR"] = str(tmp)
    p = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout, env=env)
    if binary:
        return p.returncode, p.stdout, p.stderr.decode("utf-8", "replace")
    return p.returncode, p.stdout.decode("utf-8", "replace"), p.stderr.decode("utf-8", "replace")


def shell(cmd: str, binary=False, timeout=60):
    return adb("shell", cmd, binary=binary, timeout=timeout)


def action(obj):
    RUN.mkdir(parents=True, exist_ok=True)
    rec = {"at": now(), **obj}
    with (RUN / "actions.jsonl").open("a", encoding="utf-8") as f:
        f.write(json.dumps(rec, ensure_ascii=False) + "\n")
    return rec


def png_info(data: bytes):
    if data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        raise RuntimeError("not PNG")
    return struct.unpack(">II", data[16:24])


def shot(label, displays=(0, 2)):
    recs = []
    for d in displays:
        rc, data, err = adb("exec-out", "screencap", "-p", "-d", TOKENS[d], binary=True, timeout=30)
        if rc != 0:
            raise RuntimeError(f"screencap d{d}: {err}")
        w, h = png_info(data)
        path = Path(RUN) / "shots" / f"{label}-d{d}.png"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        rec = {"at": now(), "label": label, "display": d, "w": w, "h": h,
               "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
               "file": path.relative_to(RUN).as_posix()}
        recs.append(rec)
        with (Path(RUN) / "captures.jsonl").open("a", encoding="utf-8") as f:
            f.write(json.dumps(rec, ensure_ascii=False) + "\n")
        print("SHOT", d, f"{w}x{h}", len(data), rec["sha256"][:16], rec["file"])
    action({"kind": "shot", "label": label, "displays": list(displays)})
    return recs


def ui_dump(label="ui"):
    rc, out, err = adb("exec-out", "uiautomator", "dump", "/dev/tty", timeout=40)
    a, b = out.find("<hierarchy"), out.find("</hierarchy>")
    if a < 0 or b < 0:
        print("UI dump failed", rc, err, out[:300])
        return None
    xml = out[a:b + len("</hierarchy>")]
    (Path(RUN) / "ui").mkdir(parents=True, exist_ok=True)
    (Path(RUN) / "ui" / f"{label}.xml").write_text(xml, encoding="utf-8")
    root = ET.fromstring(xml)
    lines = []
    for n in root.iter("node"):
        at = n.attrib
        text = at.get("text", "")
        desc = at.get("content-desc", "")
        if text or desc or at.get("clickable") == "true":
            lines.append(f"{at.get('bounds',''):<24} {at.get('class','').split('.')[-1]:<16} "
                         f"{'C' if at.get('clickable')=='true' else '-'} "
                         f"{text or ('DESC:'+desc if desc else '')}")
    txt = "\n".join(lines) + "\n"
    (Path(RUN) / "ui" / f"{label}.txt").write_text(txt, encoding="utf-8")
    action({"kind": "ui", "label": label, "nodes": len(lines)})
    print(txt, end="")
    return lines


def tap(x, y, display=0, hold=0):
    cmd = f"input -d {display} tap {x} {y}"
    rc, out, err = shell(cmd)
    action({"kind": "tap", "display": display, "x": x, "y": y, "rc": rc})
    print("TAP", display, x, y, rc, out.strip(), err.strip())
    if hold:
        time.sleep(hold)


def swipe(x1, y1, x2, y2, ms=300, display=0):
    rc, out, err = shell(f"input -d {display} swipe {x1} {y1} {x2} {y2} {ms}")
    action({"kind": "swipe", "display": display, "coords": [x1, y1, x2, y2], "ms": ms, "rc": rc})
    print("SWIPE", display, x1, y1, x2, y2, ms, rc, err.strip())


def key(code, display=None):
    d = f" -d {display}" if display is not None else ""
    rc, out, err = shell(f"input{d} keyevent {code}")
    action({"kind": "key", "display": display, "code": code, "rc": rc})
    print("KEY", display, code, rc, err.strip())


def sh(command):
    rc, out, err = shell(command)
    print(out, end="")
    if err:
        print(err, file=sys.stderr, end="")
    action({"kind": "sh", "command": command, "rc": rc})
    return rc, out, err


def snapshot(tag="snap"):
    stamp = datetime.now().strftime("%H%M%S")
    raw = Path(RUN) / "raw" / f"{tag}-{stamp}"
    raw.mkdir(parents=True, exist_ok=True)
    cmds = {
        "date": "date '+%Y-%m-%d %H:%M:%S %z'",
        "top": "dumpsys activity activities | grep -E 'topResumedActivity|mResumedActivity' | head -6",
        "ps": "ps -A | grep -E 'xc2duo|edenduo|peanuts' | head -15",
        "packages": "pm list packages | grep -E 'xc2duo|edenduo'",
        "versions": "dumpsys package dev.nxnative.android.xc2duoqa | grep -E 'versionName|versionCode|primaryCpuAbi' | head -8; dumpsys package dev.igawa6.edenduo | grep -E 'versionName|versionCode|primaryCpuAbi' | head -8",
        "download_zips": "sha256sum /sdcard/Download/*XC2JP*.dsmod.zip 2>/dev/null; ls -l /sdcard/Download/*XC2JP*.dsmod.zip",
        "peanuts_active": "for f in /sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/XC2JP/package.json /sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/XC2JP/dualscreen/manifest.json /sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/XC2JP/dualscreen/modules/android-arm64-v8a/0100F3400332C000.so; do [ -f \"$f\" ] && sha256sum \"$f\" || echo \"MISSING $f\"; done",
        "peanuts_installed": "cat /sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/XC2JP/installed.json 2>/dev/null; echo; find /sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/XC2JP -type f 2>/dev/null | wc -l",
        "versions_dirs": "for d in /sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/.peanuts-versions/XC2JP/*; do echo \"$d\"; done; echo '-- counts --'; for d in /sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/.peanuts-versions/XC2JP/*; do printf '%s ' \"$(basename \"$d\")\"; find \"$d\" -type f 2>/dev/null | wc -l; done; echo '-- 1.0.0 --'; for f in package.json dualscreen/manifest.json dualscreen/modules/android-arm64-v8a/0100F3400332C000.so; do sha256sum \"/sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/.peanuts-versions/XC2JP/1.0.0/$f\" 2>/dev/null; done; echo '-- rc1 --'; for f in package.json dualscreen/manifest.json dualscreen/modules/android-arm64-v8a/0100F3400332C000.so; do sha256sum \"/sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/packs/peanuts/.peanuts-versions/XC2JP/0.8.0-rc1/$f\" 2>/dev/null; done",
        "eden_load": "find /sdcard/Android/data/dev.igawa6.edenduo/files/load/0100F3400332C000 -maxdepth 4 -type f 2>/dev/null | sort | head -60",
        "eden_addons": "for d in /sdcard/Android/data/dev.igawa6.edenduo/files/load/0100F3400332C000/*; do [ -d \"$d\" ] && echo \"$(basename \"$d\") $(find \"$d\" -type f | wc -l)\"; done",
        "status": "cat /sdcard/Android/data/dev.nxnative.android.xc2duoqa/files/ctl/status.json",
    }
    for name, cmd in cmds.items():
        rc, out, err = shell(cmd)
        (raw / f"{name}.txt").write_text(out + (("\nSTDERR:\n" + err) if err else ""), encoding="utf-8")
    try:
        st = json.loads((raw / "status.txt").read_text(encoding="utf-8"))
        summary = {k: st.get(k) for k in ("app", "game", "library", "last_result")}
        (raw / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    except Exception as e:
        summary = {"error": repr(e)}
    action({"kind": "snapshot", "tag": tag, "raw": raw.relative_to(RUN).as_posix()})
    print("SNAPSHOT", raw)
    return raw


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("shot"); s.add_argument("label"); s.add_argument("--displays", default="0,2")
    s = sub.add_parser("ui"); s.add_argument("label")
    s = sub.add_parser("tap"); s.add_argument("x", type=int); s.add_argument("y", type=int); s.add_argument("--display", type=int, default=0); s.add_argument("--hold", type=float, default=0)
    s = sub.add_parser("swipe"); s.add_argument("x1", type=int); s.add_argument("y1", type=int); s.add_argument("x2", type=int); s.add_argument("y2", type=int); s.add_argument("--ms", type=int, default=300); s.add_argument("--display", type=int, default=0)
    s = sub.add_parser("key"); s.add_argument("code"); s.add_argument("--display", type=int)
    s = sub.add_parser("sh"); s.add_argument("command")
    s = sub.add_parser("snapshot"); s.add_argument("tag", nargs="?", default="snap")
    s = sub.add_parser("sleep"); s.add_argument("secs", type=float)
    a = ap.parse_args()
    if a.cmd == "shot":
        shot(a.label, [int(x) for x in a.displays.split(",") if x])
    elif a.cmd == "ui":
        ui_dump(a.label)
    elif a.cmd == "tap":
        tap(a.x, a.y, a.display, a.hold)
    elif a.cmd == "swipe":
        swipe(a.x1, a.y1, a.x2, a.y2, a.ms, a.display)
    elif a.cmd == "key":
        key(a.code, a.display)
    elif a.cmd == "sh":
        sh(a.command)
    elif a.cmd == "snapshot":
        snapshot(a.tag)
    elif a.cmd == "sleep":
        time.sleep(a.secs)


if __name__ == "__main__":
    main()

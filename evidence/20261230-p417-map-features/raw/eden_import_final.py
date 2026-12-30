"""Drive Eden Duo's normal Add-ons UI to import final P4.17.

ADB + uiautomator only. No app data is edited, no save is touched, and no
package is removed. .13/.14 stay in Download; .15 replaces the active .14
add-on through the same install UI a user would use.
"""
import json
import os
import re
import subprocess
import time
import xml.etree.ElementTree as ET
from pathlib import Path

ADB = r"C:\Users\toki\AppData\Local\ArmadaOS Freedom\tools\platform-tools-45f4d63113e895eb\adb.exe"
SERIAL = "8707947a"
PKG = "dev.igawa6.edenduo"
ROOT = Path(__file__).resolve().parents[1]
RAW = ROOT / "eden" / "raw"
SETUP = ROOT / "eden" / "setup"
LOG = RAW / "ui-actions.jsonl"
XML_REMOTE = "/sdcard/p417_window.xml"


def adb(*args, binary=False, timeout=45):
    p = subprocess.run(
        [ADB, "-s", SERIAL, *map(str, args)],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout,
    )
    return p.returncode, p.stdout if binary else p.stdout.decode("utf-8", "replace"), \
        p.stderr.decode("utf-8", "replace")


def log(obj):
    obj["time"] = time.strftime("%Y-%m-%d %H:%M:%S")
    with LOG.open("a", encoding="utf-8") as f:
        f.write(json.dumps(obj, ensure_ascii=False) + "\n")


def shell(cmd):
    rc, out, err = adb("shell", cmd)
    return rc, out, err


def tap(x, y, label, longpress=False):
    if longpress:
        cmd = f"input -d 0 swipe {int(x)} {int(y)} {int(x)} {int(y)} 950"
    else:
        cmd = f"input -d 0 tap {int(x)} {int(y)}"
    rc, out, err = shell(cmd)
    log({"kind": "tap", "label": label, "x": int(x), "y": int(y),
         "longpress": longpress, "rc": rc})
    if rc != 0:
        raise SystemExit(f"tap failed {label}: {err}")
    time.sleep(0.75)


def shot_primary(name):
    rc, data, err = adb("exec-out", "screencap", "-p", "-d", 0, binary=True)
    if rc == 0 and data:
        (SETUP / name).write_bytes(data)
        log({"kind": "screenshot", "name": name, "bytes": len(data)})


def dump(name):
    last = ""
    for _ in range(6):
        rc, out, err = shell(
            f"uiautomator dump {XML_REMOTE} >/dev/null 2>&1; cat {XML_REMOTE}"
        )
        if rc == 0 and "<hierarchy" in out:
            (RAW / name).write_text(out, encoding="utf-8")
            try:
                return ET.fromstring(out)
            except ET.ParseError as exc:
                last = str(exc)
        last = out or err
        time.sleep(0.8)
    raise SystemExit(f"uiautomator dump failed for {name}: {last[:300]}")


def bounds(node):
    m = re.match(r"\[(-?\d+),(-?\d+)\]\[(-?\d+),(-?\d+)\]", node.get("bounds", ""))
    if not m:
        return None
    a, b, c, d = map(int, m.groups())
    return a, b, c, d, (a + c) // 2, (b + d) // 2


def find_node(root, *, text=None, rid=None, desc_contains=None):
    for n in root.iter("node"):
        if text is not None and n.get("text") != text:
            continue
        if rid is not None and n.get("resource-id") != rid:
            continue
        if desc_contains is not None and desc_contains not in n.get("content-desc", ""):
            continue
        return n
    return None


def clickable_box(node):
    cur = node
    while cur is not None:
        b = bounds(cur)
        if cur.get("clickable") == "true" and b:
            return b
        cur = parent_of.get(cur)
    return bounds(node)


def click_selector(xml_name, root, label, **selector):
    node = find_node(root, **selector)
    if node is None:
        raise SystemExit(f"{label}: node not found in {xml_name} selector={selector}")
    b = clickable_box(node)
    if not b:
        raise SystemExit(f"{label}: no bounds in {xml_name}")
    log({"kind": "node", "label": label, "selector": selector,
         "text": node.get("text", ""), "desc": node.get("content-desc", ""),
         "bounds": node.get("bounds")})
    tap(b[4], b[5], label)
    return b


def find_file_item(root, tag):
    """Return the DocumentsUI grid card for the ZIP, never its preview icon."""
    name = f"map-preview.{tag}.dsmod.zip"
    for n in root.iter("node"):
        if (n.get("resource-id") == "com.android.documentsui:id/item_root" and
                n.get("clickable") == "true"):
            for d in n.iter("node"):
                if name in (d.get("content-desc", "") + " " + d.get("text", "")):
                    return n
    return None


def capture_state(label, screenshot=None):
    rc, out, err = shell(
        'echo --foreground; dumpsys activity activities | grep -m4 -E '
        '"topResumedActivity|ResumedActivity"; '
        'echo --procs; ps -A | grep -E "edenduo|yuzu"; '
        'echo --load-dirs; find /sdcard/Android/data/dev.igawa6.edenduo/files/load '
        '-mindepth 2 -maxdepth 2 -type d 2>/dev/null; '
        'echo --download-zips; ls -l /sdcard/Download/*XC2JP*.dsmod.zip 2>/dev/null; '
        'echo --download-hash-13-14-15; sha256sum '
        '/sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.13.dsmod.zip '
        '/sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.14.dsmod.zip '
        '/sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.15.dsmod.zip '
    )
    (RAW / f"state-{label}.txt").write_text(out, encoding="utf-8")
    load_lines = [l.strip() for l in out.splitlines()
                  if l.strip().startswith("/sdcard/Android/data/") and "/load/" in l]
    versions = []
    for p in load_lines:
        rc2, pj, _ = shell(f"cat {p}/package.json")
        try:
            versions.append((p, json.loads(pj).get("version")))
        except Exception:
            versions.append((p, None))
    (RAW / f"state-{label}.json").write_text(json.dumps({
        "label": label, "loads": [{"path": p, "version": v} for p, v in versions],
        "raw_state": f"state-{label}.txt",
    }, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    log({"kind": "state", "label": label, "loads": versions})
    if screenshot:
        shot_primary(screenshot)
    return load_lines, versions


def find_parents(root):
    mapping = {}
    for parent in root.iter("node"):
        for child in parent:
            if child.tag == "node":
                mapping[child] = parent
    return mapping


if __name__ == "__main__":
    # Start the normal Eden host UI.
    shell("input -d 0 keyevent 224")
    shell(f"am start -n {PKG}/org.yuzu.yuzu_emu.ui.main.MainActivity")
    time.sleep(3.5)
    root = dump("01-main-ui.xml")
    parent_of = find_parents(root)
    shot_primary("00-main.png")

    # Long-press the Xenoblade 2 game card.
    card = find_node(root, rid=f"{PKG}:id/card_game_carousel")
    if card is None:
        raise SystemExit("game card not found on main screen")
    b = bounds(card)
    tap(b[4], b[5], "longpress-game-card", longpress=True)
    time.sleep(1.8)
    root = dump("02-details-ui.xml")
    parent_of = find_parents(root)
    shot_primary("01-details.png")

    # Open Add-ons.
    click_selector("02-details-ui.xml", root, "open-addons", text="附加项")
    time.sleep(1.8)
    root = dump("03-addons-before-ui.xml")
    parent_of = find_parents(root)
    capture_state("before-any-import", "02-addons-before.png")

    for tag, ver in (("17", "1.1.0-map-preview.17"),):
        root = dump(f"04-{tag}-install-page-ui.xml")
        parent_of = find_parents(root)
        click_selector(f"04-{tag}-install-page-ui.xml", root, f"click-install-{tag}",
                       rid=f"{PKG}:id/button_install")
        time.sleep(1.0)
        root = dump(f"05-{tag}-type-dialog-ui.xml")
        parent_of = find_parents(root)
        click_selector(f"05-{tag}-type-dialog-ui.xml", root, f"choose-dual-screen-{tag}",
                       text="Dual screen mods")
        time.sleep(0.8)
        root = dump(f"06-{tag}-confirm-dialog-ui.xml")
        parent_of = find_parents(root)
        # The positive button in the alert is install; resource id is stable.
        click_selector(f"06-{tag}-confirm-dialog-ui.xml", root, f"confirm-install-{tag}",
                       rid="android:id/button1")
        time.sleep(2.8)

        # Wait for DocumentsUI and select the exact .11/.12 file card.
        picker = None
        for attempt in range(7):
            picker = dump(f"07-{tag}-picker-ui.xml")
            parent_of = find_parents(picker)
            file_node = find_file_item(picker, tag)
            if file_node is not None:
                break
            time.sleep(1.0)
        if file_node is None:
            raise SystemExit(f"picker file for .{tag} not found")
        b = bounds(file_node)
        log({"kind": "node", "label": f"pick-preview-{tag}", "selector": "grid item_root",
             "bounds": file_node.get("bounds")})
        tap(b[4], b[5], f"pick-preview-{tag}")
        time.sleep(11.0)
        root = dump(f"08-{tag}-addons-after-ui.xml")
        parent_of = find_parents(root)
        capture_state(f"after-{tag}-import", f"03-addons-after-{tag}.png")

    # Return to details and leave the host UI ready for the game launch.
    shell("input -d 0 keyevent 4")
    time.sleep(1.5)
    root = dump("09-details-final-ui.xml")
    parent_of = find_parents(root)
    shot_primary("04-details-final.png")
    capture_state("final-after-17")
    print(json.dumps({"ok": True, "loads": capture_state("verify-json")[1]},
                     ensure_ascii=False, indent=2))

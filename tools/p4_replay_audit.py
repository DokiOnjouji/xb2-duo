#!/usr/bin/env python3
"""Audit newly captured P4 .2 replay screenshots and produce derived contact sheets."""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
DEFAULT_EV = PLUGINS / "evidence/20261226-1428-p4-resource-integration"

VALID = {
    "f08": "037-f08-map-valid", "f05": "049-f05-map-valid", "f06": "060-f06-map-valid",
    "f03": "072-f03-map-valid", "f01": "092-f01-map-valid", "f07": "104-f07-map-valid",
    "c03": "122-c03-map-valid", "g02": "136-g02-map-valid", "g05": "176-g05-map-valid",
}
OOB_FOLLOW = {
    "f08": "041-f08-oob", "f05": "052-f05-oob", "f06": "064b-f06-oob", "f01": "095-f01-oob",
    "f07": "110-f07-oob", "c03": "126-c03-oob", "g02": "140-g02-oob", "g05": "180-g05-oob",
}
OOB_MAP = {
    "f08": "042-f08-oob-map", "f05": "053-f05-oob-map", "f06": "065-f06-oob-map",
    "f01": "096-f01-oob-map", "c03": "127-c03-oob-map", "g05": "181-g05-oob-map",
}
F03_CLEAR = [
    "078-f03leave-central-enter-t0.60s", "078-f03leave-central-enter-t1.20s",
]


def png_size_sha(p: Path):
    b = p.read_bytes()
    if b[:8] != b"\x89PNG\r\n\x1a\n" or b[12:16] != b"IHDR":
        return None
    return struct.unpack(">II", b[16:24]), hashlib.sha256(b).hexdigest(), len(b)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--evidence", default=str(DEFAULT_EV))
    ap.add_argument("--prefix", default="p4-")
    ap.add_argument("--tag", default="eden")
    args = ap.parse_args()
    ev = Path(args.evidence)
    shots = ev / "shots"
    rows, errors = [], []
    for kind, d, suffix in (("valid_map", VALID, "d2"), ("oob_follow", OOB_FOLLOW, "d2"),
                            ("oob_map", OOB_MAP, "d2")):
        for wid, lab in d.items():
            p = shots / f"{args.prefix}{lab}-{suffix}.png"
            info = png_size_sha(p) if p.is_file() else None
            ok = info is not None and info[0] == ((1280, 960) if suffix == "d2" else (1920, 1080))
            rec = {"kind": kind, "window": wid, "label": lab, "file": p.name,
                   "exists": p.is_file(), "ok": ok,
                   "sha256": info[1] if info else None, "bytes": info[2] if info else None}
            rows.append(rec)
            if not ok:
                errors.append(rec)
    for lab in F03_CLEAR:
        p = shots / f"{args.prefix}{lab}-d2.png"
        info = png_size_sha(p) if p.is_file() else None
        rec = {"kind": "f03_scene_reset", "window": "f03", "label": lab, "file": p.name,
               "exists": p.is_file(), "ok": info is not None and info[0] == (1280, 960),
               "sha256": info[1] if info else None, "bytes": info[2] if info else None}
        rows.append(rec)
        if not rec["ok"]:
            errors.append(rec)
    # Derived contact sheet: one fresh P4 d2 for each of the nine map-valid states.
    try:
        from PIL import Image, ImageDraw
        thumbs = []
        for wid, lab in VALID.items():
            p = shots / f"{args.prefix}{lab}-d2.png"
            if not p.is_file():
                continue
            im = Image.open(p).convert("RGB").resize((426, 320))
            dr = ImageDraw.Draw(im)
            dr.rectangle((0, 0, 62, 24), fill=(0, 0, 0))
            dr.text((6, 5), wid, fill=(255, 255, 255))
            thumbs.append(im)
        if len(thumbs) == 9:
            sheet = Image.new("RGB", (426 * 3, 320 * 3), (0, 0, 0))
            for i, im in enumerate(thumbs):
                sheet.paste(im, ((i % 3) * 426, (i // 3) * 320))
            sheet.save(ev / "analysis" / f"{args.tag}-nine-window-valid-contact.png")
    except Exception as exc:
        errors.append({"kind": "contact_sheet", "error": repr(exc)})
    report = {"schema": "xc2duo-p4-replay-audit@1", "tag": args.tag, "prefix": args.prefix,
              "existence_dimension_only": True, "semantic_pass": False,
              "note": "Only checks presence, PNG dimensions and hashes. It does not assert that a labelled screenshot actually shows the intended window or marker; semantic misses are recorded in device-summary.json and REPORT.md.",
              "total": len(rows), "passed": len(rows) - sum(1 for r in rows if not r["ok"]),
              "failed": sum(1 for r in rows if not r["ok"]), "rows": rows, "errors": errors}
    out = ev / "analysis" / f"{args.tag}-replay-evidence-audit.json"
    out.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"tag": args.tag, "total": report["total"], "passed": report["passed"],
                      "failed": report["failed"], "errors": errors}, ensure_ascii=False, indent=2))
    return 0 if report["failed"] == 0 and not errors else 1


if __name__ == "__main__":
    raise SystemExit(main())

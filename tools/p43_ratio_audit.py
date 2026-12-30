#!/usr/bin/env python3
"""Quantify P4 canvas black bars from a raw display2 screenshot (read-only)."""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from PIL import Image


def fit_rect(src_w: int, src_h: int, pane_w: int, pane_h: int) -> dict:
    scale = min(pane_w / src_w, pane_h / src_h)
    w, h = src_w * scale, src_h * scale
    x, y = (pane_w - w) / 2.0, (pane_h - h) / 2.0
    return {
        "content_w": round(w, 3), "content_h": round(h, 3),
        "bar_left_right_each": round(x, 3), "bar_top_bottom_each": round(y, 3),
        "filled_width_fraction": round(w / pane_w, 5),
        "filled_area_fraction": round(w * h / (pane_w * pane_h), 5),
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--screenshot", required=True)
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    im = Image.open(args.screenshot).convert("RGB")
    w, h = im.size
    px = im.load()
    cols = [x for x in range(w) if any(px[x, y] != (0, 0, 0) for y in range(0, h, 4))]
    rows = [y for y in range(h) if any(px[x, y] != (0, 0, 0) for x in range(0, w, 4))]
    pure_cols = [x for x in range(w) if all(px[x, y] == (0, 0, 0) for y in range(h))]
    manifest = json.loads(Path(args.manifest).read_text(encoding="utf-8"))
    cw, ch = int(manifest["canvas_w"]), int(manifest["canvas_h"])
    alt = manifest.get("canvas_alt") or {}
    obj = {
        "schema": "xc2-duo/p43-ratio-audit@1",
        "device": "Retroid Pocket Duo Lite Plus / Android 16 / display2 1280x960 (4:3)",
        "measured_p4_2_screenshot": {
            "file": Path(args.screenshot).name, "size": [w, h],
            "nonblack_bbox": [min(cols), min(rows), max(cols), max(rows)],
            "content_wh": [max(cols) - min(cols) + 1, max(rows) - min(rows) + 1],
            "pure_black_columns": len(pure_cols),
            "bar_left": min(cols), "bar_right": w - 1 - max(cols),
            "bar_top": min(rows), "bar_bottom": h - 1 - max(rows),
        },
        "p4_2_config": {"canvas": [1240, 1080], "aspect": round(1240 / 1080, 6)},
        "expected_p4_2_contain_fit_in_1280x960": fit_rect(1240, 1080, 1280, 960),
        "p4_3_config": {"canvas_w": cw, "canvas_h": ch, "canvas_alt": alt},
        "expected_p4_3_default_contain_fit_in_1280x960": fit_rect(cw, ch, 1280, 960),
        "proportions": {
            "1280x960_4_3": {f"{cw}x{ch}": fit_rect(cw, ch, 1280, 960),
                              "1240x1080": fit_rect(1240, 1080, 1280, 960)},
            "1240x1080_8_7": {f"{cw}x{ch}": fit_rect(cw, ch, 1240, 1080),
                               "1240x1080": fit_rect(1240, 1080, 1240, 1080)},
            "1920x1080_16_9": {f"{cw}x{ch}": fit_rect(cw, ch, 1920, 1080),
                                "1240x1080": fit_rect(1240, 1080, 1920, 1080),
                                "1920x1080": fit_rect(1920, 1080, 1920, 1080)},
        },
        "root_cause": "8:7 logical canvas letterboxed in the 4:3 1280x960 display2 pane; "
                      "measured 89 px pure-black columns each side match contain-fit 88.9 px",
        "chosen_fix": "default 1440x1080 (4:3) + canvas_alt narrow 1240x1080; module renders "
                      "native 1440x1080 and uses @screen.canvas_alt for the 1240 alternate",
    }
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(obj, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

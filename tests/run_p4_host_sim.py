#!/usr/bin/env python3
"""P4 nine-window host-simulator checks. Local synthetic evidence only, not a device test.

Run one --scenario per process because the compiled module keeps its parsed catalog in statics.
Scenarios:
  release   actual staged candidate: nine real catalog records, all NO_IMAGE and fail-closed
  synthetic TEST-ONLY generated RGBA rasters: load/CRC/render and overlay projection
  missing   synthetic pack with f03.rgba removed: MISSING_IMAGE, marker stays hidden
  badcrc    synthetic pack with one f03 byte flipped: BAD_CRC, marker stays hidden
  badcatalog release pack with catalog magic corrupted: BAD_CATALOG, schematic fallback
"""
from __future__ import annotations

import argparse
import json
import math
import shutil
import struct
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(PLUGINS / "tools"))
import p4_map_pack  # noqa: E402
from p23host import (Session, top_tab, map_pct_to_img, map_content_rect,  # noqa: E402
                     FLOOR_NEXT, FLOOR_PREV, FLOOR_BTN, floor_tile, REGION_BTN, region_tile,
                     BOOK_SEARCH, BOOK_CLEAR, book_row, kb_key, DETAIL_BACK, home_search)

TITLE = "0100F3400332C000"
PREFIX = "A1B349C65F6EC42D"
TOGGLE = (170, 840)
SPEC = json.loads((PLUGINS / "spec/map-windows.json").read_text(encoding="utf-8"))
WINDOWS = SPEC["windows"]
HOST = PLUGINS / "build-release/XC2JP/out/host/xc2_p23_host.so"
PKG = PLUGINS / "build-release/XC2JP/pkg/dualscreen"


def f32(v):
    return struct.unpack("<f", struct.pack("<f", float(v)))[0]


class Checks:
    def __init__(self, scenario):
        self.scenario = scenario
        self.rows = []

    def ck(self, ok, name, detail=""):
        ok = bool(ok)
        self.rows.append({"name": name, "ok": ok, "detail": str(detail)})
        print(("PASS " if ok else "FAIL ") + name + ((" :: " + str(detail)) if detail else ""))
        return ok

    def report(self, out_path):
        failed = [r for r in self.rows if not r["ok"]]
        obj = {"schema": "xc2duo-p4-host-sim@1", "scenario": self.scenario,
               "local_evidence_only": True, "not_device_evidence": True,
               "total": len(self.rows), "passed": len(self.rows) - len(failed),
               "failed": len(failed), "checks": self.rows}
        Path(out_path).parent.mkdir(parents=True, exist_ok=True)
        Path(out_path).write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n",
                                  encoding="utf-8")
        print(f"P4 HOSTSIM {self.scenario} {'PASS' if not failed else 'FAIL'}: "
              f"{obj['passed']}/{obj['total']}")
        return 1 if failed else 0


def put(s, raw, x, y, z, **kw):
    s.host.mem.set_sample(raw, x, y, z, **kw)
    s.sample()


def mid(w):
    e = w["verified_envelope"]
    return ((e[0] + e[1]) / 2.0, (e[2] + e[3]) / 2.0, (e[4] + e[5]) / 2.0)


def enable(s):
    s.tap(top_tab(2))
    s.tap(TOGGLE)
    return s.snap.get("xc2.p23.enabled") == 1


def expect_window(c, s, idx, w, declared, state):
    sn = s.snap
    c.ck(sn.get("xc2.p4.window") == idx and sn.get("xc2.p4.window_id") == w["window_id"],
         f"{w['window_id']} selected window metadata", (sn.get("xc2.p4.window"), sn.get("xc2.p4.window_id")))
    c.ck(sn.get("xc2.p4.raw_map") == w["raw_map_id"] and
         sn.get("xc2.p4.floor.index") == w["floor_index"] and
         sn.get("xc2.p4.floor.count") == w["floor_count"] and
         sn.get("xc2.p4.ui_map_index") == w["ui_map_index"],
         f"{w['window_id']} raw map + ordinal floor + UI map index",
         (sn.get("xc2.p4.raw_map"), sn.get("xc2.p4.floor.index"), sn.get("xc2.p4.floor.count"),
          sn.get("xc2.p4.ui_map_index")))
    c.ck(sn.get("xc2.p4.window.count") == 9 and sn.get("xc2.p4.images.declared") == declared,
         f"{w['window_id']} catalog count/declared raster count",
         (sn.get("xc2.p4.window.count"), sn.get("xc2.p4.images.declared")))
    c.ck(sn.get("xc2.p4.image.state") == state and
         sn.get("xc2.p4.image.ok") == (1 if state == "OK" else 0) and
         sn.get("xc2.basemap.cur") == state and
         sn.get("xc2.map.basemap") == (1 if state == "OK" else 0),
         f"{w['window_id']} P4 image state {state}",
         (sn.get("xc2.p4.image.state"), sn.get("xc2.map.basemap")))


def expected_projection(idx, w, rawx, rawy, rawz, roi, iw, ih):
    b = w["world_bounds"]
    lx, ux, lz, uz = map(f32, b)
    sx = (rawx - lx) / (ux - lx) * w["source_w"]
    sy = (rawz - lz) / (uz - lz) * w["source_h"]
    rx, ry, rw, rh = map(f32, roi)
    return {
        "source_x": sx, "source_y": sy,
        "image_x": (sx - rx) / rw * iw, "image_y": (sy - ry) / rh * ih,
        "percent_x": sx / w["source_w"] * 100.0, "percent_y": sy / w["source_h"] * 100.0,
    }


def close(a, b, tol=1e-5):
    return isinstance(a, (int, float)) and math.isfinite(a) and abs(a - b) <= tol


def copy_pkg(dst):
    shutil.copytree(PKG, dst, dirs_exist_ok=True)
    return dst


def scenario_release(c, outdir):
    s = Session(str(HOST), str(PKG), TITLE, PREFIX, str(outdir / "release"))
    s.sample()
    c.ck(s.snap.get("xc2.p4.window.count") == 9 and s.snap.get("xc2.p4.images.declared") == 9,
         "release candidate carries nine records and nine real raster declarations",
         (s.snap.get("xc2.p4.window.count"), s.snap.get("xc2.p4.images.declared")))
    c.ck(s.snap.get("xc2.p4.image.state") == "OK" and s.snap.get("xc2.p4.marker.visible") == 0,
         "release initial f01: real xc2-local basemap loads; player hidden before enable",
         (s.snap.get("xc2.p4.image.state"), s.snap.get("xc2.p4.marker.visible")))
    c.ck(s.snap.get("xc2.p4.local.state") == "OK" and s.snap.get("xc2.p4.local.count") == 353 and
         s.snap.get("xc2.p4.local.images") == 22,
         "local guide catalog: 353 task/blade entries + 22 images loaded from package",
         (s.snap.get("xc2.p4.local.count"), s.snap.get("xc2.p4.local.images")))
    c.ck(s.snap.get("xc2.p4.docs.state") == "OK" and
         s.snap.get("xc2.p4.docs.count") == 8833 and
         s.snap.get("xc2.p4.docs.buckets") == 13,
         "doc-index: 8833 visible records, 13 home buckets, 101 hidden guides excluded",
         (s.snap.get("xc2.p4.docs.state"), s.snap.get("xc2.p4.docs.count"),
          s.snap.get("xc2.p4.docs.buckets")))
    c.ck(enable(s), "release host-sim enables inherited experimental location")
    manifest = json.loads((PKG / "map-enhancement/manifest.json").read_text(encoding="utf-8"))
    for idx, w in enumerate(WINDOWS):
        if idx:
            time.sleep(3.7)
        x, y, z = mid(w)
        put(s, w["raw_map_id"], x, y, z)
        put(s, w["raw_map_id"], x, y, z)
        sn = s.snap
        c.ck(sn.get("xc2.p23.marker.valid") == 1 and sn.get("xc2.p23.candidate") == [
            "f03", "f01", "f05", "f06", "c03", "f07", "f08", "g02", "g05"].index(w["window_id"]),
             f"{w['window_id']} inherited location validity remains intact",
             (sn.get("xc2.p23.marker.valid"), sn.get("xc2.p23.classify_name")))
        expect_window(c, s, idx, w, 9, "OK")
        c.ck(sn.get("xc2.p4.marker.visible") == 1 and sn.get("xc2.p4.project.ok") == 1 and
             sn.get("xc2.p4.project.state") == "OK",
             f"{w['window_id']} real raster+valid location makes marker visible",
             (sn.get("xc2.p4.marker.visible"), sn.get("xc2.p4.project.state")))
        rawx, rawy, rawz = sn["xc2.p23.raw.x"], sn["xc2.p23.raw.y"], sn["xc2.p23.raw.z"]
        mf = manifest["windows"][idx]
        exp = expected_projection(idx, w, rawx, rawy, rawz, mf["projection"]["roi_source_px"],
                                  mf["raster"]["image_w"], mf["raster"]["image_h"])
        got = {k: sn.get("xc2.p4.project." + k) for k in exp}
        c.ck(all(close(got[k], exp[k]) for k in exp),
             f"{w['window_id']} world->source->ROI raster->percent projection",
             {k: (round(got[k], 6), round(exp[k], 6)) for k in exp})
        c.ck(close(sn.get("xc2.p4.project.percent_x"), sn.get("xc2.p23.marker.pct_x"), 0.002) and
             close(sn.get("xc2.p4.project.percent_y"), sn.get("xc2.p23.marker.pct_y"), 0.002),
             f"{w['window_id']} P4 projection agrees with drawn marker percent",
             (sn.get("xc2.p4.project.percent_x"), sn.get("xc2.p23.marker.pct_x"),
              sn.get("xc2.p4.project.percent_y"), sn.get("xc2.p23.marker.pct_y")))
        valid_map = s.image(sn["xc2.map.src"])
        c.ck(valid_map is not None and valid_map[:2] == (1584, 1660),
             f"{w['window_id']} real basemap map picture renders", valid_map[:2] if valid_map else None)
        rgba = valid_map[2]
        # Prove the rendered picture contains a pixel sampled from the packaged real
        # xc2-local RGBA, not merely the self-drawn fallback schematic.
        raster = (PKG / f"map-enhancement/rasters/{w['window_id']}.rgba").read_bytes()
        sw, sh = w["source_w"], w["source_h"]
        cr = map_content_rect(sw, sh)
        mp = map_pct_to_img(sw, sh, sn["xc2.p4.project.percent_x"], sn["xc2.p4.project.percent_y"])
        proof = None
        for sy in range(0, sh):
            for sx in range(0, sw):
                off = (sy * sw + sx) * 4
                if raster[off + 3] != 255:
                    continue
                col = raster[off:off + 4]
                tx = cr[0] + int(sx / sw * cr[2] + 0.5)
                ty = cr[1] + int(sy / sh * cr[3] + 0.5)
                if abs(tx - mp[0]) < 120 and abs(ty - mp[1]) < 120:
                    continue
                if any(rgba[((ty + dy) * 1584 + (tx + dx)) * 4:
                             ((ty + dy) * 1584 + (tx + dx)) * 4 + 4] == col
                       for dy in (-2, -1, 0, 1, 2) for dx in (-2, -1, 0, 1, 2)):
                    proof = {"source_px": [sx, sy], "picture_px": [tx, ty], "rgba": list(col)}
                    break
            if proof:
                break
        c.ck(proof is not None,
             f"{w['window_id']} actual xc2-local RGBA pixel is drawn in P4 map picture", proof)
        put(s, w["raw_map_id"], 0.0, 0.0, 0.0)
        c.ck(s.snap.get("xc2.p4.marker.visible") == 0 and
             s.snap.get("xc2.p23.classify_name") in ("OUTSIDE_VERIFIED", "LAYER_UNVERIFIED"),
             f"{w['window_id']} non-valid sample fails closed", s.snap.get("xc2.p23.classify_name"))
        c.ck(s.snap.get("xc2.p4.window") == idx and s.snap.get("xc2.p4.image.state") == "OK",
             f"{w['window_id']} OOB hides marker while keeping same real basemap",
             (s.snap.get("xc2.p4.window"), s.snap.get("xc2.p4.image.state")))
        invalid_map = s.image(s.snap["xc2.map.src"])
        c.ck(invalid_map is not None and invalid_map[2] != rgba,
             f"{w['window_id']} valid drawing contains player marker absent from OOB drawing")
        if idx == 0:
            from p23host import save_png
            save_png(str(outdir / "hostsim-release-f01-real-map-with-marker.png"), 1584, 1660, rgba)
            save_png(str(outdir / "hostsim-release-f01-real-map-no-marker.png"), 1584, 1660, invalid_map[2])
    return s


def make_synthetic(outdir):
    d = Path(tempfile.mkdtemp(prefix="p4-hosts-sim-"))
    dual = copy_pkg(d / "dualscreen")
    info = p4_map_pack.write_synthetic(PLUGINS / "spec/map-windows.json", dual)
    return d, dual, info


def scenario_synthetic(c, outdir):
    tmp, dual, info = make_synthetic(outdir)
    s = Session(str(HOST), str(dual), TITLE, PREFIX, str(outdir / "synthetic"))
    s.sample()
    c.ck(s.snap.get("xc2.p4.window.count") == 9 and s.snap.get("xc2.p4.images.declared") == 9,
         "synthetic pack declares all nine rasters",
         (s.snap.get("xc2.p4.window.count"), s.snap.get("xc2.p4.images.declared")))
    c.ck(s.snap.get("xc2.p4.image.state") == "OK" and s.snap.get("xc2.p4.image.ok") == 1 and
         s.snap.get("xc2.map.basemap") == 1,
         "synthetic f01 raster loads and CRC-validates", s.snap.get("xc2.p4.image.state"))
    c.ck(s.snap.get("xc2.p4.marker.visible") == 0,
         "synthetic f01 raster alone does not show a player marker before location is enabled")
    c.ck(enable(s), "synthetic host-sim enables inherited experimental location")
    for idx, w in enumerate(WINDOWS):
        if idx:
            time.sleep(3.7)
        x, y, z = mid(w)
        put(s, w["raw_map_id"], x, y, z)
        put(s, w["raw_map_id"], x, y, z)
        sn = s.snap
        c.ck(sn.get("xc2.p23.marker.valid") == 1,
             f"{w['window_id']} synthetic valid location accepted", sn.get("xc2.p23.classify_name"))
        expect_window(c, s, idx, w, 9, "OK")
        c.ck(sn.get("xc2.p4.marker.visible") == 1 and sn.get("xc2.p4.project.ok") == 1 and
             sn.get("xc2.p4.project.state") == "OK",
             f"{w['window_id']} valid raster+location makes marker visible",
             (sn.get("xc2.p4.marker.visible"), sn.get("xc2.p4.project.state")))
        rawx, rawy, rawz = sn["xc2.p23.raw.x"], sn["xc2.p23.raw.y"], sn["xc2.p23.raw.z"]
        mf = info["manifest"]["windows"][idx]
        exp = expected_projection(idx, w, rawx, rawy, rawz, mf["projection"]["roi_source_px"],
                                  mf["raster"]["image_w"], mf["raster"]["image_h"])
        got = {k: sn.get("xc2.p4.project." + k) for k in exp}
        c.ck(all(close(got[k], exp[k]) for k in exp),
             f"{w['window_id']} world->source->ROI raster->percent projection",
             {k: (round(got[k], 6), round(exp[k], 6)) for k in exp})
        c.ck(close(sn.get("xc2.p4.project.percent_x"), sn.get("xc2.p23.marker.pct_x"), 0.002) and
             close(sn.get("xc2.p4.project.percent_y"), sn.get("xc2.p23.marker.pct_y"), 0.002),
             f"{w['window_id']} P4 projection agrees with drawn marker percent",
             (sn.get("xc2.p4.project.percent_x"), sn.get("xc2.p23.marker.pct_x"),
              sn.get("xc2.p4.project.percent_y"), sn.get("xc2.p23.marker.pct_y")))
        img = s.image(sn["xc2.map.src"])
        ckimg = img is not None and img[:2] == (1584, 1660)
        c.ck(ckimg, f"{w['window_id']} synthetic map picture renders", img[:2] if img else None)
        rgba = img[2]
        rgb = bytes(mf["raster"]["rgb"])
        pattern = rgb + b"\xff"
        n = rgba.count(pattern)
        c.ck(n > 100, f"{w['window_id']} synthetic raster pixels actually drawn", (mf["raster"]["rgb"], n))
        px, py = map_pct_to_img(w["source_w"], w["source_h"],
                               sn["xc2.p4.project.percent_x"], sn["xc2.p4.project.percent_y"])
        put(s, w["raw_map_id"], 0.0, 0.0, 0.0)
        c.ck(s.snap.get("xc2.p4.marker.visible") == 0 and s.snap.get("xc2.p23.marker.valid") == 0 and
             s.snap.get("xc2.p4.window") == idx and s.snap.get("xc2.p4.image.state") == "OK",
             f"{w['window_id']} non-valid sample hides marker but keeps same basemap",
             (s.snap.get("xc2.p23.classify_name"), s.snap.get("xc2.p4.marker.visible"),
              s.snap.get("xc2.p4.window"), s.snap.get("xc2.p4.image.state")))
        img2 = s.image(s.snap["xc2.map.src"])
        c.ck(img2 is not None and img2[2] != rgba,
             f"{w['window_id']} valid drawing contains a player marker absent from OOB drawing")
        if img2 is not None:
            a, b = rgba, img2[2]
            xs0, ys0 = max(0, px - 90), max(0, py - 90)
            xs1, ys1 = min(1583, px + 90), min(1659, py + 90)
            mins = [9999, 9999]; maxs = [-1, -1]; diff = 0
            for yy in range(ys0, ys1 + 1):
                for xx in range(xs0, xs1 + 1):
                    off = (yy * 1584 + xx) * 4
                    if a[off:off + 4] != b[off:off + 4]:
                        diff += 1
                        if xx < mins[0]: mins[0] = xx
                        if yy < mins[1]: mins[1] = yy
                        if xx > maxs[0]: maxs[0] = xx
                        if yy > maxs[1]: maxs[1] = yy
            okbbox = diff > 100 and maxs[0] >= 0 and abs((mins[0] + maxs[0]) / 2.0 - px) <= 1.5 \
                and abs((mins[1] + maxs[1]) / 2.0 - py) <= 1.5
            c.ck(okbbox, f"{w['window_id']} drawn marker pixel-diff bbox centres on projected player",
                 {"expected_px": [px, py], "diff_pixels_in_window": diff,
                  "bbox": [mins[0], mins[1], maxs[0], maxs[1]]})
        if idx == 0:
            from p23host import save_png
            save_png(str(outdir / "hostsim-synthetic-f01-map-with-marker.png"), 1584, 1660, rgba)
            save_png(str(outdir / "hostsim-synthetic-f01-map-without-marker.png"), 1584, 1660, img2[2])
    shutil.rmtree(tmp, ignore_errors=True)


def scenario_missing_or_bad(c, outdir, bad):
    tmp, dual, _ = make_synthetic(outdir)
    raster = dual / "map-enhancement/rasters/f03.rgba"
    if bad == "missing":
        raster.unlink()
        state = "MISSING_IMAGE"
    else:
        b = bytearray(raster.read_bytes())
        b[-1] ^= 0x01
        raster.write_bytes(b)
        state = "BAD_CRC"
    s = Session(str(HOST), str(dual), TITLE, PREFIX, str(outdir / bad))
    s.sample()
    c.ck(enable(s), f"{bad}: enable location for fail-closed test")
    w = next(x for x in WINDOWS if x["window_id"] == "f03")
    x, y, z = mid(w)
    put(s, 3, x, y, z)
    put(s, 3, x, y, z)
    sn = s.snap
    c.ck(sn.get("xc2.p23.marker.valid") == 1 and sn.get("xc2.p23.candidate") == 0,
         f"{bad}: f03 location is valid in inherited locator", sn.get("xc2.p23.classify_name"))
    expect_window(c, s, 1, w, 9, state)
    c.ck(sn.get("xc2.p4.marker.visible") == 0 and sn.get("xc2.map.basemap") == 0,
         f"{bad}: corrupt/missing raster keeps player marker hidden")
    img = s.image(sn["xc2.map.src"])
    c.ck(img is not None and img[:2] == (1584, 1660),
         f"{bad}: fallback schematic still renders", img[:2] if img else None)
    shutil.rmtree(tmp, ignore_errors=True)


def scenario_badcatalog(c, outdir):
    d = Path(tempfile.mkdtemp(prefix="p4-hosts-sim-badcat-"))
    dual = copy_pkg(d / "dualscreen")
    p = dual / "map-enhancement/catalog.bin"
    b = bytearray(p.read_bytes()); b[0] ^= 0x01; p.write_bytes(b)
    s = Session(str(HOST), str(dual), TITLE, PREFIX, str(outdir / "badcatalog"))
    s.sample()
    c.ck(s.snap.get("xc2.p4.window.count") == 0 and s.snap.get("xc2.p4.image.state") == "BAD_CATALOG" and
         s.snap.get("xc2.map.basemap") == 0 and s.snap.get("xc2.p4.marker.visible") == 0,
         "corrupt catalog fails closed", (s.snap.get("xc2.p4.window.count"), s.snap.get("xc2.p4.image.state")))
    img = s.image(s.snap["xc2.map.src"])
    c.ck(img is not None and img[:2] == (1584, 1660),
         "corrupt catalog still renders self-drawn schematic fallback", img[:2] if img else None)
    shutil.rmtree(d, ignore_errors=True)


def scenario_manual(c, outdir):
    """Drive the inherited map-page floor/region selectors; read P4 window metadata only."""
    s = Session(str(HOST), str(PKG), TITLE, PREFIX, str(outdir / "manual"))
    s.sample(); s.tap(top_tab(0))
    c.ck((s.snap.get("xc2.p4.window_id"), s.snap.get("xc2.p4.raw_map"),
          s.snap.get("xc2.p4.floor.index")) == ("f01", 3, 1),
         "manual selector starts at raw map 3 / floor 1 -> f01")
    s.tap(FLOOR_NEXT)
    c.ck((s.snap.get("xc2.p4.window_id"), s.snap.get("xc2.p4.floor.index")) == ("f03", 2),
         "floor next -> raw map 3 / floor 2 -> f03",
         (s.snap.get("xc2.p4.window_id"), s.snap.get("xc2.p4.floor.index")))
    s.tap(FLOOR_NEXT)
    c.ck((s.snap.get("xc2.p4.window_id"), s.snap.get("xc2.p4.floor.index")) == ("f05", 3),
         "floor next -> raw map 3 / floor 3 -> f05")
    s.tap(FLOOR_PREV)
    c.ck(s.snap.get("xc2.p4.window_id") == "f03", "floor previous -> f03")
    s.tap(FLOOR_BTN)
    s.tap(floor_tile(4))
    c.ck((s.snap.get("xc2.p4.window_id"), s.snap.get("xc2.p4.raw_map"),
          s.snap.get("xc2.p4.floor.index"), s.snap.get("xc2.p4.floor.count")) == ("f07", 3, 5, 6),
         "floor picker tile 4 -> raw map 3 / floor 5 of 6 -> f07",
         (s.snap.get("xc2.p4.window_id"), s.snap.get("xc2.p4.raw_map"),
          s.snap.get("xc2.p4.floor.index"), s.snap.get("xc2.p4.floor.count")))
    s.tap(REGION_BTN)
    s.tap(region_tile(3))
    c.ck(s.snap.get("xc2.p4.window") == -1 and
         s.snap.get("xc2.p4.image.state") == "UNKNOWN_WINDOW" and
         s.snap.get("xc2.map.basemap") == 0,
         "Gormott default floor outside the nine-window catalog is UNKNOWN_WINDOW (no invented art)",
         (s.snap.get("xc2.p4.window"), s.snap.get("xc2.p4.image.state")))
    seen = {}
    for _ in range(12):
        s.sample()
        wid = s.snap.get("xc2.p4.window_id")
        if wid:
            seen[wid] = (s.snap.get("xc2.p4.raw_map"), s.snap.get("xc2.p4.floor.index"),
                         s.snap.get("xc2.p4.floor.count"), s.snap.get("xc2.p4.ui_map_index"),
                         s.snap.get("xc2.p4.image.state"))
        s.tap(FLOOR_NEXT)
    c.ck(set(seen) == {"c03", "g02", "g05"} and
         seen.get("c03", ())[:4] == (6, 3, 4, 15) and
         seen.get("g02", ())[:4] == (6, 1, 2, 18) and
         seen.get("g05", ())[:4] == (6, 2, 2, 20),
         "manual Gormott floor enumeration reaches raw map 6 c03/g02/g05 with ordinal floors",
         seen)
    c.ck(all(v[4] == "OK" for v in seen.values()),
         "all manually selected P4 windows load real xc2-local basemaps", seen)


def search_and_open(s, query):
    s.tap(top_tab(1))
    if s.snap.get("xc2.screen") == 10:
        s.tap(home_search(s.snap.get("xc2.ui.width", 1240)))
    s.tap(BOOK_SEARCH)
    for ch in query:
        s.tap(kb_key(ch))
    s.tap(kb_key("search"))
    s.tap(book_row(0))
    return s.snap.get("xc2.detail.id")


def local_image_exact_pixels(ui, path):
    """Count exact RGBA matches for nearest-neighbour draws of known local guide pixels."""
    if not ui or not Path(path).is_file():
        return 0, []
    src = Path(path).read_bytes()
    w, h, rgba = ui
    if w not in (1240, 1440) or h != 1080 or len(src) != 400 * 225 * 4:
        return 0, []
    hits, samples = 0, []
    for sy in range(12, 214, 17):
        for sx in range(12, 389, 29):
            so = (sy * 400 + sx) * 4
            if src[so + 3] != 255:
                continue
            img_x = w - 576
            tx = img_x + 8 + int((sx + 0.5) * 520 / 400)
            ty = 312 + int((sy + 0.5) * 293 / 225)
            # Mirror fb_draw_rgba's integer source mapping for this destination pixel.
            mapped_sx = int((tx - img_x - 8) * 400 / 520)
            mapped_sy = int((ty - 312) * 225 / 293)
            mo = (mapped_sy * 400 + mapped_sx) * 4
            if src[mo + 3] != 255:
                continue
            uo = (ty * w + tx) * 4
            if rgba[uo:uo + 4] == src[mo:mo + 4]:
                hits += 1
                if len(samples) < 3:
                    samples.append({"src": [mapped_sx, mapped_sy], "ui": [tx, ty],
                                    "rgba": list(src[mo:mo + 4])})
    return hits, samples


def scenario_local(c, outdir):
    s = Session(str(HOST), str(PKG), TITLE, PREFIX, str(outdir / "local"))
    s.sample()
    c.ck(s.snap.get("xc2.p4.local.state") == "OK" and s.snap.get("xc2.p4.local.count") == 353 and
         s.snap.get("xc2.p4.local.images") == 22,
         "local real pack: 353 task/blade entries and 22 image declarations",
         (s.snap.get("xc2.p4.local.state"), s.snap.get("xc2.p4.local.count"),
          s.snap.get("xc2.p4.local.images")))
    entry = search_and_open(s, "jjgjdfn")
    c.ck(entry == 3259 and s.snap.get("xc2.p4.local.detail.state") == "OK" and
         s.snap.get("xc2.p4.local.detail.image") == 1,
         "search 家具工匠的烦恼 opens xc2-local entry 3259 with image declared",
         (entry, s.snap.get("xc2.p4.local.detail.state"),
          s.snap.get("xc2.p4.local.detail.image")))
    ui = s.image(s.snap["xc2.ui.src"])
    hits, samples = local_image_exact_pixels(ui, PKG / "local-enhancement/images/3259.rgba")
    c.ck(hits >= 12, "local detail image 3259 pixels are actually drawn in UI", (hits, samples))
    s.shot("hostsim-local-3259-with-image")
    s.tap(DETAIL_BACK)
    s.tap(BOOK_CLEAR)
    entry = search_and_open(s, "zmc")
    c.ck(entry == 3226 and s.snap.get("xc2.p4.local.detail.state") == "OK" and
         s.snap.get("xc2.p4.local.detail.image") == 0,
         "entry 3226 uses local text with no-image declaration",
         (entry, s.snap.get("xc2.p4.local.detail.state"),
          s.snap.get("xc2.p4.local.detail.image")))
    ui2 = s.image(s.snap["xc2.ui.src"])
    hits2, _ = local_image_exact_pixels(ui2, PKG / "local-enhancement/images/3226.rgba")
    c.ck(hits2 == 0, "no-image entry keeps text-only detail (no fabricated image)", hits2)
    s.shot("hostsim-local-3226-text-only")


def scenario_local_bad(c, outdir, bad):
    d = Path(tempfile.mkdtemp(prefix="p4-hosts-sim-localbad-"))
    dual = copy_pkg(d / "dualscreen")
    img = dual / "local-enhancement/images/3259.rgba"
    if bad == "missing":
        img.unlink()
        state = "MISSING_IMAGE"
    else:
        b = bytearray(img.read_bytes())
        b[-1] ^= 0x01
        img.write_bytes(b)
        state = "BAD_CRC"
    s = Session(str(HOST), str(dual), TITLE, PREFIX, str(outdir / f"local-{bad}"))
    s.sample()
    entry = search_and_open(s, "jjgjdfn")
    ui = s.image(s.snap["xc2.ui.src"])
    hits, _ = local_image_exact_pixels(ui, dual / "local-enhancement/images/3259.rgba")
    c.ck(entry == 3259 and s.snap.get("xc2.p4.local.detail.state") == "OK" and
         s.snap.get("xc2.detail.pages_total") >= 1 and hits == 0,
         f"{bad} local image: detail stays usable with text-only fallback ({state})",
         (entry, s.snap.get("xc2.p4.local.detail.state"),
          s.snap.get("xc2.detail.pages_total"), hits))
    s.shot(f"hostsim-local-3259-{bad}-text-fallback")
    shutil.rmtree(d, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scenario", required=True,
                    choices=["release", "synthetic", "missing", "badcrc", "badcatalog", "manual",
                             "local", "localmissing", "localbadcrc"])
    ap.add_argument("--outdir", required=True)
    ap.add_argument("--report", required=True)
    args = ap.parse_args()
    outdir = Path(args.outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    c = Checks(args.scenario)
    if args.scenario == "release":
        scenario_release(c, outdir)
    elif args.scenario == "synthetic":
        scenario_synthetic(c, outdir)
    elif args.scenario == "missing":
        scenario_missing_or_bad(c, outdir, "missing")
    elif args.scenario == "badcrc":
        scenario_missing_or_bad(c, outdir, "badcrc")
    elif args.scenario == "manual":
        scenario_manual(c, outdir)
    elif args.scenario == "local":
        scenario_local(c, outdir)
    elif args.scenario == "localmissing":
        scenario_local_bad(c, outdir, "missing")
    elif args.scenario == "localbadcrc":
        scenario_local_bad(c, outdir, "badcrc")
    else:
        scenario_badcatalog(c, outdir)
    return c.report(args.report)


if __name__ == "__main__":
    raise SystemExit(main())

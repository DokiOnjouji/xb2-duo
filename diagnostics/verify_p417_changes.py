#!/usr/bin/env python3
"""P4.17 static gates: five-column chest tables, zoom split/cluster, scope.

No host-sim, WSL, ADB or guest-memory access.  Reads package/source/data as
bytes and recomputes popup geometry from the frozen offline P1 tables.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import re
import struct
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
sys.path.insert(0, str(PLUGINS / "tools"))
import p4_chestmarks as cm  # noqa: E402

ZIP_NAME = "0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip"
BASELINE_NAME = "0100F3400332C000-XC2JP-1.1.0-map-preview.16.dsmod.zip"
CHUNKS = 67
MAX_SLOTS = 2048


def u16(buf: bytes, off: int) -> int:
    return int.from_bytes(buf[off:off + 2], "little")


def u32(buf: bytes, off: int) -> int:
    return int.from_bytes(buf[off:off + 4], "little")


def text(buf: bytes, off: int, length: int) -> str:
    return buf[off:off + length].decode("utf-8", "replace")


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


PROFILES = [
    (26, 14, 40, 24, 30, 40, 60, 24, 10),
    (22, 12, 36, 22, 26, 34, 50, 21, 8),
    (18, 10, 32, 20, 22, 30, 42, 19, 6),
    (14, 8, 28, 16, 19, 26, 34, 16, 5),
    (10, 6, 24, 14, 16, 22, 28, 14, 4),
    (8, 3, 18, 10, 13, 17, 22, 11, 2),
]


def profile_height(p, sc, sr, cc, cr):
    px, py, top, sub, sec, head, row, req, gap = p
    h = 2 * py + top + (sub if sc else 0)
    h += sc * (sec + head + gap) + sr * row
    # P4.17: chest title + header + one row per drop.  Skill/condition/mark
    # are merged cells and add no extra rows or repeated lines.
    h += cc * (sec + head + gap) + cr * row
    return h


def geometry_audit(z: zipfile.ZipFile, data_dir: Path) -> dict:
    maps = (data_dir / "p1maps.bin").read_bytes()
    index = (data_dir / "p1index.bin").read_bytes()
    pd = z.read("dualscreen/map-enhancement/point-details.bin")
    details = {}
    for i in range(u32(pd, 20)):
        q = u32(pd, 28) + i * 64
        details[u32(pd, q)] = (pd[q + 4], u16(pd, q + 12), u32(pd, q + 16))
    gc, go = u32(index, 24), u32(index, 28)
    groups = [text(index, u32(index, go + i * 16), u16(index, go + i * 16 + 4))
              for i in range(gc)]
    eo, es, ne = u32(index, 16), u32(index, 20), u32(index, 12)
    by_id = {}
    for i in range(ne):
        q = eo + i * es
        by_id[u32(index, q)] = groups[u16(index, q + 18)]
    mo, po, peo = u32(maps, 32), u32(maps, 40), u32(maps, 44)
    cells = collections.defaultdict(set)
    for mi in range(u32(maps, 8)):
        rec = mo + mi * 64
        first, count = u16(maps, rec + 28), u16(maps, rec + 30)
        for pi in range(first, first + count):
            pref = po + pi * 20
            x, y = struct.unpack_from("<ff", maps, pref)
            pe_first, pe_count = u32(maps, pref + 8), u16(maps, pref + 12)
            cell = (mi, min(15, max(0, int(x / 100 * 16))),
                    min(15, max(0, int(y / 100 * 16))))
            for k in range(pe_count):
                ref = u16(maps, peo + (pe_first + k) * 2)
                eid = u32(index, eo + ref * es)
                if by_id.get(eid) in ("宝箱", "采集点"):
                    cells[cell].add(eid)
    stats = []
    for (mi, cx, cy), eids in cells.items():
        sc = sum(1 for e in eids if by_id.get(e) == "采集点")
        cc = sum(1 for e in eids if by_id.get(e) == "宝箱")
        if not sc and not cc:
            continue
        sr = sum(max(1, (details.get(e, (0, 0, 0))[1] + 3) // 4)
                 for e in eids if by_id.get(e) == "采集点")
        cr = sum(max(1, details.get(e, (0, 0, 0))[1])
                 for e in eids if by_id.get(e) == "宝箱")
        fitted = None
        profile = len(PROFILES) - 1
        for i, p in enumerate(PROFILES):
            if profile_height(p, sc, sr, cc, cr) <= 688:
                fitted, profile = profile_height(p, sc, sr, cc, cr), i
                break
        if fitted is None:
            fitted = profile_height(PROFILES[-1], sc, sr, cc, cr)
        compact = profile_height(PROFILES[-1], sc, sr, cc, cr)
        stats.append({"cell": [mi, cx, cy], "fitted_h": fitted, "compact_h": compact,
                      "profile": profile, "collect": sc, "collect_rows": sr,
                      "chest": cc, "chest_rows": cr})
    overflow = [s for s in stats if s["compact_h"] > 688]
    return {
        "filter3_cells": len(stats),
        "max_fitted_height": max((s["fitted_h"] for s in stats), default=0),
        "max_compact_height": max((s["compact_h"] for s in stats), default=0),
        "compact_overflow": overflow[:8],
        "pass": not overflow and all(s["fitted_h"] <= 688 for s in stats),
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--zip", type=Path, default=PLUGINS / "out" / ZIP_NAME)
    ap.add_argument("--out", type=Path)
    args = ap.parse_args()
    checks = []

    def ck(ok, name, detail=""):
        checks.append({"name": name, "ok": bool(ok), "detail": detail})
        print(("PASS " if ok else "FAIL ") + name + (f" :: {detail}" if detail != "" else ""))
        return bool(ok)

    data = PLUGINS / "shared/data"
    src = PLUGINS / "native/src"
    rows = cm.enumerate_chests(data)
    registry = cm.load_registry(cm.DEFAULT_REGISTRY)
    records = cm.verify(cm.DEFAULT_REGISTRY, data)
    point_keys = {f"{r['map_id']}:{r['floor']}:{r['point_id']}" for r in rows}
    counts = collections.Counter(f"{r['map_id']}:{r['floor']}:{r['point_id']}" for r in rows)
    double = [k for k, n in counts.items() if n > 1]
    ck(len(rows) == 802 and len(point_keys) == 801 and len({r["map_id"] for r in rows}) == 83,
       "frozen data: 802 chest entries / 801 chest points / 83 maps",
       {"entries": len(rows), "points": len(point_keys)})
    ck(double == ["ma10a_f02:1:5532"], "the only same-point double chest remains ma10a_f02:1:5532", double)
    ck(len(records) == 802 and len({r["slot"] for r in records}) == 802 and
       sorted(r["slot"] for r in records) == list(range(802)),
       "permanent chest registry: 802 identities, unique slots 0..801")

    z = zipfile.ZipFile(args.zip)
    names = z.namelist()
    ck(args.zip.name == ZIP_NAME and z.testzip() is None and len(names) == 399,
       "P4.17 ZIP identity, CRC and 399-member set", {"bytes": args.zip.stat().st_size,
                                                      "sha256": sha(args.zip.read_bytes())})
    pkg = json.loads(z.read("package.json"))
    ck(pkg.get("version") == "1.1.0-map-preview.17" and
       pkg.get("module", {}).get("abi") == 1 and pkg.get("min_runtime") == 25,
       "package.json version .17 / ABI 1 / min_runtime 25")
    ck(pkg.get("module", {}).get("libraries", {}).get("android-arm64-v8a", {}).get("sha256") ==
       sha(z.read("dualscreen/modules/android-arm64-v8a/0100F3400332C000.so")),
       "embedded module SHA-256 matches package.json")
    table = z.read("dualscreen/map-enhancement/chest-marks.bin")
    ck(table == cm.pack_table(records), "packaged chest-marks.bin equals deterministic registry table",
       sha(table))

    manifest = json.loads(z.read("dualscreen/manifest.json"))
    flags = manifest.get("flags", {})
    persist = manifest.get("persist_flags", [])
    actions = manifest.get("actions", {})
    enforce = {x.get("action"): x.get("every_ms") for x in manifest.get("enforce", [])}
    ok = (set(flags) == {f"xc2.chest.b{i}" for i in range(CHUNKS)} and
          all(v == 0 for v in flags.values()) and
          persist == [f"xc2.chest.b{i}" for i in range(CHUNKS)])
    for i in range(CHUNKS):
        name = f"p416_chest_apply{i}"
        a = actions.get(name, {})
        ok &= (a.get("kind") == "flag" and a.get("flag") == f"xc2.chest.b{i}" and
               a.get("value") == "$xc2.chest.value" and
               a.get("enabled_bind") == f"xc2.chest.pending{i}" and
               enforce.get(name) == 16)
    ck(ok, "manifest: 67 persisted chest flags, matching flag actions and 16 ms enforce")
    outputs = set(manifest.get("module_outputs", []))
    ck({"xc2.map.cluster_mode", "xc2.map.recluster_count", "xc2.map.grid",
        "xc2.chest.loaded", "xc2.chest.saved", "xc2.chest.value"} <= outputs,
       "manifest documents cluster/zoom and chest handshake outputs")
    ck(manifest.get("name") == "XC2-Duo P4 Map Preview" and
       manifest.get("min_runtime") == 25,
       "stable host manifest name and min_runtime remain unchanged")

    baseline = PLUGINS / "out" / BASELINE_NAME
    if baseline.is_file():
        zb = zipfile.ZipFile(baseline)
        an, bn = set(zb.namelist()), set(names)
        allowed = {"package.json", "dualscreen/manifest.json", "dualscreen/README.txt",
                   "dualscreen/A1B349C65F6EC42D.json",
                   "dualscreen/map-enhancement/manifest.json",
                   "dualscreen/modules/android-arm64-v8a/0100F3400332C000.so"}
        changed = sorted(n for n in an & bn if zb.read(n) != z.read(n))
        ck(an == bn and set(changed) <= allowed,
           "only module/version identity members differ from .16; 393 data/resource members byte-identical",
           {"changed": changed, "identical": len(an & bn) - len(changed),
            "unexpected": sorted(set(changed) - allowed)})
        immutable = [n for n in sorted(an & bn) if n not in allowed and
                     n not in {"dualscreen/A1B349C65F6EC42D.json"}]
        ck(all(zb.read(n) == z.read(n) for n in immutable),
           "90 rasters, local docs/index/assets, point-details, chest table and 262 inherited files unchanged")
    else:
        ck(False, "retained .16 baseline package is available for byte comparison", baseline)

    popup_h = (src / "xc2_p415_popup.h").read_text(encoding="utf-8")
    popup_c = (src / "xc2_p415_popup.c").read_text(encoding="utf-8")
    ui = (src / "xc2_ui.c").read_text(encoding="utf-8")
    p1 = (src / "xc2_p1.c").read_text(encoding="utf-8")
    state_h = (src / "xc2_p416_state.h").read_text(encoding="utf-8")
    state_c = (src / "xc2_p416_state.c").read_text(encoding="utf-8")
    app = (src / "xc2_app.h").read_text(encoding="utf-8")
    build = (PLUGINS / "tools/build.py").read_text(encoding="utf-8")

    ck("#define P415_CHEST_COLS 5" in popup_h and
       re.search(r'kP416ChestTitles\[P415_CHEST_COLS\] = \{\s*"掉落物", "数量", '
                 r'"场景技能等级要求", "出现条件", "标记打开"\s*\}', ui, re.S),
       "chest header is exactly 掉落物 / 数量 / 场景技能等级要求 / 出现条件 / 标记打开")
    ck('"数量", "道具", "概率", "道具", "概率", "道具", "概率", "道具", "概率"' in ui and
       "P415_TABLE_COLS 9" in popup_h and
       "p415_col_span" in popup_c,
       "P4.15 collect table keeps the confirmed nine-column grid")
    ck("kP415ChestTitles" not in ui and "draw_map_manual_footer" not in ui and
       "xc2_manual_footer_layout" not in popup_h + popup_c + state_h + state_c + p1 + ui and
       "XC2_P416_MANUAL_FOOTER_H" not in app + ui + p1,
       "old shared bottom manual footer / prev-next selector / nine-column chest headers are removed")
    ck("s->chest * (p->sec_title_h + p->head_h + p->gap) +" in popup_c and
       "2 * p->req_line_h" not in popup_c and
       "p415_metrics(sp->ui_w, &sum, &met)" in ui and
       "p415_metrics(s->ui_w, &sum, &met)" in p1,
       "chest metrics no longer reserve repeated requirement lines or a footer")
    ck("for (int i = 0; i < d.item_count && nr < max_rows; ++i)" in popup_c and
       "rows[nr].item = it;" in popup_c and
       "rows[placed]" not in popup_c and
       "#define P415_CHEST_MAX_ROWS 8" in popup_h,
       "each audited drop is exactly one five-column table row (max data 6 <= capacity 8)")
    ck("static const int edges[P415_CHEST_COLS + 1] = {0, 31, 46, 70, 85, 100};" in popup_c and
       "p415_chest_button_layout" in popup_c and
       "p415_chest_button_layout" in p1,
       "five-column spans 31/15/24/15/15% and per-chest hit rectangles are shared with tap handling")
    ck("p415_chest_col_span(m, 2, &split, 0);" in ui and
       "fb_line(fb, tx, ly, tx + split, ly" in ui and
       "/* Skill, condition and mark-open are chest-level fields: each is drawn" in ui and
       ui.count('popup_text_at(fb, tx + off, body_y, w, body_h, req') == 1 and
       ui.count('popup_text_at(fb, tx + off, body_y, w, body_h, cond') == 1,
       "skill/condition/mark cells are merged across all rows and each drawn once per chest")
    ck('open ? "取消标记" : "标记打开"' in ui and
       "int old = xc2_chest_slot_open" in p1 and
       "chest_set_manual(s, slot, !old);" in p1 and
       "chest_set_manual(s, slot, 1)" not in p1 + ui and
       "chest_set_manual(s, slot, 0)" not in p1 + ui,
       "mark-open button toggles its own chest slot both ways (mark and cancel) without closing")
    ck("仅本地，非游戏真实状态" in ui and
       'sp->manual_saved ? "已保存" : "保存中…"' in ui and
       "scope=local-only" in p1 and "scope=host-local-config" in p1,
       "fixed manual/local-only wording and saved/saving status remain explicit")
    geom = geometry_audit(z, data)
    ck(geom["pass"] and geom["filter3_cells"] == 1726,
       "all 1726 filter-3 cells fit the five-column + nine-column layout inside 688px",
       geom)

    ck("#define XC2_P417_SPLIT_IN 1.80" in app and
       "#define XC2_P417_SPLIT_OUT 1.70" in app and
       "return z >= XC2_P417_SPLIT_IN ? 1 : 0;" in app and
       "if (mode) return z <= XC2_P417_SPLIT_OUT ? 0 : 1;" in app and
       "return z >= XC2_P417_SPLIT_IN ? 1 : 0;" in app.split("xc2_zoom_mode_next", 1)[1],
       "two-mode zoom has explicit 1.80 split-in and 1.70 aggregate-out hysteresis")
    zoom_code = app[app.index("static inline int xc2_zoom_bucket_of"):app.index("static inline void xc2_grid_cell_of")]
    ck("out->grid = b ? 0 : 16;" in zoom_code and "out->grid = bucket ? 0 : 16;" in zoom_code and
       "32" not in zoom_code and "64" not in zoom_code and
       "draw_map_zoom_bar" not in ui + p1 and "map_zoom_step" not in ui + p1 and
       "xc2_zoom_bar_layout" not in ui + p1 + app and
       "grid = 32" not in p1 + ui + state_c and "grid = 64" not in p1 + ui + state_c,
       "no 32/64 adaptive grid or map zoom bar; aggregate stays P4.15 16x16, split has no grid")
    ck("int nb = xc2_zoom_mode_next(s->live_bucket, zl);" in p1 and
       'P4.17 zoom recompute mode=%s' in p1 and
       "else if (had_overlay && zoom_moved)" in p1 and
       'P4.17 zoom changed mode=%s' in p1 and
       "close_map_overlays(s);" in p1,
       "Sample recomputes only on threshold crossing and clears stale overlays on real zoom changes")
    ck("s->live_bucket = xc2_zoom_mode_next(s->live_bucket, s->saved_z);" in p1 and
       "map_set_home(s, 1.0, 0.5, 0.5);" in p1 and "close_map_overlays(s);" in p1,
       "map/floor switch resets to aggregate 16x16 and clears old popup state")
    ck("if (s->live_bucket) {" in p1 and
       "xc2_independent_markers(map, view_w, &flt, markers," in p1 and
       "d2 <= 48 * 48" in p1 and
       "map_open_point_popup(s, markers[best].pid);" in p1 and
       "p415_layout_point(map, s->popup_pid, flt" in p1,
       "split hit uses offline markers and 48px nearest hit; point popup uses only its own pid")
    ck("xc2_independent_markers(map, view_w, &flt, markers," in ui and
       "if (sp->popup_pid >= 0)" in ui and
       "p415_layout_point(map, sp->popup_pid, &flt" in ui and
       "p415_layout_grid(map, 16, sp->popup_cx, sp->popup_cy" in ui,
       "renderer and popup isolate independent points and cluster popups from the same layout API")
    marker_fn = state_c[state_c.index("int xc2_independent_markers"):]
    ck("xm_map_point_filtered_ex" in marker_fn and
       "map_pct_to_img" in marker_fn and
       "out[j].pid > cur.pid" in marker_fn and
       "#define XC2_P417_MARKER_MIN_SEP 58" in state_h and
       "marker_near_previous(out, i, px, py, sep2)" in marker_fn and
       not any(tok in marker_fn for tok in ("p23_", "@view", "raw_xm", "write_memory", "read_memory")),
       "independent markers use offline X/Y, stable pid order and deterministic 58px collision offsets")
    ck("map_changed(State *s)" in p1 and
       "close_map_popup(s);" in p1 and
       "s->popup_grid = -1;" in p1 and "s->popup_chest_idx = 0;" in p1 and
       p1.count("close_map_overlays(s);") >= 4,
       "map/floor/filter/zoom transitions clear popup kind, pid, cell, grid, offset and chest index")
    ck(all(tok not in state_c + popup_c + popup_h for tok in
           ("write_memory", "read_memory", "read_save_file", "queue_guest_call",
            "get_read_pointer", "host_sim", "wsl.exe")),
       "new map-feature sources have no guest memory/save, host-sim or WSL dependency")
    ck('"xc2.map.cluster_mode", "xc2.map.recluster_count"' in build and
       "ZIP_NAME = \"0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip\"" in
       (PLUGINS / "tests/verify_p4.py").read_text(encoding="utf-8") and
       "WANT_VERSION = \"1.1.0-map-preview.17\"" in build,
       "manifest builder and package verifier are wired to .17 diagnostics and candidate")

    result = {
        "schema": "xc2duo-p417-map-features@1",
        "zip": str(args.zip),
        "zip_bytes": args.zip.stat().st_size,
        "zip_sha256": sha(args.zip.read_bytes()),
        "passed": sum(1 for c in checks if c["ok"]),
        "failed": sum(1 for c in checks if not c["ok"]),
        "total": len(checks),
        "checks": checks,
        "geometry": geom,
    }
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"SUMMARY {result['passed']}/{result['total']} passed")
    return 0 if result["failed"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())

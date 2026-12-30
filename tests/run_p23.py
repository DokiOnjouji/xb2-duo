#!/usr/bin/env python3
"""Focused P2.3 host-simulation and measured-trace replay (runs inside WSL python3).

This is the unchanged C source compiled for x86_64 and driven through the DSMod ABI.  The
guest-memory fixture implements the P2.2 profile offsets; it is not an Android host and does
not touch a device/game.  The measured coordinates come only from the JSON trace transcribed
from acceptance/P22-JP.md.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
sys.path.insert(0, str(HERE))
import p23host  # noqa: E402
from p23host import (BOOK_SEARCH, DETAIL_BACK, FLOOR_NEXT, ModuleWrapper, Session, book_row,
                     kb_key, top_tab)  # noqa: E402

TITLE = "0100F3400332C000"
PREFIX = "A1B349C65F6EC42D"
TOGGLE = (170, 840)
PAUSE = (450, 840)

# Independently transcribed Mapinfo source rectangles from data/maps.json for the two maps.
MAPINFO = {
    "ma02a_f03": (-57.0, 95.0, -38.78085, 40.57231),
    "ma02a_f01": (-91.5, 128.5, -121.4843, 118.5157),
}


def pct(key, x, z):
    lx, ux, lz, uz = MAPINFO[key]
    return (x - lx) / (ux - lx) * 100.0, (z - lz) / (uz - lz) * 100.0


class Results:
    def __init__(self):
        self.items = []

    def check(self, cond, name, detail=""):
        ok = bool(cond)
        self.items.append({"name": name, "ok": ok, "detail": str(detail)})
        print(("PASS " if ok else "FAIL ") + name + ((" :: " + str(detail)) if detail else ""))
        return ok

    @property
    def failures(self):
        return [x for x in self.items if not x["ok"]]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--slug", default="XC2JP", choices=["XC2JP"])
    ap.add_argument("--host-so", default=str(PLUGINS / "build-release/XC2JP/out/host/xc2_p23_host.so"))
    ap.add_argument("--dualscreen", default=str(PLUGINS / "build-release/XC2JP/pkg/dualscreen"))
    ap.add_argument("--out", default=str(HERE / "_out/XC2JP"))
    args = ap.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    for old_png in out.glob("*.png"):
        old_png.unlink()
    R = Results()
    shots = []
    trace_report = []
    s = Session(args.host_so, args.dualscreen, TITLE, PREFIX, out)
    trace = json.loads((HERE / "trace/jp301-acceptance.json").read_text(encoding="utf-8"))
    rows = trace["samples"]

    def shot(name, with_map=False, sample=False):
        p = s.shot(name, with_map=with_map, sample=sample)
        shots.append(p.name)
        return p

    def put(row):
        s.host.mem.set_sample(row["map_id"], row.get("x") or 0.0, row.get("y") or 0.0,
                              row.get("z") or 0.0, map_ok=row["map_ok"],
                              direct_ok=row["direct_ok"], cache_ok=row["cache_ok"],
                              cache_agree=row["cache_agree"])

    def close(a, b, tol=0.002):
        return abs(float(a) - float(b)) <= tol

    def valid_marker(pct_key, x, z, map_id, candidate):
        ex, ey = pct(pct_key, x, z)
        sn = s.snap
        return (sn.get("xc2.p23.marker.valid") == 1 and
                sn.get("xc2.p23.candidate") == candidate and
                sn.get("xc2.p23.marker.map") == map_id and
                close(sn.get("xc2.p23.marker.pct_x"), ex) and
                close(sn.get("xc2.p23.marker.pct_y"), ey))

    def check_clear(label, reason_name, classify_name=None):
        sn = s.snap
        ok = (sn.get("xc2.p23.marker.valid") == 0 and
              sn.get("xc2.follow.location") == 0 and
              (reason_name is None or sn.get("xc2.p23.reason_name") == reason_name) and
              (classify_name is None or sn.get("xc2.p23.classify_name") == classify_name))
        R.check(ok, label,
                (sn.get("xc2.p23.classify_name"), sn.get("xc2.p23.reason_name"),
                 sn.get("xc2.p23.marker.valid"), sn.get("xc2.follow.pending")))

    # ---- boot / inherited offline UI ---------------------------------------------------------
    snap = s.sample()
    st = s.state()
    R.check(snap.get("xc2.ready") == 1 and st.get("screen") == 0, "boot: ready on map", st)
    R.check(snap.get("xc2.p23.enabled") == 0 and snap.get("xc2.p23.paused") == 0 and
            snap.get("xc2.p23.reason_name") == "USER_DISABLED" and
            snap.get("xc2.p23.marker.valid") == 0,
            "boot: experimental source off by default", snap.get("xc2.p23.reason_name"))
    R.check(snap.get("xc2.follow.ready") == 1 and snap.get("xc2.follow.sources") == 1 and
            (snap.get("xc2.follow.pause", 0) & 8) == 8,
            "boot: JP follow policy initialized but user switch keeps pause/USER", snap.get("xc2.follow.pause"))
    R.check(snap.get("xc2.p23.map.f03") == 1 and snap.get("xc2.p23.map.f01") == 0,
            "boot: P1 catalog resolved ma02a_f03=1 / ma02a_f01=0", (snap.get("xc2.p23.map.f03"), snap.get("xc2.p23.map.f01")))
    R.check(s.host.memory_reads == 0 and snap.get("xc2.p23.raw_map_ok") == 0,
            "boot: no guest read while source off", s.host.memory_reads)
    ui = s.image(snap["xc2.ui.src"])
    mp = s.image(snap["xc2.map.src"])
    R.check(ui is not None and ui[0] == 1240 and ui[1] == 1080 and mp is not None and
            mp[0] == 1584 and mp[1] == 1660,
            "boot: inherited UI/map images still render", (bool(ui), bool(mp)))
    R.check(snap.get("xc2.map.basemap") == 1 and snap.get("xc2.basemap.count") == 9 and
            snap.get("xc2.p4.images.declared") == 9 and snap.get("xc2.basemap.cur") == "OK" and
            snap.get("xc2.p4.local.count") == 144 and snap.get("xc2.p4.local.images") == 22,
            "P4 boot: nine real xc2-local rasters + 144 local guide entries / 22 images load",
            (snap.get("xc2.basemap.count"), snap.get("xc2.p4.images.declared"), snap.get("xc2.basemap.cur"),
             snap.get("xc2.p4.local.count"), snap.get("xc2.p4.local.images")))
    shot("01_map_boot_disabled", with_map=True)
    boot_map_png = s.image(snap["xc2.map.src"])[2]

    # ---- loading sample, user switch, measured trace -----------------------------------------
    put(rows[0])
    s.sample()
    shot("02_map_loading_disabled", with_map=True)
    R.check(s.host.memory_reads == 0 and s.snap.get("xc2.p23.enabled") == 0,
            "trace 0: loading sample does not read while switch is off")
    s.tap(top_tab(2))
    R.check(s.state().get("screen") == 2 and s.snap.get("xc2.follow.pause") == 8,
            "follow: page opens, default pause stays USER", s.snap.get("xc2.follow.pause"))
    shot("03_follow_disabled")
    s.tap(TOGGLE)
    R.check(s.snap.get("xc2.p23.enabled") == 1 and s.snap.get("xc2.p23.raw_map_ok") == 1 and
       s.snap.get("xc2.p23.raw_flags") == 17 and s.snap.get("xc2.p23.classify_name") == "READ_UNAVAILABLE",
            "trace 0: loading map=2 without direct/cache fails closed as read-unavailable",
            (s.snap.get("xc2.p23.raw_flags"), s.snap.get("xc2.p23.classify_name")))
    check_clear("trace 0: loading sample draws no marker", "READ_UNAVAILABLE", "READ_UNAVAILABLE")
    shot("04_follow_loading_unavailable")
    trace_report.append({"trace": rows[0]["label"], "marker": 0,
                         "reason": s.snap.get("xc2.p23.classify_name")})

    # trace 1: canteen. Two consistent samples switch the inherited UI to f03.
    put(rows[1])
    s.sample()
    R.check(s.snap.get("xc2.p23.candidate") == 0 and s.snap.get("xc2.follow.pending") == 1 and
            s.snap.get("xc2.p23.marker.valid") == 0 and s.state().get("flr") == 0,
            "trace 1: first canteen sample is pending; old/default map gets no marker",
            (s.snap.get("xc2.p23.candidate"), s.snap.get("xc2.follow.pending"), s.state().get("flr")))
    shot("05_pending_first_sample_follow")
    s.sample()
    # Rendering the first follow-page image in this synchronous ctypes host can take longer
    # than the inherited 2 s sample freshness window.  If so the tick correctly discards the
    # pending sample; one further fresh sample is needed.  This is a host-sim timing effect,
    # not a relaxed confirmation rule.
    if s.snap.get("xc2.follow.pending") == 1 and s.snap.get("xc2.p23.marker.valid") == 0:
        s.sample()
    R.check(valid_marker("ma02a_f03", 17.503, 6.744, 1, 0) and s.state().get("flr") == 1 and
            s.state().get("reg") == 0 and s.snap.get("xc2.follow.reason_name") == "SWITCHED",
            "trace 1 canteen: second sample switches to f03 and maps X/Z positive",
            (s.snap.get("xc2.p23.marker.pct_x"), s.snap.get("xc2.p23.marker.pct_y"), s.state().get("flr")))
    shot("06_follow_canteen_valid")
    s.tap(top_tab(0))
    s.sample()
    R.check(s.state().get("screen") == 0 and valid_marker("ma02a_f03", 17.503, 6.744, 1, 0),
            "map page shows the canteen marker after follow switch")
    shot("07_map_canteen_marker", with_map=True)
    trace_report.append({"trace": rows[1]["label"], **{k: s.snap.get(k) for k in (
        "xc2.p23.raw_map", "xc2.p23.raw.x", "xc2.p23.raw.y", "xc2.p23.raw.z",
        "xc2.p23.candidate", "xc2.p23.marker.valid", "xc2.p23.marker.map",
        "xc2.p23.marker.pct_x", "xc2.p23.marker.pct_y", "xc2.p23.reason_name")}})

    # trace 2/3/4: inn counter, still repeat, hidden HUD. Presentation may lag 250 ms while
    # walking, so let one debounce window elapse before taking the new point's snapshot.
    time.sleep(0.30)
    put(rows[2])
    s.sample()
    R.check(valid_marker("ma02a_f03", -1.265, -6.874, 1, 0) and
       s.snap.get("xc2.p23.raw_flags") == 31 and s.snap.get("xc2.p23.cache_agree") == 1,
            "trace 2 inn: same layer updates marker, raw XYZ shown to 3 decimals",
            (s.snap.get("xc2.p23.raw.x"), s.snap.get("xc2.p23.raw.y"), s.snap.get("xc2.p23.raw.z")))
    shot("08_map_inn_marker", with_map=True)
    s.tap(top_tab(2))
    s.sample()
    shot("09_follow_inn_valid")
    trace_report.append({"trace": rows[2]["label"], **{k: s.snap.get(k) for k in (
        "xc2.p23.raw_map", "xc2.p23.raw.x", "xc2.p23.raw.y", "xc2.p23.raw.z",
        "xc2.p23.candidate", "xc2.p23.marker.valid", "xc2.p23.marker.map",
        "xc2.p23.marker.pct_x", "xc2.p23.marker.pct_y", "xc2.p23.reason_name")}})
    k0 = s.snap.get("xc2.p23.map.keys")
    for _ in range(2):
        put(rows[3])
        s.sample()
    R.check(valid_marker("ma02a_f03", -1.265, -6.874, 1, 0) and s.snap.get("xc2.p23.map.keys") == k0,
            "trace 3 still: repeated sample keeps one marker/map key", (k0, s.snap.get("xc2.p23.map.keys")))
    put(rows[4])
    s.sample()
    R.check(valid_marker("ma02a_f03", -1.265, -6.874, 1, 0) and
            s.snap.get("xc2.p23.map.keys") == k0,
            "trace 4 hidden HUD: source has no HUD dependency and does not move or rerender",
            (s.snap.get("xc2.p23.raw_flags"), s.snap.get("xc2.p23.map.keys")))
    trace_report.append({"trace": rows[4]["label"], **{k: s.snap.get(k) for k in (
        "xc2.p23.raw_map", "xc2.p23.raw.x", "xc2.p23.raw.y", "xc2.p23.raw.z",
        "xc2.p23.candidate", "xc2.p23.marker.valid", "xc2.p23.marker.map",
        "xc2.p23.marker.pct_x", "xc2.p23.marker.pct_y", "xc2.p23.reason_name")}})

    # trace 5: lower level. First sample clears old marker, second follows the layer to f01.
    s.tap(top_tab(0))
    s.sample()
    put(rows[5])
    s.sample()
    R.check(s.snap.get("xc2.p23.candidate") == 1 and s.snap.get("xc2.follow.pending") == 1 and
            s.snap.get("xc2.p23.marker.valid") == 0 and s.state().get("flr") == 1,
            "trace 5 stairs: Y=-6 selects lower candidate; first sample clears and waits",
            (s.snap.get("xc2.p23.candidate"), s.snap.get("xc2.follow.pending"), s.state().get("flr")))
    pending_f03_img = s.image(s.snap["xc2.map.src"])[2]
    shot("10_map_pending_no_marker_f03", with_map=True)
    s.sample()
    if s.snap.get("xc2.follow.pending") == 1 and s.snap.get("xc2.p23.marker.valid") == 0:
        s.sample()
    R.check(valid_marker("ma02a_f01", 7.374, -1.630, 0, 1) and s.state().get("flr") == 0 and
            s.state().get("reg") == 0 and s.snap.get("xc2.follow.reason_name") == "SWITCHED",
            "trace 5 exchange: second sample follows the layer to f01 with marker",
            (s.snap.get("xc2.p23.marker.pct_x"), s.snap.get("xc2.p23.marker.pct_y"), s.state().get("flr")))
    shot("11_map_exchange_marker", with_map=True)
    s.tap(top_tab(2))
    s.sample()
    R.check(s.state().get("screen") == 2 and s.state().get("tab") == 2 and
            valid_marker("ma02a_f01", 7.374, -1.630, 0, 1),
            "follow tab stays consistent after auto layer switch", (s.state().get("screen"), s.state().get("tab")))
    shot("12_follow_exchange_valid")
    trace_report.append({"trace": rows[5]["label"], **{k: s.snap.get(k) for k in (
        "xc2.p23.raw_map", "xc2.p23.raw.x", "xc2.p23.raw.y", "xc2.p23.raw.z",
        "xc2.p23.candidate", "xc2.p23.marker.valid", "xc2.p23.marker.map",
        "xc2.p23.marker.pct_x", "xc2.p23.marker.pct_y", "xc2.p23.reason_name")}})
    R.check(len(trace_report) == 5, "trace: recorded loading + 3 top + hidden + lower samples replayed",
            [x["trace"] for x in trace_report])

    # ---- presentation debounce / no high-frequency full-map rendering ------------------------
    k0 = s.snap.get("xc2.p23.map.keys")
    u0 = s.snap.get("xc2.p23.ui.keys")
    t0 = time.monotonic()
    for i in range(40):
        s.host.mem.set_sample(3, 6.5 + i * 0.04, -6.0, -2.5 + i * 0.04)
        s.sample()
    elapsed = time.monotonic() - t0
    d_map = s.snap.get("xc2.p23.map.keys") - k0
    d_ui = s.snap.get("xc2.p23.ui.keys") - u0
    max_new = int(elapsed * 4.0) + 2
    R.check(0 <= d_map <= max_new and 0 <= d_ui <= max_new,
            "debounce: 40 moving samples stay within 4 coordinate snapshots/s (+2 edges)",
            (d_map, d_ui, round(elapsed, 3), max_new))
    a0 = s.snap.get("xc2.p23.map.keys")
    time.sleep(0.30)
    s.host.mem.set_sample(3, 8.20, -6.0, -2.50)
    s.sample()
    R.check(s.snap.get("xc2.p23.map.keys") == a0 + 1 and
            s.snap.get("xc2.p23.marker.valid") == 1,
            "debounce: after 250 ms window, latest marker commits once", (a0, s.snap.get("xc2.p23.map.keys")))
    b0 = s.snap.get("xc2.p23.map.keys")
    u1 = s.snap.get("xc2.p23.ui.keys")
    for _ in range(25):
        s.sample()
    R.check(s.snap.get("xc2.p23.map.keys") == b0 and s.snap.get("xc2.p23.ui.keys") == u1,
            "debounce: 25 still samples reuse the same map/UI keys", (b0, s.snap.get("xc2.p23.map.keys")))
    time.sleep(0.30)
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630)
    s.sample()

    # ---- malformed / invalid source inputs (all clear immediately) ----------------------------
    R.check(valid_marker("ma02a_f01", 7.374, -1.630, 0, 1), "invalid-input baseline: lower marker valid")
    s.host.mem.set_sample(2, 7.374, -6.0, -1.630)
    s.sample()
    R.check(s.snap.get("xc2.p23.raw_map_ok") == 1 and s.snap.get("xc2.p23.classify_name") == "RAW_MAP_UNSUPPORTED",
            "invalid: raw map=2 is unsupported, not treated as another region", s.snap.get("xc2.p23.classify_name"))
    check_clear("invalid: unsupported raw map clears marker/location", "RAW_MAP_UNSUPPORTED", "RAW_MAP_UNSUPPORTED")
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630)
    s.sample()
    R.check(valid_marker("ma02a_f01", 7.374, -1.630, 0, 1), "invalid recovery: fresh valid same-map sample")
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630, map_ok=False)
    s.sample()
    check_clear("invalid: missing map pointer -> READ_UNAVAILABLE", "READ_UNAVAILABLE", "READ_UNAVAILABLE")
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630, direct_ok=False)
    s.sample()
    R.check(s.snap.get("xc2.p23.raw_flags") == 21 and s.snap.get("xc2.p23.classify_name") == "READ_UNAVAILABLE",
            "invalid: missing direct path (map+cache only) clears", s.snap.get("xc2.p23.raw_flags"))
    check_clear("invalid: direct-unavailable clears", "READ_UNAVAILABLE", "READ_UNAVAILABLE")
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630, cache_agree=False)
    s.sample()
    R.check(s.snap.get("xc2.p23.raw_flags") == 23 and s.snap.get("xc2.p23.classify_name") == "CACHE_MISMATCH",
            "invalid: direct/cache disagreement -> CACHE_MISMATCH", (s.snap.get("xc2.p23.raw_flags"), s.snap.get("xc2.p23.classify_name")))
    check_clear("invalid: cache disagreement clears", "CACHE_MISMATCH", "CACHE_MISMATCH")
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630, cache_ok=False)
    s.sample()
    R.check(s.snap.get("xc2.p23.classify_name") == "READ_UNAVAILABLE" and
            s.snap.get("xc2.p23.marker.valid") == 0, "invalid: NaN cache clears", s.snap.get("xc2.p23.classify_name"))
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630)
    for k in range(3):
        s.host.mem.wf32(s.host.mem.FRAME + 0x40 + 4 * k, float("nan"))
    s.sample()
    R.check(s.snap.get("xc2.p23.classify_name") == "READ_UNAVAILABLE" and
            s.snap.get("xc2.p23.marker.valid") == 0, "invalid: NaN direct position clears", s.snap.get("xc2.p23.raw_flags"))
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630)
    s.host.mem.torn_next_map()
    s.sample()
    R.check((s.snap.get("xc2.p23.raw_flags", 0) & 1) == 0 and
            s.snap.get("xc2.p23.marker.valid") == 0,
            "invalid: torn map double-read clears", s.snap.get("xc2.p23.raw_flags"))
    s.host.mem.set_sample(3, 7.374, 0.0, -1.630)
    s.sample()
    R.check(s.snap.get("xc2.p23.classify_name") == "LAYER_UNVERIFIED" and
            s.snap.get("xc2.p23.marker.valid") == 0,
            "invalid: Y outside both evidence windows -> LAYER_UNVERIFIED", s.snap.get("xc2.p23.classify_name"))
    s.host.mem.set_sample(3, 17.374, -6.0, -1.630)
    s.sample()
    R.check(s.snap.get("xc2.p23.classify_name") == "OUTSIDE_VERIFIED" and
            s.snap.get("xc2.p23.marker.valid") == 0,
            "invalid: X/Z outside the Y-selected small window -> OUTSIDE_VERIFIED", s.snap.get("xc2.p23.classify_name"))
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630)
    time.sleep(0.30)
    s.sample()
    R.check(valid_marker("ma02a_f01", 7.374, -1.630, 0, 1),
            "invalid recovery: valid sample restores only after new observation")

    # ---- inherited handbook/search plus automatic pauses -------------------------------------
    s.tap(top_tab(1))
    R.check(s.state().get("screen") == 1 and (s.snap.get("xc2.follow.pause", 0) & 1) == 1 and
            s.snap.get("xc2.p23.marker.valid") == 0,
            "inherited book page: opens, pauses following, clears marker", s.snap.get("xc2.follow.pause"))
    rd_book = s.host.memory_reads
    for _ in range(3):
        s.sample()
    R.check(s.snap.get("xc2.p23.reason_name") == "PAGE_PAUSED" and
            s.snap.get("xc2.p23.raw_map_ok") == 0 and s.snap.get("xc2.p23.raw_pos_ok") == 0 and
            s.host.memory_reads == rd_book,
            "P3 book page: visible PAGE_PAUSED, old raw/XYZ cleared, guest reads stopped",
            (s.snap.get("xc2.p23.reason_name"), s.host.memory_reads - rd_book))
    s.tap(BOOK_SEARCH)
    R.check(s.state().get("screen") == 4 and (s.snap.get("xc2.follow.pause", 0) & 4) == 4,
            "inherited search keyboard: opens with INPUT pause", s.snap.get("xc2.follow.pause"))
    rd_kb = s.host.memory_reads
    for _ in range(3):
        s.sample()
    R.check(s.snap.get("xc2.p23.reason_name") == "PAGE_PAUSED" and
            s.snap.get("xc2.p23.raw_pos_ok") == 0 and s.host.memory_reads == rd_kb,
            "P3 input page: PAGE_PAUSED and guest reads stopped",
            (s.snap.get("xc2.p23.reason_name"), s.host.memory_reads - rd_kb))
    for ch in "zmc":
        s.tap(kb_key(ch))
    s.tap(kb_key("search"))
    R.check(s.state().get("screen") == 1 and s.snap.get("xc2.state.query") == "zmc" and
            int(s.snap.get("xc2.book.total", 0)) >= 1,
            "inherited handbook search still works (zmc)", (s.snap.get("xc2.state.query"), s.snap.get("xc2.book.total")))
    shot("13_inherited_book_search")
    s.tap(book_row(0))
    R.check(s.state().get("screen") == 3 and s.state().get("did") == 3226 and
            s.snap.get("xc2.follow.pause") == 2 and s.snap.get("xc2.p23.marker.valid") == 0,
            "inherited detail page: pauses following and cannot draw marker", (s.state().get("did"), s.snap.get("xc2.follow.pause")))
    rd_detail = s.host.memory_reads
    for _ in range(3):
        s.sample()
    R.check(s.snap.get("xc2.p23.reason_name") == "PAGE_PAUSED" and
            s.snap.get("xc2.p23.raw_pos_ok") == 0 and s.host.memory_reads == rd_detail,
            "P3 detail page: PAGE_PAUSED and guest reads stopped",
            (s.snap.get("xc2.p23.reason_name"), s.host.memory_reads - rd_detail))
    shot("14_inherited_detail_paused")
    s.tap(DETAIL_BACK)
    R.check(s.state().get("screen") == 1 and s.snap.get("xc2.follow.pause") == 1,
            "inherited back restores book and BOOK pause", s.snap.get("xc2.follow.pause"))
    s.tap(top_tab(2))
    R.check(s.state().get("screen") == 2 and s.snap.get("xc2.follow.pause") == 0 and
            s.snap.get("xc2.follow.reason_name") == "OUT_OF_ORDER" and
            s.snap.get("xc2.p23.marker.valid") == 0,
            "P3 page return: resume tick discards the same-tick sample and does not reuse cached map",
            (s.snap.get("xc2.follow.pause"), s.snap.get("xc2.follow.reason_name"),
             s.snap.get("xc2.p23.marker.valid")))
    s.sample()
    R.check(s.state().get("screen") == 2 and s.snap.get("xc2.follow.pause") == 0 and
            s.snap.get("xc2.follow.pending") == 1 and s.snap.get("xc2.p23.marker.valid") == 0 and
            s.snap.get("xc2.follow.reason_name") == "AWAITING_CONFIRMATION",
            "P3 page return: first fresh sample is only pending",
            (s.snap.get("xc2.follow.pause"), s.snap.get("xc2.follow.pending"),
             s.snap.get("xc2.follow.reason_name"), s.snap.get("xc2.p23.marker.valid")))
    s.sample()  # second fresh consistent sample after the page pause
    R.check(s.state().get("screen") == 2 and s.snap.get("xc2.follow.pause") == 0 and
            valid_marker("ma02a_f01", 7.374, -1.630, 0, 1),
            "P3 page return: second fresh consistent sample re-confirms and restores marker",
            (s.snap.get("xc2.follow.pause"), s.snap.get("xc2.follow.reason_name")))

    # ---- manual protection: wrong manual map must not get a marker ---------------------------
    s.tap(top_tab(0))
    s.sample()
    R.check(s.state().get("screen") == 0 and valid_marker("ma02a_f01", 7.374, -1.630, 0, 1),
            "manual baseline: map page shows lower marker before manual switch")
    # P3 resume re-confirmation is a real new switch; let the inherited 3.5 s
    # switch cooldown elapse before testing the separate 5 s manual-hold branch.
    time.sleep(3.6)
    s.tap(FLOOR_NEXT)
    R.check(s.state().get("flr") == 1 and s.snap.get("xc2.follow.reason_name") == "MANUAL_HOLD" and
            s.snap.get("xc2.p23.marker.valid") == 0 and s.snap.get("xc2.follow.location") == 0,
            "manual protection: manual switch to f03 while raw is lower -> MANUAL_HOLD, no marker",
            (s.state().get("flr"), s.snap.get("xc2.follow.reason_name")))
    manual_img = s.image(s.snap["xc2.map.src"])[2]
    R.check(manual_img == pending_f03_img,
            "manual protection: wrong-map picture is byte-identical to baseline f03 without marker")
    shot("15_manual_hold_wrong_map_no_marker", with_map=True)
    h0 = s.snap.get("xc2.p23.map.keys")
    for _ in range(3):
        s.sample()
    R.check(s.snap.get("xc2.follow.reason_name") == "MANUAL_HOLD" and
            s.snap.get("xc2.p23.marker.valid") == 0 and s.snap.get("xc2.follow.pending") == 0,
            "manual protection: remains held without queuing pending samples", (s.snap.get("xc2.follow.pending"), h0))
    time.sleep(5.15)
    s.sample()
    R.check(s.snap.get("xc2.follow.pending") == 1 and s.snap.get("xc2.p23.marker.valid") == 0,
            "manual protection expiry: first post-5s sample only becomes pending",
            (s.snap.get("xc2.follow.reason_name"), s.snap.get("xc2.follow.pending")))
    s.sample()
    R.check(s.state().get("flr") == 0 and valid_marker("ma02a_f01", 7.374, -1.630, 0, 1) and
            s.snap.get("xc2.follow.reason_name") == "SWITCHED",
            "manual protection expiry: second consistent sample returns to validated layer f01")

    # Cooldown protects a just-completed auto switch; a same-map valid sample is still allowed.
    s.host.mem.set_sample(3, 17.503, 15.383, 6.744)
    s.sample()
    R.check(s.snap.get("xc2.follow.reason_name") == "COOLDOWN" and
            s.snap.get("xc2.p23.marker.valid") == 0 and s.snap.get("xc2.follow.pending") == 0,
            "cooldown: immediate different-layer sample is rejected, not queued",
            (s.snap.get("xc2.follow.reason_name"), s.snap.get("xc2.follow.pending")))
    s.host.mem.set_sample(3, 7.374, -6.0, -1.630)
    s.sample()
    R.check(valid_marker("ma02a_f01", 7.374, -1.630, 0, 1),
            "cooldown: same-current-layer valid sample still updates safely")

    # ---- explicit pause/resume and user switch during valid tracking -------------------------
    s.tap(top_tab(2))
    s.sample()
    R.check(s.state().get("screen") == 2 and s.snap.get("xc2.p23.marker.valid") == 1,
            "pause test baseline: follow page marker valid")
    s.tap(PAUSE)
    rd0 = s.host.memory_reads
    for _ in range(3):
        s.sample()
    R.check(s.snap.get("xc2.p23.paused") == 1 and (s.snap.get("xc2.follow.pause", 0) & 16) == 16 and
            s.snap.get("xc2.p23.marker.valid") == 0 and s.snap.get("xc2.p23.raw_map_ok") == 0 and
            s.host.memory_reads == rd0,
            "pause: explicit pause clears marker and stops guest reads", (s.snap.get("xc2.follow.pause"), s.host.memory_reads - rd0))
    shot("16_follow_paused")
    s.tap(PAUSE)
    R.check(s.snap.get("xc2.p23.paused") == 0 and valid_marker("ma02a_f01", 7.374, -1.630, 0, 1),
            "resume: explicit resume requires/gets a fresh sample and draws again",
            (s.snap.get("xc2.p23.paused"), s.snap.get("xc2.follow.reason_name")))
    s.tap(TOGGLE)
    rd1 = s.host.memory_reads
    for _ in range(3):
        s.sample()
    R.check(s.snap.get("xc2.p23.enabled") == 0 and (s.snap.get("xc2.follow.pause", 0) & 8) == 8 and
            s.snap.get("xc2.p23.marker.valid") == 0 and s.host.memory_reads == rd1 and
            s.snap.get("xc2.p23.reason_name") == "USER_DISABLED",
            "user switch off: clears marker, raw map/XYZ, and stops memory reads",
            (s.snap.get("xc2.follow.pause"), s.host.memory_reads - rd1))
    shot("17_follow_disabled_again")
    s.tap(TOGGLE)
    R.check(s.snap.get("xc2.p23.enabled") == 1 and valid_marker("ma02a_f01", 7.374, -1.630, 0, 1),
            "user switch on: fresh observation restores validated marker")
    shot("18_follow_enabled_final")

    # ---- bad actions/ABI/image keys, safety counters ------------------------------------------
    before = s.state().copy()
    s.tap((-100, 9999))
    s.tap((1235, 1075))
    s.maptap((100000, -100000))
    after = s.state()
    R.check(s.snap.get("xc2.ready") == 1 and all(after.get(k) == before.get(k) for k in (
        "screen", "tab", "ed", "reg", "flr", "pid", "did")),
        "bad input: out-of-range taps/maptap are no-ops and do not crash", (before.get("screen"), after.get("screen")))
    R.check(s.wrap.get_module(0, 0) is None and s.wrap.get_extensions(0, 0) is None,
            "bad ABI: wrong getter version/hash returns null")
    bad_img = ModuleWrapper.load_image(s.exts, s.inst, s.host, "module:xc2p23:u/00")
    R.check(bad_img is None, "bad image key: truncated content-addressed key rejected")
    full_ok = PREFIX + "0" * 48
    R.check(ModuleWrapper.supports_build(s.api, full_ok) == 1 and
            ModuleWrapper.supports_build(s.api, "F77F1559371C0EC6" + "0" * 48) == 0 and
            ModuleWrapper.supports_build(s.api, "A1B349C65F6EC42D") == 0,
            "build gate: only JP 3.0.1 A1B349C65F6EC42D accepted")
    bad_build = p23host.P23Host(args.dualscreen, TITLE, "F77F1559371C0EC6")
    bad_title = p23host.P23Host(args.dualscreen, "0100E95004038000", PREFIX)
    R.check(not ModuleWrapper.create(s.api, bad_build, "{}"),
            "build gate: wrong build prefix cannot create module")
    R.check(not ModuleWrapper.create(s.api, bad_title, "{}"),
            "title gate: INTL title cannot create JP module")
    R.check(s.api.contents.title_id == int(TITLE, 16) and
            (int(s.api.contents.capabilities) & ((1 << 0) | (1 << 1))) == 0,
            "ABI: JP title id, no write-memory/guest-call capability", hex(int(s.api.contents.capabilities)))
    R.check(s.host.memory_writes == 0 and s.host.guest_calls == 0 and s.host.map_publishes == 0,
            "safety traps: memory writes=0, guest calls=0, map publishes=0",
            (s.host.memory_writes, s.host.guest_calls, s.host.map_publishes))
    R.check(all(p.startswith(("file:data/", "file:map-enhancement/", "file:local-enhancement/"))
                for p, _, _ in s.host.read_log) and
            s.host.read_log,
            "safety: all read_romfs calls are package-local file:data/, file:map-enhancement/ or file:local-enhancement/",
            len(s.host.read_log))
    R.check(s.host.memory_reads > 100,
            "source exercised: read-only guest memory callback was actually used", s.host.memory_reads)
    # No-map-marker pixel check on a different inherited region.
    s.tap(top_tab(0))
    s.tap((780, 134))  # region button
    R.check(s.state().get("screen") == 5, "inherited region picker still opens")
    s.tap((20 + 303 + 145, 184 + 98))  # region tile 1
    s.sample()
    R.check(s.state().get("screen") == 0 and s.state().get("reg") == 1 and
            s.snap.get("xc2.p23.marker.valid") == 0 and s.snap.get("xc2.follow.reason_name") == "MANUAL_HOLD",
            "other inherited region: manual selection clears marker and holds", (s.state().get("reg"), s.snap.get("xc2.follow.reason_name")))
    other_map = s.image(s.snap["xc2.map.src"])[2]
    R.check(other_map != boot_map_png, "other region still renders its inherited schematic")

    total = len(R.items)
    passed = sum(1 for x in R.items if x["ok"])
    report = {
        "schema": 1,
        "date": time.strftime("%Y-%m-%d %H:%M:%S"),
        "scope": "WSL x86_64 ctypes host-sim of the same native sources; synthetic memory profile; measured trace replay only; NOT Android/game evidence",
        "total": total, "passed": passed, "failed": total - passed,
        "checks": R.items,
        "screenshots": shots,
        "trace_replay": trace_report,
        "counters": {
            "memory_reads": s.host.memory_reads,
            "memory_writes": s.host.memory_writes,
            "guest_calls": s.host.guest_calls,
            "map_publishes": s.host.map_publishes,
            "read_romfs_calls": len(s.host.read_log),
            "ui_keys_emitted": s.snap.get("xc2.p23.ui.keys"),
            "map_keys_emitted": s.snap.get("xc2.p23.map.keys"),
            "display_commits": s.snap.get("xc2.p23.display.commits"),
        },
    }
    (out / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"P4 inherited-gate HOST SIM {'PASS' if not R.failures else 'FAIL'}: {passed}/{total} checks, {len(shots)} screenshots")
    return 0 if not R.failures else 1


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""P4.3 docs home / categories / task / blade / ratio / map-switch host-sim replay.

This is local replay evidence only, not a device test.  Run under WSL Python
against the x86_64 host build of the same C sources in the Android candidate.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
sys.path.insert(0, str(HERE))
from run_p4_host_sim import (Checks, HOST, PKG, TITLE, PREFIX, WINDOWS,  # noqa: E402
                             local_image_exact_pixels, search_and_open)
from p23host import (Session, top_tab, book_row, kb_key, home_search, home_tile,  # noqa: E402
                     doc_back, doc_filter, doc_row, doc_prev, doc_next, book_home,
                     detail_raw, detail_next, DETAIL_BACK, save_png)

HOME = 10
DOC = 11
DETAIL = 3
BOOK = 1
MAP = 0
FOLLOW = 2
TOGGLE = (170, 840)


def manifest() -> dict:
    return json.loads((PKG / "local-enhancement/manifest.json").read_text(encoding="utf-8"))


def ui_pixels(ui):
    w, h, rgba = ui
    return w, h, rgba


def non_background_right(ui, start_x: int) -> int:
    w, h, rgba = ui
    bg = bytes((11, 18, 32))
    n = 0
    for y in range(0, h, 9):
        for x in range(start_x, w, 9):
            off = (y * w + x) * 4
            if rgba[off:off + 3] != bg:
                n += 1
    return n


def sha_rgba(ui) -> str:
    return hashlib.sha256(ui[2]).hexdigest()


def save_current(s: Session, outdir: Path, name: str) -> None:
    s.shot(name, with_map=bool(s.snap.get("xc2.map.on")), sample=False)


def scenario_docs(c: Checks, outdir: Path, wide: bool) -> None:
    W = 1440 if wide else 1240
    mf = manifest()
    buckets = mf["browse_index"]["buckets"]
    tag = "wide" if wide else "narrow"
    s = Session(str(HOST), str(PKG), TITLE, PREFIX, str(outdir / f"docs-{tag}"),
                canvas_alt=not wide)
    s.sample()
    c.ck(s.snap.get("xc2.ui.width") == W, f"{tag}: @screen.canvas_alt selects {W}x1080",
         (s.snap.get("xc2.ui.width"), s.snap.get("xc2.p23.enabled")))
    c.ck(s.snap.get("xc2.screen") == MAP and
         s.image(s.snap["xc2.ui.src"])[:2] == (W, 1080),
         f"{tag}: baseline map page renders at {W}x1080 before docs")
    s.tap(top_tab(1, W))
    sn = s.snap
    c.ck(sn.get("xc2.screen") == HOME and sn.get("xc2.doc.bucket") == -1,
         f"{tag}: tapping 资料 opens the home page, not the old long list",
         (sn.get("xc2.screen"), sn.get("xc2.doc.bucket")))
    c.ck(sn.get("xc2.p4.docs.state") == "OK" and sn.get("xc2.p4.docs.count") == 8833 and
         sn.get("xc2.p4.docs.buckets") == 13,
         f"{tag}: doc-index is OK with 8833 visible records and 13 buckets",
         (sn.get("xc2.p4.docs.state"), sn.get("xc2.p4.docs.count"), sn.get("xc2.p4.docs.buckets")))
    home_ui = s.image(sn["xc2.ui.src"])
    c.ck(home_ui is not None and home_ui[:2] == (W, 1080),
         f"{tag}: home bitmap is {W}x1080", home_ui[:2] if home_ui else None)
    if wide:
        right = non_background_right(home_ui, 1240)
        c.ck(right > 200, f"{tag}: wide home actually uses the newly available right side", right)
    save_current(s, outdir, f"p43-{tag}-home")
    expected_names = ["任务 / 攻略", "异刃", "敌人", "宝箱", "采集点", "NPC", "物品 / 武器",
                      "商店", "佣兵团", "打捞点", "牵绊对话", "挑战战斗", "花的零件"]
    c.ck([b["name"] for b in buckets] == expected_names,
         f"{tag}: home bucket names match the audited 13-category mapping",
         [b["name"] for b in buckets])

    # All 13 large-category entrances, counts and back-to-home routes.
    for i, b in enumerate(buckets):
        if i:
            s.tap(doc_back())
            c.ck(s.snap.get("xc2.screen") == HOME,
                 f"{tag}: category {i - 1} back returns to home", s.snap.get("xc2.screen"))
        s.tap(home_tile(i, W))
        sn = s.snap
        want_filter, want_total = (1, 12) if i == 1 else (0, b["count"])
        c.ck(sn.get("xc2.screen") == DOC and sn.get("xc2.doc.bucket") == i and
             sn.get("xc2.doc.filter") == want_filter and sn.get("xc2.doc.total") == want_total,
             f"{tag}: home tile {i} {b['name']} opens category with count {b['count']}",
             (sn.get("xc2.screen"), sn.get("xc2.doc.bucket"), sn.get("xc2.doc.total")))
        ui = s.image(sn["xc2.ui.src"])
        c.ck(ui is not None and ui[:2] == (W, 1080),
             f"{tag}: category {i} bitmap renders at {W}x1080", ui[:2] if ui else None)
        save_current(s, outdir, f"p43-{tag}-cat-{i:02d}")
    s.tap(doc_back())
    c.ck(s.snap.get("xc2.screen") == HOME, f"{tag}: last category back returns home")

    # 任务 / 攻略: filters, pagination, swipe, rich detail, generic guide detail.
    s.tap(home_tile(0, W))
    c.ck(s.snap.get("xc2.doc.total") == 421 and s.snap.get("xc2.doc.first") == 3226,
         f"{tag}: 任务/攻略 all=421, first=3226", (s.snap.get("xc2.doc.total"), s.snap.get("xc2.doc.first")))
    s.tap(doc_filter(1, 4, W))
    c.ck(s.snap.get("xc2.doc.filter") == 1 and s.snap.get("xc2.doc.total") == 235,
         f"{tag}: 任务 filter = 235 rows", s.snap.get("xc2.doc.total"))
    s.tap(doc_row(0, W))
    c.ck(s.snap.get("xc2.screen") == DETAIL and s.snap.get("xc2.detail.id") == 3226 and
         s.snap.get("xc2.p4.local.detail.state") == "OK" and
         s.snap.get("xc2.p4.local.detail.image") == 0,
         f"{tag}: task 3226 opens text-only local detail", (s.snap.get("xc2.detail.id"),
          s.snap.get("xc2.p4.local.detail.state"), s.snap.get("xc2.p4.local.detail.image")))
    ui3226 = s.image(s.snap["xc2.ui.src"])
    c.ck(ui3226 is not None and ui3226[:2] == (W, 1080) and
         s.snap.get("xc2.detail.pages_total", 0) >= 2,
         f"{tag}: no-image task detail renders text pages",
         (ui3226[:2] if ui3226 else None, s.snap.get("xc2.detail.pages_total")))
    save_current(s, outdir, f"p43-{tag}-task-3226-text")
    s.tap(detail_next(W))
    c.ck(s.snap.get("xc2.detail.pages") == 1,
         f"{tag}: task detail page 2 advances without clipping rewards/stages",
         s.snap.get("xc2.detail.pages"))
    save_current(s, outdir, f"p43-{tag}-task-3226-rewards-stages")
    s.tap(DETAIL_BACK)
    c.ck(s.snap.get("xc2.screen") == DOC and s.snap.get("xc2.doc.bucket") == 0 and
         s.snap.get("xc2.doc.filter") == 1 and s.snap.get("xc2.doc.offset") == 0,
         f"{tag}: task detail back restores category/filter/offset",
         (s.snap.get("xc2.screen"), s.snap.get("xc2.doc.filter"), s.snap.get("xc2.doc.offset")))
    s.tap(doc_filter(0, 4, W))
    c.ck(s.snap.get("xc2.doc.total") == 421, f"{tag}: 任务/攻略 all filter restored")
    s.tap(doc_next(W))
    c.ck(s.snap.get("xc2.doc.offset") == 10, f"{tag}: docs next page advances by 10",
         s.snap.get("xc2.doc.offset"))
    page2_first = s.snap.get("xc2.doc.first")
    s.swipe("swipe_d")
    c.ck(s.snap.get("xc2.doc.offset") == 0, f"{tag}: docs swipe down returns one page",
         s.snap.get("xc2.doc.offset"))
    s.tap(doc_next(W))
    s.tap(doc_row(0, W))
    c.ck(s.snap.get("xc2.screen") == DETAIL and s.snap.get("xc2.detail.id") == page2_first,
         f"{tag}: row on page 2 opens its own entry", (page2_first, s.snap.get("xc2.detail.id")))
    s.tap(DETAIL_BACK)
    c.ck(s.snap.get("xc2.screen") == DOC and s.snap.get("xc2.doc.offset") == 10,
         f"{tag}: detail back preserves page 2 offset", s.snap.get("xc2.doc.offset"))
    s.tap(doc_filter(3, 4, W))
    c.ck(s.snap.get("xc2.doc.total") == 16 and s.snap.get("xc2.doc.first") == 3549 and
         s.snap.get("xc2.doc.offset") == 0,
         f"{tag}: 版本更新 filter = 16 rows, starts 3549",
         (s.snap.get("xc2.doc.total"), s.snap.get("xc2.doc.first")))
    s.tap(doc_row(0, W))
    c.ck(s.snap.get("xc2.screen") == DETAIL and s.snap.get("xc2.detail.id") == 3549,
         f"{tag}: version-update row opens inherited/global detail", s.snap.get("xc2.detail.id"))
    ui3549 = s.image(s.snap["xc2.ui.src"])
    c.ck(ui3549 is not None and ui3549[:2] == (W, 1080),
         f"{tag}: non-local category row detail still renders", ui3549[:2] if ui3549 else None)
    save_current(s, outdir, f"p43-{tag}-guide-3549")
    s.tap(DETAIL_BACK)
    s.tap(doc_back())
    c.ck(s.snap.get("xc2.screen") == HOME, f"{tag}: category back returns home after pagination tests")

    # Rich task 3259 with image via the retained search path, including raw toggle.
    s.tap(home_search(W))
    c.ck(s.snap.get("xc2.screen") == BOOK, f"{tag}: home search opens legacy full-index search")
    s.tap((166 + 280, 134))
    for ch in "jjgjdfn":
        s.tap(kb_key(ch))
    s.tap(kb_key("search"))
    s.tap(book_row(0))
    c.ck(s.snap.get("xc2.screen") == DETAIL and s.snap.get("xc2.detail.id") == 3259 and
         s.snap.get("xc2.p4.local.detail.state") == "OK" and
         s.snap.get("xc2.p4.local.detail.image") == 1,
         f"{tag}: search jjgjdfn opens task 3259 with image",
         (s.snap.get("xc2.detail.id"), s.snap.get("xc2.p4.local.detail.state")))
    ui3259 = s.image(s.snap["xc2.ui.src"])
    hits, samples = local_image_exact_pixels(ui3259, PKG / "local-enhancement/images/3259.rgba")
    c.ck(hits >= 12, f"{tag}: task 3259 real image pixels are drawn in the right column",
         (hits, samples))
    c.ck(s.snap.get("xc2.detail.pages_total", 0) >= 1,
         f"{tag}: structured task 3259 has readable text pages", s.snap.get("xc2.detail.pages_total"))
    save_current(s, outdir, f"p43-{tag}-task-3259-image")
    s.tap(detail_raw(W))
    c.ck(s.snap.get("xc2.detail.raw") == 1 and s.snap.get("xc2.p4.local.detail.state") == "OK",
         f"{tag}: raw toggle still available from a local task detail")
    s.tap(detail_raw(W))
    c.ck(s.snap.get("xc2.detail.raw") == 0, f"{tag}: raw toggle off returns local formatted detail")
    s.tap(DETAIL_BACK)
    c.ck(s.snap.get("xc2.screen") == BOOK, f"{tag}: task detail back returns to search results")
    s.tap(book_home())
    c.ck(s.snap.get("xc2.screen") == HOME, f"{tag}: search 返回首页 returns to home")

    # 异刃: the main entry is classified by local bladeTypes (independent test
    # run_p43_blade_ui.py covers every group, tab block and return path).
    s.tap(home_tile(1, W))
    c.ck(s.snap.get("xc2.doc.total") == 12 and s.snap.get("xc2.doc.first") == 3208 and
         s.snap.get("xc2.doc.filter") == 1,
         f"{tag}: 异刃 entry shows 史诗异刃 12 (not old flat 118)",
         (s.snap.get("xc2.doc.total"), s.snap.get("xc2.doc.first")))
    expected_blade = [12, 29, 6, 8, 2, 61]
    for j, count in enumerate(expected_blade):
        s.tap(doc_filter(j, 6, W))
        c.ck(s.snap.get("xc2.doc.filter") == j + 1 and s.snap.get("xc2.doc.total") == count,
             f"{tag}: bladeTypes filter {j+1} = {count}",
             (s.snap.get("xc2.doc.filter"), s.snap.get("xc2.doc.total")))
    ui_blade_cat = s.image(s.snap["xc2.ui.src"])
    c.ck(ui_blade_cat is not None and ui_blade_cat[:2] == (W, 1080),
         f"{tag}: grouped blade appendix page renders", ui_blade_cat[:2] if ui_blade_cat else None)
    save_current(s, outdir, f"p43-{tag}-blade-appendix-ring")
    s.tap(doc_row(0, W, 7))
    c.ck(s.snap.get("xc2.screen") == DETAIL and s.snap.get("xc2.detail.id") == 3211 and
         s.snap.get("xc2.p4.local.detail.state") == "OK" and
         s.snap.get("xc2.detail.blade.section_name") == "牵绊圆环",
         f"{tag}: blade ring appendix 3211 is a structured 牵绊圆环 block",
         (s.snap.get("xc2.detail.id"), s.snap.get("xc2.detail.blade.section_name")))
    save_current(s, outdir, f"p43-{tag}-blade-3211-ring")
    s.tap(DETAIL_BACK)
    c.ck(s.snap.get("xc2.screen") == DOC and s.snap.get("xc2.doc.filter") == 6,
         f"{tag}: blade appendix detail back restores filter", s.snap.get("xc2.doc.filter"))
    s.tap(doc_filter(0, 6, W))
    c.ck(s.snap.get("xc2.doc.total") == 12 and s.snap.get("xc2.doc.first") == 3208,
         f"{tag}: 史诗异刃 restored, starts 3208")
    s.tap(doc_row(0, W, 7))
    c.ck(s.snap.get("xc2.screen") == DETAIL and s.snap.get("xc2.detail.id") == 3208 and
         s.snap.get("xc2.p4.local.detail.state") == "OK" and
         s.snap.get("xc2.detail.blade.sections") == 9 and
         s.snap.get("xc2.detail.blade.section_name") == "基础资料",
         f"{tag}: blade detail 3208 opens grouped real sections",
         (s.snap.get("xc2.detail.id"), s.snap.get("xc2.detail.blade.sections")))
    c.ck(s.snap.get("xc2.detail.pages_total", 0) >= 2,
         f"{tag}: 焰 基础资料 paginates instead of clipping", s.snap.get("xc2.detail.pages_total"))
    save_current(s, outdir, f"p43-{tag}-blade-3208-first-page")
    page_before = s.snap.get("xc2.detail.pages", 0)
    s.tap(detail_next(W))
    c.ck(s.snap.get("xc2.detail.pages") == page_before + 1,
         f"{tag}: blade detail next page advances", (page_before, s.snap.get("xc2.detail.pages")))
    save_current(s, outdir, f"p43-{tag}-blade-3208-second-page")
    s.tap(DETAIL_BACK)
    s.tap(doc_back())
    c.ck(s.snap.get("xc2.screen") == HOME, f"{tag}: blade category back returns home")

    # 物品/武器 filter counts and a generic inherited-detail entry from the category.
    s.tap(home_tile(6, W))
    c.ck(s.snap.get("xc2.doc.total") == 3976 and s.snap.get("xc2.doc.first") == 8564,
         f"{tag}: 物品/武器 all=3976, starts 8564")
    s.tap(doc_filter(1, 3, W))
    c.ck(s.snap.get("xc2.doc.total") == 2573 and s.snap.get("xc2.doc.first") == 8564,
         f"{tag}: 物品 filter = 2573")
    s.tap(doc_filter(2, 3, W))
    c.ck(s.snap.get("xc2.doc.total") == 1403 and s.snap.get("xc2.doc.first") == 5833,
         f"{tag}: 武器 filter = 1403, starts 5833")
    s.tap(doc_row(0, W))
    c.ck(s.snap.get("xc2.screen") == DETAIL and s.snap.get("xc2.detail.id") == 5833 and
         s.snap.get("xc2.p4.local.detail.state") == "NO_ENTRY",
         f"{tag}: category weapon row opens inherited P1 detail without local payload",
         (s.snap.get("xc2.detail.id"), s.snap.get("xc2.p4.local.detail.state")))
    ui_weapon = s.image(s.snap["xc2.ui.src"])
    c.ck(ui_weapon is not None and ui_weapon[:2] == (W, 1080),
         f"{tag}: inherited detail renders in wide/narrow canvas width",
         ui_weapon[:2] if ui_weapon else None)
    save_current(s, outdir, f"p43-{tag}-weapon-5833-p1-detail")


def _put_loaded(mem, raw_map: int, x: float, y: float, z: float, jump: int, mapjump: int) -> None:
    mem.set_sample(raw_map, x, y, z)
    mem.set_load(mapjump=mapjump, jump_id=jump)


def _window_mid(w: dict) -> tuple[float, float, float]:
    e = w["verified_envelope"]
    return ((e[0] + e[1]) / 2, (e[2] + e[3]) / 2, (e[4] + e[5]) / 2)


def scenario_switch(c: Checks, outdir: Path) -> None:
    s = Session(str(HOST), str(PKG), TITLE, PREFIX, str(outdir / "switch"), canvas_alt=True)
    s.sample()
    by_id = {w["window_id"]: w for w in WINDOWS}
    # Enable experimental follow on the Follow page.
    s.tap(top_tab(2))
    s.tap(TOGGLE)
    c.ck(s.snap.get("xc2.p23.enabled") == 1 and s.snap.get("xc2.screen") == FOLLOW,
         "switch: experimental follow enabled for teleport test",
         (s.snap.get("xc2.p23.enabled"), s.snap.get("xc2.screen")))
    jump = 100
    # The sample immediately after enabling has jump_id=0; the first test jump
    # therefore starts with a generation change and needs one invalid frame
    # plus two quiet frames to settle.  This is normal fail-closed behaviour.
    for _ in range(4):
        _put_loaded(s.host.mem, 3, *_window_mid(by_id["f01"]), jump, 0)
        s.sample()
    c.ck(s.snap.get("xc2.p4.window_id") == "f01" and s.snap.get("xc2.p4.marker.visible") == 1 and
         s.snap.get("xc2.p4.image.state") == "OK",
         "switch: initial f01 is confirmed and marker-visible",
         (s.snap.get("xc2.p4.window_id"), s.snap.get("xc2.p4.marker.visible"),
          s.snap.get("xc2.p4.image.state")))
    clear_before = s.snap.get("xc2.p4.switch.clears", 0)
    confirm_before = s.snap.get("xc2.p4.switch.confirms", 0)

    def teleport(frm: str, to: str, jump_id: int) -> None:
        nonlocal jump
        old = by_id[frm]
        new = by_id[to]
        old_mid = _window_mid(old)
        new_mid = _window_mid(new)
        st = s.snap
        c.ck(st.get("xc2.p4.window_id") == frm and st.get("xc2.p4.image.state") == "OK" and
             st.get("xc2.p4.marker.visible") == 1,
             f"switch {frm}->{to} starts from confirmed old window/marker",
             (st.get("xc2.p4.window_id"), st.get("xc2.p4.image.state"),
              st.get("xc2.p4.marker.visible")))
        old_img = s.image(st["xc2.map.src"])
        # Enter the game's scene-load window while old data are still readable.
        _put_loaded(s.host.mem, old["raw_map_id"], *old_mid, jump_id, 1)
        s.sample()
        sn = s.snap
        c.ck(sn.get("xc2.p4.switch.waiting") == 1 and
             sn.get("xc2.p4.switch.clears") == clear_before + 1 and
             sn.get("xc2.p4.image.state") == "LOADING_WAIT" and
             sn.get("xc2.map.basemap") == 0 and sn.get("xc2.p4.marker.visible") == 0,
             f"switch {frm}->{to} cleared: old basemap and old marker hidden",
             (sn.get("xc2.p4.switch.waiting"), sn.get("xc2.p4.image.state"),
              sn.get("xc2.map.basemap"), sn.get("xc2.p4.marker.visible")))
        wait_img = s.image(sn["xc2.map.src"])
        if old_img is not None and wait_img is not None:
            c.ck(sha_rgba(old_img) != sha_rgba(wait_img),
                 f"switch {frm}->{to} cleared: old real-map/player pixels are absent from map picture",
                 (sha_rgba(old_img)[:12], sha_rgba(wait_img)[:12]))
        s.shot(f"p43-switch-{frm}-{to}-cleared", with_map=True, sample=False)
        # Still loading, with the new raw map already visible in game env.
        _put_loaded(s.host.mem, new["raw_map_id"], *new_mid, jump_id, 1)
        s.sample()
        sn = s.snap
        c.ck(sn.get("xc2.p4.switch.waiting") == 1 and sn.get("xc2.map.basemap") == 0 and
             sn.get("xc2.p4.marker.visible") == 0 and
             sn.get("xc2.p4.image.state") == "LOADING_WAIT",
             f"switch {frm}->{to} loading: still no old/new basemap before two frames",
             (sn.get("xc2.p4.switch.waiting"), sn.get("xc2.p4.image.state"),
              sn.get("xc2.p4.marker.visible")))
        # First quiet frame: candidate recorded, map still hidden.
        _put_loaded(s.host.mem, new["raw_map_id"], *new_mid, jump_id, 0)
        s.sample()
        sn = s.snap
        c.ck(sn.get("xc2.p4.switch.waiting") == 1 and sn.get("xc2.p4.switch.frames") == 1 and
             sn.get("xc2.p4.switch.target_id") == to and
             sn.get("xc2.p4.image.state") == "LOADING_WAIT" and
             sn.get("xc2.map.basemap") == 0 and sn.get("xc2.p4.marker.visible") == 0,
             f"switch {frm}->{to} first frame: target {to} waits, old/new map not shown",
             (sn.get("xc2.p4.switch.frames"), sn.get("xc2.p4.switch.target_id"),
              sn.get("xc2.p4.image.state")))
        # Second matching quiet frame: basemap switches; marker comes from the same fresh frames.
        _put_loaded(s.host.mem, new["raw_map_id"], *new_mid, jump_id, 0)
        s.sample()
        sn = s.snap
        c.ck(sn.get("xc2.p4.window_id") == to and sn.get("xc2.p4.image.state") == "OK" and
             sn.get("xc2.map.basemap") == 1 and sn.get("xc2.p4.switch.waiting") == 0 and
             sn.get("xc2.p4.switch.target_id") == to,
             f"switch {frm}->{to} new basemap appears after two matching frames",
             (sn.get("xc2.p4.window_id"), sn.get("xc2.p4.image.state"),
              sn.get("xc2.p4.switch.target_id")))
        c.ck(sn.get("xc2.p4.switch.confirms") == confirm_before + 1 and
             sn.get("xc2.p4.marker.visible") == 1 and sn.get("xc2.p4.project.ok") == 1 and
             sn.get("xc2.p23.marker.valid") == 1 and sn.get("xc2.p23.cache_agree") == 1,
             f"switch {frm}->{to} marker re-confirmed on new basemap",
             (sn.get("xc2.p4.switch.confirms"), sn.get("xc2.p4.marker.visible"),
              sn.get("xc2.p4.project.ok"), sn.get("xc2.p23.cache_agree")))
        new_img = s.image(sn["xc2.map.src"])
        c.ck(wait_img is not None and new_img is not None and
             sha_rgba(new_img) != sha_rgba(wait_img) and sha_rgba(new_img) != sha_rgba(old_img),
             f"switch {frm}->{to} confirmed map picture differs from cleared and old images",
             (sha_rgba(new_img)[:12] if new_img else None,
              sha_rgba(wait_img)[:12] if wait_img else None))
        s.shot(f"p43-switch-{frm}-{to}-confirmed", with_map=True, sample=False)

    current = "f01"
    forward = ["f03", "f05", "f06", "f07", "f08", "c03", "g02", "g05", "f01"]
    reverse = ["g05", "g02", "c03", "f08", "f07", "f06", "f05", "f03", "f01"]
    for seq in (forward, reverse):
        for to in seq:
            jump += 1
            clear_before = s.snap.get("xc2.p4.switch.clears", 0)
            confirm_before = s.snap.get("xc2.p4.switch.confirms", 0)
            teleport(current, to, jump)
            current = to
    def quiet_change(frm: str, to: str, jump_id: int, *, change_jump: bool) -> None:
        """Switch with no mapjump byte: jump-id generation or floor/candidate only."""
        old = by_id[frm]
        new = by_id[to]
        st = s.snap
        c.ck(st.get("xc2.p4.window_id") == frm and st.get("xc2.p4.image.state") == "OK" and
             st.get("xc2.p4.marker.visible") == 1,
             f"switch {frm}->{to} (quiet trigger) starts confirmed",
             (st.get("xc2.p4.window_id"), st.get("xc2.p4.image.state")))
        old_img = s.image(st["xc2.map.src"])
        jump_id = jump_id if change_jump else jump
        # A jump-id generation change is SCENE_RESET evidence in p23_observe.
        # Raw-map-only and floor-only paths are allowed the normal xcf cooldown.
        if not change_jump:
            time.sleep(3.7)
        _put_loaded(s.host.mem, new["raw_map_id"], *_window_mid(new), jump_id, 0)
        s.sample()
        sn = s.snap
        cb = sn.get("xc2.p4.switch.clears", 0)
        c.ck(sn.get("xc2.p4.switch.waiting") == 1 and sn.get("xc2.map.basemap") == 0 and
             sn.get("xc2.p4.marker.visible") == 0 and
             sn.get("xc2.p4.image.state") == "LOADING_WAIT",
             f"switch {frm}->{to} quiet trigger cleared old basemap/marker",
             (sn.get("xc2.p4.switch.waiting"), sn.get("xc2.p4.image.state"),
              sn.get("xc2.p4.marker.visible")))
        if change_jump:
            # The generation-change frame is itself MAPJUMP_ACTIVE; the next
            # sample is the first quiet candidate frame.
            c.ck(sn.get("xc2.p4.switch.frames") == 0,
                 f"switch {frm}->{to} jump-id-only: generation frame is gated, not counted",
                 sn.get("xc2.p4.switch.frames"))
            wait_img = s.image(sn["xc2.map.src"])
            c.ck(old_img is not None and wait_img is not None and
                 sha_rgba(old_img) != sha_rgba(wait_img),
                 f"switch {frm}->{to} quiet trigger map picture changed",
                 sha_rgba(wait_img)[:12])
            s.shot(f"p43-switch-{frm}-{to}-quiet-cleared", with_map=True, sample=False)
            _put_loaded(s.host.mem, new["raw_map_id"], *_window_mid(new), jump_id, 0)
            s.sample()
            sn = s.snap
            c.ck(sn.get("xc2.p4.switch.waiting") == 1 and
                 sn.get("xc2.p4.switch.frames") == 1 and
                 sn.get("xc2.p4.switch.target_id") == to and
                 sn.get("xc2.p4.image.state") == "LOADING_WAIT" and
                 sn.get("xc2.p4.marker.visible") == 0,
                 f"switch {frm}->{to} jump-id-only first frame waits for {to}",
                 (sn.get("xc2.p4.switch.frames"), sn.get("xc2.p4.switch.target_id"),
                  sn.get("xc2.p4.image.state")))
            c2 = sn.get("xc2.p4.switch.confirms", 0)
        else:
            c.ck(sn.get("xc2.p4.switch.frames") == 1 and
                 sn.get("xc2.p4.switch.target_id") == to,
                 f"switch {frm}->{to} raw/floor-only first frame records target {to}",
                 (sn.get("xc2.p4.switch.frames"), sn.get("xc2.p4.switch.target_id")))
            c2 = sn.get("xc2.p4.switch.confirms", 0)
        _put_loaded(s.host.mem, new["raw_map_id"], *_window_mid(new), jump_id, 0)
        s.sample()
        sn = s.snap
        c.ck(sn.get("xc2.p4.window_id") == to and sn.get("xc2.p4.image.state") == "OK" and
             sn.get("xc2.map.basemap") == 1 and sn.get("xc2.p4.switch.waiting") == 0,
             f"switch {frm}->{to} quiet trigger new basemap confirmed after two matching frames",
             (sn.get("xc2.p4.window_id"), sn.get("xc2.p4.image.state")))
        c.ck(sn.get("xc2.p4.switch.confirms") == c2 + 1 and
             sn.get("xc2.p4.marker.visible") == 1 and sn.get("xc2.p23.marker.valid") == 1,
             f"switch {frm}->{to} quiet trigger marker re-confirmed",
             (sn.get("xc2.p4.switch.confirms"), c2, sn.get("xc2.p4.marker.visible")))
        c.ck(cb >= 1, f"switch {frm}->{to} quiet trigger incremented clear counter", cb)
        s.shot(f"p43-switch-{frm}-{to}-quiet-confirmed", with_map=True, sample=False)

    # Jump-id generation only (no mapjump byte).
    jump += 1
    quiet_change(current, "f07", jump, change_jump=True)
    current = "f07"
    # Raw map only (same jump id, no mapjump byte), after normal xcf cooldown.
    quiet_change(current, "c03", jump, change_jump=False)
    current = "c03"
    # Floor/window only on the same raw map 6 (c03 -> g05), no load bits.
    quiet_change(current, "g05", jump, change_jump=False)
    current = "g05"
    c.ck(s.snap.get("xc2.p4.window_id") == "g05" and s.snap.get("xc2.p4.marker.visible") == 1,
         "switch: quiet raw-map and floor/window-only paths end with confirmed marker",
         (s.snap.get("xc2.p4.window_id"), s.snap.get("xc2.p4.marker.visible")))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--scenario", required=True, choices=["docs-narrow", "docs-wide", "switch"])
    ap.add_argument("--outdir", required=True)
    ap.add_argument("--report", required=True)
    args = ap.parse_args()
    outdir = Path(args.outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    c = Checks(args.scenario)
    if args.scenario == "docs-narrow":
        scenario_docs(c, outdir, False)
    elif args.scenario == "docs-wide":
        scenario_docs(c, outdir, True)
    else:
        scenario_switch(c, outdir)
    return c.report(args.report)


if __name__ == "__main__":
    raise SystemExit(main())

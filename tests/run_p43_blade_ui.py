#!/usr/bin/env python3
"""P4.3 · real xc2-local blade taxonomy / grouped detail host-sim replay.

Wide 1440×1080 and narrow 1240×1080.  Local replay is not a device test.
"""
from __future__ import annotations

import argparse, hashlib, json, shutil, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
sys.path.insert(0, str(HERE))
from p23host import (Session, top_tab, home_tile, home_search, doc_back, doc_filter, doc_row,
                     doc_prev, doc_next, DETAIL_BACK, detail_next)
from run_p4_host_sim import HOST, PKG, TITLE, PREFIX

HOME, DOC, DETAIL = 10, 11, 3
EXPECTED = [("史诗异刃", 12, 3208), ("稀有异刃", 29, 3406),
            ("Expansion Pass 异刃", 6, 3409), ("伊拉异刃", 8, 3550),
            ("Nintendo Switch 2 Edition", 2, 26401), ("牵绊圆环附页", 61, 3211)]
SECTIONS_3208 = ["基础资料", "人物简介", "必杀技", "异刃武技", "战斗技能", "场景技能",
                 "牵绊圆环", "策略", "其他形象立绘"]
SLUG = ["basic", "bio", "special-arts", "blade-arts", "battle-skills", "field-skills",
        "affinity-ring", "strategy", "other-art"]


def sha(ui):
    return hashlib.sha256(ui[2]).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--outdir", required=True)
    ap.add_argument("--report", required=True)
    args = ap.parse_args()
    out = Path(args.outdir)
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    checks = []

    def ck(cond, name, detail=None):
        checks.append({"name": name, "ok": bool(cond), "detail": str(detail) if detail is not None else ""})
        print(("PASS " if cond else "FAIL ") + name + (f" :: {detail}" if detail is not None else ""))
        return bool(cond)

    mf = json.loads((PKG / "local-enhancement/manifest.json").read_text(encoding="utf-8"))
    ba = mf["blade_audit"]
    bbucket = mf["browse_index"]["buckets"][1]
    ck([(f["label"], f["count"]) for f in bbucket["filters"]] ==
       [("全部主名册", 57)] + [(n, c) for n, c, _ in EXPECTED] and
       bbucket["count"] == 118 and ba["main_roster_profiles"] == 57 and
       ba["ring_external_pages"] == 61 and ba["total_group_blades"] == 118,
       "audit: 57 main roster profiles in five local bladeTypes + 61 companion pages; visible blade bucket remains 118",
       bbucket["filters"])
    ck(ba["profile_bucket_counts"] == {"史诗异刃": 12, "稀有异刃": 29, "Expansion Pass 异刃": 6,
                                       "伊拉异刃": 8, "Nintendo Switch 2 Edition": 2} and
       ba["roster_columns"] == ["名称", "属性", "战斗类别", "武器", "能力修正", "辅助核心插槽"] and
       mf["browse_index"]["raw_blade_sub_counts"] == {"攻击": 23, "牵绊圆环": 61, "回复": 15, "防御(初始)": 2,
                                       "攻击(初始)": 1, "防御": 14, "": 2},
       "audit: roster columns/profile buckets and original raw sub counts are preserved",
       {"buckets": ba["profile_bucket_counts"], "sub": mf["browse_index"]["raw_blade_sub_counts"]})
    ck(ba["detail_section_presence"].get("必杀技") == 56 and
       ba["detail_section_presence"].get("异刃武技") == 56 and
       ba["detail_section_presence"].get("战斗技能") == 56 and
       ba["detail_section_presence"].get("场景技能") == 55 and
       ba["detail_section_presence"].get("牵绊圆环") == 110 and
       ba["detail_section_presence"].get("料理") == 2 and
       ba["detail_section_presence"].get("机械纺织") == 1 and
       ba["detail_section_presence"].get("饭团") == 1 and
       ba["detail_section_presence"].get("冰雕") == 1 and
       ba["detail_section_presence"].get("甜品") == 1 and
       ba["structured_text_sections_total"] >= 400,
       "audit: real bladeHtml sections include 必杀技/异刃武技/战斗技能/场景技能/牵绊圆环 and the 6 crafting companions keep real suffixes",
       {k: ba["detail_section_presence"].get(k) for k in
        ["基础资料", "必杀技", "异刃武技", "战斗技能", "场景技能", "牵绊圆环",
         "料理", "机械纺织", "饭团", "冰雕", "甜品"]})

    for wide in (True, False):
        tag = "wide" if wide else "narrow"
        W = 1440 if wide else 1240
        s = Session(str(HOST), str(PKG), TITLE, PREFIX, str(out / tag), canvas_alt=not wide)
        s.sample()
        ck(s.snap.get("xc2.ui.width") == W, f"{tag}: real dual-width canvas {W}", s.snap.get("xc2.ui.width"))
        s.tap(top_tab(1, W)); s.sample()
        ck(s.snap.get("xc2.screen") == HOME and s.snap.get("xc2.p4.docs.count") == 8833 and
           s.snap.get("xc2.p4.docs.buckets") == 13,
           f"{tag}: docs home still reports all 8833 visible local rows / 13 buckets")
        s.tap(home_tile(1, W)); s.sample()
        sn = s.snap
        ck(sn.get("xc2.screen") == DOC and sn.get("xc2.doc.bucket") == 1 and
           sn.get("xc2.doc.filter") == 1 and sn.get("xc2.doc.total") == 12 and
           sn.get("xc2.doc.first") == 3208,
           f"{tag}: 异刃 entry opens a classified main-roster group (史诗异刃 12), not flat 118",
           (sn.get("xc2.doc.filter"), sn.get("xc2.doc.total"), sn.get("xc2.doc.first")))
        s.shot(f"{tag}-blade-group-01-史诗异刃", with_map=False, sample=False)
        # Five real bladeTypes groups + appendix, each with its own count/first entry.
        for j, (label, count, first) in enumerate(EXPECTED):
            s.tap(doc_filter(j, 6, W)); s.sample()
            sn = s.snap
            ck(sn.get("xc2.doc.filter") == j + 1 and sn.get("xc2.doc.total") == count and
               sn.get("xc2.doc.first") == first,
               f"{tag}: bladeTypes filter {label} = {count}, first {first}",
               (sn.get("xc2.doc.filter"), sn.get("xc2.doc.total"), sn.get("xc2.doc.first")))
            s.shot(f"{tag}-blade-group-{j+2:02d}-{label.replace(' ', '-')}", with_map=False, sample=False)
        # Appendix page: row 0 opens structured ring page; back preserves filter and offset.
        s.tap(doc_row(0, W, 7)); s.sample()
        sn = s.snap
        ck(sn.get("xc2.screen") == DETAIL and sn.get("xc2.detail.id") == 3211 and
           sn.get("xc2.detail.blade.sections") == 1 and
           sn.get("xc2.detail.blade.section_name") == "牵绊圆环",
           f"{tag}: appendix row opens structured 牵绊圆环 page for 焰", sn.get("xc2.detail.blade.section_name"))
        s.shot(f"{tag}-blade-appendix-ring-3211", with_map=False, sample=False)
        s.tap(DETAIL_BACK); s.sample()
        ck(s.snap.get("xc2.screen") == DOC and s.snap.get("xc2.doc.filter") == 6 and
           s.snap.get("xc2.doc.offset") == 0,
           f"{tag}: appendix detail back restores blade filter 6/offset0")
        # Rare group paging at 7 tall cards per page: offset 0→7→0.
        s.tap(doc_filter(1, 6, W)); s.sample()
        ck(s.snap.get("xc2.doc.filter") == 2 and s.snap.get("xc2.doc.total") == 29,
           f"{tag}: rare blades count 29")
        first0 = s.snap.get("xc2.doc.first")
        s.tap(doc_next(W)); s.sample()
        ck(s.snap.get("xc2.doc.offset") == 7 and s.snap.get("xc2.doc.first") != first0,
           f"{tag}: blade list pages by 7 tall roster cards", (s.snap.get("xc2.doc.offset"), s.snap.get("xc2.doc.first")))
        s.shot(f"{tag}-blade-rare-page2", with_map=False, sample=False)
        s.tap(doc_row(0, W, 7)); s.sample()
        ck(s.snap.get("xc2.screen") == DETAIL and s.snap.get("xc2.detail.id") == s.snap.get("xc2.detail.id") and
           s.snap.get("xc2.detail.id") not in (0, first0),
           f"{tag}: page-2 rare card opens its own detail", s.snap.get("xc2.detail.id"))
        s.tap(DETAIL_BACK); s.sample()
        ck(s.snap.get("xc2.screen") == DOC and s.snap.get("xc2.doc.filter") == 2 and
           s.snap.get("xc2.doc.offset") == 7,
           f"{tag}: rare page-2 detail back restores filter2/offset7",
           (s.snap.get("xc2.doc.filter"), s.snap.get("xc2.doc.offset")))
        s.tap(doc_prev()); s.sample()
        ck(s.snap.get("xc2.doc.offset") == 0, f"{tag}: blade previous page returns offset0")
        # 焰 detail: nine real h2 sections, structured tab strip, bottom paging.
        s.tap(doc_filter(0, 6, W)); s.sample()
        s.tap(doc_row(0, W, 7)); s.sample()
        sn = s.snap
        ck(sn.get("xc2.screen") == DETAIL and sn.get("xc2.detail.id") == 3208 and
           sn.get("xc2.detail.blade.sections") == 9 and sn.get("xc2.detail.blade.section") == 0 and
           sn.get("xc2.detail.blade.section_name") == "基础资料",
           f"{tag}: 焰 opens grouped detail, default real section 基础资料",
           (sn.get("xc2.detail.blade.sections"), sn.get("xc2.detail.blade.section_name")))
        ck(sn.get("xc2.detail.pages_total", 0) >= 2,
           f"{tag}: 焰 基础资料 is paginated instead of clipped", sn.get("xc2.detail.pages_total"))
        s.shot(f"{tag}-blade-3208-sec0-basic-p1", with_map=False, sample=False)
        s.tap(detail_next(W)); s.sample()
        ck(s.snap.get("xc2.detail.pages") == 1, f"{tag}: 基础资料 next page advances")
        s.shot(f"{tag}-blade-3208-sec0-basic-p2", with_map=False, sample=False)
        s.tap(DETAIL_BACK); s.sample(); s.tap(doc_row(0, W, 7)); s.sample()
        for idx, name in enumerate(SECTIONS_3208):
            for _try in range(12):
                off = s.snap.get("xc2.detail.blade.offset", 0)
                vis = s.snap.get("xc2.detail.blade.visible", 0)
                if off <= idx < off + vis:
                    break
                s.tap(((W - 40) if idx >= off + vis else 40, 200)); s.sample()
            off = s.snap.get("xc2.detail.blade.offset", 0)
            vis = s.snap.get("xc2.detail.blade.visible", 0)
            ck(vis > 0 and off <= idx < off + vis and
               all(s.snap.get(f"xc2.detail.blade.visible{i}.w", 0) > 0 for i in range(vis)),
               f"{tag}: blade section tab geometry available ({vis} visible, offset {off})")
            k = idx - off
            s.tap((s.snap[f"xc2.detail.blade.visible{k}.x"] + s.snap[f"xc2.detail.blade.visible{k}.w"] // 2, 200))
            s.sample()
            sn = s.snap
            ck(sn.get("xc2.detail.blade.section") == idx and
               sn.get("xc2.detail.blade.section_name") == name,
               f"{tag}: 焰 detail block {idx}: {name}",
               (sn.get("xc2.detail.blade.section"), sn.get("xc2.detail.blade.section_name")))
            s.shot(f"{tag}-blade-3208-sec{idx}-{SLUG[idx]}", with_map=False, sample=False)
            if idx in (2, 6):
                ck(s.snap.get("xc2.detail.pages_total", 0) >= 2,
                   f"{tag}: {name} paginates its real block", s.snap.get("xc2.detail.pages_total"))
                s.tap(detail_next(W)); s.sample()
                ck(s.snap.get("xc2.detail.pages") == 1 and s.snap.get("xc2.detail.blade.section") == idx,
                   f"{tag}: {name} next page stays in selected block")
                s.shot(f"{tag}-blade-3208-sec{idx}-{SLUG[idx]}-p2", with_map=False, sample=False)
        # cycle back arrow through visible tabs (cover left arrow and boundary).
        for _ in range(9):
            s.tap((40, 200)); s.sample()
        ck(s.snap.get("xc2.detail.blade.section") == 8, f"{tag}: left tab arrow scrolls but keeps selected block")
        s.tap(DETAIL_BACK); s.sample()
        ck(s.snap.get("xc2.screen") == DOC and s.snap.get("xc2.doc.bucket") == 1 and
           s.snap.get("xc2.doc.filter") == 1 and s.snap.get("xc2.doc.offset") == 0,
           f"{tag}: grouped blade detail 返回 restores its group/filter/offset", 
           (s.snap.get("xc2.doc.filter"), s.snap.get("xc2.doc.offset")))
        s.tap(doc_back()); s.sample()
        ck(s.snap.get("xc2.screen") == HOME,
           f"{tag}: blade category 返回首页 returns home")
        # Return path through full search to a ring row: structured too.
        s.tap(home_search(W)); s.sample()
        ck(s.snap.get("xc2.screen") == 1, f"{tag}: full search still available from home")

    report = {"schema": "xc2-duo/p43-blade-ui-replay@1", "total": len(checks),
              "passed": sum(c["ok"] for c in checks), "failed": sum(not c["ok"] for c in checks),
              "checks": checks}
    rp = Path(args.report); rp.parent.mkdir(parents=True, exist_ok=True)
    rp.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"P4.3 BLADE UI REPLAY {'PASS' if report['failed']==0 else 'FAIL'}: {report['passed']}/{report['total']}")
    return 0 if report["failed"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())

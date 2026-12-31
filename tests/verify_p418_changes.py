#!/usr/bin/env python3
"""P4.18 docs-only change audit (no device/host-sim claims).

Verifies the new docs classification/index data, the docs chest popup
contract and that the frozen P4.17 map package members/source files remain
byte-identical.  The optional Q5 linkage design is deliberately *not* part of
this code audit: it must add no map<->docs runtime path.
"""
from __future__ import annotations

import hashlib
import json
import re
import struct
import sys
import zipfile
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
REPO = PLUGINS.parent
ZIP_NAME = "0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip"
EVIDENCE = PLUGINS / "evidence/20261230-p418-docs-phase0"
SRC = PLUGINS / "native/src"

ENEMY_AREAS = {
    "古拉": 136, "斯佩比亚帝国": 95, "伊拉王国": 86, "洛修利亚王国": 75,
    "英维迪亚烈王国": 74, "利贝拉里塔斯岛屿群": 65, "檀佩兰提亚": 63,
    "世界树": 29, "艾尔皮斯灵洞": 26, "莫尔斯断崖": 18, "莫尔斯之地": 14,
    "古代船": 7, "第一低轨道站": 2,
}
ENEMY_RARE = {
    "古拉": 18, "洛修利亚王国": 12, "斯佩比亚帝国": 12, "伊拉王国": 12,
    "英维迪亚烈王国": 10, "世界树": 9, "利贝拉里塔斯岛屿群": 8,
    "檀佩兰提亚": 7, "艾尔皮斯灵洞": 5, "莫尔斯断崖": 5, "": 4, "莫尔斯之地": 3,
}
NPC_AREAS = {
    "英维迪亚烈王国": 168, "斯佩比亚帝国": 150, "古拉": 139, "阿伐利缇亚商会": 118,
    "伊拉王国": 89, "洛修利亚王国": 82, "阿卡狄亚教廷": 74,
    "利贝拉里塔斯岛屿群": 60, "檀佩兰提亚": 18, "": 4, "挑战之地": 3,
    "莫尔斯断崖": 3, "第一低轨道站": 2, "莫尔斯之地": 2, "艾尔皮斯灵洞": 2,
    "古代船": 2, "阿卡狄亚巨神兽船": 1, "世界树": 1, "云海探查船 涡潮号": 1, "爷爷": 1,
}
NPC_RACES = {
    "斯佩比亚人": 198, "诺彭族": 181, "英维迪亚人": 142, "洛修利亚人": 127,
    "古拉人": 111, "未知": 105, "阿卡狄亚人": 35, "芙涅克斯": 17, "": 4,
}
FLOWER_KINDS = {
    "": 89, "暴击强化": 10, "防御强化": 65, "格挡强化": 27, "HP增加": 2,
    "状态强化": 10, "敌人种族特效": 70, "连击强化": 10, "其他": 21,
    "特殊回复": 41, "攻击强化": 123, "御刃者连击强化": 20, "回避强化": 16,
    "抗性强化": 35, "仇恨减少": 20, "仇恨增加": 20, "命中强化": 15,
    "战斗报酬增加": 10, "牵绊强化": 25, "异刃强化": 38, "连锁攻击强化": 2,
}
CHALLENGE_DIFFS = {
    "★": 1, "★☆": 1, "★★☆": 2, "★★": 2, "★★★": 7, "★★★★": 7,
    "★★★★☆": 2, "★★★☆": 1, "★★★★★": 1, "SPECIAL BATTLE": 3,
}


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_hash_list(path: Path):
    out = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        digest, name = line.split(None, 1)
        out[name.strip()] = digest
    return out


def main():
    report_path = Path(sys.argv[1]) if len(sys.argv) > 1 else EVIDENCE / "verify-p418-changes.json"
    zip_path = Path(sys.argv[2]) if len(sys.argv) > 2 else PLUGINS / "out" / ZIP_NAME
    checks = []

    def ck(cond, name, detail=""):
        ok = bool(cond)
        checks.append({"name": name, "ok": ok, "detail": str(detail)})
        print(("PASS " if ok else "FAIL ") + name + ((" :: " + str(detail)) if detail else ""))
        return ok

    raw = zip_path.read_bytes()
    z = zipfile.ZipFile(zip_path)
    names = z.namelist()
    pkg = json.loads(z.read("package.json"))
    ck(pkg.get("version") == "1.1.0-map-preview.26" and pkg.get("title_id") == "0100F3400332C000",
       "package identity is the P4.18 docs preview .26", pkg.get("version"))
    so = z.read("dualscreen/modules/android-arm64-v8a/0100F3400332C000.so")
    pkg_so = None
    for n in names:
        if n.endswith(".so") and n != "dualscreen/modules/android-arm64-v8a/0100F3400332C000.so":
            pkg_so = n
    ck(pkg_so is None and len(so) > 100000, "single ARM64 module present", (len(so), sha(so)))

    # Frozen P4.17 map package members, byte for byte.
    protected = read_hash_list(EVIDENCE / "protected-p417-members.sha256")
    ck(len(protected) == 94, "frozen baseline lists 94 map members", len(protected))
    bad_members = [n for n, h in protected.items() if n not in names or sha(z.read(n)) != h]
    map_members = [n for n in names if n.startswith("dualscreen/map-enhancement/")]
    ck(not bad_members and len(map_members) == 94 and set(map_members) == set(protected),
       "all 94 frozen P4.17 map members byte-identical (no added/removed map member)",
       {"changed": bad_members, "map_members": len(map_members)})
    mm = json.loads(z.read("dualscreen/map-enhancement/manifest.json"))
    ck(mm.get("identity", {}).get("candidate_version") == "1.1.0-map-preview.17",
       "frozen map manifest identity intentionally stays .17", mm.get("identity"))

    # Frozen map-owned sources/tools/specs.
    source_hashes = read_hash_list(EVIDENCE / "protected-baseline.sha256")
    bad_sources = []
    for rel, h in source_hashes.items():
        p = REPO / rel
        if not p.is_file() or sha(p.read_bytes()) != h:
            bad_sources.append(rel)
    ck(not bad_sources and len(source_hashes) == 17,
       "17 frozen P4.17 map source/tool/spec files remain byte-identical",
       {"changed": bad_sources, "count": len(source_hashes)})

    # docs index.
    dz = z.read("dualscreen/local-enhancement/doc-index.bin")
    magic, ver, bc, rc, total, crc, roff, soff, rsz, res = struct.unpack_from("<8sIIIIIIIII", dz, 0)
    ck(magic == b"X2P4DOC1" and ver == 1 and bc == 13 and rc == 8833 and total == len(dz) and
       rsz == 32 and res == 0 and crc == (__import__("zlib").crc32(dz[44:]) & 0xFFFFFFFF),
       "doc-index.bin keeps X2P4DOC1 v1 / 32-byte records / 8833 visible entries",
       (len(dz), sha(dz)))
    buckets = []
    for i in range(bc):
        no, nl, fb, fc, bt, rv = struct.unpack_from("<IIIIII", dz, 44 + i * 24)
        buckets.append((dz[soff + no:soff + no + nl].decode("utf-8"), fb, fc, bt))
    filters = []
    for i in range(bc):
        no, nl, fb, fc, bt, rv = struct.unpack_from("<IIIIII", dz, 44 + i * 24)
        fl = []
        for j in range(fc):
            lo, ll, count, fb2 = struct.unpack_from("<IIII", dz, 44 + bc * 24 + (fb + j) * 16)
            fl.append((dz[soff + lo:soff + lo + ll].decode("utf-8"), count))
        filters.append(fl)
    recs = []
    for i in range(rc):
        r = dz[roff + i * 32:roff + (i + 1) * 32]
        eid, b, filt, no, subo, areao, nl, sl, al, rflags, rv = struct.unpack("<IHHIIIHHHHI", r)
        nm = dz[soff + no:soff + no + nl].decode("utf-8")
        sub = dz[soff + subo:soff + subo + sl].decode("utf-8")
        area = dz[soff + areao:soff + areao + al].decode("utf-8")
        recs.append({"id": eid, "bucket": b, "filter": filt, "sub": sub,
                     "name": nm, "area": area})
    ck(len({r["id"] for r in recs}) == 8833 and all(r["bucket"] < 13 for r in recs),
       "all doc record ids unique and buckets in range")
    b2 = [r for r in recs if r["bucket"] == 2]
    b5 = [r for r in recs if r["bucket"] == 5]
    b3 = [r for r in recs if r["bucket"] == 3]
    ck(len(b2) == 1200 and len(b5) == 920 and len(b3) == 663,
       "enemy 1200 / NPC 920 / chest 663 visible records", (len(b2), len(b5), len(b3)))

    ea = Counter(r["area"] for r in b2)
    na = Counter(r["area"] for r in b5)
    ck(len(ea) == 14 and sum(ea.values()) == 1200 and all(ea[k] == v for k, v in ENEMY_AREAS.items()) and ea[""] == 510,
       "Q1 enemy area groups: 13 named + unlabelled = 14; all counts audited", dict(ea))
    ck(len(na) == 20 and sum(na.values()) == 920 and all(na[k] == v for k, v in NPC_AREAS.items()),
       "Q3 NPC area groups: 19 named + unlabelled = 20; all counts audited", dict(na))
    rare = Counter(r["area"] for r in b2 if r["sub"] == "珍稀种")
    ck(sum(rare.values()) == 105 and all(rare[k] == v for k, v in ENEMY_RARE.items()),
       "Q1 rare-kind enemy totals match source subtype (105 rare / 1095 ordinary)", dict(rare))
    gormott = [r for r in b2 if r["area"] == "古拉"]
    ck(sum(1 for r in gormott if r["sub"] == "珍稀种") == 18 and
       sum(1 for r in gormott if r["sub"] != "珍稀种") == 118,
       "Guura example: 118 ordinary + 18 rare = 136", len(gormott))
    races = Counter(r["sub"] for r in b5)
    ck(len(races) == 9 and all(races[k] == v for k, v in NPC_RACES.items()),
       "Q3 NPC race tags are the existing source '性别·人种' value (9 buckets incl. 4 blank)", dict(races))
    ck(all(r["sub"] == "" for r in b3),
       "Q4 chest records stay source-shaped (sub empty; UI badge is presentation-only)")
    b6 = [r for r in recs if r["bucket"] == 6]
    b11 = [r for r in recs if r["bucket"] == 11]
    b12 = [r for r in recs if r["bucket"] == 12]
    ck(len(b6) == 3976 and len(b11) == 27 and len(b12) == 669,
       "Phase 1: items/weapons 3976 / challenge 27 / flower parts 669 visible records",
       (len(b6), len(b11), len(b12)))
    flowers = Counter(r["sub"] for r in b12)
    ck(dict(flowers) == FLOWER_KINDS,
       "flower-part category data equals local 种类 field (20 named + unlabelled 89)", dict(flowers))
    diffs = Counter(r["sub"] for r in b11)
    specials = sorted(r["name"] for r in b11 if r["sub"] == "SPECIAL BATTLE")
    ck(dict(diffs) == CHALLENGE_DIFFS and specials ==
       ["巨神兽战舰强袭", "疯狂进击", "羽蛇袭击"],
       "challenge list has 24 local star strings + 3 SPECIAL BATTLE (no missing/empty)",
       {"counts": dict(diffs), "specials": specials})
    items = [r for r in b6 if r["filter"] == 1]
    weapons = [r for r in b6 if r["filter"] == 2]
    ic = Counter(r["sub"] for r in items)
    wc = Counter(r["sub"] for r in weapons)
    ck(len(items) == 2573 and len(weapons) == 1403 and len(ic) == 11 and len(wc) == 32 and
       ic["饰品"] == 668 and ic[""] == 12 and wc["大剑"] == 61 and wc["圣杯之剑"] == 61,
       "items/weapons are separate filter groups with audited sub categories",
       {"items": len(items), "weapons": len(weapons), "item_cats": len(ic), "weapon_types": len(wc)})

    # Source-level Q4/Q6 popup contract.
    apph = (SRC / "xc2_app.h").read_text(encoding="utf-8")
    uic = (SRC / "xc2_ui.c").read_text(encoding="utf-8")
    p1c = (SRC / "xc2_p1.c").read_text(encoding="utf-8")
    d18 = (SRC / "xc2_docs18.c").read_text(encoding="utf-8")
    ck("int h = 324 + body_h;" in apph and "*py = (1080 + 88 - h) / 2;" in apph,
       "Q6 detail modal height is content-driven and vertically centered in the safe area")
    ck("int body_h = d18_chest_detail_body_h(sp->doc_chest_sel_id, W);" in uic and
       "doc18_detail_bottom_rect(px, py, pw, body_h" in uic and
       "doc18_detail_mark_rect(px, py, pw, body_h" in uic and
       "int body_h = d18_chest_detail_body_h(s->doc_chest_sel_id, W);" in p1c and
       "doc18_detail_mark_rect(px, py, pw, body_h" in p1c,
       "renderer and tap handler share the same body_h geometry (bottom button hitbox aligned)")
    ck("int h = 168 + n * 92 + (n - 1) * 8 + 96;" in apph and "if (n > 5) n = 5;" in apph and
       "if (n > 5) n = 5;" in uic,
       "Q4 collection modal grows with cluster count and caps at the measured max 5")
    ck('open ? "取消标记" : "标记打开", open ? 0 : 1, enabled' in uic and
       "chest_set_manual(s, slot, !old);" in p1c and
       'if (s->doc_bucket == 3 && s->doc_chest_kind)' in p1c,
       "Q6 bottom action toggles the real P4.16 slot through chest_set_manual; popup swallows taps")
    cols = re.search(r"static inline void doc18_detail_cols\(.*?\n\}", apph, re.S)
    coltext = cols.group(0) if cols else ""
    ck(all(f"* {n} / 100" in coltext for n in (31, 46, 70, 85)),
       "detail table keeps audited 31/15/24/15/15 column proportions", coltext.replace("\n", " ")[:220])
    ck("int d18_wrap_count_px(const char" in d18 and "return d18_wrap_count_px(text, maxw, px);" in uic,
       "UI and data layout share one pixel-wrap line counter")
    d18p = (SRC / "xc2_docs18.c").read_text(encoding="utf-8")
    h18 = (SRC / "xc2_docs18.h").read_text(encoding="utf-8")
    head = re.search(r"#define\s+D18_MAX_CLUSTER_CHESTS\s+(\d+)", h18)
    ck(bool(head) and int(head.group(1)) >= 5, "docs chest helper supports at least the measured 5-chest cluster max",
       head.group(1) if head else "missing")
    d18_docs = uic[uic.index("P4.18 docs-only visuals"):uic.index("static void render_home")]
    ck("doc18_detail_modal_rect(W, body_h" in d18_docs and
       "render_doc18_chest_collection" in d18_docs and
       "render_doc18_chest_detail" in d18_docs and
       'tx_draw(fb, px + 32, py + 28, title, C_TEXT);' in d18_docs,
       "docs-side chest collection/detail UI is isolated in the P4.18 docs visual block")
    # P4.18 Phase 1: implemented docs map hub / category hub / grouped detail contracts.
    tools = (PLUGINS / "tools" / "p43_docs_index.py").read_text(encoding="utf-8")
    ck("def challenge_difficulty_map" in tools and "def flower_kind" in tools and
       'group == "挑战战斗"' in tools and 'group == "花的零件"' in tools,
       "visible index carries local challenge difficulty and flower 种类 categories")
    ck("ui_doc18_map_flow" in uic and "ui_doc18_region_picker" in uic and
       "ui_doc18_map_list" in uic and "ui_doc18_map_view" in uic and
       "ui_doc18_point_popup" in uic and "tap_doc18_map_flow" in p1c and
       "doc_open_chest_marker" in p1c and "d18_map_point_doc_entries" in d18p and
       "d18_maps_for_region" in d18p and "d18_region_visible_groups" in d18p,
       "three-level visible docs map flow and point→detail popup are implemented")
    ck("open_map_context_from_detail" in p1c and "do_map_jump(s);" not in p1c and
       "doc_map_mode = 1;" in p1c and "doc_area = -1;" in p1c and "doc_map = -1;" in p1c and
       "push_screen(s, SC_DOC);" in p1c and "暂无对应地图点位" in uic and
       "在地图查看" in uic and "在地图查看" in p1c,
       "detail→map is routed through docs map context; no direct do_map_jump call; no-map label present")
    ck("ui_doc18_challenge_list" in uic and "ui_detail_challenge" in uic and
       "ui_doc18_hub_entry" in uic and "ui_doc18_cat_page" in uic and
       "ui_doc18_hub_list" in uic and "ui_detail_flower" in uic and
       "ui_detail_item" in uic and "ui_detail_weapon" in uic,
       "challenge, flower-part, item and weapon list/detail pages are implemented")
    ck("doc18_detail_full_rect" not in apph and "doc18_detail_full_rect" not in uic and
       "doc18_detail_full_rect" not in p1c and "完整资料 ›" not in uic and
       "open_detail_from_map(s, id);" not in p1c and
       "标记打开" in uic and "取消标记" in uic and
       'open ? "取消标记" : "标记打开", open ? 0 : 1, enabled' in uic,
       "chest popup has no full-documents button and retains Q4/Q6 table plus mark action")
    ofm = re.search(r"static void open_detail_from_map\(State \*s, int id\) \{.*?\n\}", p1c, re.S)
    ofm_text = ofm.group(0) if ofm else ""
    ck(bool(ofm) and "doc_clear_chest_popup" not in ofm_text and
       "doc_clear_point_popup" not in ofm_text and
       "s->doc_target_id = id;" in ofm_text and "open_detail(s, id);" in ofm_text and
       "s->detail_from_map = 1;" in ofm_text and
       "pop_screen(s);" in p1c,
       "map-detail entry preserves source popup state; detail top back still pops to its source screen")
    ck("ui_doc18_collect_full" in uic and "ui_doc18_salvage_full" in uic and
       "popup_draw_collect" in uic and "kDocSalvageTitles6" in uic and
       "p4d_salvage_page(" in uic and "p4d_salvage_cell(" in uic and
       "p4d_salvage_page_count" in p1c and
       "doc_point_kind = (n == 1 && (s->doc_bucket == 4 || s->doc_bucket == 9)) ? 2 : 1;" in p1c and
       "if (s->doc_point_kind == 2 && (bucket == 4 || bucket == 9))" in p1c and
       "s->doc_point_kind = 2;" in p1c and
       "doc18_full_prev_rect" in p1c and "doc18_full_next_rect" in p1c and
       "P415_SECTION_COLLECT" in uic and "DOC18_COLLECT_FULL_H" in apph and
       "DOC18_SALVAGE_FULL_H" in apph and "打开 ›" in uic,
       "collect/salvage single and multi-entry map popups open complete content directly: "
       "nine-column collect table, 2/4/6-column salvage source tables and paging")
    p4docs = (SRC / "xc2_p4docs.c").read_text(encoding="utf-8")
    stblob = z.read("dualscreen/local-enhancement/salvage-tables.bin")
    sth = struct.unpack_from("<8sIIIIIIIIIII", stblob, 0)
    ck(sth[0] == b"X2P4SLG1" and sth[1] == 1 and sth[2] == 41 and sth[3] == 683 and
       sth[4] == 8074 and sth[10] == len(stblob) and
       sth[11] == (__import__("zlib").crc32(stblob[64:]) & 0xffffffff) and
       "file:local-enhancement/salvage-tables.bin" in p4docs and
       "X2P4SLG1" in p4docs and "p4d_salvage_state" in p4docs and
       "p4d_salvage_page_count" in p4docs and "p4d_salvage_page(" in p4docs and
       "p4d_salvage_cell" in p4docs,
       "salvage-tables.bin is packaged with 41 entries / 683 tables / 8074 cells and native loader")
    ck("d18_entry_area_group" in d18p and "d18_map_content_rect" in d18p and
       "p4d_cat_group_count" in p4docs and "d18_region_visible_groups" in d18p and
       "p4d_cat_list_page" in p4docs,
       "offline region→map→point mapping and category helpers are present")
    modelc = (SRC / "xc2_model.c").read_text(encoding="utf-8")
    ck("int xm_doc_entry_visible(" in modelc and
       "p4d_entry_info(id, &de)" in modelc and
       "if (!xm_doc_entry_visible((int)e.id)) continue;" in modelc and
       "p1_query_count(&q)" not in modelc,
       "docs search results are filtered through the visible doc-index membership; hidden guides excluded")
    ck("if (!xm_doc_entry_visible(id)) return;" in p1c and
       "s->detail_id = id;" in p1c and "push_screen(s, SC_DETAIL);" in p1c and
       "if (!xm_doc_entry_visible(id)) return;" in
       re.search(r"static void open_detail_from_map\(State \*s, int id\) \{.*?\n\}",
                 p1c, re.S).group(0),
       "docs detail and map-popup entry share the visible doc-index guard")

    report = {"schema": "xc2duo-p418-changes@1", "candidate": ZIP_NAME, "bytes": len(raw),
              "sha256": sha(raw), "module_sha256": sha(so),
              "doc_index_sha256": sha(dz),
              "salvage_tables_sha256": sha(stblob), "total": len(checks),
              "passed": sum(1 for c in checks if c["ok"]),
              "failed": sum(1 for c in checks if not c["ok"]), "checks": checks}
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"P4.18 CHANGES VERIFY {'PASS' if report['failed'] == 0 else 'FAIL'}: "
          f"{report['passed']}/{report['total']}")
    return 0 if report["failed"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())

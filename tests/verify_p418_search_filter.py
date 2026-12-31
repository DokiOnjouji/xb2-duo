#!/usr/bin/env python3
"""P4.18.26 docs search hidden-filter audit (data + static paths, no device claims).

The local guide catalog marks 101 database guide rows as hidden (93 base + 8
Torna).  The docs browse index already contains only the remaining 8,833
visible records.  This gate proves that using that same visible membership as
the search-result filter yields zero hidden results while retaining every
visible record, checks each of the 101 hidden rules individually and walks
every base/Torna search/guide page.  It also audits all native entry/detail
paths and asserts that xm_search_page() and open_detail() share the same
doc-index visibility predicate instead of returning or opening raw P1 rows.
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
REPO = PLUGINS.parent
SOURCE_ROOT = REPO.parent / "xc2-local"
SRC = PLUGINS / "native/src"
ZIP_NAME = "0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip"
PREFIX_LOCAL = "dualscreen/local-enhancement/"


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def u16(data: bytes, off: int) -> int:
    return struct.unpack_from("<H", data, off)[0]


def u32(data: bytes, off: int) -> int:
    return struct.unpack_from("<I", data, off)[0]


def read_doc_ids(blob: bytes) -> tuple[set[int], int]:
    magic, ver, buckets, records, total, crc, roff, soff, rsz, rsv = struct.unpack_from(
        "<8sIIIIIIIII", blob, 0)
    if magic != b"X2P4DOC1" or ver != 1 or buckets != 13 or rsz != 32:
        raise ValueError("bad doc-index header")
    if total != len(blob) or crc != (__import__("zlib").crc32(blob[44:]) & 0xFFFFFFFF):
        raise ValueError("bad doc-index length/CRC")
    ids = set()
    for i in range(records):
        r = blob[roff + i * 32:roff + (i + 1) * 32]
        ids.add(struct.unpack_from("<I", r, 0)[0])
    return ids, records


def read_p1_entries(blob: bytes) -> list[dict]:
    if blob[:4] != b"PXI1":
        raise ValueError("bad p1 index magic")
    n, eo, stride = u32(blob, 12), u32(blob, 16), u32(blob, 20)
    gc, go = u32(blob, 24), u32(blob, 28)
    groups = []
    for i in range(gc):
        off, length = u32(blob, go + i * 16), u16(blob, go + i * 16 + 4)
        groups.append(blob[off:off + length].decode("utf-8"))
    out = []
    for i in range(n):
        e = blob[eo + i * stride:eo + (i + 1) * stride]
        eid = u32(e, 0)
        no, nl = u32(e, 4), u16(e, 8)
        flags = u16(e, 10)
        group_index = u16(e, 18)
        if no + nl > len(blob):
            raise ValueError("P1 name out of range")
        out.append({
            "id": eid,
            "name": blob[no:no + nl].decode("utf-8"),
            "edition": (flags >> 2) & 1,
            "group": groups[group_index],
        })
    return out


def function_body(source: str, signature: str) -> str:
    try:
        start = source.index(signature)
    except ValueError:
        return ""
    brace = source.index("{", start)
    depth = 0
    i = brace
    state = "code"
    while i < len(source):
        c = source[i]
        nxt = source[i + 1] if i + 1 < len(source) else ""
        if state == "code":
            if c == "/" and nxt == "/":
                state = "line"
            elif c == "/" and nxt == "*":
                state = "block"
            elif c == '"':
                state = "string"
            elif c == "'":
                state = "char"
            elif c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    return source[start:i + 1]
        elif state == "line":
            if c == "\n":
                state = "code"
        elif state == "block":
            if c == "*" and nxt == "/":
                state = "code"
                i += 1
        elif state == "string":
            if c == "\\":
                i += 1
            elif c == '"':
                state = "code"
        elif state == "char":
            if c == "\\":
                i += 1
            elif c == "'":
                state = "code"
        i += 1
    return ""


def main() -> int:
    report_path = (Path(sys.argv[1]) if len(sys.argv) > 1
                   else PLUGINS / "evidence/20261231-p418-search-hidden-filter/"
                                "verify-p418-search-filter.json")
    zip_path = (Path(sys.argv[2]) if len(sys.argv) > 2
                else PLUGINS / "out" / ZIP_NAME)
    checks = []

    def ck(cond, name, detail=""):
        ok = bool(cond)
        checks.append({"name": name, "ok": ok, "detail": str(detail)})
        print(("PASS " if ok else "FAIL ") + name + ((" :: " + str(detail)) if detail else ""))
        return ok

    catalog = json.loads((SOURCE_ROOT / "guide-catalog.json").read_text(encoding="utf-8"))
    hidden_base = {int(x["id"]) for x in catalog["base"].get("hidden", [])}
    hidden_torna = {int(x["id"]) for x in catalog["torna"].get("hidden", [])}
    hidden = hidden_base | hidden_torna
    base_visible_guides = {int(x) for x in catalog["base"].get("order", [])}
    torna_visible_guides = {int(x) for x in catalog["torna"].get("order", [])}
    updates = {int(x) for x in catalog["base"].get("updates", [])}
    ck(len(hidden_base) == 93 and len(hidden_torna) == 8 and len(hidden) == 101 and
       not (hidden_base & hidden_torna),
       "local guide-catalog hidden rule is 93 base + 8 Torna = 101 unique IDs",
       {"base": len(hidden_base), "torna": len(hidden_torna), "total": len(hidden)})

    z = zipfile.ZipFile(zip_path)
    names = set(z.namelist())
    raw = zip_path.read_bytes()
    p1 = read_p1_entries(z.read("dualscreen/data/p1index.bin"))
    doc_ids, doc_n = read_doc_ids(z.read(PREFIX_LOCAL + "doc-index.bin"))
    p1_ids = {e["id"] for e in p1}
    ck(len(p1) == 8934 and len(p1_ids) == 8934 and doc_n == 8833 and
       len(doc_ids) == 8833 and not (hidden & doc_ids) and len(hidden & p1_ids) == 101 and
       (p1_ids - doc_ids) == hidden and doc_ids <= p1_ids,
       "doc-index visible membership excludes exactly the 101 hidden IDs and loses no visible record",
       {"p1": len(p1_ids), "doc_index": len(doc_ids), "hidden_in_p1": len(hidden & p1_ids),
        "hidden_in_doc_index": len(hidden & doc_ids),
        "p1_minus_doc_index": len(p1_ids - doc_ids)})

    filtered_entries = [e for e in p1 if e["id"] in doc_ids]
    filtered_ids = {e["id"] for e in filtered_entries}
    ck(len(filtered_entries) == 8833 and not (filtered_ids & hidden) and doc_ids <= filtered_ids,
       "membership filter yields 8,833 visible results with 0 hidden hits",
       {"kept": len(filtered_entries), "hidden_hits": len(filtered_ids & hidden)})

    def simulate(query: str, edition: int | None = None, group: str | None = None):
        needle = query.casefold()
        raw_ids = []
        for e in p1:
            if edition is not None and e["edition"] != edition:
                continue
            if group is not None and e["group"] != group:
                continue
            if needle and needle not in e["name"].casefold():
                continue
            raw_ids.append(e["id"])
        kept = [eid for eid in raw_ids if eid in doc_ids]
        return raw_ids, kept

    cases = []
    raw_all_base, kept_all_base = simulate("", edition=0)
    cases.append({"case": "search-all-base", "raw": len(raw_all_base), "filtered": len(kept_all_base),
                  "hidden_hits": len(set(kept_all_base) & hidden)})
    ck(len(raw_all_base) == 7972 and len(kept_all_base) == 7879 and
       not (set(kept_all_base) & hidden),
       "搜索全库 body edition drops 93 hidden base guides and keeps 7,879 visible results",
       cases[-1])

    raw_all_torna, kept_all_torna = simulate("", edition=1)
    cases.append({"case": "search-all-torna", "raw": len(raw_all_torna),
                  "filtered": len(kept_all_torna), "hidden_hits": len(set(kept_all_torna) & hidden)})
    ck(len(raw_all_torna) == 962 and len(kept_all_torna) == 954 and
       not (set(kept_all_torna) & hidden),
       "Torna search drops 8 hidden Torna guides and keeps 954 visible results",
       cases[-1])

    raw_guide_base, kept_guide_base = simulate("", edition=0, group="攻略")
    cases.append({"case": "guide-group-base", "raw": len(raw_guide_base),
                  "filtered": len(kept_guide_base), "hidden_hits": len(set(kept_guide_base) & hidden)})
    ck(len(raw_guide_base) == 248 and len(kept_guide_base) == 155 and
       not (set(kept_guide_base) & hidden) and
       (base_visible_guides | updates) <= set(kept_guide_base),
       "攻略搜索结果 base edition drops 93 hidden rows; all 139 visible guides + 16 updates stay",
       cases[-1])

    raw_guide_torna, kept_guide_torna = simulate("", edition=1, group="攻略")
    cases.append({"case": "guide-group-torna", "raw": len(raw_guide_torna),
                  "filtered": len(kept_guide_torna), "hidden_hits": len(set(kept_guide_torna) & hidden)})
    ck(len(raw_guide_torna) == 39 and len(kept_guide_torna) == 31 and
       not (set(kept_guide_torna) & hidden),
       "攻略搜索结果 Torna edition drops 8 hidden rows and preserves all 31 visible guides",
       cases[-1])

    raw_home, kept_home = simulate("首页", edition=0)
    cases.append({"case": "home-search-首页", "raw": len(raw_home), "filtered": len(kept_home),
                  "raw_ids": raw_home, "filtered_ids": kept_home,
                  "hidden_hits": len(set(kept_home) & hidden)})
    ck(raw_home == [1] and kept_home == [],
       "searching 首页 returns ID 1 only in raw P1 data and zero results after hidden filtering",
       cases[-1])

    raw_visible_guide, kept_visible_guide = simulate("流程攻略", edition=0)
    removed_guide = set(raw_visible_guide) - set(kept_visible_guide)
    cases.append({"case": "visible-guide-keyword", "raw": len(raw_visible_guide),
                  "filtered": len(kept_visible_guide), "removed": sorted(removed_guide),
                  "hidden_hits": len(set(kept_visible_guide) & hidden)})
    ck(3362 not in kept_visible_guide and
       bool(kept_visible_guide) and removed_guide <= hidden and
       not (set(kept_visible_guide) & hidden) and 3362 in removed_guide,
       "visible guide keyword search still works while hidden ID 3362 is removed",
       cases[-1])

    raw_task, kept_task = simulate("捉迷藏", edition=0)
    cases.append({"case": "visible-task-keyword", "raw": len(raw_task), "filtered": len(kept_task),
                  "raw_ids": raw_task, "filtered_ids": kept_task})
    ck(raw_task == [3226] and kept_task == [3226],
       "visible task keyword 捉迷藏 still opens visible ID 3226",
       cases[-1])

    raw_item, kept_item = simulate("普通核心水晶", edition=0)
    ck(len(raw_item) >= 1 and len(kept_item) == len(raw_item) and 8564 in kept_item and
       not (set(kept_item) & hidden),
       "visible item keyword 普通核心水晶 still returns visible ID 8564",
       {"raw": len(raw_item), "filtered": len(kept_item), "has_8564": 8564 in kept_item})

    raw_torna_enemy, kept_torna_enemy = simulate("珍稀种敌人", edition=1)
    ck(raw_torna_enemy == [4194] and kept_torna_enemy == [],
       "Torna hidden ID 4194 珍稀种敌人 has exactly one raw name hit and zero filtered hits",
       {"raw_ids": raw_torna_enemy, "filtered_ids": kept_torna_enemy})

    # One data assertion for every hidden rule row.  Each hidden record must be
    # present in raw P1, absent from the visible docs set, findable in raw data by
    # its name, and absent from the filtered result of that same name query.
    per_hidden = []
    for volume, edition in (("base", 0), ("torna", 1)):
        for item in catalog[volume].get("hidden", []):
            hid = int(item["id"])
            name = str(item["name"])
            raw_ids, kept = simulate(name, edition=edition)
            row = {
                "volume": volume,
                "id": hid,
                "name": name,
                "in_p1": hid in p1_ids,
                "in_doc_index": hid in doc_ids,
                "raw_name_hits": len(raw_ids),
                "raw_contains_id": hid in raw_ids,
                "filtered_total": len(kept),
                "filtered_contains_id": hid in kept,
                "filtered_hidden_hits": len(set(kept) & hidden),
                "ok": (hid in p1_ids and hid not in doc_ids and hid in raw_ids and
                       hid not in kept and not (set(kept) & hidden)),
            }
            per_hidden.append(row)
    ck(len(per_hidden) == 101 and all(x["ok"] for x in per_hidden) and
       sum(1 for x in per_hidden if x["volume"] == "base") == 93 and
       sum(1 for x in per_hidden if x["volume"] == "torna") == 8,
       "all 101 hidden IDs individually pass P1-present/docs-absent/raw-hit/filtered-absent assertions",
       {"asserted": len(per_hidden), "passed": sum(1 for x in per_hidden if x["ok"]),
        "base": sum(1 for x in per_hidden if x["volume"] == "base" and x["ok"]),
        "torna": sum(1 for x in per_hidden if x["volume"] == "torna" and x["ok"])})

    # Paging must be applied after hidden filtering.  Walk every page at the UI
    # page size and prove pages are disjoint, complete and hidden-free.
    pagination_cases = []
    for case_name, ids, expected_pages in (
        ("search-all-base", kept_all_base, 788),
        ("search-all-torna", kept_all_torna, 96),
        ("guide-group-base", kept_guide_base, 16),
        ("guide-group-torna", kept_guide_torna, 4),
    ):
        pages = [ids[start:start + 10] for start in range(0, len(ids), 10)]
        flattened = [eid for page in pages for eid in page]
        no_hidden = all(not (set(page) & hidden) for page in pages)
        no_dupes = len(flattened) == len(set(flattened)) and flattened == ids
        last_ok = (not pages[-1] or len(pages[-1]) == ((len(ids) - 1) % 10) + 1)
        rec = {"case": case_name, "total": len(ids), "pages": len(pages),
               "expected_pages": expected_pages, "no_hidden": no_hidden,
               "complete_disjoint_ordered": no_dupes, "last_page": len(pages[-1]) if pages else 0,
               "ok": len(pages) == expected_pages and no_hidden and no_dupes and last_ok}
        pagination_cases.append(rec)
    ck(len(pagination_cases) == 4 and all(x["ok"] for x in pagination_cases),
       "filtered pagination is complete/disjoint/hidden-free across all base/Torna search and guide pages",
       pagination_cases)

    model_src = (SRC / "xc2_model.c").read_text(encoding="utf-8")
    model_h = (SRC / "xc2_model.h").read_text(encoding="utf-8")
    p1_src = (SRC / "xc2_p1.c").read_text(encoding="utf-8")
    ui_src = (SRC / "xc2_ui.c").read_text(encoding="utf-8")
    p4d_src = (SRC / "xc2_p4docs.c").read_text(encoding="utf-8")
    body = function_body(model_src, "int xm_search_page(")
    pred_body = function_body(model_src, "int xm_doc_entry_visible(")
    info_body = function_body(p4d_src, "int p4d_entry_info(")
    open_detail_body = function_body(p1_src, "static void open_detail(")
    render_book_body = function_body(ui_src, "static void render_book(")
    render_keyboard_body = function_body(ui_src, "static void render_keyboard(")
    render_group_body = function_body(ui_src, "static void render_group(")
    tap_book_body = function_body(p1_src, "static void tap_book(")
    tap_home_body = function_body(p1_src, "static void tap_home(")
    tap_doc18_area_body = function_body(p1_src, "static void tap_doc18_area(")
    open_doc_search_body = function_body(p1_src, "static void open_doc_search(")
    tap_group_body = function_body(p1_src, "static void tap_group(")
    do_swipe_body = function_body(p1_src, "static void do_swipe(")
    open_from_map_body = function_body(p1_src, "static void open_detail_from_map(")
    ck(("int xm_doc_entry_visible(int id);" in model_h and bool(pred_body) and
        "p4d_entry_info(id, &de) == 1" in pred_body and "P4dEntry de;" in pred_body),
       "single exported docs-index visibility predicate gates every search-derived path")
    ck("g_doc_state != 1" in info_body and "id <= 0" in info_body and
       "return 0;" in info_body,
       "docs membership lookup fails closed when doc-index is unavailable or the ID is invalid",
       {"predicate_chars": len(pred_body), "lookup_chars": len(info_body)})
    ck(bool(body) and "xm_doc_entry_visible((int)e.id)" in body and
       "p1_query_count(&q)" not in body,
       "xm_search_page walks visible results only; raw p1_query_count is not used for totals",
       {"body_chars": len(body)})
    ck(bool(open_detail_body) and
       "if (!xm_doc_entry_visible(id)) return;" in open_detail_body and
       open_detail_body.index("if (!xm_doc_entry_visible(id)) return;") <
       open_detail_body.index("s->detail_id = id;") and
       "push_screen(s, SC_DETAIL);" in open_detail_body,
       "open_detail rejects non-visible docs IDs before touching state or pushing detail",
       {"body_chars": len(open_detail_body)})
    ck(bool(open_from_map_body) and
       "if (!xm_doc_entry_visible(id)) return;" in open_from_map_body and
       open_from_map_body.index("if (!xm_doc_entry_visible(id)) return;") <
       open_from_map_body.index("s->doc_target_id = id;") and
       open_from_map_body.index("if (!xm_doc_entry_visible(id)) return;") <
       open_from_map_body.index("open_detail(s, id);"),
       "map-popup detail entry rejects non-visible IDs before mutating target state",
       {"body_chars": len(open_from_map_body)})

    # Every raw P1 query traversal must live in xm_search_page.  UI/list paths
    # can only receive already-filtered result IDs through xm_search_page.
    query_symbols = ("p1_query_init(", "p1_query_set_text(", "p1_query_next(")
    stray = []
    for p in sorted(SRC.glob("*.c")):
        text = p.read_text(encoding="utf-8")
        for symbol in query_symbols:
            occurrences = text.count(symbol)
            allowed = body.count(symbol) if p.name == "xc2_model.c" else 0
            if occurrences != allowed:
                stray.append({"file": p.name, "symbol": symbol,
                              "occurrences": occurrences, "allowed": allowed})
    ck(not stray and all(body.count(x) == 1 for x in query_symbols),
       "the P1 raw query traversal exists only inside xm_search_page; no other C path bypasses it",
       {"stray": stray})

    ck("xm_search_page(sp->query, sp->book_edition, sp->book_group, sp->book_off," in render_book_body and
       "XC2_BOOK_ROWS, ids, &total);" in render_book_body and
       "xm_search_page(sp->input, sp->book_edition, sp->book_group, 0, 5, ids, &total);" in render_keyboard_body and
       'xm_search_page("", sp->book_edition, g, 0, 0, 0, &total);' in render_group_body,
       "search results, keyboard live preview and group counts all call the filtered xm_search_page",
       {"book_chars": len(render_book_body), "keyboard_chars": len(render_keyboard_body),
        "group_chars": len(render_group_body)})

    ck("home_search_rect(W, &rx, &ry, &rw, &rh);" in tap_home_body and
       "open_doc_search(s);" in tap_home_body and
       "if (in_rect(x, y, rx, ry, rw, rh)) {\n        open_doc_search(s);" in tap_home_body and
       "doc18_search_rect(W, &rx, &ry, &rw, &rh);" in tap_doc18_area_body and
       "open_doc_search(s);" in tap_doc18_area_body and
       'push_screen(s, SC_BOOK);' in open_doc_search_body,
       "docs-home full search and in-category search buttons enter the same SC_BOOK search page")

    ck("xm_search_page(s->query, s->book_edition, s->book_group, s->book_off, XC2_BOOK_ROWS," in tap_book_body and
       "if (i < got && ids[i]) open_detail(s, ids[i]);" in tap_book_body and
       "s->book_off += XC2_BOOK_ROWS;" in tap_book_body and
       "if (s->book_off + XC2_BOOK_ROWS < total)" in tap_book_body and
       "xm_search_page(s->query, s->book_edition, s->book_group, 0, 0, 0, &total);" in do_swipe_body and
       "if (dir == 0 && s->book_off + XC2_BOOK_ROWS < total)" in do_swipe_body,
       "search rows/paging/swipe use filtered IDs and filtered totals; detail opens only a returned visible row")

    ck("if (s->book_edition != i) {" in tap_book_body and
       "s->book_edition = i;" in tap_book_body and
       "s->book_off = 0;" in tap_book_body and
       "s->book_group = g;" in tap_group_body and
       "s->book_off = 0;" in tap_group_body and
       "xm_search_page(sp->query, sp->book_edition, sp->book_group," in render_book_body and
       "xm_search_page(sp->input, sp->book_edition, sp->book_group," in render_keyboard_body,
       "base/Torna switch and guide-group switch reset paging and feed the same filter in results and preview")

    ck("s->input_target = INPUT_BOOK;" in tap_book_body and
       "push_screen(s, SC_KEYBOARD);" in tap_book_body and
       "memcpy(s->query, s->input, sizeof(s->query));" in function_body(p1_src, "static void kb_key_tap(") and
       "s->book_off = 0;" in function_body(p1_src, "static void kb_key_tap("),
       "keyboard preview consumes the same edition/group state and submitting resets result paging")

    report = {
        "schema": "xc2duo-p418-search-filter@2",
        "candidate": zip_path.name,
        "candidate_bytes": len(raw),
        "candidate_sha256": sha(raw),
        "p1_index_sha256": sha(z.read("dualscreen/data/p1index.bin")),
        "doc_index_sha256": sha(z.read(PREFIX_LOCAL + "doc-index.bin")),
        "guide_catalog_sha256": sha((SOURCE_ROOT / "guide-catalog.json").read_bytes()),
        "counts": {
            "hidden_base": len(hidden_base), "hidden_torna": len(hidden_torna),
            "hidden_total": len(hidden), "p1_total": len(p1), "doc_index_total": len(doc_ids),
            "filtered_total": len(filtered_entries), "filtered_hidden_hits": len(filtered_ids & hidden),
            "visible_guides_base": len(base_visible_guides),
            "visible_guides_torna": len(torna_visible_guides), "updates": len(updates),
        },
        "query_cases": cases,
        "per_hidden_assertions": per_hidden,
        "pagination_cases": pagination_cases,
        "total": len(checks),
        "passed": sum(1 for c in checks if c["ok"]),
        "failed": sum(1 for c in checks if not c["ok"]),
        "checks": checks,
    }
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"P4.18 SEARCH FILTER VERIFY {'PASS' if report['failed'] == 0 else 'FAIL'}: "
          f"{report['passed']}/{report['total']}")
    return 0 if report["failed"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())

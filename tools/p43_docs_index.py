#!/usr/bin/env python3
"""P4.3 local-database audit, document text shaping, and binary browse index.

Source of truth is the embedded `#db` JSON in xc2-local/异度神剑2.html.  The
index only carries fields already present in that database (plus the existing
guide-catalog cleanup policy and directory.js.tpl's derived guideType label).
No field is invented; all bytes are deterministic for a given source.
"""
from __future__ import annotations

import hashlib
import html
import json
import re
import struct
import zlib
from collections import Counter
from pathlib import Path

import p4_xc2_local as xl
from p43_blade_shape import BLADE_TYPES, blade_summary, roster_profiles, shape_all_blades
from p43_task_flow import task_stage_lines

DOC_MAGIC = b"X2P4DOC1"
DOC_VERSION = 1
DOC_BUCKET_COUNT = 13
DOC_RECORD_SIZE = 32
DOC_HEADER_SIZE = 44
DOC_BUCKET_SIZE = 24
DOC_FILTER_SIZE = 16
DOC_MAX_BYTES = 2 * 1024 * 1024

# Ordered as they appear on the P4.3 home page.  Group membership comes from
# xc2-local's existing `group` field; only the UI-facing grouping is new.
BUCKETS = [
    ("任务 / 攻略", "任务 235 + 可见攻略 170 + 版本更新 16", [0, 1]),
    ("异刃", "本地名册 57 主条目（5 个 bladeTypes 分组）+ 61 个附属页（55 牵绊圆环 + 6 制作页）", [1]),
    ("敌人", "敌人 1200；显示本地 sub 与地区", [2]),
    ("宝箱", "宝箱 663", [3]),
    ("采集点", "采集点 364；显示本地 sub 与地区", [4]),
    ("NPC", "NPC 920；显示地区", [5]),
    ("物品 / 武器", "物品 2573 + 武器 1403", [6]),
    ("商店", "商店 87", [7]),
    ("佣兵团", "佣兵团 274", [8]),
    ("打捞点", "打捞点 41", [9]),
    ("牵绊对话", "牵绊对话 73", [10]),
    ("挑战战斗", "挑战战斗 27", [11]),
    ("花的零件", "花的零件 669", [12]),
]

GROUP_BUCKET = {
    "敌人": 2, "宝箱": 3, "采集点": 4, "NPC": 5,
    "商店": 7, "佣兵团": 8, "打捞点": 9, "牵绊对话": 10,
    "挑战战斗": 11, "花的零件": 12,
}
BLADE_SUB_ORDER = ["攻击", "攻击(初始)", "回复", "防御", "防御(初始)", "牵绊圆环", ""]


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def load_db_html(root: Path) -> tuple[list[dict], dict]:
    """Read the current full local HTML database; never writes xc2-local."""
    path = root / "异度神剑2.html"
    raw = path.read_bytes()
    text = raw.decode("utf-8")
    m = re.search(r'<script id="db" type="application/json">(.*?)</script>', text, re.S)
    if not m:
        raise ValueError(f"embedded #db missing: {path}")
    rows = json.loads(m.group(1))
    if len(rows) != 8934:
        raise ValueError(f"local database count changed: {len(rows)}")
    return rows, {
        "html": path.name, "bytes": len(raw), "sha256": sha256_bytes(raw),
        "embedded_json_bytes": len(m.group(1).encode("utf-8")),
    }


def guide_type(name: str) -> str:
    """The existing directory.js.tpl classification, reproduced verbatim in spirit."""
    if re.search(r"^流程攻略|^特殊事件|^剧情事件", name):
        return "流程与剧情"
    if re.search(r"^Ver\.|版本更新|Staff|Edition", name):
        return "版本资料"
    if re.search(r"^核心水晶掉落", name):
        return "核心水晶掉落"
    if re.search(r"战斗|战技|挑战|连击|敌人", name):
        return "战斗与挑战"
    if re.search(r"宝箱|收集|采集|打捞|封印石|石板", name):
        return "地图与探索"
    if re.search(r"任务|佣兵团|交易所|商店", name):
        return "任务与交易"
    if re.search(r"道具|装备|产权|晶片|饰品|核心", name):
        return "道具与装备"
    if re.search(r"异刃|御刃者|牵绊|^(虎|齐格|尼娅|莱克斯|凡达姆|梅勒芙|真|霞|劳拉|阿德尔|光|绵津见|迦具土|尤格|米诺奇)(/|$)", name):
        return "角色与异刃"
    return "综合指南"


def _blank_label(value: str) -> str:
    return value if value else "空字段"

def npc_race(row: dict) -> str:
    """P4.18 NPC facet: the source body's `性别 · 人种` value (display only).

    The local database has no NPC profession/faction column; this reuses only
    the existing detail text.  The data-index `sub` slot carries the race for
    bucket 5 so the docs UI can show it without changing the record format.
    """
    text = str(row.get("text", "") or "")
    m = re.search(r"性别\s*·\s*人种\n([^\n]+)", text)
    if not m:
        return ""
    parts = m.group(1).rsplit("·", 1)
    return parts[-1].strip()

def source_field(row: dict, key: str) -> str:
    """Read one existing `key　value` line from the source body text."""
    for line in str(row.get("text", "") or "").splitlines():
        if line.startswith(key + "　"):
            return line[len(key) + 1:].strip()
    return ""

def flower_kind(row: dict) -> str:
    """P4.18 Phase 1 flower-part category: the existing `种类` field."""
    return source_field(row, "种类")

def challenge_difficulty_map(rows: list[dict]) -> dict[str, str]:
    """Difficulty strings from the local 挑战战斗 page's own 挑战列表."""
    page = next((r for r in rows if r.get("group") == "攻略" and r.get("name") == "挑战战斗"), None)
    if page is None or "挑战列表" not in str(page.get("text", "")):
        raise ValueError("local 挑战战斗 page/挑战列表 missing")
    section = str(page.get("text", "")).split("挑战列表", 1)[1]
    out: dict[str, str] = {}
    for raw in section.splitlines():
        line = raw.strip()
        if not line or line.startswith("名称") or "·" not in line:
            continue
        name, value = line.split("·", 1)
        value = value.strip()
        if value == "SPECIAL BATTLE" or (value and set(value) <= {"★", "☆"}):
            out[name.strip()] = value
    names = [str(r.get("name", "")) for r in rows if r.get("group") == "挑战战斗"]
    if len(names) != 27 or len(out) != 27 or any(not out.get(n) for n in names):
        raise ValueError(f"challenge difficulty coverage {len(out)} != 27")
    return out


def build_visible_records(rows: list[dict], guide_catalog: dict) -> dict:
    """Return all 8,833 visible records with bucket/filter assignments.

    `filter` is the index in the bucket's filter table (0=all, >=1=concrete).
    Order is deterministic: bucket order on the home page, row order inside
    each group; the 186 visible guides follow the existing catalog order.
    """
    hidden = {int(x["id"]) for x in guide_catalog["base"].get("hidden", [])}
    hidden |= {int(x["id"]) for x in guide_catalog["torna"].get("hidden", [])}
    updates = [int(x) for x in guide_catalog["base"].get("updates", [])]
    updates_set = set(updates)
    base_order = [int(x) for x in guide_catalog["base"].get("order", [])]
    torna_order = [int(x) for x in guide_catalog["torna"].get("order", [])]
    guide_ids_known = hidden | updates_set | set(base_order) | set(torna_order)
    by_id = {int(r["id"]): r for r in rows}
    guide_rows = [r for r in rows if r.get("group") == "攻略"]
    if {int(r["id"]) for r in guide_rows} != guide_ids_known:
        raise ValueError("guide-catalog.json no longer covers the local guide database")
    if len(guide_ids_known) != 287:
        raise ValueError("guide-catalog total changed")

    bucket_of: dict[int, int] = {}
    filter_of: dict[int, int] = {}
    records: list[dict] = []

    def add(row: dict, bucket: int, filt: int, sub_override: str | None = None,
            area_override: str | None = None) -> None:
        rid = int(row["id"])
        if rid in bucket_of:
            raise ValueError(f"duplicate visible record {rid}")
        rec = {
            "id": rid, "bucket": bucket, "filter": filt,
            "name": str(row.get("name", "")),
            "sub": str(row.get("sub", "") if sub_override is None else sub_override),
            "area": str(row.get("area", "") or "") if area_override is None else area_override,
        }
        bucket_of[rid] = bucket
        filter_of[rid] = filt
        records.append(rec)

    # b0: all tasks first, then visible guides in the current local policy order.
    for row in rows:
        if row.get("group") == "任务":
            add(row, 0, 1)
    for rid in base_order + torna_order:
        if rid in hidden or rid in updates_set:
            continue
        row = by_id[rid]
        add(row, 0, 2, guide_type(str(row.get("name", ""))))
    for rid in updates:
        row = by_id[rid]
        add(row, 0, 3, "")

    # b1: use the actual local blade roster structure from blade.js.tpl.
    # `t=异刃` profiles provide five bladeTypes buckets and six roster columns.
    # Only the 57 profile rows are the main list; the 61 `base/牵绊圆环` rows
    # are companion pages (still searchable and browsable in the appendix).
    blade_counts = Counter(str(r.get("sub", "")) for r in rows if r.get("group") == "异刃")
    roster = roster_profiles(rows)
    profiles = roster["profiles"]
    group_index = {name: i + 1 for i, name in enumerate(BLADE_TYPES)}
    main_rows = [r for r in rows if r.get("group") == "异刃" and int(r["id"]) in profiles]
    main_rows.sort(key=lambda r: (group_index[profiles[int(r["id"])]["bucket"]],
                                  profiles[int(r["id"])]["order"]))
    for row in main_rows:
        rid = int(row["id"])
        p = profiles[rid]
        add(row, 1, group_index[p["bucket"]], area_override=blade_summary(row, roster))
    companion_rows = [r for r in rows if r.get("group") == "异刃" and int(r["id"]) not in profiles]
    ring_rows = [r for r in companion_rows if str(r.get("name", "")).split("/", 1)[1] == "牵绊圆环"]
    craft_rows = [r for r in companion_rows if str(r.get("name", "")).split("/", 1)[1] != "牵绊圆环"]
    for row in ring_rows:
        add(row, 1, len(BLADE_TYPES) + 1, area_override=str(row.get("name", "")).split("/")[0])
    for row in craft_rows:
        add(row, 1, len(BLADE_TYPES) + 2, area_override=str(row.get("name", "")).split("/")[0])

    challenge_diff = challenge_difficulty_map(rows)
    for group, b in GROUP_BUCKET.items():
        for row in rows:
            if row.get("group") != group:
                continue
            if group == "NPC":
                add(row, b, 0, sub_override=npc_race(row))
            elif group == "花的零件":
                add(row, b, 0, sub_override=flower_kind(row))
            elif group == "挑战战斗":
                add(row, b, 0, sub_override=challenge_diff[str(row.get("name", ""))])
            else:
                add(row, b, 0)

    # b6 joins two existing groups; filter 1/2 remains source-truthful.
    for row in rows:
        if row.get("group") == "物品":
            add(row, 6, 1)
        elif row.get("group") == "武器":
            add(row, 6, 2)

    # Verify exact coverage/counts and group assignments.
    expected = len(rows) - len(hidden)
    if len(records) != expected or len(records) != 8833:
        raise ValueError(f"visible index count {len(records)} != {expected}")
    for b in range(DOC_BUCKET_COUNT):
        pass
    filters = []
    for b, (name, desc, _groups) in enumerate(BUCKETS):
        recs = [r for r in records if r["bucket"] == b]
        concrete: list[tuple[str, int]] = []
        if b == 0:
            concrete = [("任务", sum(r["filter"] == 1 for r in recs)),
                        ("攻略", sum(r["filter"] == 2 for r in recs)),
                        ("版本更新", sum(r["filter"] == 3 for r in recs))]
        elif b == 1:
            concrete = [(name, sum(profiles[int(r["id"])]["bucket"] == name for r in main_rows))
                        for name in BLADE_TYPES]
            concrete.append(("牵绊圆环附页", len(ring_rows)))
            concrete.append(("制作附页", len(craft_rows)))
            if sum(n for _, n in concrete) != len(recs):
                raise ValueError("blade local roster mapping does not cover all 118 blade rows")
            if sum(n for _, n in concrete[:5]) != 57 or len(ring_rows) != 55 or len(craft_rows) != 6:
                raise ValueError("local blade roster shape changed: expected 57 main + 55 ring + 6 craft")
        elif b == 6:
            concrete = [("物品", sum(r["filter"] == 1 for r in recs)),
                        ("武器", sum(r["filter"] == 2 for r in recs))]
        if b == 1:
            filt = [("全部主名册", sum(1 for r in recs if 1 <= r["filter"] <= 5))] + concrete
        else:
            filt = [("全部", len(recs))] + concrete
        if b == 1:
            # Filter 0 is the main roster (57): records 1..5.  Filter 6 is the
            # ring appendix (55); filter 7 is the crafting appendix (6).  Native
            # p4d only special-cases filter 0 == 1..5; 6/7 are plain filters.
            if sum(r["filter"] == 0 for r in recs) != 0:
                raise ValueError("blade filter-0 must be derived, not stored on records")
            if sum(1 for r in recs if 1 <= r["filter"] <= 5) != filt[0][1]:
                raise ValueError("blade main-roster count mismatch")
            if filt[0][0] != "全部主名册":
                raise ValueError("blade main-roster label mismatch")
            for i, (label, count) in enumerate(filt[1:], 1):
                if sum(r["filter"] == i for r in recs) != count:
                    raise ValueError(f"blade filter {label} count mismatch")
        else:
            if sum(r["filter"] == 0 for r in recs) != (len(recs) if not concrete else 0):
                raise ValueError(f"bucket {b} filter-0 mismatch")
            for i, (label, count) in enumerate(filt[1:], 1):
                if sum(r["filter"] == i for r in recs) != count:
                    raise ValueError(f"bucket {b} filter {label} count mismatch")
        filters.append([{"label": label, "count": count} for label, count in filt])
    bucket_totals = [filters[i][0]["count"] for i in range(DOC_BUCKET_COUNT)]
    # The visible database total stays 8833: the blade category still contains
    # all 118 entries, but its default view enters a 57-row main roster and the
    # 61 ring companion pages live in their own appendix filter.
    bucket_totals[1] = len([r for r in records if r["bucket"] == 1])
    return {
        "records": records, "filters": filters,
        "bucket_totals": bucket_totals,
        "total": len(records), "hidden_count": len(hidden),
        "hidden_ids": sorted(hidden), "updates": updates,
        "raw_blade_sub_counts": dict(blade_counts),
        "blade_group_counts": {name: sum(profiles[int(r["id"])]["bucket"] == name for r in main_rows)
                               for name in BLADE_TYPES},
        "blade_roster": roster,
        "guide_order": {"base": base_order, "torna": torna_order},
    }


def build_doc_index_blob(records: list[dict], filters: list[list[dict]],
                         bucket_totals: list[int] | None = None) -> tuple[bytes, dict]:
    """Serialise the browse index described by xc2_p4docs.h."""
    strings = bytearray(b"\0")  # offset 0 is an empty string
    offsets: dict[str, tuple[int, int]] = {"": (0, 0)}

    def intern(value: str) -> tuple[int, int]:
        nonlocal strings
        value = value or ""
        if value in offsets:
            return offsets[value]
        raw = value.encode("utf-8")
        if len(raw) > 65535:
            raise ValueError("doc-index string too long")
        off = len(strings)
        strings += raw + b"\0"
        offsets[value] = (off, len(raw))
        return offsets[value]

    rec_blobs = []
    for r in records:
        no, nl = intern(r["name"])
        so, sl = intern(r["sub"])
        ao, al = intern(r["area"])
        rec = struct.pack("<IHHIIIHHHHI", int(r["id"]), int(r["bucket"]), int(r["filter"]),
                          no, so, ao, nl, sl, al, 0, 0)
        if len(rec) != DOC_RECORD_SIZE:
            raise AssertionError(len(rec))
        rec_blobs.append(rec)

    bucket_rows = []
    filter_rows = []
    filter_base = 0
    strings_off = 0  # patched after all names are interned below
    # Intern bucket/filter labels before calculating string offsets.
    bucket_meta = []
    for b, (name, desc, _groups) in enumerate(BUCKETS):
        no, nl = intern(name)
        fl = filters[b]
        bt = bucket_totals[b] if bucket_totals is not None else fl[0]["count"]
        bucket_meta.append((no, nl, filter_base, len(fl), bt))
        for label_entry in fl:
            lo, ll = intern(label_entry["label"])
            filter_rows.append((lo, ll, int(label_entry["count"]), b))
        filter_base += len(fl)

    records_off = DOC_HEADER_SIZE + DOC_BUCKET_COUNT * DOC_BUCKET_SIZE + len(filter_rows) * DOC_FILTER_SIZE
    strings_off = records_off + len(records) * DOC_RECORD_SIZE
    for no, nl, fb, fc, total in bucket_meta:
        bucket_rows.append(struct.pack("<IIIIII", no, nl, fb, fc, total, 0))
    filter_blob = b"".join(struct.pack("<IIII", *row) for row in filter_rows)
    head = bytearray(DOC_HEADER_SIZE)
    body = b"".join(bucket_rows) + filter_blob + b"".join(rec_blobs) + bytes(strings)
    total = DOC_HEADER_SIZE + len(body)
    if total > DOC_MAX_BYTES:
        raise ValueError(f"doc index too large: {total}")
    crc = zlib.crc32(body) & 0xFFFFFFFF
    struct.pack_into("<8sIIIIIIIII", head, 0, DOC_MAGIC, DOC_VERSION, DOC_BUCKET_COUNT,
                     len(records), total, crc, records_off, strings_off,
                     DOC_RECORD_SIZE, 0)
    blob = bytes(head) + body
    info = {
        "magic": DOC_MAGIC.decode("ascii"), "version": DOC_VERSION,
        "bucket_count": DOC_BUCKET_COUNT, "record_count": len(records),
        "record_size": DOC_RECORD_SIZE, "filter_count": len(filter_rows),
        "records_off": records_off, "strings_off": strings_off,
        "bytes": len(blob), "crc32": f"{crc:08x}", "sha256": sha256_bytes(blob),
    }
    return blob, info


def _clean_inline(value: str, title: str) -> str:
    text = xl.plain_text(value.replace("<br>", "\n").replace("<br/>", "\n"), title)
    return " ".join(text.split())


def _field(content: str, name: str) -> str:
    m = re.search(r"^\|" + re.escape(name) + r"=(.*)$", content, re.M)
    return m.group(1).strip() if m else ""


def _reward_items(raw: str) -> list[str]:
    out: list[str] = []
    for m in re.finditer(r"\{\{ItemQuestRewardRow\|([^{}]+)\}\}", raw):
        parts = [p.strip() for p in m.group(1).split("|") if p.strip()]
        if not parts:
            continue
        name = parts[0]
        if len(parts) > 1 and re.fullmatch(r"\d+", parts[1]):
            name += " × " + parts[1]
        out.append(name)
    if not out and raw.strip():
        # Preserve any unknown template as readable text; never discard reward data.
        cleaned = _clean_inline(raw, "")
        if cleaned:
            out.append(cleaned)
    return out


def rich_task_text(page: dict, row: dict) -> str:
    """Shape 144 pages.json tasks into labelled sections without inventing data."""
    content = page["revisions"][0]["content"]
    name = str(row.get("name", ""))
    category = _clean_inline(_field(content, "分类"), name) or str(row.get("sub", ""))
    loc = " / ".join(x for x in (_clean_inline(_field(content, k), name)
                                for k in ("地点1", "地点2", "地点3")) if x)
    npc = _clean_inline(_field(content, "NPC"), name)
    cond = _clean_inline(_field(content, "条件"), name)
    summary_raw = _field(content, "任务说明")
    summary = [line.strip() for line in xl.plain_text(summary_raw, name).splitlines() if line.strip()]
    stage_lines = task_stage_lines(content, name)
    sections: list[str] = []
    overview = ["【任务概览】", "分类：" + (category or "未标注")]
    if loc:
        overview.append("地点：" + loc)
    if npc:
        overview.append("委托人 / NPC：" + npc)
    sections.append("\n".join(overview))
    if cond:
        sections.append("【条件】\n" + cond)
    if summary:
        sections.append("【任务正文】\n" + "\n".join(summary))

    def reward_lines(suffix: str) -> list[str]:
        def k(n: str) -> str:
            return _field(content, n + suffix)
        coin, exp, sp = k("金币"), k("EXP"), k("SP")
        dev_area, dev_inc = k("发展度地区"), k("发展度增加")
        trust, items_raw = k("信赖度"), k("物品")
        lines: list[str] = []
        bits = []
        if coin:
            bits.append("金币 " + coin + " G")
        if exp:
            bits.append("EXP " + exp)
        if sp:
            bits.append("SP " + sp)
        if trust:
            bits.append("信赖度 " + trust)
        if bits:
            lines.append(" · ".join(bits))
        if dev_area or dev_inc:
            lines.append("发展度 " + dev_area + (" +" + dev_inc if dev_inc else ""))
        items = _reward_items(items_raw)
        if items:
            lines.append("物品：" + "、".join(items))
        return lines

    base_rewards = reward_lines("")
    if base_rewards:
        sections.append("【奖励 · 基础】\n" + "\n".join(base_rewards))
    branch_rewards = reward_lines("b")
    if branch_rewards:
        sections.append("【奖励 · 分支字段 b】\n" + "\n".join(branch_rewards))
    if stage_lines:
        sections.append("【任务阶段】\n" + "\n".join(stage_lines))
    done = _clean_inline(_field(content, "任务完成说明"), name)
    if done:
        sections.append("【任务完成说明】\n" + done)
    return "\n\n".join(sections)


def text_for_task(root: Path, row: dict, pages_by_id: dict[int, dict]) -> tuple[str, str]:
    """Return (text, kind) for one of the 235 local task entries."""
    rid = int(row["id"])
    page = pages_by_id.get(rid)
    if page is not None:
        return rich_task_text(page, row), "task-rich"
    text = str(row.get("text", "")).strip() or "（本地数据库没有该任务的正文）"
    return "【任务资料 · 本地数据库清洗文本】\n" + text, "task-plain"


def text_for_blade(row: dict) -> str:
    lines = []
    for line in str(row.get("text", "")).splitlines():
        line = line.rstrip()
        if line.count("  ·  ") == 1:
            a, b = line.split("  ·  ", 1)
            line = a.strip() + "：" + b.strip()
        lines.append(line)
    return "【异刃资料 · 本地数据库】\n" + "\n".join(lines).strip()


def build_text_payloads(root: Path) -> dict:
    """Build the 353 local text payloads plus deterministic provenance stats."""
    rows, db_info = load_db_html(root)
    by_id = {int(r["id"]): r for r in rows}
    pages = xl.load_json(root / "pages.json")
    pages_by_id = {int(p["pageid"]): p for p in pages}
    texts: dict[int, str] = {}
    kinds: dict[int, str] = {}
    shaped_blades, blade_audit = shape_all_blades(rows)
    for row in rows:
        rid = int(row["id"])
        if row.get("group") == "任务":
            text, kind = text_for_task(root, row, pages_by_id)
            texts[rid] = text
            kinds[rid] = kind
        elif row.get("group") == "异刃":
            texts[rid] = shaped_blades[rid]
            kinds[rid] = "blade-structured"
    if len(texts) != 353 or len(kinds) != 353:
        raise ValueError((len(texts), len(kinds)))
    return {
        "rows": rows, "db_info": db_info, "texts": texts, "kinds": kinds,
        "task_rich": sorted(i for i, k in kinds.items() if k == "task-rich"),
        "task_plain": sorted(i for i, k in kinds.items() if k == "task-plain"),
        "blades": sorted(i for i, k in kinds.items() if k == "blade-structured"),
        "blade_audit": blade_audit,
        "raw_text_bytes": sum(len(v.encode("utf-8")) for v in texts.values()),
    }


def build_audit(root: Path) -> dict:
    rows, db_info = load_db_html(root)
    gc = xl.load_json(root / "guide-catalog.json")
    visible = build_visible_records(rows, gc)
    blob, info = build_doc_index_blob(visible["records"], visible["filters"], visible["bucket_totals"])
    texts = build_text_payloads(root)
    counts = Counter(str(r.get("group", "")) for r in rows)
    return {
        "schema": "xc2-duo/p43-docs-audit@1",
    "candidate_version": "1.1.0-map-preview.26",
        "source": db_info,
        "database_records": len(rows),
        "database_groups": dict(counts),
        "guide_catalog_policy": {
            "base": {k: (len(v) if isinstance(v, list) else v)
                     for k, v in gc["base"].items()},
            "torna": {k: (len(v) if isinstance(v, list) else v)
                      for k, v in gc["torna"].items()},
            "hidden_excluded": visible["hidden_count"],
            "hidden_ids": visible["hidden_ids"],
            "updates": visible["updates"],
            "visible_guides": sum(1 for r in visible["records"]
                                  if r["bucket"] == 0 and r["filter"] == 2),
            "visible_updates": sum(1 for r in visible["records"]
                                   if r["bucket"] == 0 and r["filter"] == 3),
        },
        "raw_blade_sub_counts": visible["raw_blade_sub_counts"],
        "blade_group_counts": visible["blade_group_counts"],
        "npc_race_counts": dict(Counter(
            npc_race(r) for r in rows if r.get("group") == "NPC")),
        "flower_kind_counts": dict(Counter(
            flower_kind(r) for r in rows if r.get("group") == "花的零件")),
        "challenge_difficulty_counts": dict(Counter(
            challenge_difficulty_map(rows).values())),
        "buckets": [
            {"index": i, "name": name, "description": desc,
             "count": visible["bucket_totals"][i], "filters": visible["filters"][i]}
            for i, (name, desc, _groups) in enumerate(BUCKETS)
        ],
        "visible_total": visible["total"],
        "excluded_hidden": visible["hidden_count"],
        "doc_index": info,
        "blade_audit": texts["blade_audit"],
        "text_payloads": {
            "catalog_entries": len(texts["texts"]),
            "tasks": len([r for r in rows if r.get("group") == "任务"]),
            "blades": len([r for r in rows if r.get("group") == "异刃"]),
            "blade_structured_sections": texts["blade_audit"]["structured_text_sections_total"],
            "blade_main_roster": texts["blade_audit"]["main_roster_profiles"],
            "blade_ring_companions": texts["blade_audit"]["ring_external_pages"],
            "task_rich_from_pages_json": len(texts["task_rich"]),
            "task_plain_from_db_text": len(texts["task_plain"]),
            "task_rich_ids": texts["task_rich"],
            "task_plain_ids": texts["task_plain"],
            "raw_text_utf8_bytes": texts["raw_text_bytes"],
        },
        "notes": [
            "fields used: only id/name/group/sub/area/text/flow/grade + guide catalog policy; pages.json task flow headings/list markup are grouped into stages and steps without invention",
            "no new blade category or property is invented; local sub values are listed verbatim",
            "guideType is reproduced from directory.js.tpl; hidden guides are excluded from normal browse",
            "NPC `sub` in the visible docs index is the existing source body's `性别 · 人种` value; the source has no profession/faction field",
            "花的零件 `sub` in the visible docs index is the existing source body's `种类` value; empty remains empty and is displayed as 未标注",
            "挑战战斗 `sub` in the visible docs index is the local 挑战战斗 page's own 挑战列表 难易度 value (24 star strings + 3 SPECIAL BATTLE); no value is inferred",
            "maps.cjs only attaches map coordinates and portraits; tiles.cjs only selects image resources",
        ],
    }


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=str(Path(__file__).resolve().parents[3] / "xc2-local"))
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    obj = build_audit(Path(args.source).resolve())
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"visible_total": obj["visible_total"],
                      "buckets": [(b["name"], b["count"]) for b in obj["buckets"]],
                      "doc_index": obj["doc_index"], "text_payloads": {
                          k: v for k, v in obj["text_payloads"].items()
                          if not k.endswith("_ids")}}, ensure_ascii=False, indent=2))

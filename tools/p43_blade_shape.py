#!/usr/bin/env python3
"""Audit and shape xc2-local blade roster + grouped blade detail pages.

The native P4.3 UI previously treated all 118 `group=异刃` database rows as a
single flat list and flattened their `text` into one running document.  This
module re-reads the actual local blade builders:

* blade.js.tpl -> the roster profiles table (t == "异刃") gives 5 bladeTypes
  buckets and six columns (name/attribute/combat class/weapon/aurora bonus/core
  slots) for 57 main entries; 61 additional `.../牵绊圆环` pages are companions.
* blade-detail.js.tpl -> bladeHtml is split on <h2>; 基础资料 is the part before
  the first <h2>, followed by real local h2 sections (必杀技, 异刃武技,
  战斗技能, 场景技能, 牵绊圆环...).  We emit only a deterministic readable
  projection of those existing fields; no new gameplay claims are invented.

The result is UTF-8 plain text split by lines `@@section@@`.  P4.3 stores it in
the same local catalog; the native renderer uses the markers for grouped tabs.
"""
from __future__ import annotations

import copy
import re
from collections import Counter
from typing import Iterable

from lxml import html as LH

SECTION_MARK = "@@"
BLADE_TYPES = ["史诗异刃", "稀有异刃", "Expansion Pass 异刃", "伊拉异刃", "Nintendo Switch 2 Edition"]


def _clean(value: str) -> str:
    return " ".join((value or "").replace("\xa0", " ").split())


def _text_no_spoiler(node, reveal: bool = False) -> str:
    """Visible text with xc2-local's existing spoiler placeholder, plus <br> newlines."""
    if reveal or node is None:
        return ""
    tag = getattr(node, "tag", "")
    if isinstance(tag, str) and tag.lower() == "xcspoiler":
        return "〔剧情已隐藏〕"
    if isinstance(tag, str) and tag.lower() == "br":
        return "\n"
    out = node.text or ""
    for ch in node:
        out += _text_no_spoiler(ch, reveal)
        out += ch.tail or ""
    return out


def _lines(text: str) -> list[str]:
    out = []
    for ln in (text or "").splitlines():
        v = _clean(ln)
        if v:
            out.append(v)
    return out


def _cells(row):
    return [(_clean(_text_no_spoiler(c)) or "—") for c in row if isinstance(c.tag, str)]


def _cell_text(node) -> str:
    """Clean one table cell for a ｜-separated table: collapse whitespace, compact
    material lists ('肉味辣椒 ×1绚丽南瓜' -> '肉味辣椒×1、绚丽南瓜'), and mark empty."""
    t = _clean(_text_no_spoiler(node))
    if not t:
        return "—"
    # "×N" immediately followed by the next CJK item -> insert 、 between them.
    t = re.sub(r"(×\d+)([\u4e00-\u9fff\u3040-\u30ff])", r"\1、\2", t)
    # Drop the space before "×N".
    t = re.sub(r" (?=×\d)", "", t)
    return t


def _table_lines(table) -> list[str]:
    """Shape one local table into readable ｜-separated rows.

    Three-or-more-column header tables (制作页 名称/所需材料/出现条件, 牵绊圆环
    阶段/效果/获得条件, 结节 技能/Lv/威力/…) become a header line plus one
    ｜-separated row per data row.  Two-column label/value tables (基础资料) stay
    "key：value".  Never drops a row or column.
    """
    trs = [tr for tr in table.iter("tr")]
    if not trs:
        return _lines(_text_no_spoiler(table))
    rows = [[c for c in tr if isinstance(c.tag, str) and c.tag.lower() in ("th", "td")] for tr in trs]
    rows = [r for r in rows if r]
    if not rows:
        return _lines(_text_no_spoiler(table))
    first = rows[0]
    first_all_th = all(str(c.tag).lower() == "th" for c in first)

    # Two-column label/value (基础资料 attributes, names/CV): keep "key：value".
    if all(len(r) == 2 for r in rows) and not (first_all_th and len(first) == 2):
        out = []
        for row in rows:
            key = _clean(_text_no_spoiler(row[0])) or "字段"
            val = _cell_text(row[1])
            out.append(f"{key}：{val}")
        return out

    # Header table -> ｜-separated header line + data rows.
    if first_all_th and len(first) >= 2:
        headers = [_clean(_text_no_spoiler(c)) or "字段" for c in first]
        out = ["｜".join(headers)]
        for row in rows[1:]:
            vals = [_cell_text(c) for c in row]
            if len(vals) < len(headers):
                vals += ["—"] * (len(headers) - len(vals))
            out.append("｜".join(vals[:len(headers)]))
        return out

    # Defensive fallback: join every cell with ｜.
    out = []
    for row in rows:
        out.append("｜".join(_cell_text(c) for c in row))
    return out


def _list_lines(node, depth: int = 0) -> list[str]:
    out = []
    pad = "  " * depth
    for li in [x for x in node if isinstance(x.tag, str) and x.tag.lower() == "li"]:
        own = ""
        if li.text:
            own += li.text
        for ch in li:
            if isinstance(ch.tag, str) and ch.tag.lower() in ("ul", "ol"):
                continue
            own += _text_no_spoiler(ch)
            own += ch.tail or ""
        own = _clean(own)
        if own:
            out.append(f"{pad}· {own}")
        for ch in li:
            if isinstance(ch.tag, str) and ch.tag.lower() in ("ul", "ol"):
                out.extend(_list_lines(ch, depth + 1))
    return out


def _block_lines(node) -> list[str]:
    tag = str(node.tag).lower()
    if tag == "h3":
        v = _clean(_text_no_spoiler(node))
        return [f"【{v}】"] if v else []
    if tag in ("h4", "h5", "h6"):
        v = _clean(_text_no_spoiler(node))
        return [f"【{v}】"] if v else []
    if tag == "table":
        return _table_lines(node)
    if tag in ("ul", "ol"):
        return _list_lines(node)
    if tag == "p":
        return _lines(_text_no_spoiler(node))
    if tag == "hr":
        return []
    if tag == "dl":
        return _lines(_text_no_spoiler(node))
    if tag in ("h2",):
        return []
    if tag == "xcspoiler":
        return ["〔剧情已隐藏〕"]
    # Generic container/leaf.
    v = _lines(_text_no_spoiler(node))
    return v


def shape_html(raw_html: str, title: str = "") -> list[tuple[str, str]]:
    """Return ordered (section name, readable body) pairs from bladeHtml."""
    root = LH.fragment_fromstring(raw_html or "", create_parent="div")
    # lxml may keep comments; only real element tags below are substantive.
    chunks: list[tuple[str, list]] = []
    cur_name = "基础资料"
    cur: list = []
    for ch in list(root):
        if not isinstance(ch.tag, str):
            continue
        if ch.tag.lower() == "h2":
            name = _clean(_text_no_spoiler(ch))
            if cur:
                chunks.append((cur_name, cur))
            cur_name = name or "资料"
            cur = []
        else:
            cur.append(ch)
    if cur:
        chunks.append((cur_name, cur))
    if not chunks and (root.text or "").strip():
        chunks = [("基础资料", [root])]
    out: list[tuple[str, str]] = []
    for name, nodes in chunks:
        lines: list[str] = []
        for node in nodes:
            for ln in _block_lines(node):
                if ln:
                    lines.append(ln)
        # Blank line between a subsection heading and content is handled by
        # pagination; keep the body compact but readable.
        if lines and any(x.startswith("【") for x in lines):
            spaced: list[str] = []
            for ln in lines:
                if spaced and ln.startswith("【") and spaced[-1] != "":
                    spaced.append("")
                spaced.append(ln)
            lines = spaced
        text = "\n".join(lines).strip()
        if text:
            out.append((name, text))
    return out


def roster_profiles(rows: list[dict]) -> dict:
    """Reproduce blade.js.tpl's profile construction (roster of 57 main entries)."""
    bl = [r for r in rows if r.get("group") == "异刃"]
    meta = next((r for r in rows if r.get("t") == "异刃"), None)
    if meta is None:
        raise ValueError("xc2-local blade roster meta entry (t=异刃) missing")
    by_name = {str(r.get("name", "")): r for r in bl}
    profiles: dict[int, dict] = {}
    bucket = ""
    for line in str(meta.get("text", "")).split("\n"):
        title = line.replace("「", "").replace("」", "")
        if title in BLADE_TYPES:
            bucket = title
            continue
        fields = line.split("  ·  ")
        if not bucket or len(fields) != 6 or fields[0] == "名称":
            continue
        nm = fields[0].rstrip("*^")
        row = by_name.get(nm)
        if not row:
            continue
        profiles[int(row["id"])] = {"bucket": bucket, "fields": fields, "order": len(profiles)}
    return {"meta": meta, "profiles": profiles, "by_name": by_name, "blades": bl}


def group_name_for_row(row: dict, roster: dict) -> str:
    """Main roster entries use their profile bucket; ring pages use the appendix."""
    rid = int(row["id"])
    if rid in roster["profiles"]:
        return roster["profiles"][rid]["bucket"]
    return "牵绊圆环附页"


def blade_summary(row: dict, roster: dict) -> str:
    """Compact roster columns shown on the list's second line."""
    rid = int(row["id"])
    p = roster["profiles"].get(rid)
    if p:
        f = p["fields"]
        bits = [f[1], f[2], f[3]]
        if f[4] and f[4] != "-":
            bits.append("修正 " + f[4])
        bits.append("插槽 " + (f[5] if f[5] and f[5] != "-" else "—"))
        return " · ".join(x.replace("*", "") for x in bits)
    # Ring appendix: its main entry is already the prefix of the local name.
    name = str(row.get("name", ""))
    return "主条目：" + name.split("/")[0] if "/" in name else "附属页"


def shape_all_blades(rows: list[dict]) -> tuple[dict[int, str], dict]:
    """Build structured catalog text for all 118 blade rows and audit metrics."""
    roster = roster_profiles(rows)
    by_name = roster["by_name"]
    texts: dict[int, str] = {}
    h2_counter = Counter()
    section_counter = Counter()
    html_chars = 0
    hidden_spoilers = 0
    for row in roster["blades"]:
        rid = int(row["id"])
        raw = str(row.get("bladeHtml", "") or "")
        html_chars += len(raw.encode("utf-8"))
        hidden_spoilers += len(re.findall(r"<xcspoiler\b", raw, re.I))
        sections = shape_html(raw, str(row.get("name", "")))
        # Follow blade-detail.js.tpl: every companion `base/<suffix>` page supplies
        # its suffix-named tab on the base blade's detail.  牵绊圆环 overwrites the
        # ring tab in place (its own h2 may be empty); 料理/机械纺织/饭团/冰雕/甜品
        # append as new tabs so they are reachable from the main blade, not only from
        # the appendix.  Each companion row itself stays a browsable appendix page.
        if rid in roster["profiles"]:
            base_name = str(row.get("name", ""))
            for comp in roster["blades"]:
                cname = str(comp.get("name", ""))
                if not cname.startswith(base_name + "/") or comp is row:
                    continue
                suffix = cname.split("/", 1)[1]
                comp_sections = shape_html(str(comp.get("bladeHtml", "") or ""), cname)
                if not comp_sections:
                    continue
                body = comp_sections[0][1]
                found = False
                secs = []
                for (n, t) in sections:
                    if n == suffix:
                        secs.append((n, body))
                        found = True
                    else:
                        secs.append((n, t))
                if not found:
                    secs.append((suffix, body))
                sections = secs
        else:
            # A companion row (base/<suffix>) has no h2 of its own.  Name its single
            # group by the real local companion suffix, which blade-detail.js.tpl also
            # exposes as `y.name.slice(name.length+1)` — 牵绊圆环 (55) plus 料理 (2),
            # 机械纺织 (1), 饭团 (1), 冰雕 (1), 甜品 (1).  Never force every companion
            # into 牵绊圆环: that would invent a wrong field for the six crafting pages.
            suffix = str(row.get("name", "")).split("/", 1)[1] if "/" in str(row.get("name", "")) else "牵绊圆环"
            if sections and len(sections) == 1 and sections[0][0] == "基础资料":
                sections = [(suffix, sections[0][1])]
            elif not sections:
                plain = _lines(str(row.get("text", "")))
                if plain:
                    sections = [(suffix, "\n".join(plain))]
        buf: list[str] = []
        for actual_h2 in re.findall(r"<h2[^>]*>(.*?)</h2>", raw, re.S | re.I):
            h2_counter[_clean(re.sub(r"<[^>]+>", "", actual_h2))] += 1
        for name, body in sections:
            name = _clean(name).replace("@@", "")
            body = _clean_markers(body)
            if not name or not body:
                continue
            section_counter[name] += 1
            buf += [SECTION_MARK + name + SECTION_MARK, body]
        if not buf:
            # Extremely defensive fallback: never emit empty text for a blade.
            buf = [SECTION_MARK + "基础资料" + SECTION_MARK,
                   "\n".join(_lines(str(row.get("text", "")))) or "（本地数据库该异刃条目没有正文）"]
        texts[rid] = "\n".join(buf).strip() + "\n"
    # Add roster summaries in the doc-index area slot later; expose here too.
    profiles = roster["profiles"]
    fields = {}
    for p in profiles.values():
        for k, v in zip(["名称", "属性", "战斗类别", "武器", "能力修正", "辅助核心插槽"], p["fields"]):
            fields.setdefault(k, []).append(v)
    info = {
        "schema": "xc2-duo/p43-blade-audit@1",
        "source": "xc2-local 异度神剑2.html embedded #db: group=异刃 + t=异刃 roster + bladeHtml",
        "total_group_blades": len(roster["blades"]),
        "main_roster_profiles": len(profiles),
        "ring_external_pages": len(roster["blades"]) - len(profiles),
        "blade_types_order": BLADE_TYPES,
        "profile_bucket_counts": dict(Counter(p["bucket"] for p in profiles.values())),
        "roster_columns": ["名称", "属性", "战斗类别", "武器", "能力修正", "辅助核心插槽"],
        "sub_counts_all_118": dict(Counter(str(r.get("sub", "")) for r in roster["blades"])),
        "sub_counts_main_57": dict(Counter(str(r.get("sub", "")) for r in roster["blades"] if int(r["id"]) in profiles)),
        "profile_field_counts": {k: dict(Counter(v)) for k, v in fields.items() if k in ("属性", "战斗类别", "武器")},
        "profile_examples": {str(k): {"name": by_name_name(roster, k), **v} for k, v in list(profiles.items())[:5]},
        "detail_h2_sections": dict(h2_counter.most_common()),
        "detail_section_presence": dict(section_counter.most_common()),
        "detail_h3_blocks": sum(len(re.findall(r"<h3>", str(r.get("bladeHtml", "")))) for r in roster["blades"]),
        "detail_html_utf8_bytes": html_chars,
        "spoiler_spans_replaced_with_placeholder": hidden_spoilers,
        "structured_text_utf8_bytes": sum(len(v.encode("utf-8")) for v in texts.values()),
        "structured_text_sections_total": sum(v.count(SECTION_MARK) // 2 for v in texts.values()),
        "section_marker": SECTION_MARK,
        "notes": [
            "Roster buckets/columns/order parsed from local blade.js.tpl semantics; not invented.",
            "Main list exposes 57 profile rows in five local bladeTypes groups; the 61 companion pages remain browsable under 牵绊圆环附页 and via their base blade's details.",
            "Details are grouped by real bladeHtml h2 section names; ring cells keep 阶段/效果/获得条件 labels.",
            "xcspoiler content is replaced by the existing local placeholder 〔剧情已隐藏〕; no new spoilers shown.",
        ],
    }
    return texts, info


def by_name_name(roster: dict, rid: int) -> str:
    p = roster["profiles"].get(rid)
    if not p:
        return ""
    for r in roster["blades"]:
        if int(r["id"]) == rid:
            return str(r.get("name", ""))
    return ""


def _clean_markers(text: str) -> str:
    # Section markers are reserved at the start of lines.
    return "\n".join(("〔" + x[2:] if x.startswith("@@") else x) for x in text.split("\n"))

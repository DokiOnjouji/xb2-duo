#!/usr/bin/env python3
"""Build the P4.15 map-popup point-details resource from the user-designated
xc2-local embedded database.  This resource is used only by map popups
(collect-point materials and chest drops); it never alters documentation
pages or their indexes.

Binary layout (little-endian, 64-byte header):
  magic[8] = "X2P4PNT1"; version=2; record_size=64; item_size=24;
  record_count; item_count; records_off; items_off; strings_off;
  total_bytes; crc32(bytes[64:]); 16 reserved zero bytes.
Record (64 bytes): entry_id u32; kind u8 (1 collect,2 chest); status u8
  (0 missing,1 partial,2 complete); flags u8 (bit0 chest needs field present,
  bit1 chest when field present); reserved u8; min_qty u16; max_qty u16;
  item_count u16; reserved u16; first_item u32; sub_off u32; sub_len u16;
  reserved u16; area_off u32; area_len u16; reserved u16; gold_off u32;
  gold_len u16; reserved u16; needs_off u32; needs_len u16; reserved u16;
  when_off u32; when_len u16; reserved u16; reserved u32.
Item (24 bytes): name_off u32; name_len u16; qty_len u16; qty_off u32;
  chance_len u16; rarity_len u16; chance_off u32; rarity_off u32.
All string offsets are relative to strings_off; each string is followed by NUL.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import re
import struct
import zlib
from pathlib import Path

MAGIC = b"X2P4PNT1"
VERSION = 2
HEADER_SIZE = 64
REC_SIZE = 64
ITEM_SIZE = 24
MAX_BYTES = 512 * 1024


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def extract_rows(root: Path) -> list[dict]:
    db = root / "异度神剑2.html"
    html = db.read_text(encoding="utf-8")
    m = re.search(r'<script id="db" type="application/json">(.*?)</script>', html, re.S)
    if not m:
        raise SystemExit(f"embedded #db missing in {db}")
    return json.loads(m.group(1))


def _chance_lines(text: str) -> list[tuple[str, str]]:
    """Every material/probability line in source order (duplicates preserved)."""
    out: list[tuple[str, str]] = []
    for line in text.splitlines():
        m = re.match(r"^(.+?)[\u3000\s]+(\d+%)$", line.strip())
        if m:
            out.append((m.group(1).strip(), m.group(2)))
    return out


def _range_from_text(text: str) -> tuple[int, int]:
    lo = re.search(r"最少采集数量[\u3000\s]*(\d+)", text)
    hi = re.search(r"最多采集数量[\u3000\s]*(\d+)", text)
    return (int(lo.group(1)) if lo else 0, int(hi.group(1)) if hi else 0)


def build(root: Path) -> tuple[bytes, dict]:
    rows = extract_rows(root)
    strings = bytearray()
    string_cache: dict[str, tuple[int, int]] = {}

    def add_str(value: str | None) -> tuple[int, int]:
        s = "" if value is None else str(value)
        if s in string_cache:
            return string_cache[s]
        encoded = s.encode("utf-8")
        if b"\0" in encoded:
            raise ValueError("embedded NUL in point-details string")
        off = len(strings)
        strings.extend(encoded)
        strings.append(0)
        string_cache[s] = (off, len(encoded))
        return off, len(encoded)

    records = []
    items = []
    audit_cases = {}
    duplicate_chance_records = 0
    for r in rows:
        group = r.get("group")
        if group not in ("采集点", "宝箱"):
            continue
        eid = int(r["id"])
        area = str(r.get("area") or "").strip()
        sub = str(r.get("sub") or "").strip()
        text = str(r.get("text") or "")
        if group == "采集点":
            kind = 1
            grades_raw = r.get("grades") or {}
            if isinstance(grades_raw, str):
                try:
                    import ast
                    grades_raw = ast.literal_eval(grades_raw)
                except Exception:
                    grades_raw = {}
            if not isinstance(grades_raw, dict):
                grades_raw = {}
            names = [str(n) for n in grades_raw.keys()]
            lo, hi = _range_from_text(text)
            chance_entries = _chance_lines(text)
            if chance_entries:
                # The source table lists up to four material/probability slots.
                # Two records repeat the same material name with different
                # probabilities; preserve every source slot rather than
                # collapsing by name.
                seen = {name for name, _ in chance_entries}
                if len(seen) < len(chance_entries):
                    duplicate_chance_records += 1
                reco_items = [(name, "", pct, str(grades_raw.get(name) or ""))
                              for name, pct in chance_entries]
                for name in names:
                    if name not in seen:
                        reco_items.append((name, "", "", str(grades_raw.get(name) or "")))
            else:
                reco_items = [(name, "", "", str(grades_raw.get(name) or "")) for name in names]
            if not reco_items:
                status = 0
            elif not sub or not area or lo <= 0 or hi <= 0 or lo > hi:
                status = 1
            else:
                status = 2
            gold = ""
            min_qty, max_qty = lo, hi
            if group == "采集点" and not reco_items:
                min_qty = max_qty = 0
            needs_present = when_present = False
            needs_text = when_text = ""
        else:
            kind = 2
            chest = r.get("chest") or {}
            if isinstance(chest, str):
                try:
                    import ast
                    chest = ast.literal_eval(chest)
                except Exception:
                    chest = {}
            if not isinstance(chest, dict):
                chest = {}
            gold = str(chest.get("gold") or "").strip()
            needs_present = ("needs" in chest and chest.get("needs") is not None)
            needs_raw = chest.get("needs") if needs_present else []
            if isinstance(needs_raw, str):
                try:
                    import ast
                    parsed = ast.literal_eval(needs_raw)
                    needs_raw = parsed if isinstance(parsed, list) else [parsed]
                except Exception:
                    needs_raw = [needs_raw]
            needs_list = [str(x).strip() for x in needs_raw
                          if isinstance(needs_raw, list) and str(x).strip()]
            needs_text = "\n".join(needs_list)
            when_present = ("when" in chest and chest.get("when") is not None)
            when_text = str(chest.get("when") or "").strip() if when_present else ""
            grades_raw = r.get("grades") or {}
            if not isinstance(grades_raw, dict):
                grades_raw = {}
            reco_items = []
            loot = chest.get("loot") or []
            if not isinstance(loot, list):
                loot = []
            for pair in loot:
                if not isinstance(pair, (list, tuple)) or len(pair) < 2:
                    continue
                name = str(pair[0] or "").strip()
                if not name:
                    continue
                qty = str(pair[1] if pair[1] is not None else "").strip()
                rarity = str(grades_raw.get(name) or "").strip()
                reco_items.append((name, qty, "", rarity))
            if not reco_items and not gold:
                status = 0
            elif not area:
                status = 1
            else:
                status = 2
            min_qty = max_qty = 0
        first_item = len(items)
        for name, qty, chance, rarity in reco_items:
            no, nl = add_str(name)
            qo, ql = add_str(qty)
            co, cl = add_str(chance)
            ro, rl = add_str(rarity)
            items.append((no, nl, ql, qo, cl, rl, co, ro))
        records.append((eid, kind, status, min_qty, max_qty, len(reco_items), first_item,
                        add_str(sub), add_str(area), add_str(gold),
                        add_str(needs_text), add_str(when_text),
                        (1 if needs_present else 0) | (2 if when_present else 0)))
        if eid in (5327, 11625, 11634):
            audit_cases[str(eid)] = {
                "id": eid, "name": r.get("name"), "kind": kind, "status": status,
                "sub": sub, "area": area, "min_qty": min_qty, "max_qty": max_qty,
                "gold": gold,
                "items": [{"name": x[0], "qty": x[1], "chance": x[2], "rarity": x[3]}
                          for x in reco_items],
            }
    records.sort(key=lambda x: x[0])
    if len({r[0] for r in records}) != len(records):
        raise SystemExit("duplicate point-details entry id")
    records_off = HEADER_SIZE
    items_off = records_off + len(records) * REC_SIZE
    strings_off = items_off + len(items) * ITEM_SIZE
    total = strings_off + len(strings)
    if total > MAX_BYTES:
        raise SystemExit(f"point-details.bin too large: {total} > {MAX_BYTES}")
    out = bytearray(total)
    struct.pack_into("<8sIIIIIIIIII16s", out, 0, MAGIC, VERSION, REC_SIZE, ITEM_SIZE,
                     len(records), len(items), records_off, items_off, strings_off, total,
                     0, b"\0" * 16)
    for i, (eid, kind, status, mn, mx, icount, first, sub_ref, area_ref, gold_ref,
            needs_ref, when_ref, flags) in enumerate(records):
        o = records_off + i * REC_SIZE
        struct.pack_into("<IBB", out, o, eid, kind, status)
        out[o + 6] = flags
        out[o + 7] = 0
        struct.pack_into("<HHHH", out, o + 8, mn, mx, icount, 0)
        struct.pack_into("<I", out, o + 16, first)
        for off, ref in ((20, sub_ref), (28, area_ref), (36, gold_ref),
                         (44, needs_ref), (52, when_ref)):
            struct.pack_into("<IHH", out, o + off, ref[0], ref[1], 0)
        struct.pack_into("<I", out, o + 60, 0)
    for i, (no, nl, ql, qo, cl, rl, co, ro) in enumerate(items):
        o = items_off + i * ITEM_SIZE
        struct.pack_into("<IHHIHHII", out, o, no, nl, ql, qo, cl, rl, co, ro)
    out[strings_off:] = strings
    struct.pack_into("<I", out, 44, zlib.crc32(out[HEADER_SIZE:]) & 0xFFFFFFFF)
    blob = bytes(out)

    audit = {
        "source_db": str(root / "异度神剑2.html"),
        "source_db_sha256": hashlib.sha256((root / "异度神剑2.html").read_bytes()).hexdigest(),
        "format": "xc2-duo/p415-map-popup-details@2",
        "magic": MAGIC.decode(),
        "bytes": len(blob),
        "sha256": sha256_bytes(blob),
        "crc32": f"{zlib.crc32(blob[HEADER_SIZE:]) & 0xffffffff:08x}",
        "record_count": len(records),
        "item_count": len(items),
        "collect_records": sum(1 for r in records if r[1] == 1),
        "chest_records": sum(1 for r in records if r[1] == 2),
        "collect_materials": sum(r[5] for r in records if r[1] == 1),
        "chest_loot_items": sum(r[5] for r in records if r[1] == 2),
        "status": dict(collections.Counter(f"{'collect' if r[1] == 1 else 'chest'}:{r[2]}" for r in records)),
        "chest_gold_present": sum(1 for r in records if r[1] == 2 and r[9][1] > 0),
        "chest_needs_present": sum(1 for r in records if r[1] == 2 and (r[12] & 1)),
        "chest_needs_empty_present": sum(1 for r in records
                                         if r[1] == 2 and (r[12] & 1) and r[10][1] == 0),
        "chest_needs_missing": sum(1 for r in records if r[1] == 2 and not (r[12] & 1)),
        "chest_when_present": sum(1 for r in records if r[1] == 2 and (r[12] & 2)),
        "chest_when_empty_present": sum(1 for r in records
                                        if r[1] == 2 and (r[12] & 2) and r[11][1] == 0),
        "chest_when_missing": sum(1 for r in records if r[1] == 2 and not (r[12] & 2)),
        "collect_duplicate_chance_entries": duplicate_chance_records,
        "missing_drop_records": [r[0] for r in records if r[2] == 0],
        "audit_cases": audit_cases,
    }
    return blob, audit


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=str(Path(__file__).resolve().parents[3] / "xc2-local"))
    ap.add_argument("--out", required=True)
    ap.add_argument("--audit", required=True)
    args = ap.parse_args()
    blob, audit = build(Path(args.source).resolve())
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(blob)
    Path(args.audit).write_text(json.dumps(audit, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: v for k, v in audit.items() if k != "audit_cases"}, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

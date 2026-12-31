#!/usr/bin/env python3
"""Build the P4.18 read-only salvage-popup table resource.

The 41 source entries in the local database carry a structured ``salvage``
field.  The P1 detail text flattens it, so it cannot be rendered as tables in
the docs map popup.  This tool preserves every source condition, key
combination, bottle and non-empty table in source order:

* 2 columns  - enemy table       (probability | name)
* 4 columns  - collectable table (probability | required item | quantity | extra item)
* 6 columns  - treasure table    (probability | box type | gold | required item |
                                  quantity | extra item)

Binary layout (little-endian):
  64-byte header: magic[8]="X2P4SLG1"; version u32=1; entry_count;
    page_count; cell_count; string_bytes; entry_off; page_off; cell_off;
    str_off; total_bytes; crc32(payload after byte 64); 12 reserved bytes.
  entry record (16 bytes): entry_id u32; first_page u32; page_count u32;
    reserved u32.  Entries are sorted by entry_id.
  page record (48 bytes): first_cell u32; row_count u32; cols u16;
    reserved u16; then four (offset u32, length u32) source string spans for
    condition/weather, keys, bottle and table title, followed by reserved u32.
  cell record (8 bytes): string offset u32; string length u32.  Offsets are
    relative to str_off.
  string pool: UTF-8 NUL-terminated strings.  A cell that contains multiple
    source lines is joined with '\n' so the runtime can draw the complete list
    with word wrapping.  Empty source cells are empty strings.
"""
from __future__ import annotations

import argparse
import ast
import collections
import json
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import p43_docs_index as p43  # noqa: E402

MAGIC = b"X2P4SLG1"
VERSION = 1
HEADER_SIZE = 64
ENTRY_SIZE = 16
PAGE_SIZE = 48
CELL_SIZE = 8
MAX_BYTES = 512 * 1024
SALVAGE_GROUP = "打捞点"


def _as_salvage(value):
    if isinstance(value, list):
        return value
    if isinstance(value, str) and value.strip():
        try:
            parsed = json.loads(value)
        except Exception:
            try:
                parsed = ast.literal_eval(value)
            except Exception:
                return []
        return parsed if isinstance(parsed, list) else []
    return []


def _cell_text(cell) -> str:
    if cell is None:
        return ""
    if isinstance(cell, str):
        return cell
    if isinstance(cell, (list, tuple)):
        parts = []
        for item in cell:
            if item is None:
                continue
            parts.append(str(item))
        return "\n".join(parts)
    return str(cell)


def build(rows: list[dict]) -> tuple[bytes, dict]:
    """Return the binary resource and its deterministic audit metadata."""
    source_rows = sorted(
        (r for r in rows if r.get("group") == SALVAGE_GROUP),
        key=lambda r: int(r.get("id", 0)),
    )
    pool = bytearray(b"\0")
    intern_cache: dict[str, tuple[int, int]] = {"": (0, 0)}

    def intern(text: str) -> tuple[int, int]:
        if text is None:
            text = ""
        if text in intern_cache:
            return intern_cache[text]
        raw = text.encode("utf-8")
        if b"\0" in raw:
            raise ValueError("NUL byte in source salvage string")
        off = len(pool)
        pool.extend(raw)
        pool.append(0)
        ref = (off, len(raw))
        intern_cache[text] = ref
        return ref

    pages: list[dict] = []
    entries: list[dict] = []
    for row in source_rows:
        entry_id = int(row.get("id", 0))
        if entry_id <= 0:
            continue
        salvage = _as_salvage(row.get("salvage"))
        first_page = len(pages)
        for condition in salvage:
            if not isinstance(condition, dict):
                continue
            weather = str(condition.get("name") or "")
            keys = str(condition.get("keys") or "")
            for bottle in condition.get("bottles") or []:
                if not isinstance(bottle, dict):
                    continue
                bottle_name = str(bottle.get("name") or "")
                for table in bottle.get("tables") or []:
                    if not isinstance(table, dict):
                        continue
                    raw_rows = table.get("rows") or []
                    if not raw_rows:
                        continue
                    cols = max((len(r) for r in raw_rows if isinstance(r, (list, tuple))), default=0)
                    if cols not in (2, 4, 6):
                        raise ValueError((entry_id, table.get("title"), cols))
                    norm_rows = []
                    for raw in raw_rows:
                        if not isinstance(raw, (list, tuple)):
                            raw = []
                        norm_rows.append([_cell_text(raw[c] if c < len(raw) else "") for c in range(cols)])
                    pages.append({
                        "entry_id": entry_id,
                        "weather": weather,
                        "keys": keys,
                        "bottle": bottle_name,
                        "title": str(table.get("title") or ""),
                        "cols": cols,
                        "rows": norm_rows,
                    })
        entries.append({
            "entry_id": entry_id,
            "first_page": first_page,
            "page_count": len(pages) - first_page,
        })

    entry_off = HEADER_SIZE
    page_off = entry_off + len(entries) * ENTRY_SIZE
    cell_off = page_off + len(pages) * PAGE_SIZE
    str_off = cell_off  # cell records are emitted first, then the string pool
    cell_records: list[tuple[int, int]] = []
    page_records = []
    total_rows = 0
    table_titles = collections.Counter()
    column_counts = collections.Counter()
    for page in pages:
        first_cell = len(cell_records)
        for row in page["rows"]:
            for text in row:
                cell_records.append(intern(text))
            total_rows += 1
        w_off, w_len = intern(page["weather"])
        k_off, k_len = intern(page["keys"])
        b_off, b_len = intern(page["bottle"])
        t_off, t_len = intern(page["title"])
        page_records.append({
            "first_cell": first_cell,
            "row_count": len(page["rows"]),
            "cols": page["cols"],
            "weather": (w_off, w_len),
            "keys": (k_off, k_len),
            "bottle": (b_off, b_len),
            "title": (t_off, t_len),
        })
        table_titles[page["title"]] += 1
        column_counts[page["cols"]] += 1
    str_off = cell_off + len(cell_records) * CELL_SIZE
    total_bytes = str_off + len(pool)
    if total_bytes > MAX_BYTES:
        raise ValueError(f"salvage table resource exceeds {MAX_BYTES} bytes: {total_bytes}")

    entry_blob = bytearray()
    for entry in entries:
        entry_blob.extend(struct.pack("<IIII", entry["entry_id"], entry["first_page"],
                                      entry["page_count"], 0))
    page_blob = bytearray()
    for record in page_records:
        page_blob.extend(struct.pack("<IIHH", record["first_cell"], record["row_count"],
                                     record["cols"], 0))
        for key in ("weather", "keys", "bottle", "title"):
            off, length = record[key]
            page_blob.extend(struct.pack("<II", off, length))
        page_blob.extend(b"\0" * 4)
        if len(page_blob) % PAGE_SIZE != 0:
            raise AssertionError("page record size")
    cell_blob = bytearray()
    for off, length in cell_records:
        cell_blob.extend(struct.pack("<II", off, length))
    payload = bytes(entry_blob + page_blob + cell_blob + pool)
    header = bytearray(HEADER_SIZE)
    header[0:8] = MAGIC
    struct.pack_into("<IIIIIIIIIII", header, 8, VERSION, len(entries), len(pages),
                     len(cell_records), len(pool), entry_off, page_off, cell_off,
                     str_off, HEADER_SIZE + len(payload),
                     zlib.crc32(payload) & 0xFFFFFFFF)
    blob = bytes(header) + payload
    audit = {
        "magic": MAGIC.decode("ascii"),
        "version": VERSION,
        "bytes": len(blob),
        "crc32": f"{zlib.crc32(payload) & 0xffffffff:08x}",
        "entry_count": len(entries),
        "page_count": len(pages),
        "row_count": total_rows,
        "cell_count": len(cell_records),
        "string_bytes": len(pool),
        "column_counts": {str(k): v for k, v in sorted(column_counts.items())},
        "table_titles": dict(sorted(table_titles.items())),
        "entries_without_pages": [
            {"entry_id": e["entry_id"], "name": str(next((r.get("name") for r in source_rows
                                                            if int(r.get("id", 0)) == e["entry_id"]), ""))}
            for e in entries if e["page_count"] == 0
        ],
        "headers": {
            "2": ["概率", "名称"],
            "4": ["概率", "必出道具", "数量", "额外道具（概率）"],
            "6": ["概率", "宝箱类型", "金币", "必出道具", "数量", "额外道具（概率）"],
        },
        "source_group": SALVAGE_GROUP,
        "source_order": "entry id ascending; condition, bottle and table in source order",
        "cell_text": "source cell lines joined by UTF-8 newline; no values rewritten",
    }
    return blob, audit


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=str(Path(__file__).resolve().parents[3] / "xc2-local"))
    ap.add_argument("--out", default="")
    args = ap.parse_args()
    rows, _info = p43.load_db_html(Path(args.source).resolve())
    blob, audit = build(rows)
    if args.out:
        out = Path(args.out).resolve()
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(blob)
        audit["sha256"] = __import__("hashlib").sha256(blob).hexdigest()
    print(json.dumps(audit, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

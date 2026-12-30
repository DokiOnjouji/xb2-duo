#!/usr/bin/env python3
"""Versioned chest manual-mark registry and runtime lookup table.

The host owns the persisted bits (32 x int64 runtime flags, 2048 slots).  This
tool assigns one never-reused slot to every chest identity in the package's P1
map index.  The package-local binary is a read-only key -> slot lookup used by
the native module; it never contains or changes manual states.

Usage:
  p4_chestmarks.py verify  [--registry SPEC] [--data SHARED_DATA]
  p4_chestmarks.py refresh [--registry SPEC] [--data SHARED_DATA]
  p4_chestmarks.py build   [--registry SPEC] [--data SHARED_DATA] --out FILE

`refresh` is the explicit index migration step.  It preserves known identities'
slots, retires removed identities without reusing their slots, and allocates
only previously unused slots to new identities.  Normal build never reorders.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
DEFAULT_REGISTRY = PLUGINS / "spec/chest-marks-v1.json"
DEFAULT_DATA = PLUGINS / "shared/data"

MAGIC = b"X2P4CHM1"
VERSION = 1
CAPACITY = 2048
WORDS = 67
HEADER_SIZE = 64
RECORD_SIZE = 48
MAP_ID_FIELD = 24
REGISTRY_SCHEMA = "xc2duo-p4-chest-marks@1"


def _u16(buf: bytes, off: int) -> int:
    return int.from_bytes(buf[off:off + 2], "little")


def _u32(buf: bytes, off: int) -> int:
    return int.from_bytes(buf[off:off + 4], "little")


def _f32(buf: bytes, off: int) -> float:
    return struct.unpack_from("<f", buf, off)[0]


def _text(buf: bytes, off: int, length: int) -> str:
    return buf[off:off + length].decode("utf-8", "replace")


def enumerate_chests(data_dir: Path) -> list[dict]:
    """Enumerate chest point entries from the same indexes the module loads."""
    maps = (data_dir / "p1maps.bin").read_bytes()
    index = (data_dir / "p1index.bin").read_bytes()
    if maps[:4] != b"MAP1" or index[:4] != b"PXI1":
        raise ValueError("bad P1 index magic")
    if _u32(index, 12) > 65535:
        raise ValueError("too many index entries for 16-bit point references")
    group_count = _u32(index, 24)
    group_off = _u32(index, 28)
    groups = [_text(index, _u32(index, group_off + i * 16),
                    _u16(index, group_off + i * 16 + 4)) for i in range(group_count)]
    chest_group = groups.index("\u5b9d\u7bb1")
    entry_count = _u32(index, 12)
    entry_off = _u32(index, 16)
    entry_stride = _u32(index, 20)
    point_off = _u32(maps, 40)
    point_entry_off = _u32(maps, 44)
    map_off = _u32(maps, 32)
    map_count = _u32(maps, 8)

    def entry_ref(ref_index: int) -> tuple[int, int]:
        if ref_index >= entry_count:
            raise ValueError(f"point entry reference {ref_index} out of range")
        rec = entry_off + ref_index * entry_stride
        if _u16(index, rec + 18) >= group_count:
            raise ValueError(f"entry {ref_index} group out of range")
        return _u32(index, rec), _u16(index, rec + 18)

    floor_by_region: dict[tuple[int, int], int] = {}
    out: list[dict] = []
    for map_index in range(map_count):
        rec = map_off + map_index * 64
        map_id = _text(maps, _u32(maps, rec), _u16(maps, rec + 4))
        if not map_id or len(map_id.encode("utf-8")) > MAP_ID_FIELD - 1:
            raise ValueError(f"map id {map_id!r} does not fit {MAP_ID_FIELD - 1} bytes")
        region_code = _u32(maps, rec + 24)
        edition = maps[rec + 36]
        key = (edition, region_code)
        floor = floor_by_region.get(key, 0)
        floor_by_region[key] = floor + 1
        first = _u16(maps, rec + 28)
        count = _u16(maps, rec + 30)
        for point_id in range(count):
            pref = point_off + (first + point_id) * 20
            pe_first = _u32(maps, pref + 8)
            pe_count = _u16(maps, pref + 12)
            x = _f32(maps, pref)
            y = _f32(maps, pref + 4)
            for k in range(pe_count):
                entry_id, group = entry_ref(_u16(maps, point_entry_off + (pe_first + k) * 2))
                if group == chest_group:
                    pid = first + point_id
                    out.append({
                        "identity": f"{map_id}:{floor}:{pid}:{entry_id}",
                        "map_id": map_id, "floor": floor, "point_id": pid,
                        "entry_id": entry_id, "map_index": map_index, "x": x, "y": y,
                    })
    # Detect duplicate identities before assigning any state slot.
    seen: set[str] = set()
    for row in out:
        if row["identity"] in seen:
            raise ValueError(f"duplicate chest identity {row['identity']}")
        seen.add(row["identity"])
    # One slot per chest ENTRY.  The required three-part point key stays the
    # primary key; only a point with two chest records adds entry_id to keep
    # both manual states independent.  Initial sort order matches the runtime
    # key order (map_id, floor, pid, entry_id).
    out.sort(key=lambda r: (r["map_id"], r["floor"], r["point_id"], r["entry_id"]))
    first_at_point: set[str] = set()
    for row in out:
        point_key = f"{row['map_id']}:{row['floor']}:{row['point_id']}"
        if point_key not in first_at_point:
            row["state_key"] = point_key
            first_at_point.add(point_key)
        else:
            row["state_key"] = f"{point_key}#{row['entry_id']}"
    return out


def _registry_items(registry: dict) -> list[dict]:
    items = registry.get("items")
    if not isinstance(items, list):
        raise ValueError("registry items must be an array")
    seen_identity: set[str] = set()
    seen_slots: set[int] = set()
    for item in items:
        if not isinstance(item, dict):
            raise ValueError("registry item must be an object")
        identity = item.get("identity")
        slot = item.get("slot")
        if not isinstance(identity, str) or isinstance(slot, bool) or not isinstance(slot, int):
            raise ValueError("registry item needs string identity and integer slot")
        if identity in seen_identity:
            raise ValueError(f"duplicate registry identity {identity}")
        if slot < 0 or slot >= CAPACITY or slot in seen_slots:
            raise ValueError(f"invalid or duplicate registry slot {slot}")
        seen_identity.add(identity)
        seen_slots.add(slot)
    return items


def load_registry(path: Path) -> dict:
    registry = json.loads(path.read_text(encoding="utf-8"))
    if registry.get("schema") != REGISTRY_SCHEMA or registry.get("version") != VERSION:
        raise ValueError("unsupported chest marks registry schema/version")
    if registry.get("capacity") != CAPACITY or registry.get("words") != WORDS:
        raise ValueError("chest marks registry capacity/word count mismatch")
    _registry_items(registry)
    return registry


def refresh_registry(path: Path, data_dir: Path, reset: bool = False) -> dict:
    """Explicit migration: keep known slots, retire removed keys, allocate new."""
    old = load_registry(path) if path.is_file() and not reset else {
        "schema": REGISTRY_SCHEMA, "version": VERSION, "capacity": CAPACITY,
        "words": WORDS, "next_slot": 0, "items": [],
    }
    old_items = _registry_items(old)
    by_identity = {item["identity"]: dict(item) for item in old_items}
    for item in by_identity.values():
        item["active"] = False
    next_slot = max([int(old.get("next_slot", 0))] + [i["slot"] + 1 for i in old_items])
    for row in enumerate_chests(data_dir):
        ident = row["identity"]
        item = by_identity.get(ident)
        if item is None:
            if next_slot >= CAPACITY:
                raise ValueError(
                    f"chest marks capacity exhausted at {CAPACITY}; a new persist version is required")
            item = {"identity": ident, "slot": next_slot}
            next_slot += 1
            by_identity[ident] = item
        item["state_key"] = row["state_key"]
        item["active"] = True
    registry = {
        "schema": REGISTRY_SCHEMA, "version": VERSION, "capacity": CAPACITY,
        "words": WORDS, "next_slot": next_slot, "retired_slots_never_reused": True,
        "source": "shared/data/p1maps.bin + p1index.bin",
        "items": sorted(by_identity.values(), key=lambda x: x["slot"]),
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(registry, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    return registry


def build_records(registry: dict, rows: list[dict]) -> list[dict]:
    """Match every current identity to its active registry slot; fail closed."""
    items = _registry_items(registry)
    by_identity = {item["identity"]: item for item in items}
    missing = [r["identity"] for r in rows
               if not by_identity.get(r["identity"], {}).get("active", False)]
    if missing:
        raise ValueError(
            "chest marks registry lacks current identities: " + ", ".join(missing[:4]) +
            "; run tools/p4_chestmarks.py refresh (explicit index migration)")
    retired = [item for item in items
               if not item.get("active", False) and item["identity"] not in {r["identity"] for r in rows}]
    # Retired entries stay in the registry and keep their slot; only active
    # entries are emitted to the package lookup table.
    records = [dict(row, slot=by_identity[row["identity"]]["slot"],
                    state_key=by_identity[row["identity"]].get("state_key", row["state_key"]))
               for row in rows]
    if len(records) + len(retired) > CAPACITY:
        raise ValueError("active + retired chest identities exceed capacity")
    return sorted(records, key=lambda r: r["slot"])


def pack_table(records: list[dict]) -> bytes:
    if len(records) > CAPACITY:
        raise ValueError("too many chest mark records")
    total = HEADER_SIZE + len(records) * RECORD_SIZE
    out = bytearray(total)
    struct.pack_into("<8sIIIIIII", out, 0, MAGIC, VERSION, HEADER_SIZE, RECORD_SIZE,
                     CAPACITY, len(records), HEADER_SIZE, total)
    for i, row in enumerate(records):
        off = HEADER_SIZE + i * RECORD_SIZE
        raw_map = row["map_id"].encode("utf-8")
        struct.pack_into("<IIHH", out, off, row["slot"], row["entry_id"], row["floor"],
                         row["point_id"])
        out[off + 12:off + 12 + len(raw_map)] = raw_map
        struct.pack_into("<ff", out, off + 36, float(row["x"]), float(row["y"]))
    struct.pack_into("<I", out, 36, zlib.crc32(out[HEADER_SIZE:]) & 0xFFFFFFFF)
    return bytes(out)


def parse_table(blob: bytes, cap: int = CAPACITY) -> list[dict]:
    if len(blob) < HEADER_SIZE or blob[:8] != MAGIC:
        raise ValueError("bad chest marks magic/header")
    version, header_size, record_size, capacity, count, rec_off, total = struct.unpack_from(
        "<IIIIIII", blob, 8)
    if (version, header_size, record_size, capacity) != (VERSION, HEADER_SIZE, RECORD_SIZE, cap):
        raise ValueError("unsupported chest marks binary format")
    if total != len(blob) or rec_off != HEADER_SIZE or rec_off + count * record_size != total:
        raise ValueError("chest marks binary length mismatch")
    if struct.unpack_from("<I", blob, 36)[0] != (zlib.crc32(blob[HEADER_SIZE:]) & 0xFFFFFFFF):
        raise ValueError("chest marks binary CRC mismatch")
    out = []
    for i in range(count):
        off = rec_off + i * record_size
        slot, entry_id, floor, point_id = struct.unpack_from("<IIHH", blob, off)
        raw = blob[off + 12:off + 12 + MAP_ID_FIELD].split(b"\0", 1)[0]
        out.append({"slot": slot, "entry_id": entry_id, "floor": floor, "point_id": point_id,
                    "map_id": raw.decode("utf-8"), "x": _f32(blob, off + 36),
                    "y": _f32(blob, off + 40)})
    return out


def verify(registry_path: Path, data_dir: Path) -> list[dict]:
    registry = load_registry(registry_path)
    rows = enumerate_chests(data_dir)
    records = build_records(registry, rows)
    if len({r["slot"] for r in records}) != len(records):
        raise ValueError("duplicate slots in generated records")
    if len({r["identity"] for r in records}) != len(records):
        raise ValueError("duplicate chest identities in generated records")
    # Round-trip through the runtime table format.
    parsed = parse_table(pack_table(records))
    if len(parsed) != len(rows) or {r["slot"] for r in parsed} != {r["slot"] for r in records}:
        raise ValueError("chest marks binary round-trip mismatch")
    return records


def stage(ds: Path, registry_path: Path | None = None, data_dir: Path | None = None) -> dict:
    registry_path = registry_path or DEFAULT_REGISTRY
    data_dir = data_dir or DEFAULT_DATA
    records = verify(registry_path, data_dir)
    blob = pack_table(records)
    out = ds / "map-enhancement/chest-marks.bin"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(blob)
    return {
        "file": "map-enhancement/chest-marks.bin",
        "magic": MAGIC.decode("ascii"), "version": VERSION,
        "capacity": CAPACITY, "words": WORDS, "slots": len(records),
        "bytes": len(blob), "crc32": f"{zlib.crc32(blob[HEADER_SIZE:]) & 0xFFFFFFFF:08x}",
        "sha256": hashlib.sha256(blob).hexdigest(),
        "registry": str(registry_path.relative_to(PLUGINS)).replace("\\", "/")
        if registry_path.is_relative_to(PLUGINS) else str(registry_path),
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("command", choices=("verify", "refresh", "build"))
    ap.add_argument("--registry", type=Path, default=DEFAULT_REGISTRY)
    ap.add_argument("--data", type=Path, default=DEFAULT_DATA)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--reset", action="store_true",
                    help="refresh only: discard the previous registry (never for a shipped slot map)")
    args = ap.parse_args()
    if args.command == "refresh":
        registry = refresh_registry(args.registry, args.data, reset=args.reset)
        rows = enumerate_chests(args.data)
        print(json.dumps({"registry": str(args.registry), "active": sum(1 for i in registry["items"] if i.get("active")),
                          "slots_total": len(registry["items"]), "next_slot": registry["next_slot"],
                          "current_chests": len(rows)}, ensure_ascii=False, indent=2))
        return 0
    if args.command == "verify":
        records = verify(args.registry, args.data)
        print(json.dumps({"ok": True, "records": len(records),
                          "distinct_slots": len({r["slot"] for r in records})}, ensure_ascii=False))
        return 0
    if not args.out:
        raise SystemExit("build requires --out")
    records = verify(args.registry, args.data)
    blob = pack_table(records)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(blob)
    print(json.dumps({"out": str(args.out), "bytes": len(blob), "records": len(records)}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, KeyError) as exc:
        print(f"p4_chestmarks: {exc}", file=sys.stderr)
        raise SystemExit(2)

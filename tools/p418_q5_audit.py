#!/usr/bin/env python3
"""Q5 design-only data audit: docs <-> map point mapping, no runtime code.

Reads the visible docs index from a built package and the frozen P1 offline
map tables from plugins-p4/shared/data.  Produces facts for the Q5 design
document; it does not generate native code and does not read runtime/player
coordinates.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import struct
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
DEFAULT_ZIP = PLUGINS / "out" / "0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip"
DOC_BUCKET_PREFIX = "dualscreen/local-enhancement/"


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def u16(b: bytes, o: int) -> int:
    return int.from_bytes(b[o:o + 2], "little")


def u32(b: bytes, o: int) -> int:
    return int.from_bytes(b[o:o + 4], "little")


def text(b: bytes, o: int, n: int) -> str:
    return b[o:o + n].decode("utf-8", "replace")


def load_docs(dz: bytes):
    magic, ver, bc, rc, total, crc, roff, soff, rsz, res = struct.unpack_from("<8sIIIIIIIII", dz, 0)
    if magic != b"X2P4DOC1" or ver != 1 or rsz != 32:
        raise SystemExit("not an X2P4DOC1 v1 doc-index.bin")
    buckets = []
    filters = []
    for i in range(bc):
        no, nl, fb, fc, bt, rv = struct.unpack_from("<IIIIII", dz, 44 + i * 24)
        buckets.append({"index": i, "name": text(dz, soff + no, nl), "total": bt})
        fl = []
        for j in range(fc):
            lo, ll, count, fb2 = struct.unpack_from("<IIII", dz, 44 + bc * 24 + (fb + j) * 16)
            fl.append({"label": text(dz, soff + lo, ll), "count": count})
        filters.append(fl)
    docs = {}
    for i in range(rc):
        r = dz[roff + i * 32:roff + (i + 1) * 32]
        eid, b, flags, no, subo, areao, nl, sl, al, fl, rv = struct.unpack("<IHHIIIHHHHI", r)
        docs[eid] = {
            "bucket": b, "name": text(dz, soff + no, nl), "sub": text(dz, soff + subo, sl),
            "area": text(dz, soff + areao, al),
        }
    return docs, buckets, filters, {"bytes": len(dz), "sha256": sha(dz), "record_count": rc,
                                    "bucket_count": bc, "visible_total": rc}


def load_maps(data_dir: Path):
    maps = (data_dir / "p1maps.bin").read_bytes()
    index = (data_dir / "p1index.bin").read_bytes()
    gc, go = u32(index, 24), u32(index, 28)
    groups = [text(index, u32(index, go + i * 16), u16(index, go + i * 16 + 4))
              for i in range(gc)]
    eo, es, ne = u32(index, 16), u32(index, 20), u32(index, 12)
    group_by_eid = {}
    eid_by_ref = {}
    for i in range(ne):
        q = eo + i * es
        eid = u32(index, q)
        group_by_eid[eid] = groups[u16(index, q + 18)]
        eid_by_ref[i] = eid
    mo, po, peo = u32(maps, 32), u32(maps, 40), u32(maps, 44)
    map_count = u32(maps, 8)
    points = []
    for mi in range(map_count):
        rec = mo + mi * 64
        first, count = u16(maps, rec + 28), u16(maps, rec + 30)
        map_info = {
            "map_index": mi,
            "id": text(maps, u32(maps, rec), u16(maps, rec + 4)),
            "title": text(maps, u32(maps, rec + 12), u16(maps, rec + 16)),
        }
        for pi in range(first, first + count):
            pref = po + pi * 20
            x, y = struct.unpack_from("<ff", maps, pref)
            pe_first, pe_count = u32(maps, pref + 8), u16(maps, pref + 12)
            refs = [eid_by_ref.get(u16(maps, peo + (pe_first + k) * 2)) for k in range(pe_count)]
            points.append({**map_info, "point_index": pi, "x": x, "y": y, "refs": refs})
    return maps, index, points, group_by_eid, map_count


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--zip", type=Path, default=DEFAULT_ZIP)
    ap.add_argument("--data", type=Path, default=PLUGINS / "shared/data")
    ap.add_argument("--out", type=Path,
                    default=PLUGINS / "evidence/20261230-p418-q1q3q4q6/q5-data-mapping-audit.json")
    args = ap.parse_args()
    raw = args.zip.read_bytes()
    z = zipfile.ZipFile(args.zip)
    docs, buckets, filters, doc_info = load_docs(z.read(DOC_BUCKET_PREFIX + "doc-index.bin"))
    maps, index, points, group_by_eid, map_count = load_maps(args.data)

    mapped_entries = set()
    point_count_by_eid = collections.Counter()
    group_entries = collections.defaultdict(set)
    group_points = collections.Counter()
    for p in points:
        for e in p["refs"]:
            if e is None:
                continue
            mapped_entries.add(e)
            group_entries[group_by_eid.get(e, "?")].add(e)
        for e in set(x for x in p["refs"] if x is not None):
            point_count_by_eid[e] += 1
        for g in {group_by_eid.get(e, "?") for e in p["refs"] if e is not None}:
            group_points[g] += 1

    multi_by_group = collections.Counter()
    for e, n in point_count_by_eid.items():
        if n > 1:
            multi_by_group[group_by_eid.get(e, "?")] += 1
    mapped_in_visible = sum(1 for e in mapped_entries if e in docs)
    refs_missing_doc = sum(1 for p in points for e in p["refs"] if e is not None and e not in docs)
    mapped_by_bucket = collections.Counter(docs[e]["bucket"] for e in mapped_entries if e in docs)
    docs_by_bucket = collections.Counter(d["bucket"] for d in docs.values())
    entry_refs = sum(len(p["refs"]) for p in points)

    # 16x16 chest clusters, same cell rule as the native docs helper/map grid.
    clusters = collections.defaultdict(set)
    for p in points:
        for e in p["refs"]:
            if e is None or group_by_eid.get(e) != "宝箱":
                continue
            cx = min(15, max(0, int(p["x"] / 100.0 * 16.0)))
            cy = min(15, max(0, int(p["y"] / 100.0 * 16.0)))
            clusters[(p["map_index"], cx, cy)].add(e)
    cluster_counts = collections.Counter(len(v) for v in clusters.values())
    cluster_cells = len(clusters)
    untagged = [p for p in points if len(p["refs"]) > 1]

    samples = {}
    for eid in (1521, 11625, 11634):
        samples[str(eid)] = {
            "doc": docs.get(eid),
            "map_group": group_by_eid.get(eid),
            "points": [{"map_id": p["id"], "title": p["title"], "point_index": p["point_index"],
                        "x": round(p["x"], 4), "y": round(p["y"], 4)}
                       for p in points if eid in p["refs"]],
        }
    p204 = next(p for p in points if 11625 in p["refs"])
    p213 = next(p for p in points if 11634 in p["refs"])
    cell = lambda p: (min(15, max(0, int(p["x"] / 100.0 * 16.0))),
                      min(15, max(0, int(p["y"] / 100.0 * 16.0))))
    samples["204_213_same_cell"] = {
        "map_id": p204["id"], "title": p204["title"],
        "point_index_204": p204["point_index"], "point_index_213": p213["point_index"],
        "cell_204": cell(p204), "cell_213": cell(p213),
        "same_16x16_cell": (p204["map_index"],) + cell(p204) == (p213["map_index"],) + cell(p213),
    }
    report = {
        "schema": "xc2duo-p418-q5-map-docs-mapping-audit@1",
        "purpose": "Q5 design-only data mapping audit; no runtime implementation",
        "source": {
            "zip": args.zip.name, "zip_bytes": len(raw), "zip_sha256": sha(raw),
            "doc_index": doc_info,
            "p1maps_sha256": sha(maps), "p1index_sha256": sha(index),
            "frozen_p1_data_only": "offline tables; no player position / runtime coordinates / save data",
        },
        "docs": {
            "visible_total": len(docs), "bucket_count": len(buckets),
            "buckets": [{"index": b["index"], "name": b["name"], "total": b["total"],
                         "filters": filters[b["index"]]} for b in buckets],
        },
        "maps": {
            "map_records": map_count, "points": len(points), "entry_refs": entry_refs,
            "multi_entry_points": sum(1 for p in points if len(set(p["refs"])) > 1),
            "mapped_distinct_entries": len(mapped_entries),
            "mapped_entries_by_group": {g: len(s) for g, s in sorted(group_entries.items(),
                                                                     key=lambda kv: -len(kv[1]))},
            "map_points_by_group": dict(group_points),
            "multi_point_entries_total": sum(1 for n in point_count_by_eid.values() if n > 1),
            "multi_point_entries_by_group": dict(multi_by_group),
        },
        "mapping": {
            "mapped_entries_in_visible_docs": mapped_in_visible,
            "mapped_entries_missing_from_visible_docs": sorted(mapped_entries - set(docs)),
            "entry_refs_without_visible_doc": refs_missing_doc,
            "unmapped_visible_docs": len(docs) - mapped_in_visible,
            "mapped_entries_by_doc_bucket": dict(sorted(mapped_by_bucket.items())),
            "visible_docs_by_bucket": dict(sorted(docs_by_bucket.items())),
            "docs_buckets_without_map_points": [
                {"index": b["index"], "name": b["name"], "total": b["total"]}
                for b in buckets if mapped_by_bucket.get(b["index"], 0) == 0
            ],
        },
        "chest_clusters_16x16": {
            "cells_with_chests": cluster_cells,
            "max_chests_in_a_cell": max(cluster_counts),
            "cluster_size_distribution": {str(k): v for k, v in sorted(cluster_counts.items())},
            "doc_204_213_same_cell": samples["204_213_same_cell"],
        },
        "samples": samples,
        "limitations": [
            "This is a data-contract audit, not a rendering or device test.",
            "Inherited P1 docs detail has a 看地图 button (do_map_jump, first offline point only, no target highlight/point chooser). Q5 r1 leaves it unchanged; the designed 在地图查看 highlight/multi-point state is not implemented.",
            "Items/weapons/shops/quests/blades/challenges/parts/aux docs have no map point tables in the frozen P1 map data; design must show 暂无对应地图点位.",
            "Mapping a docs entry to multiple map points does not define a single automatic target; future UX needs an explicit point list/choice.",
        ],
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    ok = (len(mapped_entries) == mapped_in_visible and refs_missing_doc == 0 and
          args.out.is_file())
    print(json.dumps({"audit": str(args.out), "visible_docs": len(docs),
                      "mapped_entries_in_visible": mapped_in_visible,
                      "unmapped_visible": len(docs) - mapped_in_visible,
                      "points": len(points), "entry_refs": entry_refs,
                      "multi_entry_points": report["maps"]["multi_entry_points"],
                      "multi_point_entries": report["maps"]["multi_point_entries_total"],
                      "max_chests_per_16x16_cell": max(cluster_counts)},
                     ensure_ascii=False, indent=2))
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

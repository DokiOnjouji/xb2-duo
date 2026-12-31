#!/usr/bin/env python3
"""Stage real xc2-local maps and local guide details into a P4 dualscreen package."""
from __future__ import annotations

import hashlib
import json
import shutil
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import p4_map_pack  # noqa: E402
import p4_xc2_local as xl  # noqa: E402
import p415_point_details as p415points  # noqa: E402
import p43_docs_index as p43  # noqa: E402
import p418_salvage_tables as p418salvage  # noqa: E402

LOC_MAGIC = b"X2P4LOC1"
LOC_VERSION = 1
LOC_REC_SIZE = 96
LOC_HEADER_SIZE = 32
LOC_IMAGE_W = 400
LOC_IMAGE_H = 225
MAX_GALLERY = 2


def _local_catalog(records: list[dict], blob: bytearray, *, strings_off: int) -> bytes:
    """records carry absolute title/text offsets in blob-coordinate space."""
    out = bytearray()
    for r in records:
        rec = bytearray(LOC_REC_SIZE)
        struct.pack_into("<I", rec, 0, r["entry_id"])
        struct.pack_into("<I", rec, 4, r["title_off"])
        struct.pack_into("<H", rec, 8, r["title_len"])
        struct.pack_into("<H", rec, 10, 1 if r["has_image"] else 0)
        struct.pack_into("<I", rec, 12, r["text_off"])
        struct.pack_into("<I", rec, 16, r["text_len"])
        if r["has_image"]:
            struct.pack_into("<HH", rec, 20, r["image_w"], r["image_h"])
            struct.pack_into("<II", rec, 24, r["image_bytes"], r["image_crc"])
            rec[32:64] = r["image_sha"]
        # gallery count (number of 400x225 images packed for this entry), offset 64.
        struct.pack_into("<H", rec, 64, int(r.get("gallery_count", 0)))
        out += rec
    body = bytes(out) + bytes(blob)
    total = LOC_HEADER_SIZE + len(body)
    if strings_off != LOC_HEADER_SIZE + len(out):
        raise ValueError("local strings offset mismatch")
    crc = zlib.crc32(body) & 0xffffffff
    header = struct.pack("<8sIIIIII", LOC_MAGIC, LOC_VERSION, LOC_REC_SIZE,
                         len(records), total, crc, strings_off)
    assert len(header) == LOC_HEADER_SIZE
    return header + body


def get_text(root: Path, page: dict) -> str:
    return xl.plain_text(page["revisions"][0]["content"], page["title"])


def stage_local(root: Path, ds: Path) -> dict:
    """Create the expanded P4.3 local-enhancement resources.

    Text payloads cover all 235 local tasks (144 rich pages.json shapes + 91
    database texts) and all 118 local blades.  The separate CRC-protected
    doc-index.bin carries the 8,833 visible browse records after the existing
    guide-catalog cleanup policy.  The 22 image-bearing task pages stage up to
    MAX_GALLERY available references each (33 frames at MAX_GALLERY=2).
    """
    out = ds / "local-enhancement"
    images_dir = out / "images"
    source_dir = out / "source"
    images_dir.mkdir(parents=True, exist_ok=True)
    source_dir.mkdir(parents=True, exist_ok=True)

    resolved, page_stats = xl.resolve_task_pages(root)
    resolved_by_id = {p["id"]: p for p in resolved}
    payloads = p43.build_text_payloads(root)
    rows = payloads["rows"]
    rows_by_id = {int(r["id"]): r for r in rows}
    all_ids = sorted(payloads["texts"])

    # The audited source snapshots are copied byte-for-byte.
    snapshots = []
    for name in ("guide-catalog.json", "pages.json"):
        src = root / name
        dst = source_dir / (name + ".txt")
        shutil.copyfile(src, dst)
        snapshots.append({"source_file": name, "runtime_file": f"local-enhancement/source/{name}.txt",
                          "bytes": dst.stat().st_size, "sha256": xl.sha256_file(dst)})

    sorted_entries = all_ids
    recs: list[dict] = []
    blob = bytearray(b"\0")  # offset 0 is an empty string
    entry_manifest: list[dict] = []
    missing_refs: list[dict] = []
    image_count = 0
    text_total = 0
    image_raw_total = 0
    for pid in sorted_entries:
        row = rows_by_id[pid]
        title = str(row["name"])
        text = payloads["texts"][pid]
        title_b = title.encode("utf-8")
        text_b = text.encode("utf-8")
        title_off = LOC_HEADER_SIZE + LOC_REC_SIZE * len(sorted_entries) + len(blob)
        blob += title_b + b"\0"
        text_off = LOC_HEADER_SIZE + LOC_REC_SIZE * len(sorted_entries) + len(blob)
        blob += text_b + b"\0"
        text_total += len(text_b)
        r = resolved_by_id.get(pid)
        img_rec = None
        gallery: list[dict] = []
        if r:
            avail = [ref for ref in r["refs"] if ref["available"]][:MAX_GALLERY]
            for n, ref in enumerate(avail):
                ref_path = root / ref["media_file"]
                rgba, layout = xl.fit_rgba(ref_path, (LOC_IMAGE_W, LOC_IMAGE_H))
                ipath = images_dir / (f"{pid}.rgba" if n == 0 else f"{pid}_{n}.rgba")
                ipath.write_bytes(rgba)
                ihash = xl.sha256_bytes(rgba)
                icrc = zlib.crc32(rgba) & 0xffffffff
                image_count += 1
                image_raw_total += len(rgba)
                rec = {
                    "entry_id": pid, "entry_title": title, "index": n, "selected_ref": ref["name"],
                    "source_media_file": ref["media_file"], "source_media_bytes": ref["source_bytes"],
                    "source_media_sha256": ref["source_sha256"],
                    "source_dimensions": [ref["width"], ref["height"]],
                    "runtime_file": f"local-enhancement/images/{pid if n == 0 else f'{pid}_{n}'}.rgba",
                    "runtime_size": [LOC_IMAGE_W, LOC_IMAGE_H], "runtime_bytes": len(rgba),
                    "runtime_sha256": ihash, "runtime_crc32": f"{icrc:08x}", "fit": layout,
                }
                gallery.append(rec)
                if n == 0:
                    img_rec = rec
        recs.append({
            "entry_id": pid, "title_off": title_off, "title_len": len(title_b),
            "text_off": text_off, "text_len": len(text_b), "has_image": bool(img_rec),
            "image_w": LOC_IMAGE_W if img_rec else 0, "image_h": LOC_IMAGE_H if img_rec else 0,
            "image_bytes": img_rec["runtime_bytes"] if img_rec else 0,
            "image_crc": int(img_rec["runtime_crc32"], 16) if img_rec else 0,
            "image_sha": bytes.fromhex(img_rec["runtime_sha256"]) if img_rec else b"\0" * 32,
            "gallery_count": len(gallery),
        })
        entry_manifest.append({
            "entry_id": pid, "title": title, "group": row.get("group", ""),
            "sub": row.get("sub", ""), "kind": payloads["kinds"][pid],
            "text_utf8_bytes": len(text_b),
            "text_sha256": xl.sha256_bytes(text_b),
            "image": img_rec,
            "images": gallery,
            "refs": r["refs"] if r else [],
        })
        if r:
            for ref in r["refs"]:
                if not ref["available"]:
                    missing_refs.append({"entry_id": pid, "title": title, "ref": ref["name"]})
    strings_off = LOC_HEADER_SIZE + LOC_REC_SIZE * len(sorted_entries)
    catalog = _local_catalog(recs, blob, strings_off=strings_off)
    (out / "catalog.bin").write_bytes(catalog)

    guide_catalog = xl.load_json(root / "guide-catalog.json")
    visible = p43.build_visible_records(rows, guide_catalog)
    doc_blob, doc_info = p43.build_doc_index_blob(visible["records"], visible["filters"],
                                                   visible["bucket_totals"])
    (out / "doc-index.bin").write_bytes(doc_blob)
    # P4.18: preserve the source salvage tables so the docs map popup can show
    # the complete drop/item tables without opening a second detail page.
    salvage_blob, salvage_info = p418salvage.build(rows)
    (out / "salvage-tables.bin").write_bytes(salvage_blob)
    db_audit = p43.build_audit(root)
    local_manifest = {
        "schema": "xc2-duo/p4-local-enhancement-manifest@2",
        "identity": {"candidate_version": "1.1.0-map-preview.26",
                     "title_id": "0100F3400332C000", "build_prefix": "A1B349C65F6EC42D"},
        "runtime_catalog": {"file": "local-enhancement/catalog.bin", "magic": "X2P4LOC1",
                            "version": LOC_VERSION, "record_size": LOC_REC_SIZE,
                            "count": len(recs), "bytes": len(catalog),
                            "strings_off": strings_off,
                            "crc32": f"{zlib.crc32(catalog[32:]) & 0xffffffff:08x}",
                            "sha256": xl.sha256_bytes(catalog)},
        "source": {"root": str(root), "user_designated": True,
                   "upstream_note": "https://xenoblade2.cn/ via xc2-local; confirm terms before public redistribution.",
                   "snapshots": snapshots},
        "selection": {
            "catalog_entries": len(recs),
            "pages_total": len(recs),
            "tasks_total": 235, "blades_total": 118,
            "task_rich_from_pages_json": len(payloads["task_rich"]),
            "task_plain_from_db_text": len(payloads["task_plain"]),
            "pages_with_image": sum(1 for e in entry_manifest if e["images"]),
            "total_gallery_images": image_count,
            "available_media_refs": page_stats["available_files"],
            "missing_media_refs": len(missing_refs),
            "policy": f"all 235 local tasks + 118 local blades get xc2-local text; 144 task pages use structured pages.json fields with grouped flow/task steps, 91 remaining tasks keep database-cleaned text; every available referenced media file per pages.json task is converted to 400x225 RGBA8 in source order, up to {MAX_GALLERY} per entry (package budget); missing images stay text-only",
        },
        "blade_audit": db_audit["blade_audit"],
        "format": {
            "text_encoding": "UTF-8, NUL-terminated, offsets absolute in local-enhancement/catalog.bin",
            "image": "straight-alpha RGBA8, 400x225, top-down; runtime files local-enhancement/images/<entry_id>.rgba and <entry_id>_<n>.rgba (n>=1)",
            "integrity": "catalog CRC32 + count/record range validation; per-image length+CRC32+SHA-256 recorded here",
            "runtime_paths": "file:local-enhancement/ only",
        },
        "browse_index": {
            "file": "local-enhancement/doc-index.bin",
            "magic": p43.DOC_MAGIC.decode("ascii"), "version": p43.DOC_VERSION,
            "bytes": len(doc_blob), "sha256": p43.sha256_bytes(doc_blob),
            "crc32": doc_info["crc32"], "record_count": doc_info["record_count"],
            "bucket_count": doc_info["bucket_count"], "filter_count": doc_info["filter_count"],
            "visible_total": visible["total"], "hidden_guides_excluded": visible["hidden_count"],
            "database_sha256": db_audit["source"]["sha256"],
            "database_records": db_audit["database_records"],
            "buckets": [
                {"index": i, "name": name, "description": desc,
                 "count": visible["bucket_totals"][i],
                 "filters": visible["filters"][i]}
                for i, (name, desc, _g) in enumerate(p43.BUCKETS)
            ],
            "raw_blade_sub_counts": visible["raw_blade_sub_counts"],
            "mapping_note": "local group/sub/area fields + existing guide-catalog policy only; no invented blade fields",
        },
        "salvage_tables": {
            **salvage_info,
            "file": "local-enhancement/salvage-tables.bin",
            "sha256": xl.sha256_bytes(salvage_blob),
        },
        "fallback": {
            "image_missing_or_bad": "text-only local notice; never draw a placeholder image",
            "local_catalog_missing_or_bad": "inherited P1 detail text continues to be used",
            "browse_index_missing_or_bad": "home shows explicit index unavailable state; old search page still opens",
            "salvage_tables_missing_or_bad": "docs map pops remain available; salvage popup shows an explicit local-data-unavailable notice",
        },
        "entries": entry_manifest,
        "missing_refs": missing_refs,
    }
    (out / "manifest.json").write_text(json.dumps(local_manifest, ensure_ascii=False, indent=2) + "\n",
                                      encoding="utf-8")
    return {"catalog_bytes": len(catalog), "catalog_sha256": xl.sha256_bytes(catalog),
            "catalog_crc32": local_manifest["runtime_catalog"]["crc32"],
            "pages": len(recs), "images": image_count, "text_utf8_bytes": text_total,
            "doc_index_bytes": len(doc_blob), "doc_index_sha256": p43.sha256_bytes(doc_blob),
            "doc_index_crc32": doc_info["crc32"], "visible_total": visible["total"],
            "salvage_tables_bytes": len(salvage_blob),
            "salvage_tables_sha256": xl.sha256_bytes(salvage_blob),
            "salvage_tables_crc32": salvage_info["crc32"],
            "image_raw_bytes": image_raw_total, "missing_refs": len(missing_refs),
            "manifest": local_manifest}


def stage_maps(root: Path, spec_path: Path, ds: Path) -> dict:
    """Decode the ninety packed WebPs (80 base + 10 DLC3/Torna) into the P4 catalog."""
    spec = p4_map_pack.load_spec(spec_path)
    out = ds / "map-enhancement"
    rasters = out / "rasters"
    rasters.mkdir(parents=True, exist_ok=True)
    images: dict[str, dict] = {}
    raster_records: dict[str, dict] = {}
    for w in spec["windows"]:
        rel = f"packed/{w['map_id']}_map_0.png.webp"
        src = root / rel
        if not src.is_file():
            raise SystemExit(f"missing xc2-local map: {src}")
        data, info = xl.map_rgba(src, w["source_w"], w["source_h"])
        dst = rasters / f"{w['window_id']}.rgba"
        dst.write_bytes(data)
        images[w["window_id"]] = {"w": w["source_w"], "h": w["source_h"], "rgba": data,
                                  "roi": [0.0, 0.0, float(w["source_w"]), float(w["source_h"])]}
        raster_records[w["window_id"]] = {
            "source_file": rel, "source_bytes": src.stat().st_size,
            "source_sha256": xl.sha256_file(src), "source_format": info["format"],
            "source_mode": info["mode"], "source_size": info["size"],
            "source_frames": info["frames"], "alpha_extrema": info["alpha_extrema"],
            "source_webp_sha256": xl.sha256_file(src),
        }
    catalog, crc, csha = p4_map_pack.build_catalog(spec, images)
    manifest = p4_map_pack.manifest_for(spec, catalog, crc, csha, synthetic=False)
    manifest["resource_state"] = "xc2-local-verified-preview"
    manifest["release_usable"] = False
    manifest["redistribution_note"] = (
        "Built from the user-designated F:\\CodeSpace\\xc2-local source for preview verification. "
        "Upstream wiki terms apply; confirm permission before public redistribution.")
    manifest["source"] = {"root": str(root), "designated_by": "user",
                          "source_audit": "P4_RESOURCE_MANIFEST.md / p4-xc2-local-resource-audit.json",
                          "runtime_roi": "full source map [0,0,source_w,source_h]"}
    manifest.pop("blocker", None)
    manifest["license_gate"] = "Not an OSI/SPDX license: this preview records explicit user designation and upstream site provenance. Public redistribution is not claimed."
    for idx, entry in enumerate(manifest["windows"]):
        w = spec["windows"][idx]
        data = images[w["window_id"]]["rgba"]
        entry["projection"]["roi_source_px"] = [0, 0, w["source_w"], w["source_h"]]
        entry["raster"] = {
            "required": True, "present": True,
            "expected_file": f"map-enhancement/rasters/{w['window_id']}.rgba",
            "file": f"map-enhancement/rasters/{w['window_id']}.rgba",
            "image_w": w["source_w"], "image_h": w["source_h"],
            "bytes": len(data), "crc32": f"{zlib.crc32(data) & 0xffffffff:08x}",
            "sha256": xl.sha256_bytes(data),
            "license": "user-designated xc2-local; upstream xenoblade2.cn terms apply (not SPDX)",
            "provenance": f"xc2-local/{raster_records[w['window_id']]['source_file']} -> Pillow RGBA8 full-size",
            "source": raster_records[w["window_id"]],
        }
    (out / "catalog.bin").write_bytes(catalog)
    point_blob, point_audit = p415points.build(root)
    (out / "point-details.bin").write_bytes(point_blob)
    manifest["point_details"] = {
        "file": "map-enhancement/point-details.bin",
        "format": point_audit["format"],
        "magic": point_audit["magic"],
        "bytes": len(point_blob),
        "sha256": point_audit["sha256"],
        "crc32": point_audit["crc32"],
        "record_count": point_audit["record_count"],
        "item_count": point_audit["item_count"],
        "collect_records": point_audit["collect_records"],
        "collect_materials": point_audit["collect_materials"],
        "chest_records": point_audit["chest_records"],
        "chest_loot_items": point_audit["chest_loot_items"],
        "chest_gold_present": point_audit["chest_gold_present"],
        "chest_needs_present": point_audit["chest_needs_present"],
        "chest_needs_empty_present": point_audit["chest_needs_empty_present"],
        "chest_needs_missing": point_audit["chest_needs_missing"],
        "chest_when_present": point_audit["chest_when_present"],
        "chest_when_empty_present": point_audit["chest_when_empty_present"],
        "chest_when_missing": point_audit["chest_when_missing"],
        "collect_duplicate_chance_entries": point_audit["collect_duplicate_chance_entries"],
        "status_counts": point_audit["status"],
        "source_db_sha256": point_audit["source_db_sha256"],
        "scope": "map popup only: collect materials and chest drops; documentation pages/indexes are unchanged",
    }
    (out / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
                                      encoding="utf-8")
    return {"catalog_bytes": len(catalog), "catalog_sha256": csha, "catalog_crc32": f"{crc:08x}",
            "images": len(images), "manifest": manifest,
            "image_raw_bytes": sum(len(v["rgba"]) for v in images.values()),
            "image_sha256": {k: xl.sha256_bytes(v["rgba"]) for k, v in images.items()},
            "point_details": manifest["point_details"],
            "point_details_audit": point_audit}


def stage_all(root: Path, spec_path: Path, ds: Path) -> dict:
    return {"maps": stage_maps(root, spec_path, ds), "local": stage_local(root, ds)}


if __name__ == "__main__":
    import argparse

    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=str(Path(__file__).resolve().parents[3] / "xc2-local"))
    ap.add_argument("--spec", default=str(HERE.parent / "spec/map-windows.json"))
    ap.add_argument("--into", required=True)
    args = ap.parse_args()
    result = stage_all(Path(args.source).resolve(), Path(args.spec).resolve(), Path(args.into).resolve())
    print(json.dumps({k: ({kk: vv for kk, vv in v.items() if kk not in ("manifest",)}
                          if isinstance(v, dict) else v) for k, v in result.items()},
                     ensure_ascii=False, indent=2, default=str))

#!/usr/bin/env python3
"""P4 map-enhancement resource catalog builder.

The release candidate ships the ninety-window catalog and manifest, but no image bytes: the
real artwork has not been authored/provided under a redistributable license.  This tool can
also build a TEST-ONLY synthetic pack (solid generated colours) outside the release tree so
host-sim can prove raster loading, fallback and projection.  Synthetic pixels are never
staged into the published candidate.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path

MAGIC = b"X2P4MAP1"
VERSION = 1
HEADER_SIZE = 32
REC_SIZE = 192
WINDOW_COUNT = 90
IMAGE_FLAG_PRESENT = 1


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _pad(s: str, n: int) -> bytes:
    b = s.encode("ascii")
    if not b or len(b) >= n or b"\0" in b:
        raise ValueError(f"invalid fixed string {s!r} for {n} bytes")
    return b + b"\0" * (n - len(b))


def load_spec(path: Path) -> dict:
    spec = json.loads(Path(path).read_text(encoding="utf-8"))
    if spec.get("schema") != "xc2-duo/p4-map-windows@1":
        raise ValueError("bad map-window spec schema")
    wins = spec.get("windows", [])
    if len(wins) != WINDOW_COUNT:
        raise ValueError(f"need exactly {WINDOW_COUNT} windows")
    prefix = ["f01", "f03", "f05", "f06", "f07", "f08", "c03", "g02", "g05",
              "t11", "t12", "t82", "t83", "t84", "t85", "t86", "t87", "t88", "t89"]
    if [w["window_id"] for w in wins[:len(prefix)]] != prefix:
        raise ValueError(f"first {len(prefix)} window ids must be {prefix}")
    if any(not w["window_id"].startswith("b") for w in wins[len(prefix):]):
        raise ValueError("new base windows must use bNN window ids after the retained 19")
    if len({w["window_id"] for w in wins}) != len(wins):
        raise ValueError("duplicate window_id")
    if len({w["map_id"] for w in wins}) != len(wins):
        raise ValueError("duplicate map_id")
    if len({(w["raw_map_id"], w["floor_group"], w["floor_index"]) for w in wins}) != len(wins):
        raise ValueError("duplicate raw-map/floor selection")
    return spec


def _record(w: dict, img: dict | None) -> bytes:
    b = w["world_bounds"]
    e = w["verified_envelope"]
    if img is None:
        iw = ih = ibytes = icrc = flags = roi_x = roi_y = roi_w = roi_h = 0
        roi_x = roi_y = 0.0
        roi_w, roi_h = float(w["source_w"]), float(w["source_h"])
    else:
        iw, ih = img["w"], img["h"]
        data = img["rgba"]
        if iw <= 0 or ih <= 0 or iw > 2048 or ih > 2048 or iw * ih > 1100 * 1200:
            raise ValueError("image dimensions outside P4 bounds")
        if len(data) != iw * ih * 4:
            raise ValueError("image byte size mismatch")
        ibytes, icrc, flags = len(data), zlib.crc32(data) & 0xFFFFFFFF, IMAGE_FLAG_PRESENT
        roi_x, roi_y, roi_w, roi_h = map(float, img["roi"])
        if roi_w <= 0 or roi_h <= 0 or roi_x < 0 or roi_y < 0 or \
                roi_x + roi_w > w["source_w"] + 1e-3 or roi_y + roi_h > w["source_h"] + 1e-3:
            raise ValueError("invalid ROI")
    fixed = struct.pack("<8s32sHHHHHHHH", _pad(w["window_id"], 8), _pad(w["map_id"], 32),
                        int(w["raw_map_id"]), int(w["floor_index"]), int(w["floor_count"]),
                        int(w["ui_map_index"]), int(w["source_w"]), int(w["source_h"]), iw, ih)
    floats = struct.pack("<14f", roi_x, roi_y, roi_w, roi_h,
                         b[0], b[1], b[2], b[3], e[0], e[1], e[2], e[3], e[4], e[5])
    rest = struct.pack("<IIII", ibytes, icrc, flags, 0)
    rec = fixed + floats + rest + _pad(w["floor_group"], 32) + b"\0" * 32
    assert len(rec) == REC_SIZE, len(rec)
    return rec


def build_catalog(spec: dict, images: dict[str, dict] | None = None) -> tuple[bytes, int, str]:
    images = images or {}
    records = [_record(w, images.get(w["window_id"])) for w in spec["windows"]]
    body = b"".join(records)
    total = HEADER_SIZE + len(body)
    crc = zlib.crc32(body) & 0xFFFFFFFF
    header = struct.pack("<8sIIIIII", MAGIC, VERSION, REC_SIZE, len(records), total, crc, 0)
    assert len(header) == HEADER_SIZE
    return header + body, crc, sha(header + body)


def manifest_for(spec: dict, catalog: bytes, crc: int, csha: str,
                 synthetic: bool = False) -> dict:
    wins = []
    for idx, w in enumerate(spec["windows"]):
        b = w["world_bounds"]
        e = w["verified_envelope"]
        in_release = not synthetic
        entry = {
            "index": idx,
            "window_id": w["window_id"],
            "map_id": w["map_id"],
            "raw_map_id": w["raw_map_id"],
            "floor_group": w["floor_group"],
            "floor_index": w["floor_index"],
            "floor_count": w["floor_count"],
            "ui_map_index": w["ui_map_index"],
            "source_w": w["source_w"],
            "source_h": w["source_h"],
            "map_points": w["map_points"],
            "orientation": "x-right-z-down",
            "world_bounds": {"lower_x": b[0], "upper_x": b[1], "lower_z": b[2], "upper_z": b[3]},
            "verified_envelope": {"min_x": e[0], "max_x": e[1], "min_y": e[2],
                                  "max_y": e[3], "min_z": e[4], "max_z": e[5]},
            "projection": {"roi_source_px": [0, 0, w["source_w"], w["source_h"]],
                           "x_right": True, "z_down": True},
            "raster": {"required": True, "present": False, "expected_file": None,
                       "image_w": 0, "image_h": 0, "bytes": 0, "crc32": None,
                       "sha256": None, "license": None, "provenance": None},
        }
        if synthetic:
            # Test helper writes the generated files; dimensions are fixed there.
            entry["raster"].update({"present": True, "license": "test-only-synthetic-generated",
                                    "provenance": "tools/p4_map_pack.py --synthetic-into"})
        else:
            entry["raster"]["expected_file"] = f"map-enhancement/rasters/{w['window_id']}.rgba"
        wins.append(entry)
    if synthetic:
        return {"schema": "xc2-duo/p4-map-enhancement-manifest@1",
                "identity": {"candidate_version": spec["candidate_version"],
                             "title_id": spec["title_id"], "build_prefix": spec["build_prefix"]},
                "runtime_catalog": {"file": "map-enhancement/catalog.bin", "bytes": len(catalog),
                                    "sha256": csha, "crc32": f"{crc:08x}",
                                    "record_size": REC_SIZE, "count": WINDOW_COUNT},
                "resource_state": "test-only-synthetic",
                "release_usable": False,
                "synthetic": True,
                "warning": "TEST ONLY. Generated solid-colour rasters; never package or publish.",
                "windows": wins}
    return {"schema": "xc2-duo/p4-map-enhancement-manifest@1",
            "identity": {"candidate_version": spec["candidate_version"],
                         "title_id": spec["title_id"], "build_prefix": spec["build_prefix"]},
            "runtime_catalog": {"file": "map-enhancement/catalog.bin", "bytes": len(catalog),
                                "sha256": csha, "crc32": f"{crc:08x}",
                                "record_size": REC_SIZE, "count": WINDOW_COUNT},
            "format": {
                "raster": "straight-alpha RGBA8; row-major; top-down; little-endian not applicable to bytes",
                "orientation": "x-right-z-down",
                "roi_units": "source pixels",
                "runtime_paths": "package-local file:map-enhancement/ only",
                "max_image_side": 2048, "max_image_pixels": 1320000,
                "external_urls": "none; no network API is used",
            },
            "resource_state": "awaiting_license_cleared_rasters",
            "release_usable": False,
            "blocker": spec["raster_policy"]["reason"],
            "license_gate": "Every raster must record an explicit SPDX license, original author, "
                            "source provenance and matching SHA-256 before it can be staged.",
            "windows": wins}


def synthetic_images(spec: dict) -> tuple[dict[str, dict], dict]:
    """Return deterministic, original test-only pixels plus their ROI overrides."""
    images = {}
    for idx, w in enumerate(spec["windows"]):
        iw = ih = 96
        d = hashlib.sha256(("xc2duo-p4-synthetic:" + w["window_id"]).encode()).digest()
        rgb = [40 + d[0] % 180, 40 + d[1] % 180, 40 + d[2] % 180]
        # Make each solid colour distinctive and keep alpha fully opaque.
        data = bytes([rgb[0], rgb[1], rgb[2], 255]) * (iw * ih)
        roi = [0.0, 0.0, float(w["source_w"]), float(w["source_h"])]
        if w["window_id"] == "f01":
            roi = [w["source_w"] / 4.0, w["source_h"] / 4.0,
                   w["source_w"] / 2.0, w["source_h"] / 2.0]
        images[w["window_id"]] = {"w": iw, "h": ih, "rgba": data, "roi": roi, "rgb": rgb}
    return images, {}


def write_release(spec_path: Path, into: Path) -> dict:
    spec = load_spec(spec_path)
    catalog, crc, csha = build_catalog(spec)
    manifest = manifest_for(spec, catalog, crc, csha, synthetic=False)
    out = Path(into) / "map-enhancement"
    out.mkdir(parents=True, exist_ok=True)
    (out / "catalog.bin").write_bytes(catalog)
    (out / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
                                       encoding="utf-8")
    return {"catalog_bytes": len(catalog), "catalog_sha256": csha, "catalog_crc32": f"{crc:08x}",
            "manifest": manifest, "images": 0}


def write_synthetic(spec_path: Path, into: Path) -> dict:
    spec = load_spec(spec_path)
    images, _ = synthetic_images(spec)
    catalog, crc, csha = build_catalog(spec, images)
    manifest = manifest_for(spec, catalog, crc, csha, synthetic=True)
    out = Path(into) / "map-enhancement"
    rasters = out / "rasters"
    rasters.mkdir(parents=True, exist_ok=True)
    for w in spec["windows"]:
        img = images[w["window_id"]]
        (rasters / (w["window_id"] + ".rgba")).write_bytes(img["rgba"])
    (out / "catalog.bin").write_bytes(catalog)
    for e in manifest["windows"]:
        w = next(x for x in spec["windows"] if x["window_id"] == e["window_id"])
        img = images[w["window_id"]]
        e["projection"]["roi_source_px"] = img["roi"]
        e["raster"].update({"image_w": img["w"], "image_h": img["h"],
                            "bytes": len(img["rgba"]), "crc32": zlib.crc32(img["rgba"]) & 0xFFFFFFFF,
                            "sha256": sha(img["rgba"]),
                            "file": f"map-enhancement/rasters/{w['window_id']}.rgba",
                            "rgb": img["rgb"]})
    (out / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
                                       encoding="utf-8")
    return {"catalog_bytes": len(catalog), "catalog_sha256": csha, "manifest": manifest,
            "images": images}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec", default=str(Path(__file__).resolve().parents[1] / "spec/map-windows.json"))
    ap.add_argument("--into", required=True, help="dualscreen staging directory")
    ap.add_argument("--synthetic-into", help="TEST ONLY: write generated rasters into this dualscreen dir")
    args = ap.parse_args()
    spec = Path(args.spec)
    if args.synthetic_into:
        result = write_synthetic(spec, Path(args.synthetic_into))
    else:
        result = write_release(spec, Path(args.into))
    print(json.dumps({"catalog_bytes": result["catalog_bytes"],
                      "catalog_sha256": result["catalog_sha256"],
                      "images": result["images"] if isinstance(result["images"], int) else len(result["images"])},
                     ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

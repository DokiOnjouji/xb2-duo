#!/usr/bin/env python3
"""Build the current P4 preview (P4.18 docs Q1/Q3/Q4/Q6 / 1.1.0-map-preview.26) on Windows with Zig (no WSL, no host-sim).

This mirrors tools/build.py staging/packing but replaces the WSL NDK compile step
with the existing diagnostics/compile_zig.ps1 command line.  The package is still
written by the unmodified upstream build_dualscreen_package.py with its fixed ZIP
timestamps, so independent builds can be compared byte-for-byte.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import build as p4build

PLUGINS = Path(__file__).resolve().parents[1]
REPO = PLUGINS.parent
BUILD_ROOT = PLUGINS / "build-release"
OUT = PLUGINS / "out"
UPSTREAM_TOOL = REPO / "upstream-companions" / "tools" / "build_dualscreen_package.py"
DEFAULT_ZIG = Path(
    r"C:\Users\toki\AppData\Local\Temp\dsh-30dhtu\p22-zig\zig-windows-x86_64-0.13.0\zig.exe"
)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def log(message: str, path: Path) -> None:
    print(message)
    with path.open("a", encoding="utf-8") as f:
        f.write(message + "\n")


def clean_previous(build_dir: Path, candidate: str) -> None:
    for name in ("pkg", "raw", "out", "gen"):
        target = build_dir / name
        if target.exists():
            shutil.rmtree(target)
    for name in ("compile.log", "build.json", "repack.json", "build-log.txt", candidate):
        target = build_dir / name
        if target.is_file():
            target.unlink()


def patch_unused_section_names(path: Path, log_path: Path) -> None:
    """Remove stale .debug_*/.symtab/.strtab names left in .shstrtab by Zig objcopy.

    The sections themselves are already removed.  The upstream packer vetoes raw
    occurrences of those strings, so rewrite only the now-unreferenced string-table
    entries with same-length placeholders (no ELF offset changes).
    """
    b = bytearray(path.read_bytes())
    shoff = struct.unpack_from("<Q", b, 40)[0]
    shentsize = struct.unpack_from("<H", b, 58)[0]
    shnum = struct.unpack_from("<H", b, 60)[0]
    shstrndx = struct.unpack_from("<H", b, 62)[0]
    if not shoff or shstrndx == 0 or shstrndx >= shnum:
        raise SystemExit("invalid ELF section table while cleaning .shstrtab")
    shstr_off = struct.unpack_from("<Q", b, shoff + shstrndx * shentsize + 24)[0]
    shstr_size = struct.unpack_from("<Q", b, shoff + shstrndx * shentsize + 32)[0]
    seg = bytes(b[shstr_off:shstr_off + shstr_size])
    # Refuse to mask a still-live section: only stale string-table names may be rewritten.
    for i in range(1, shnum):
        nmoff = struct.unpack_from("<I", b, shoff + i * shentsize)[0]
        end = seg.find(b"\0", nmoff)
        if end < 0:
            end = len(seg)
        nm = seg[nmoff:end]
        if nm.startswith(b".debug_") or nm in (b".symtab", b".strtab"):
            raise SystemExit(f"ELF still has live section {nm!r}; cannot clean shstrtab")
    seg2 = seg.replace(b".debug_", b".zzzzz_").replace(b".symtab", b".zzzzz_").replace(b".strtab", b".zzzzz_")
    if len(seg2) != len(seg):
        raise SystemExit("shstrtab replacement length changed")
    b[shstr_off:shstr_off + shstr_size] = seg2
    data = bytes(b)
    for needle in (b".debug_info", b".debug_str", b".debug_line", b".symtab", b".strtab", b"/home/"):
        if needle in data:
            raise SystemExit(f"module still contains forbidden needle {needle!r}")
    path.write_bytes(data)
    log(f"[strip] cleaned stale .shstrtab names; {len(data)} B", log_path)


def compile_zig(build_dir: Path, zig: Path, target: dict, source: Path, log_path: Path) -> Path:
    src = PLUGINS / "native" / "src"
    gen = build_dir / "gen"
    gen.mkdir(parents=True, exist_ok=True)
    version = json.loads((PLUGINS / "targets.json").read_text(encoding="utf-8"))["version"]
    p4build.make_target_header(target, version, gen / "xc2_target.h")
    out_dir = build_dir / "out" / "android-arm64-v8a"
    out_dir.mkdir(parents=True, exist_ok=True)
    raw_so = out_dir / f"{target['title_id']}.raw.so"
    so = out_dir / f"{target['title_id']}.so"
    names = [
        "xc2_doc.c", "xc2_gfx.c", "xc2_model.c", "xc2_p1.c", "xc2_p23_locator.c",
        "xc2_p23_reader.c", "xc2_p4docs.c", "xc2_p4local.c", "xc2_p4map.c",
        "xc2_p415_popup.c", "xc2_p416_state.c", "xc2_chestmarks.c",
        "xc2_text.c", "xc2_ui.c", "xc2_docs18.c",
    ]
    sources = [src / n for n in names] + [PLUGINS / "follow" / "xc2_follow.c"]
    common = [
        "cc", "-target", "aarch64-linux-android", "-std=c11", "-O2", "-g0",
        "-fno-exceptions", "-fno-rtti", "-fvisibility=hidden",
        "-ffunction-sections", "-fdata-sections", "-fPIC", "-ffreestanding",
        "-fno-stack-protector", "-fno-emulated-tls", "-Wall", "-Wextra",
        "-Wno-unused-parameter",
        "-I", str(PLUGINS / "native" / "abi"),
        "-I", str(src),
        "-I", str(gen),
        "-I", str(PLUGINS / "follow"),
        "-isystem", str(PLUGINS / "native" / "hostshim"),
        "-DP1FONT_PAGE_CACHE_SLOTS=12",
    ]
    link = [
        "-shared", "-nostdlib",
        f"-Wl,--version-script={PLUGINS / 'native' / 'exports.map'}",
        "-Wl,--gc-sections", "-Wl,-z,relro,-z,now", "-Wl,--no-undefined",
        str(REPO / "diagnostics" / "libc-device.so"),
    ]
    cmd = [str(zig)] + common + [str(p) for p in sources] + link + ["-o", str(raw_so)]
    proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    (build_dir / "compile.log").write_text(
        ("$ " + " ".join(cmd) + "\n" + (proc.stdout or "") + (proc.stderr or "")),
        encoding="utf-8",
    )
    if proc.returncode != 0:
        raise SystemExit(f"Zig compile failed ({proc.returncode}); see {build_dir / 'compile.log'}")
    copy_cmd = [str(zig), "objcopy", "--strip-all", str(raw_so), str(so)]
    cproc = subprocess.run(copy_cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if cproc.returncode != 0:
        shutil.copyfile(raw_so, so)
    raw_so.unlink(missing_ok=True)
    if not so.is_file():
        raise SystemExit("Zig compile produced no .so")
    patch_unused_section_names(so, log_path)
    shown = str(so.relative_to(PLUGINS)) if so.is_relative_to(PLUGINS) else str(so)
    log(f"[zig] {shown} {so.stat().st_size} B sha256={sha256_file(so)}", log_path)
    return so


def build(target: dict, cfg: dict, build_dir: Path, zig: Path, source: Path,
          out_dir: Path, publish: bool) -> dict:
    build_dir.mkdir(parents=True, exist_ok=True)
    clean_previous(build_dir, target["candidate"])
    log_path = build_dir / "build-log.txt"
    log(f"=== build_windows.py {' '.join(sys.argv[1:])} ===", log_path)
    data_info = p4build.verify_data(cfg, log_path)
    version = cfg["version"]
    so = compile_zig(build_dir, zig, target, source, log_path)
    stage_root = build_dir / "pkg"
    p4build.stage_package(target, cfg, data_info, source, stage_root=stage_root)
    raw_dir = build_dir / "raw"
    raw_dir.mkdir(parents=True, exist_ok=True)
    packer_cmd = [
        sys.executable, str(UPSTREAM_TOOL),
        "--package", str(stage_root),
        "--output", str(raw_dir),
        "--name", target["package_name"],
        "--version", version,
        "--module", f"android-arm64-v8a={so}",
        "--abi", str(cfg["module_abi"]),
        "--build-id", target["build_prefix"],
        "--min-runtime", str(cfg["min_runtime"]),
    ]
    proc = subprocess.run(packer_cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    log("$ " + " ".join(packer_cmd), log_path)
    if proc.stdout:
        log(proc.stdout.rstrip(), log_path)
    if proc.stderr:
        log(proc.stderr.rstrip(), log_path)
    if proc.returncode != 0:
        raise SystemExit(f"upstream packer failed ({proc.returncode})")
    raw_zip = raw_dir / f"{target['title_id']}.dsmod.zip"
    if not raw_zip.is_file():
        raise SystemExit(f"upstream packer did not write {raw_zip}")
    candidate_local = build_dir / target["candidate"]
    shutil.copyfile(raw_zip, candidate_local)
    lm = json.loads((stage_root / "dualscreen/local-enhancement/manifest.json").read_text(encoding="utf-8"))
    mm = json.loads((stage_root / "dualscreen/map-enhancement/manifest.json").read_text(encoding="utf-8"))
    record = {
        "slug": target["slug"], "title_id": target["title_id"],
        "build_prefix": target["build_prefix"], "version": version,
        "functional_baseline": p4build.WANT_BASELINE,
        "release_status": "local preview verified source; public redistribution terms not asserted",
        "candidate": target["candidate"],
        "candidate_path": str(candidate_local.resolve()).replace("\\", "/"),
        "candidate_bytes": candidate_local.stat().st_size,
        "candidate_sha256": sha256_file(candidate_local),
        "raw_zip_sha256": sha256_file(candidate_local),
        "module_so": (str(so.relative_to(PLUGINS)) if so.is_relative_to(PLUGINS) else str(so)).replace("\\", "/"),
        "module_so_bytes": so.stat().st_size,
        "module_so_sha256": sha256_file(so),
        "host_sim_so_sha256": None,
        "data": data_info,
        "map_enhancement": {
            "catalog": "dualscreen/map-enhancement/catalog.bin",
            "catalog_sha256": (stage_root / "dualscreen/map-enhancement/catalog.bin").exists() and
                              sha256_file(stage_root / "dualscreen/map-enhancement/catalog.bin"),
            "manifest": "dualscreen/map-enhancement/manifest.json",
            "images": sum(1 for w in mm["windows"] if w["raster"].get("present")),
            "image_raw_bytes": sum(w["raster"].get("bytes", 0) for w in mm["windows"]),
            "resource_state": mm["resource_state"],
            "source": str(source),
            "point_details": mm.get("point_details"),
            "manual_chest_marks": {
                "file": "dualscreen/map-enhancement/chest-marks.bin",
                "bytes": (stage_root / "dualscreen/map-enhancement/chest-marks.bin").stat().st_size,
                "sha256": sha256_file(stage_root / "dualscreen/map-enhancement/chest-marks.bin"),
            },
        },
        "local_enhancement": {
            "catalog": "dualscreen/local-enhancement/catalog.bin",
            "catalog_sha256": lm["runtime_catalog"]["sha256"],
            "manifest": "dualscreen/local-enhancement/manifest.json",
            "pages": lm["runtime_catalog"]["count"],
            "images": lm["selection"]["pages_with_image"],
            "text_utf8_bytes": sum(e["text_utf8_bytes"] for e in lm["entries"]),
            "image_raw_bytes": sum((e["image"] or {}).get("runtime_bytes", 0) for e in lm["entries"]),
            "missing_refs": lm["selection"]["missing_media_refs"],
            "doc_index": "dualscreen/local-enhancement/doc-index.bin",
            "doc_index_bytes": lm["browse_index"]["bytes"],
            "doc_index_sha256": lm["browse_index"]["sha256"],
            "doc_index_crc32": lm["browse_index"]["crc32"],
            "visible_docs": lm["browse_index"]["visible_total"],
            "buckets": lm["browse_index"]["bucket_count"],
            "salvage_tables": "dualscreen/local-enhancement/salvage-tables.bin",
            "salvage_tables_bytes": lm["salvage_tables"]["bytes"],
            "salvage_tables_sha256": lm["salvage_tables"]["sha256"],
            "salvage_tables_crc32": lm["salvage_tables"]["crc32"],
            "salvage_entries": lm["salvage_tables"]["entry_count"],
            "salvage_pages": lm["salvage_tables"]["page_count"],
            "salvage_rows": lm["salvage_tables"]["row_count"],
            "total_gallery_images": lm["selection"].get("total_gallery_images"),
            "multi_image_tasks": lm["selection"].get("multi_image_tasks"),
        },
        "host_sim_note": "Not built or run (host-sim prohibited).",
    }
    repack = {
        "candidate": target["candidate"], "candidate_bytes": record["candidate_bytes"],
        "candidate_sha256": record["candidate_sha256"], "module_so_bytes": record["module_so_bytes"],
        "module_so_sha256": record["module_so_sha256"], "source": str(source),
        "version": version, "build_dir": str(build_dir.resolve()).replace("\\", "/"),
        "toolchain": f"Zig Windows native ({zig.name}); no WSL, no host-sim",
    }
    (build_dir / "build.json").write_text(json.dumps(record, ensure_ascii=False, indent=2) + "\n",
                                          encoding="utf-8")
    (build_dir / "repack.json").write_text(json.dumps(repack, ensure_ascii=False, indent=2) + "\n",
                                           encoding="utf-8")
    log(f"[built] {target['slug']}: {candidate_local} ({record['candidate_bytes']} bytes) "
        f"sha256={record['candidate_sha256']}", log_path)
    if publish:
        out_dir.mkdir(parents=True, exist_ok=True)
        published = out_dir / target["candidate"]
        shutil.copyfile(candidate_local, published)
        final_dir = BUILD_ROOT / target["slug"]
        final_dir.mkdir(parents=True, exist_ok=True)
        for name in ("gen", "out", "pkg"):
            src_d = build_dir / name
            dst_d = final_dir / name
            if dst_d.exists():
                shutil.rmtree(dst_d)
            if src_d.is_dir():
                shutil.copytree(src_d, dst_d)
        for name in ("compile.log", "build-log.txt"):
            if (build_dir / name).is_file():
                shutil.copyfile(build_dir / name, final_dir / name)
        final_record = dict(record)
        final_record["candidate_path"] = str(published.resolve()).replace("\\", "/")
        final_record["module_so"] = f"build-release/{target['slug']}/out/android-arm64-v8a/{target['title_id']}.so"
        (final_dir / "build.json").write_text(
            json.dumps(final_record, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        p4build.write_sums(out_dir)
        log(f"[published] {published} sha256={sha256_file(published)}", log_path)
    return record


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", required=True)
    ap.add_argument("--publish", action="store_true",
                    help="copy candidate to plugins-p4/out and mirror artifacts to build-release/XC2JP")
    ap.add_argument("--out", default=str(OUT))
    ap.add_argument("--source", default=str(REPO.parent / "xc2-local"))
    ap.add_argument("--zig", default=os.environ.get("XC2_ZIG", str(DEFAULT_ZIG)))
    args = ap.parse_args()
    cfg = json.loads((PLUGINS / "targets.json").read_text(encoding="utf-8"))
    p4build.validate_config(cfg)
    target = cfg["targets"][0]
    if target["slug"] != "XC2JP":
        raise SystemExit("this P4 builder only supports XC2JP")
    zig = Path(args.zig)
    if not zig.is_file():
        raise SystemExit(f"zig not found: {zig}")
    rec = build(target, cfg, Path(args.build_dir).resolve(), zig, Path(args.source).resolve(),
                Path(args.out).resolve(), args.publish)
    print(json.dumps({"candidate": rec["candidate"], "bytes": rec["candidate_bytes"],
                      "sha256": rec["candidate_sha256"],
                      "module_so_sha256": rec["module_so_sha256"]}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

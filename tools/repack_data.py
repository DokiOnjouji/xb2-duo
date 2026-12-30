#!/usr/bin/env python3
"""Data-only repack of the P4.3 JP candidate (no WSL compile step).

Regenerates the inherited P1 data copy plus map-enhancement and local-enhancement
resources from the user-designated xc2-local source, then runs the upstream
packer against the already-compiled arm64 module.  The arm64 module and the map
raster pipeline are unchanged by the P4.3 blade-classification fix (Python-only);
this script reproduces the data + packaging half deterministically.

Usage:
    python tools/repack_data.py --source <xc2-local> --so <arm64.so> --out <root> [--run]
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
REPO = PLUGINS.parent
sys.path.insert(0, str(HERE))
import p4_source_pack  # noqa: E402

UPSTREAM_TOOL = REPO / "upstream-companions" / "tools" / "build_dualscreen_package.py"
WANT_VERSION = "1.1.0-map-preview.15"
WANT_TITLE = "0100F3400332C000"
WANT_BUILD = "A1B349C65F6EC42D"
WANT_SLUG = "XC2JP"
WANT_NAME = "XC2-Duo P4 Map Preview Companion"
WANT_MANIFEST = "XC2-Duo P4 Map Preview"
WANT_MODULE = "XC2-Duo P4 Map Preview Companion (ABI 1)"
WANT_CANDIDATE = "0100F3400332C000-XC2JP-1.1.0-map-preview.15.dsmod.zip"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def stage(root: Path, source: Path, spec: Path) -> None:
    ds = root / "dualscreen"
    (ds / "data").mkdir(parents=True)
    for src in sorted((PLUGINS / "shared" / "data").rglob("*")):
        if src.is_file():
            rel = src.relative_to(PLUGINS / "shared" / "data")
            dst = ds / "data" / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
    p4_source_pack.stage_all(source, spec, ds)

    resources = json.loads((ds / "local-enhancement" / "manifest.json").read_text(encoding="utf-8"))
    me = json.loads((ds / "map-enhancement" / "manifest.json").read_text(encoding="utf-8"))
    lm = resources
    marker = {
        "format": 1,
        "_note": f"XC2-Duo P4 JP xc2-local resource preview candidate build marker ({WANT_VERSION}); NOT a public release.",
        "region": "JP", "title_id": WANT_TITLE, "build_prefix": WANT_BUILD,
        "game": "Xenoblade Chronicles 2 (JP) 3.0.1 v1048576",
        "data_version": None,
        "map_enhancement_catalog_sha256": me["runtime_catalog"]["sha256"],
        "map_enhancement_resource_state": "xc2-local-verified-preview",
        "local_enhancement_catalog_sha256": lm["runtime_catalog"]["sha256"],
        "local_enhancement_resource_state": "xc2-local-verified-preview",
    }
    (ds / f"{WANT_BUILD}.json").write_text(json.dumps(marker, ensure_ascii=False, indent=1) + "\n",
                                           encoding="utf-8")

    template = (PLUGINS / "shared" / "manifest.template.json").read_text(encoding="utf-8")
    manifest_text = (template.replace("@@TITLE_ID@@", WANT_TITLE)
                     .replace("@@MANIFEST_NAME@@", WANT_MANIFEST)
                     .replace("@@BUILD_PREFIX@@", WANT_BUILD)
                     .replace("@@VERSION@@", WANT_VERSION))
    manifest = json.loads(manifest_text)
    (ds / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=1) + "\n",
                                      encoding="utf-8")

    readme = (PLUGINS / "shared" / "README.txt").read_text(encoding="utf-8")
    readme = (readme.replace("@@REGION@@", "JP").replace("@@VERSION@@", WANT_VERSION)
              .replace("@@TITLE_ID@@", WANT_TITLE).replace("@@BUILD_PREFIX@@", WANT_BUILD))
    (ds / "README.txt").write_text(readme, encoding="utf-8")


def pack(root: Path, so: Path, out_dir: Path) -> Path:
    out_dir.mkdir(parents=True, exist_ok=True)
    cmd = [
        sys.executable, str(UPSTREAM_TOOL),
        "--package", str(root),
        "--output", str(out_dir),
        "--name", WANT_NAME,
        "--version", WANT_VERSION,
        "--module", f"android-arm64-v8a={so}",
        "--abi", "1",
        "--build-id", WANT_BUILD,
        "--min-runtime", "25",
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if proc.stdout:
        print(proc.stdout)
    if proc.stderr:
        print(proc.stderr, file=sys.stderr)
    if proc.returncode != 0:
        raise SystemExit(f"packer failed ({proc.returncode})")
    return out_dir / f"{WANT_TITLE}.dsmod.zip"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=str(REPO.parent / "xc2-local"))
    ap.add_argument("--spec", default=str(PLUGINS / "spec" / "map-windows.json"))
    ap.add_argument("--so", default=str(PLUGINS / "build-release" / WANT_SLUG / "out" /
                                       "android-arm64-v8a" / f"{WANT_TITLE}.so"))
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    source = Path(args.source).resolve()
    spec = Path(args.spec).resolve()
    so = Path(args.so).resolve()
    out = Path(args.out).resolve()
    if out.exists():
        shutil.rmtree(out)
    stage_root = out / "pkg"
    stage_root.mkdir(parents=True)
    stage(stage_root, source, spec)
    raw = pack(stage_root, so, out / "raw")
    candidate = out / WANT_CANDIDATE
    shutil.copyfile(raw, candidate)
    info = {
        "candidate": candidate.name,
        "candidate_bytes": candidate.stat().st_size,
        "candidate_sha256": sha256_file(candidate),
        "module_so_sha256": sha256_file(so),
        "module_so_bytes": so.stat().st_size,
        "source": str(source),
        "version": WANT_VERSION,
    }
    (out / "repack.json").write_text(json.dumps(info, ensure_ascii=False, indent=2) + "\n",
                                     encoding="utf-8")
    print(json.dumps(info, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())

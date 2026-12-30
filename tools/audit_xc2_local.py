#!/usr/bin/env python3
"""Stage-1 audit: real xc2-local map/guide resources, hashes, dimensions and budget."""
from __future__ import annotations

import argparse
import json
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
REPO = PLUGINS.parent
sys.path.insert(0, str(HERE))
import p4_xc2_local as xl  # noqa: E402
from p4_map_pack import load_spec, WINDOW_COUNT, sha  # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=str(REPO.parent / "xc2-local"))
    ap.add_argument("--spec", default=str(PLUGINS / "spec/map-windows.json"))
    ap.add_argument("--outdir", required=True)
    args = ap.parse_args()
    root = Path(args.source).resolve()
    out = Path(args.outdir).resolve()
    out.mkdir(parents=True, exist_ok=True)
    spec = load_spec(Path(args.spec))
    if len(spec["windows"]) != WINDOW_COUNT:
        raise SystemExit("need ninety windows (80 base + 10 DLC3/Torna)")

    maps = []
    map_raw_total = map_z_total = 0
    for w in spec["windows"]:
        rel = f"packed/{w['map_id']}_map_0.png.webp"
        path = root / rel
        if not path.is_file():
            raise SystemExit(f"missing map source: {path}")
        src = path.read_bytes()
        rgba, info = xl.map_rgba(path, w["source_w"], w["source_h"])
        z = zlib.compress(rgba, 9)
        map_raw_total += len(rgba)
        map_z_total += len(z)
        b = w["world_bounds"]
        e = w["verified_envelope"]
        maps.append({
            "window_id": w["window_id"], "map_id": w["map_id"],
            "raw_map_id": w["raw_map_id"], "floor_group": w["floor_group"],
            "floor_index": w["floor_index"], "floor_count": w["floor_count"],
            "ui_map_index": w["ui_map_index"],
            "source_file": rel, "source_bytes": len(src),
            "source_sha256": xl.sha256_bytes(src),
            "format": info["format"], "mode": info["mode"],
            "width": info["size"][0], "height": info["size"][1],
            "frames": info["frames"], "alpha_extrema": info["alpha_extrema"],
            "alpha_bbox": info["alpha_bbox"],
            "source_dimensions_match_catalog": info["size"] == [w["source_w"], w["source_h"]],
            "world_bounds": {"lower_x": b[0], "upper_x": b[1], "lower_z": b[2], "upper_z": b[3]},
            "verified_envelope": {"min_x": e[0], "max_x": e[1], "min_y": e[2],
                                  "max_y": e[3], "min_z": e[4], "max_z": e[5]},
            "projection": {
                "orientation": "x-right-z-down",
                "formula": "sx=(x-lower_x)/(upper_x-lower_x)*source_w; sy=(z-lower_z)/(upper_z-lower_z)*source_h",
                "runtime_roi_source_px": [0, 0, w["source_w"], w["source_h"]],
            },
            "planned_runtime_file": f"map-enhancement/rasters/{w['window_id']}.rgba",
            "planned_runtime_bytes": len(rgba),
            "planned_runtime_sha256": xl.sha256_bytes(rgba),
            "planned_runtime_crc32": f"{zlib.crc32(rgba) & 0xffffffff:08x}",
            "zlib9_estimate_bytes": len(z),
        })

    pages, page_stats = xl.resolve_task_pages(root)
    selected = [p for p in pages if p["chosen_image"]]
    guide_raw_total = guide_z_total = 0
    guide_images = []
    for p in selected:
        ch = p["chosen_image"]
        rgba, layout = xl.fit_rgba(ch["path"], (400, 225))
        z = zlib.compress(rgba, 9)
        guide_raw_total += len(rgba)
        guide_z_total += len(z)
        text = xl.plain_text(p["title"] and pages and next(
            (q["revisions"][0]["content"] for q in xl.load_json(root / "pages.json")
             if int(q["pageid"]) == p["id"]), ""), p["title"])
        guide_images.append({
            "entry_id": p["id"], "entry_title": p["title"],
            "selected_ref": ch["name"], "source_media_file": ch["media_file"],
            "source_media_bytes": ch["source_bytes"], "source_media_sha256": ch["source_sha256"],
            "source_dimensions": [ch["width"], ch["height"]],
            "runtime_file": f"local-enhancement/images/{p['id']}.rgba",
            "runtime_size": [400, 225], "runtime_bytes": len(rgba),
            "runtime_sha256": xl.sha256_bytes(rgba),
            "runtime_crc32": f"{zlib.crc32(rgba) & 0xffffffff:08x}",
            "fit": layout, "zlib9_estimate_bytes": len(z),
            "plain_text_bytes": len(text.encode("utf-8")),
        })
    # One text extraction pass for all 144 pages (not repeated per image).
    raw_pages = xl.load_json(root / "pages.json")
    texts = {int(p["pageid"]): xl.plain_text(p["revisions"][0]["content"], p["title"])
             for p in raw_pages}
    text_raw_total = sum(len(v.encode("utf-8")) for v in texts.values())
    gc = xl.load_json(root / "guide-catalog.json")
    catalog_ids = []
    for k in ("base", "torna"):
        part = gc[k]
        catalog_ids += list(part.get("order", []))
        catalog_ids += [x["id"] for x in part.get("hidden", [])]
        if k == "base":
            catalog_ids += list(part.get("updates", []))
    source_files = [
        ("guide-catalog.json", "local-enhancement/source/guide-catalog.json.txt"),
        ("pages.json", "local-enhancement/source/pages.json.txt"),
    ]
    source_snapshots = []
    for rel, dest in source_files:
        b = (root / rel).read_bytes()
        source_snapshots.append({"source_file": rel, "runtime_file": dest, "bytes": len(b),
                                 "sha256": xl.sha256_bytes(b)})

    baseline_template = PLUGINS / "shared/data/p1index.bin"
    budget = {
        "inherited_formal_zip_bytes": 16132360,
        "inherited_zip_hard_cap_bytes": 24 * 1024 * 1024,
        "raster_compressed_budget_bytes": 8 * 1024 * 1024,
        "map_source_webp_bytes": sum(m["source_bytes"] for m in maps),
        "map_runtime_raw_rgba_bytes": map_raw_total,
        "map_zlib9_estimate_bytes": map_z_total,
        "task_text_plain_utf8_bytes": text_raw_total,
        "selected_task_images": len(guide_images),
        "guide_image_raw_rgba_bytes": guide_raw_total,
        "guide_image_zlib9_estimate_bytes": guide_z_total,
        "source_snapshot_raw_bytes": sum(x["bytes"] for x in source_snapshots),
        "estimated_asset_deflated_bytes": map_z_total + guide_z_total + 180_000,
        "estimated_total_zip_bytes": 16132360 + map_z_total + guide_z_total + 180_000,
        "headroom_to_24_mib_bytes": 24 * 1024 * 1024 - (
            16132360 + map_z_total + guide_z_total + 180_000),
        "note": "zlib-9 estimates before catalogs/ZIP headers; final byte counts are recorded by the build.",
    }
    if budget["estimated_asset_deflated_bytes"] > 8 * 1024 * 1024:
        raise SystemExit("planned resources exceed the 8 MiB asset budget")
    if budget["estimated_total_zip_bytes"] > 24 * 1024 * 1024:
        raise SystemExit("planned resources exceed the 24 MiB ZIP cap")

    missing = []
    for p in pages:
        for r in p["refs"]:
            if not r["available"]:
                missing.append({"entry_id": p["id"], "title": p["title"], "ref": r["name"]})
    audit = {
        "schema": "xc2-duo/p4-xc2-local-resource-audit@1",
        "candidate_version": "1.1.0-map-preview.2",
        "source": {
            "designated_by": "user", "root": str(root),
            "read_only_for_audit": True,
            "upstream_note": "xc2-local/README.md: data from xenoblade2.cn; confirm terms before public redistribution.",
        },
        "coordinate_contract": spec["coordinate_contract"],
        "maps": maps,
        "task_pages": {
            "source_pages_json": {"bytes": (root / "pages.json").stat().st_size,
                                  "sha256": xl.sha256_file(root / "pages.json")},
            "stats": page_stats,
            "all_pages": [{"id": p["id"], "title": p["title"],
                           "plain_text_bytes": len(texts[p["id"]].encode("utf-8")),
                           "refs_total": len(p["refs"]),
                           "refs_available": sum(1 for r in p["refs"] if r["available"]),
                           "selected_image": (p["chosen_image"]["media_file"] if p["chosen_image"] else None)}
                          for p in pages],
            "selected_images": guide_images,
            "missing_refs": missing,
            "fallback": "图片缺失时资料详情继续显示 xc2-local 纯文字；不使用占位图或伪造图片。",
        },
        "guide_catalog": {
            "source": {"bytes": (root / "guide-catalog.json").stat().st_size,
                       "sha256": xl.sha256_file(root / "guide-catalog.json")},
            "base": {"total": gc["base"].get("total"), "visible": gc["base"].get("visible"),
                     "hidden": len(gc["base"].get("hidden", [])),
                     "updates": len(gc["base"].get("updates", []))},
            "torna": {"total": gc["torna"].get("total"), "visible": gc["torna"].get("visible"),
                      "hidden": len(gc["torna"].get("hidden", []))},
            "ids_total": len(catalog_ids), "ids_unique": len(set(catalog_ids)),
            "runtime_use": "source snapshot + manifest audit; P1 guide text remains available as fallback",
        },
        "source_snapshots": source_snapshots,
        "packaging_plan": {
            "independent_root": "plugins-p4",
            "candidate_version": "1.1.0-map-preview.2",
            "candidate_name": "0100F3400332C000-XC2JP-1.1.0-map-preview.2.dsmod.zip",
            "baseline_1_0_0_sha256": "f28e1f9162942ae4f7a0b01783f4717f81011a1ff88cc61a13719dc20ed44bb5",
            "rollback_rc1_sha256": "ddfb70b509e9297831de59ee268ac15bad4837444a198a67f4892d3879b5c79c",
            "maps_copy_decision": "Do NOT copy WebP. Decode at full catalog size into straight-alpha RGBA8; P4 runtime reads only catalog.bin + rasters/<window>.rgba and CRC-checks them.",
            "map_files": "9 RGBA files, full source dimensions, ROI=[0,0,source_w,source_h]",
            "guide_copy_decision": "Copy original guide-catalog.json and pages.json byte-for-byte as .json.txt audit snapshots (the upstream packer requires every *.json to be an object); compile pages.json to one local catalog.bin (plain text for all 144 tasks) and 22 selected images resized to 400x225 RGBA8. Click detail shows local text and, when available, image; missing image uses text-only fallback.",
            "guide_image_selection": "First available referenced media file per task page; 22 pages have one; 78 available media refs total are not all included to respect ZIP budget.",
            "folders": ["map-enhancement/catalog.bin", "map-enhancement/manifest.json",
                        "map-enhancement/rasters/<window_id>.rgba",
                        "local-enhancement/catalog.bin", "local-enhancement/manifest.json",
                        "local-enhancement/images/<entry_id>.rgba",
                        "local-enhancement/source/{guide-catalog.json.txt,pages.json.txt}"],
            "integrity": "catalog header CRC32 + per-raster/guide-image CRC32; SHA-256 and source hash recorded in manifests and verified by package tests",
            "fallback": "map missing/bad => self-drawn schematic + BASEMAP_UNAVAILABLE/no marker; guide image missing/bad => text-only local detail; local catalog missing/bad => P1 text details",
            "budget": budget,
        },
        "generated_unix_ms": None,
    }
    (out / "p4-xc2-local-resource-audit.json").write_text(
        json.dumps(audit, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    md = []
    md += [
        "# P4 资源清单与打包方案（由 audit_xc2_local.py 生成）",
        "",
        f"- 资源源：`{root}`（用户明确指定；只读审计）",
        "- 候选版本：`1.1.0-map-preview.2`，独立目录 `plugins-p4`，不修改 `plugins-p3`。",
        "- 1.0.0 基线 SHA-256：`f28e1f91…44bb5`；rc1 保留 SHA-256：`ddfb70b5…5c79c`。",
        "- 来源说明：xc2-local README 指向 `https://xenoblade2.cn/`；公开转载前仍需确认授权，本轮按用户指定用于本地增强预览验收。",
        "",
        "## 1. 九窗口真实底图",
        "",
        "| 窗口 | 地图号 | raw/楼层 | 源文件（相对 xc2-local） | 字节 | SHA-256（前16） | 格式/模式/尺寸 | RGBA 未压缩 | zlib-9 估算 |",
        "| --- | --- | --- | --- | ---: | --- | --- | ---: | ---: |",
    ]
    for m in maps:
        md.append(
            f"| {m['window_id']} | `{m['map_id']}` | {m['raw_map_id']} / {m['floor_index']} of {m['floor_count']} | "
            f"`{m['source_file']}` | {m['source_bytes']:,} | `{m['source_sha256'][:16]}…` | "
            f"{m['format']} {m['mode']} {m['width']}×{m['height']} | {m['planned_runtime_bytes']:,} | "
            f"{m['zlib9_estimate_bytes']:,} |")
    md += [
        "",
        "九张底图全部解码为直通 alpha RGBA8（行主序、顶到底），不保留 WebP 封装在运行期。"
        "源尺寸均等于 P4 地图目录的 `source_w/source_h`；每窗 ROI 为 `[0,0,source_w,source_h]`，"
        "方向 `x-right-z-down`，投影公式见 JSON `coordinate_contract`。",
        "",
        "## 2. 资料资源与选择策略",
        "",
        f"- `guide-catalog.json`：{(root / 'guide-catalog.json').stat().st_size:,} B，SHA-256 `{(root / 'guide-catalog.json').name}`；"
        f"本体 {audit['guide_catalog']['base']}，伊拉 {audit['guide_catalog']['torna']}；共 {len(catalog_ids)} 个唯一目录 ID。原样作为 `local-enhancement/source/guide-catalog.json.txt` 审计快照。",
        f"- `pages.json`：{(root / 'pages.json').stat().st_size:,} B，144 个任务页；全部转成纯文本，共 {text_raw_total:,} UTF-8 字节。原样作为 `local-enhancement/source/pages.json.txt` 审计快照。",
        f"- 任务页引用：{page_stats['available_files']} 条可用媒体引用、{page_stats['missing_refs']} 条缺失引用（{page_stats['missing_unique_names']} 个唯一名）。"
        f"{page_stats['pages_with_image']} 个任务页至少有一张可用图。",
        f"- 打包选择：每个有图任务页取**第一张可用图**，共 {len(guide_images)} 张，输出 400×225 RGBA8（等比缩放+底色留边，不裁切）；"
        f"原始 {guide_raw_total:,} B，zlib-9 估算 {guide_z_total:,} B。其余可用图暂不打包以控制 24 MiB 上限；缺失引用保留回退。",
        "- 规划整合的资料详情：`local-enhancement/catalog.bin`（144 条本地文字+图片索引）与每页图片；正常详情优先用 xc2-local 文字，图片读 CRC 成功才绘制，否则同页文字回退。",
        "",
        "### 图片文件（选中）",
        "",
        "| 条目 ID | 标题 | 源 media | 源字节 | 运行期 RGBA | CRC32 |",
        "| ---: | --- | --- | ---: | ---: | --- |",
    ]
    for g in guide_images:
        md.append(f"| {g['entry_id']} | {g['entry_title']} | `{g['source_media_file']}` | {g['source_media_bytes']:,} | {g['runtime_bytes']:,} | `{g['runtime_crc32']}` |")
    md += [
        "",
        "## 3. 打包预算",
        "",
        "| 项目 | 字节 |",
        "| --- | ---: |",
        f"| 继承 1.0.0 基线 ZIP | {budget['inherited_formal_zip_bytes']:,} |",
        f"| 九窗口源 WebP 合计（仅审计） | {budget['map_source_webp_bytes']:,} |",
        f"| 九窗口运行期 RGBA 未压缩合计 | {budget['map_runtime_raw_rgba_bytes']:,} |",
        f"| 九窗口 zlib-9 估算合计 | {budget['map_zlib9_estimate_bytes']:,} |",
        f"| 22 张资料图 RGBA 未压缩合计 | {budget['guide_image_raw_rgba_bytes']:,} |",
        f"| 22 张资料图 zlib-9 估算合计 | {budget['guide_image_zlib9_estimate_bytes']:,} |",
        f"| 预计新增压缩资源（含 catalog/来源快照余量） | {budget['estimated_asset_deflated_bytes']:,} |",
        f"| **预计最终 ZIP** | **{budget['estimated_total_zip_bytes']:,}** |",
        f"| 硬上限 | {budget['inherited_zip_hard_cap_bytes']:,}（24 MiB） |",
        f"| 预计余量 | {budget['headroom_to_24_mib_bytes']:,} |",
        "",
        "硬预算：九窗+资料真实栅格压缩后 ≤ 8 MiB；最终 ZIP ≤ 24 MiB。最终实际值由构建报告与包结构检查补记。",
        "",
        "## 4. 独立目录、manifest/catalog 与缺图回退",
        "",
        "- 独立产物目录 `plugins-p4/`，版本 `1.1.0-map-preview.2`；新 ZIP 文件名带 `.2`，不覆盖旧候选或 P3 的 1.0.0 / rc1。",
        "- `map-enhancement/catalog.bin`：9 条窗口记录，声明真实 RGBA 的宽高/字节/CRC；`map-enhancement/manifest.json` 记录源 WebP 与运行期文件 SHA-256、尺寸、世界边界、投影和授权说明。",
        "- `local-enhancement/catalog.bin`：144 条任务记录（ID、标题、纯文本偏移、可选图片尺寸/字节/CRC/SHA-256）；`local-enhancement/manifest.json` 记录每个源引用、缺失引用、转换方式、哈希与计数。",
        "- 地图缺文件/坏 CRC/坏目录：不画玩家点，回退自绘示意图并显示 `BASEMAP_UNAVAILABLE` / 具体状态。",
        "- 资料缺图/坏图：本地详情仍显示文字，并提示“缺图，已回退文字详情”；本地目录整体不可用时继续使用继承 P1 文字详情。",
        "",
        f"缺失资料引用明细（{len(missing)} 条）见 JSON `task_pages.missing_refs`。",
    ]
    (out / "P4_RESOURCE_MANIFEST.md").write_text("\n".join(md) + "\n", encoding="utf-8")
    print(json.dumps({"maps": len(maps), "task_pages": page_stats,
                      "selected_guide_images": len(guide_images),
                      "budget": budget}, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

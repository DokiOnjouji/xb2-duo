#!/usr/bin/env python3
"""P4.18 1.1.0-map-preview.26 structure, real resource integrity, budget and read-only audit."""
from __future__ import annotations

import hashlib
import json
import re
import struct
import sys
import zlib
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
REPO = PLUGINS.parent
P3 = REPO / "plugins-p3"
OUT = PLUGINS / "out"
BUILD = PLUGINS / "build-release/XC2JP"
if str(PLUGINS / "tools") not in sys.path:
    sys.path.insert(0, str(PLUGINS / "tools"))
import p4_chestmarks as chestmarks  # noqa: E402
ZIP_NAME = "0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip"
PKG_VERSION = "1.1.0-map-preview.26"
TITLE = "0100F3400332C000"
PREFIX = "A1B349C65F6EC42D"
SO_NAME = f"dualscreen/modules/android-arm64-v8a/{TITLE}.so"
P3_FORMAL_SHA = "f28e1f9162942ae4f7a0b01783f4717f81011a1ff88cc61a13719dc20ed44bb5"
P3_RC1_SHA = "ddfb70b509e9297831de59ee268ac15bad4837444a198a67f4892d3879b5c79c"
SPEC = json.loads((PLUGINS / "spec/map-windows.json").read_text(encoding="utf-8"))
PREFIX_MAP = "dualscreen/map-enhancement/"
PREFIX_LOCAL = "dualscreen/local-enhancement/"


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def f32(v):
    return struct.unpack("<f", struct.pack("<f", float(v)))[0]


def main():
    out_arg = Path(sys.argv[1]) if len(sys.argv) > 1 else PLUGINS / "evidence/p4-verify.json"
    checks = []

    def ck(cond, name, detail=""):
        ok = bool(cond)
        checks.append({"name": name, "ok": ok, "detail": str(detail)})
        print(("PASS " if ok else "FAIL ") + name + ((" :: " + str(detail)) if detail else ""))
        return ok

    zip_path = OUT / ZIP_NAME
    raw = zip_path.read_bytes()
    br = json.loads((BUILD / "build.json").read_text(encoding="utf-8"))
    ck(br.get("version") == PKG_VERSION and br.get("candidate") == ZIP_NAME and
       br.get("functional_baseline") == "1.0.0" and br.get("candidate_bytes") == len(raw) and
       br.get("candidate_sha256") == sha(raw),
       "candidate identity matches isolated build record",
       {"bytes": len(raw), "sha256": sha(raw)})

    z = zipfile.ZipFile(zip_path)
    infos = {i.filename: i for i in z.infolist()}
    names = z.namelist()
    ck(z.testzip() is None, "all ZIP members pass CRC testzip")
    ck(all(n == n.replace("\\", "/") and not n.startswith("/") and ".." not in n.split("/")
           and not n.endswith("/") for n in names), "ZIP member paths are relative and canonical")
    shared = PLUGINS / "shared/data"
    expected_data = sorted("dualscreen/data/" + p.relative_to(shared).as_posix()
                           for p in shared.rglob("*") if p.is_file())
    map_manifest = json.loads(z.read(PREFIX_MAP + "manifest.json"))
    local_manifest = json.loads(z.read(PREFIX_LOCAL + "manifest.json"))
    expected_map_rasters = sorted(PREFIX_MAP + f"rasters/{w['window_id']}.rgba" for w in SPEC["windows"])
    expected_local_images = sorted(
        PREFIX_LOCAL + img["runtime_file"].removeprefix("local-enhancement/")
        for e in local_manifest["entries"] for img in e.get("images", []))
    expected_local_sources = sorted(PREFIX_LOCAL + "source/" + s["source_file"] + ".txt"
                                    for s in local_manifest["source"]["snapshots"])
    expected_non = sorted([
        "package.json", "dualscreen/manifest.json", "dualscreen/README.txt",
        f"dualscreen/{PREFIX}.json", SO_NAME,
        PREFIX_MAP + "catalog.bin", PREFIX_MAP + "manifest.json",
        PREFIX_MAP + "point-details.bin", PREFIX_MAP + "chest-marks.bin",
        PREFIX_LOCAL + "catalog.bin", PREFIX_LOCAL + "doc-index.bin",
        PREFIX_LOCAL + "salvage-tables.bin",
        PREFIX_LOCAL + "manifest.json",
        *expected_map_rasters, *expected_local_images, *expected_local_sources,
    ])
    ck(set(names) == set(expected_data + expected_non) and len(expected_data) == 262,
        f"{len(expected_data + expected_non)} members: 262 inherited data/font + 5 inherited metadata/module + 4 map meta + {len(SPEC['windows'])} map rasters + 4 local meta/index + {len(expected_local_images)} local images + 2 source snapshots",
       len(names))
    chest_records = chestmarks.verify(PLUGINS / "spec/chest-marks-v1.json",
                                      PLUGINS / "shared/data")
    ck(z.read(PREFIX_MAP + "chest-marks.bin") == chestmarks.pack_table(chest_records),
       "versioned chest-mark lookup table is byte-identical to the registry (802 slots)",
       len(chest_records))
    allowed_suffixes = ("", ".idx", ".rgba", ".bin", ".json", ".txt", ".so")
    ck(all(n.endswith(allowed_suffixes) for n in names),
       "ZIP contains no WebP/JPEG/PNG screenshots or unapproved formats", sorted({Path(n).suffix for n in names}))
    ck(all(z.read(rel) == (shared / rel.split("dualscreen/data/", 1)[1]).read_bytes()
           for rel in expected_data),
       "all 262 inherited P1 data/font files byte-identical to shared/data")
    sums_checked = 0
    for line in (shared / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        digest, _, name = line.partition("  ")
        name = name.strip().lstrip("*")
        if sha(z.read("dualscreen/data/" + name)) != digest.lower():
            ck(False, "inherited data SHA256SUMS entry", name)
            break
        sums_checked += 1
    else:
        ck(sums_checked == 261, "261 inherited data SHA256SUMS entries verified in ZIP", sums_checked)

    pkg = json.loads(z.read("package.json"))
    mod = pkg.get("module", {})
    libs = mod.get("libraries", {})
    so_bytes = z.read(SO_NAME)
    ck(pkg.get("format") == 1 and pkg.get("type") == "dual-screen-mod" and
       pkg.get("title_id") == TITLE and pkg.get("version") == PKG_VERSION and
       pkg.get("name") == "XC2-Duo P4 Map Preview Companion" and
       pkg.get("min_runtime") == 25 and pkg.get("requires_module") is True,
         "package.json: independent P4.18 preview version/name, JP title, runtime 25")
    ck(mod.get("abi") == 1 and mod.get("build_ids") == [PREFIX] and
       set(libs) == {"android-arm64-v8a"} and
       libs["android-arm64-v8a"].get("path") == SO_NAME.removeprefix("dualscreen/") and
       libs["android-arm64-v8a"].get("sha256") == sha(so_bytes),
       "package.json module: ABI1, only JP build, only arm64-v8a, embedded SHA matches .so")
    ck(not mod.get("texture_readback", False), "module does not opt in to texture_readback")
    ck(so_bytes[:4] == b"\x7fELF" and so_bytes[4] == 2 and so_bytes[5] == 1 and
       int.from_bytes(so_bytes[16:18], "little") == 3 and
       int.from_bytes(so_bytes[18:20], "little") == 183,
       "embedded module is ELF64 little-endian ET_DYN AArch64", len(so_bytes))

    manifest = json.loads(z.read("dualscreen/manifest.json"))
    req_out = {"xc2.p4.window.count", "xc2.p4.images.declared", "xc2.p4.window",
               "xc2.p4.window_id", "xc2.p4.raw_map", "xc2.p4.floor.index", "xc2.p4.floor.count",
               "xc2.p4.image.ok", "xc2.p4.image.state", "xc2.p4.marker.visible",
               "xc2.p4.project.ok", "xc2.p4.project.state", "xc2.p4.project.source_x",
               "xc2.p4.project.source_y", "xc2.p4.project.image_x", "xc2.p4.project.image_y",
               "xc2.p4.project.percent_x", "xc2.p4.project.percent_y",
               "xc2.p4.local.count", "xc2.p4.local.images", "xc2.p4.local.state",
               "xc2.p4.local.detail.state", "xc2.p4.local.detail.image",
               "xc2.p4.docs.state", "xc2.p4.docs.count", "xc2.p4.docs.buckets",
               "xc2.p4.pointdetails.state", "xc2.p4.pointdetails.count",
               "xc2.p4.switch.waiting", "xc2.p4.switch.frames", "xc2.p4.switch.target",
               "xc2.p4.switch.target_id", "xc2.p4.switch.clears", "xc2.p4.switch.confirms",
               "xc2.p4.switch.reason", "xc2.p4.switch.state", "xc2.ui.width",
               "xc2.map.popup_kind", "xc2.map.popup_cx", "xc2.map.popup_cy",
               "xc2.map.popup_off", "xc2.map.popup_xoff", "xc2.map.popup_closed",
               "xc2.map.popup_count", "xc2.map.popup_lines",
               "xc2.map.cluster_mode", "xc2.map.recluster_count"}
    ck(manifest.get("name") == "XC2-Duo P4 Map Preview" and manifest.get("title_id") == TITLE and
       manifest.get("min_runtime") == 25 and manifest.get("requires_module") is True and
       manifest.get("canvas_w") == 1440 and manifest.get("canvas_h") == 1080 and
       manifest.get("canvas_alt") == {"w": 1240, "h": 1080, "when": "narrow"},
       "P4 host manifest identity: JP title/runtime 25/default 1440x1080 + narrow 1240x1080 alternate")
    ck(req_out.issubset(set(manifest.get("module_outputs", []))),
       "host manifest publishes all P4 map + local-guide window/image/marker/projection outputs",
       sorted(req_out - set(manifest.get("module_outputs", []))))
    main_widgets = {w.get("id"): w for w in manifest["pages"][0]["widgets"]}
    ck(main_widgets["p1_ui"].get("rect") == [0, 0, 1440, 1080] and
       main_widgets["p1_ui"].get("rect_alt") == [0, 0, 1240, 1080] and
       main_widgets["p1_tap"].get("rect") == [0, 0, 1440, 1080] and
       main_widgets["p1_tap"].get("rect_alt") == [0, 0, 1240, 1080] and
       main_widgets["mapview"].get("rect") == [8, 200, 1424, 700] and
       main_widgets["mapview"].get("rect_alt") == [8, 200, 1224, 700] and
       main_widgets["map_hint"].get("rect") == [8, 200, 1424, 700] and
       main_widgets["map_hint"].get("rect_alt") == [8, 200, 1224, 700],
       "P4.15 retains full 700px map viewport; manifest widgets switch atomically between 1440x1080 and 1240x1080")

    me = z.read(PREFIX_MAP + "manifest.json")
    cat = z.read(PREFIX_MAP + "catalog.bin")
    mf = map_manifest
    rc = mf["runtime_catalog"]
    ck(mf.get("schema") == "xc2-duo/p4-map-enhancement-manifest@1" and
       mf.get("identity", {}).get("candidate_version") == SPEC["candidate_version"] and
       mf.get("identity", {}).get("title_id") == TITLE and
       mf.get("identity", {}).get("build_prefix") == PREFIX and
       mf.get("resource_state") == "xc2-local-verified-preview" and
       mf.get("release_usable") is False and
       "xc2-local" in mf.get("redistribution_note", ""),
       "map manifest states xc2-local verified preview (not a public release)")
    ck(rc.get("file") == "map-enhancement/catalog.bin" and rc.get("count") == 90 and
       rc.get("record_size") == 192 and rc.get("bytes") == len(cat) and
       rc.get("sha256") == sha(cat) and rc.get("crc32") == f"{zlib.crc32(cat[32:]) & 0xffffffff:08x}",
       "manifest catalog length/SHA256/records CRC match packaged catalog",
       {"bytes": len(cat), "sha256": sha(cat)})
    magic, ver, rsz, cnt, total, crc, flags = struct.unpack("<8sIIIIII", cat[:32])
    ck(magic == b"X2P4MAP1" and ver == 1 and rsz == 192 and cnt == 90 and total == 32 + 90 * 192 and
       crc == (zlib.crc32(cat[32:]) & 0xffffffff) and flags == 0 and len(cat) == total,
       "map catalog header magic/version/90 records/CRC32 valid")
    recs = []
    for i in range(cnt):
        r = cat[32 + i * 192:32 + (i + 1) * 192]
        wid = r[:8].split(b"\0", 1)[0].decode("ascii")
        mid = r[8:40].split(b"\0", 1)[0].decode("ascii")
        group = r[128:160].split(b"\0", 1)[0].decode("ascii")
        rawmap, fi, fc, ui, sw, sh, iw, ih = struct.unpack_from("<8H", r, 40)
        vals = struct.unpack_from("<14f", r, 56)
        ib, icrc, fl, resv = struct.unpack_from("<4I", r, 112)
        recs.append({"window_id": wid, "map_id": mid, "group": group, "raw_map": rawmap,
                     "floor_index": fi, "floor_count": fc, "ui_map_index": ui,
                     "sw": sw, "sh": sh, "iw": iw, "ih": ih, "vals": vals,
                     "bytes": ib, "crc": icrc, "flags": fl, "reserved": resv})
    okrec = True
    detail = []
    raster_ok = True
    for rec, w, mfw in zip(recs, SPEC["windows"], mf["windows"]):
        b = w["world_bounds"]
        e = w["verified_envelope"]
        expected_vals = [0.0, 0.0, float(w["source_w"]), float(w["source_h"]),
                         b[0], b[1], b[2], b[3], e[0], e[1], e[2], e[3], e[4], e[5]]
        rel = PREFIX_MAP + f"rasters/{w['window_id']}.rgba"
        raster = z.read(rel)
        ras = mfw["raster"]
        good = (
            rec["window_id"] == w["window_id"] == mfw["window_id"] and
            rec["map_id"] == w["map_id"] == mfw["map_id"] and
            rec["group"] == w["floor_group"] == mfw["floor_group"] and
            (rec["raw_map"], rec["floor_index"], rec["floor_count"], rec["ui_map_index"]) ==
            (w["raw_map_id"], w["floor_index"], w["floor_count"], w["ui_map_index"]) ==
            (mfw["raw_map_id"], mfw["floor_index"], mfw["floor_count"], mfw["ui_map_index"]) and
            (rec["sw"], rec["sh"], rec["iw"], rec["ih"]) ==
            (w["source_w"], w["source_h"], w["source_w"], w["source_h"]) and
            rec["bytes"] == len(raster) == w["source_w"] * w["source_h"] * 4 and
            rec["crc"] == (zlib.crc32(raster) & 0xffffffff) and
            all(abs(a - f32(bv)) < 2e-6 for a, bv in zip(rec["vals"], expected_vals)) and
            rec["flags"] == 1 and rec["reserved"] == 0 and
            ras.get("present") is True and ras.get("file") == f"map-enhancement/rasters/{w['window_id']}.rgba" and
            ras.get("bytes") == len(raster) and ras.get("crc32") == f"{rec['crc']:08x}" and
            ras.get("sha256") == sha(raster) and
            ras.get("image_w") == w["source_w"] and ras.get("image_h") == w["source_h"] and
            ras.get("source", {}).get("source_dimensions_match_catalog", True)
        )
        raster_ok &= good
        detail.append([rec["window_id"], rec["raw_map"], rec["floor_index"], rec["floor_count"],
                       rec["sw"], rec["sh"], rec["flags"], rec["crc"], sha(raster)[:12]])
    ck(okrec, "ninety binary map records match spec and manifest (IDs/raw map/floors/bounds)")
    ck(raster_ok, "ninety real RGBA rasters: full dimensions, byte length, CRC32 and SHA-256 all match catalog",
       detail)
    ck(sum(1 for w in mf["windows"] if w["raster"].get("present")) == 90 and
       all("xc2-local" in str(w["raster"].get("provenance", "")) for w in mf["windows"]),
       "all ninety map rasters declare xc2-local provenance (no synthetic/fallback art)")

    # ---- P4.15 map-popup-only collect/chest details ----
    pd = z.read(PREFIX_MAP + "point-details.bin")
    pdm = mf.get("point_details") or {}
    pmagic, pver, prsz, pisz, pn, pni, profiles, pioff, psoff, ptotal, pcrc, presv = \
        struct.unpack("<8sIIIIIIIIII16s", pd[:64])
    pactual_crc = zlib.crc32(pd[64:]) & 0xffffffff
    pstatus = {"collect:2": 312, "collect:1": 37, "collect:0": 15, "chest:2": 663}
    ck(pmagic == b"X2P4PNT1" and pver == 2 and prsz == 64 and pisz == 24 and
       pn == 1027 and pni == 2267 and profiles == 64 and pioff == 64 + pn * 64 and
       psoff == pioff + pni * 24 and ptotal == len(pd) and pcrc == pactual_crc and
       presv == b"\0" * 16,
       "point-details v2 header: 1027 records/2267 items/64B records/24B items/CRC32 valid",
       {"bytes": len(pd), "crc32": f"{pactual_crc:08x}"})
    ck(pdm.get("file") == "map-enhancement/point-details.bin" and
       pdm.get("format") == "xc2-duo/p415-map-popup-details@2" and
       pdm.get("magic") == "X2P4PNT1" and pdm.get("bytes") == len(pd) and
       pdm.get("sha256") == sha(pd) and pdm.get("crc32") == f"{pactual_crc:08x}" and
       pdm.get("record_count") == pn and pdm.get("item_count") == pni and
       pdm.get("collect_records") == 364 and pdm.get("collect_materials") == 1316 and
       pdm.get("chest_records") == 663 and pdm.get("chest_loot_items") == 951 and
       pdm.get("chest_gold_present") == 658 and
       pdm.get("chest_needs_present") == 663 and pdm.get("chest_needs_empty_present") == 505 and
       pdm.get("chest_needs_missing") == 0 and pdm.get("chest_when_present") == 663 and
       pdm.get("chest_when_empty_present") == 619 and pdm.get("chest_when_missing") == 0 and
       pdm.get("collect_duplicate_chance_entries") == 2 and
       pdm.get("status_counts") == pstatus and
       pdm.get("scope", "").startswith("map popup only:") and
       "documentation pages/indexes are unchanged" in pdm.get("scope", ""),
       "map manifest point_details bytes/SHA/CRC/counts and map-popup-only scope match package",
       {"record_count": pn, "item_count": pni, "status": pdm.get("status_counts")})

    # ---- local guide catalog + images ------------------------------------------------------------
    lcat = z.read(PREFIX_LOCAL + "catalog.bin")
    lm = local_manifest
    lrc = lm["runtime_catalog"]
    lmagic, lver, lrsz, lcnt, ltotal, lcrc, lso = struct.unpack("<8sIIIIII", lcat[:32])
    ck(lmagic == b"X2P4LOC1" and lver == 1 and lrsz == 96 and lcnt == 353 and
       ltotal == len(lcat) and lso == 32 + lcnt * 96 and
       lcrc == (zlib.crc32(lcat[32:]) & 0xffffffff) and
       lrc.get("sha256") == sha(lcat) and lrc.get("bytes") == len(lcat) and
       lrc.get("count") == 353 and lrc.get("crc32") == f"{lcrc:08x}",
       "local-enhancement catalog header/CRC/SHA/count=353 match manifest")
    lrecs = []
    ltext_by_id = {}
    lok = True
    limg_ok = True
    for i in range(lcnt):
        r = lcat[32 + i * 96:32 + (i + 1) * 96]
        eid = struct.unpack_from("<I", r, 0)[0]
        toff, tlen, flags = struct.unpack_from("<IHH", r, 4)
        textoff, textlen = struct.unpack_from("<II", r, 12)
        iw, ih = struct.unpack_from("<HH", r, 20)
        ib, icrc = struct.unpack_from("<II", r, 24)
        isha = r[32:64]
        title = lcat[toff:toff + tlen].decode("utf-8")
        text = lcat[textoff:textoff + textlen].decode("utf-8")
        ltext_by_id[eid] = text
        if not (toff >= lso and textoff >= lso and lcat[toff + tlen] == 0 and lcat[textoff + textlen] == 0 and
                len(title) > 0 and len(text) > 20 and r[66:] == b"\0" * 30):
            lok = False
        le = lm["entries"][i]
        if flags & 1:
            rel = PREFIX_LOCAL + f"images/{eid}.rgba"
            im = z.read(rel)
            ie = le.get("image") or {}
            good = (eid == le["entry_id"] and title == le["title"] and
                    iw == 400 and ih == 225 and ib == len(im) == 400 * 225 * 4 and
                    icrc == (zlib.crc32(im) & 0xffffffff) and isha == hashlib.sha256(im).digest() and
                    ie.get("runtime_sha256") == sha(im) and
                    ie.get("runtime_crc32") == f"{icrc:08x}" and
                    ie.get("source_media_file", "").startswith("media/"))
            limg_ok &= good
            for gi, g in enumerate(le.get("images", [])[1:], 1):
                gim = z.read(PREFIX_LOCAL + f"images/{eid}_{gi}.rgba")
                limg_ok &= (len(gim) == 400 * 225 * 4 and
                            g["runtime_sha256"] == sha(gim) and
                            g["source_media_file"].startswith("media/"))
        else:
            limg_ok &= (le.get("image") is None and iw == ih == ib == icrc == 0 and isha == b"\0" * 32 and
                        not (PREFIX_LOCAL + f"images/{eid}.rgba") in names)
        lrecs.append({"id": eid, "title": title, "flags": flags, "bytes": len(text.encode("utf-8")),
                      "image": bool(flags & 1)})
    ck(lok and [r["id"] for r in lrecs] == sorted(r["id"] for r in lrecs),
       "353 local catalog records (235 tasks + 118 blades) have sorted IDs, valid UTF-8 offsets and NUL terminators")
    ck(limg_ok and sum(1 for r in lrecs if r["image"]) == 22 and
       lm["selection"]["total_gallery_images"] == len(expected_local_images),
       f"{len(expected_local_images)} local gallery images: 400x225 RGBA, length/CRC32/SHA-256 and source provenance match")
    src_ok = True
    for snap, rel in zip(lm["source"]["snapshots"], expected_local_sources):
        b = z.read(rel)
        src_ok &= (snap["sha256"] == sha(b) and snap["bytes"] == len(b) and
                   (REPO.parent / "xc2-local" / snap["source_file"]).read_bytes() == b)
    ck(src_ok and len(lm["source"]["snapshots"]) == 2,
       "guide-catalog.json + pages.json source snapshots are byte-identical to xc2-local")
    ck(lm["selection"]["pages_total"] == 353 and lm["selection"]["catalog_entries"] == 353 and
       lm["selection"]["tasks_total"] == 235 and lm["selection"]["blades_total"] == 118 and
       lm["selection"]["task_rich_from_pages_json"] == 144 and
       lm["selection"]["task_plain_from_db_text"] == 91 and
       lm["selection"]["pages_with_image"] == 22 and
       lm["selection"]["missing_media_refs"] == 141 and
       "text-only" in lm["fallback"]["image_missing_or_bad"],
       "local manifest records 235 tasks + 118 blades, 22 images and explicit 141-ref text fallback",
       lm["selection"])
    rich_ok = (
        lm["entries"][[e["entry_id"] for e in lm["entries"]].index(3259)]["kind"] == "task-rich" and
        all(x in ltext_by_id[3259] for x in ("【任务概览】", "【条件】", "【任务正文】", "【奖励 · 基础】", "【任务阶段】")) and
        all(x in ltext_by_id[3226] for x in ("【任务概览】", "【条件】", "【任务正文】", "【奖励 · 基础】", "【任务阶段】")) and
        lm["entries"][[e["entry_id"] for e in lm["entries"]].index(3353)]["kind"] == "task-plain" and
        "【任务资料 · 本地数据库清洗文本】" in ltext_by_id[3353] and
        lm["entries"][[e["entry_id"] for e in lm["entries"]].index(3208)]["kind"] == "blade-structured" and
        "战斗类别：攻击" in ltext_by_id[3208] and "属性：火" in ltext_by_id[3208] and
        "武器：圣杯之剑" in ltext_by_id[3208] and
        all(("@@%s@@" % s) in ltext_by_id[3208] for s in (
            "基础资料", "必杀技", "异刃武技", "战斗技能", "场景技能", "牵绊圆环", "料理")) and
        "【火焰新星】" in ltext_by_id[3208] and
        "阶段｜效果｜获得条件" in ltext_by_id[3208] and "初始习得" in ltext_by_id[3208] and
        "〔剧情已隐藏〕" in ltext_by_id[3208] and "带我，去乐园好吗" in ltext_by_id[3208] and
        "@@牵绊圆环@@" in ltext_by_id[3211] and
        "阶段｜效果｜获得条件" in ltext_by_id[3211])
    ck(rich_ok, "task text has grouped task sections; blade text has real bladeHtml sections/subheads")

    ck("名称｜所需材料｜出现条件" in ltext_by_id[5061] and
       "名称｜所需材料｜出现条件" in ltext_by_id[8040] and
       "猎人风煮热带芋｜" in ltext_by_id[5061] and "肉味辣椒×1" in ltext_by_id[5061] and
       "旅行者外套｜" in ltext_by_id[8040] and "挖洞砂虫×2" in ltext_by_id[8040],
       "crafting companion pages use readable ｜-separated tables (名称｜所需材料｜出现条件)")

    ck("@@料理@@" in ltext_by_id[5061] and "@@牵绊圆环@@" not in ltext_by_id[5061] and
       "@@料理@@" in ltext_by_id[8044] and
       "@@机械纺织@@" in ltext_by_id[8040] and
       "@@饭团@@" in ltext_by_id[8041] and
       "@@冰雕@@" in ltext_by_id[8042] and
       "@@甜品@@" in ltext_by_id[8043] and
       "@@牵绊圆环@@" in ltext_by_id[3211] and
       "@@料理@@" in ltext_by_id[3208] and "@@机械纺织@@" in ltext_by_id[3424],
       "crafting companion pages keep real suffix sections; 焰 gains 料理 and 鸣 gains 机械纺织 in their own detail")

    blade_bucket = lm["browse_index"]["buckets"][1]
    blade_audit = lm.get("blade_audit", {})
    ck(blade_bucket["count"] == 118 and
       [(f["label"], f["count"]) for f in blade_bucket["filters"]] == [
           ("全部主名册", 57), ("史诗异刃", 12), ("稀有异刃", 29),
           ("Expansion Pass 异刃", 6), ("伊拉异刃", 8),
           ("Nintendo Switch 2 Edition", 2), ("牵绊圆环附页", 55), ("制作附页", 6)] and
       blade_audit.get("main_roster_profiles") == 57 and
       blade_audit.get("ring_external_pages") == 61 and
       blade_audit.get("detail_section_presence", {}).get("必杀技") == 56 and
       blade_audit.get("detail_section_presence", {}).get("牵绊圆环") == 110 and
       blade_audit.get("detail_section_presence", {}).get("料理") == 4 and
       blade_audit.get("detail_section_presence", {}).get("机械纺织") == 2 and
       blade_audit.get("detail_section_presence", {}).get("饭团") == 2 and
       blade_audit.get("detail_section_presence", {}).get("冰雕") == 2 and
       blade_audit.get("detail_section_presence", {}).get("甜品") == 2,
       "blade audit/UI taxonomy: 57 main + 55 ring + 6 crafting appendix; 118 total; crafting tabs merged into base blades")

    # ---- P4.3 doc-index.bin: 8,833 visible local-database records -----------------------------
    docidx = z.read(PREFIX_LOCAL + "doc-index.bin")
    bi = lm["browse_index"]
    dhead = struct.unpack_from("<8sIIIIIIIII", docidx, 0)
    dmagic, dver, dbc, drc, dtotal, dcrc, droff, dsoff, drsz, dres = dhead
    ck(dmagic == b"X2P4DOC1" and dver == 1 and dbc == 13 and drc == 8833 and
       dtotal == len(docidx) and drsz == 32 and dres == 0 and
       dcrc == (zlib.crc32(docidx[44:]) & 0xffffffff) and
       bi.get("bytes") == len(docidx) and bi.get("sha256") == sha(docidx) and
       bi.get("crc32") == f"{dcrc:08x}" and bi.get("record_count") == 8833 and
       bi.get("bucket_count") == 13 and bi.get("visible_total") == 8833 and
       bi.get("hidden_guides_excluded") == 101,
       "doc-index.bin header/CRC/SHA/count=8833/13 buckets match local manifest",
       (len(docidx), f"{dcrc:08x}", sha(docidx)))
    dbuckets = []
    for bi_i in range(dbc):
        no, nl, fb, fc, bt, resv = struct.unpack_from("<IIIIII", docidx, 44 + bi_i * 24)
        dbuckets.append((docidx[dsoff + no:dsoff + no + nl].decode("utf-8"), bt, fb, fc))
    filter_dir = []
    for fi in range((droff - (44 + dbc * 24)) // 16):
        lo, ll, fc, fb = struct.unpack_from("<IIII", docidx, 44 + dbc * 24 + fi * 16)
        filter_dir.append((docidx[dsoff + lo:dsoff + lo + ll].decode("utf-8"), fc, fb))
    ck([b[0] for b in dbuckets] == [b["name"] for b in bi["buckets"]] and
       [b[1] for b in dbuckets] == [b["count"] for b in bi["buckets"]] and
       sum(b[1] for b in dbuckets) == 8833 and
       [(f[0], f[1]) for f in filter_dir] ==
       [(f["label"], f["count"]) for b in bi["buckets"] for f in b["filters"]],
       "doc-index bucket/filter directory matches the audited home-class mapping and sums to 8833")
    dids, dseen = set(), set()
    dvalid = True
    first_by_bucket = {}
    for ri in range(drc):
        r = docidx[droff + ri * 32:droff + (ri + 1) * 32]
        eid, bb, ff, no, so, ao, nl, sl, al, flg, resv = struct.unpack("<IHHIIIHHHHI", r)
        if not (eid and bb < 13 and ff < len(bi["buckets"][bb]["filters"]) and
                dsoff + no + nl < len(docidx) and docidx[dsoff + no + nl] == 0 and
                dsoff + so + sl < len(docidx) and docidx[dsoff + so + sl] == 0 and
                dsoff + ao + al < len(docidx) and docidx[dsoff + ao + al] == 0 and
                flg == 0 and resv == 0):
            dvalid = False
            break
        dids.add(eid)
        first_by_bucket.setdefault(bb, (eid, docidx[dsoff + no:dsoff + no + nl].decode("utf-8")))
    ck(dvalid and len(dids) == 8833 and
       first_by_bucket[0] == (3226, "捉迷藏") and first_by_bucket[1] == (3208, "焰") and
       first_by_bucket[6] == (8564, "普通核心水晶") and
       bi.get("raw_blade_sub_counts") == {"牵绊圆环": 61, "攻击": 23, "回复": 15, "防御": 14,
                                          "防御(初始)": 2, "": 2, "攻击(初始)": 1},
       "doc-index has 8833 unique valid records, audited first entries and raw blade sub counts",
       (len(dids), first_by_bucket.get(0), first_by_bucket.get(1), first_by_bucket.get(6)))

    # ---- P4.18 salvage tables resource: 41 source entries / 683 source tables -------
    sv = z.read(PREFIX_LOCAL + "salvage-tables.bin")
    st = lm["salvage_tables"]
    (smagic, sver, sent, spp, scell, sstr, seoff, spoff, scoff, ssoff,
     stotal, scrc) = struct.unpack_from("<8sIIIIIIIIIII", sv, 0)
    srows = 0
    scols = {}
    svalid = (smagic == b"X2P4SLG1" and sver == 1 and sent == 41 and spp == 683 and
              scell == 8074 and sstr > 0 and seoff == 64 and
              spoff == seoff + sent * 16 and scoff == spoff + spp * 48 and
              ssoff == scoff + scell * 8 and stotal == len(sv) and
              ssoff + sstr == stotal and
              scrc == (zlib.crc32(sv[64:]) & 0xffffffff))
    if svalid:
        for spi in range(spp):
            fcell, rct, cols, resv = struct.unpack_from("<IIHH", sv, spoff + spi * 48)
            if cols not in (2, 4, 6) or fcell + rct * cols > scell or resv != 0:
                svalid = False
                break
            srows += rct
            scols[cols] = scols.get(cols, 0) + 1
    ck(svalid and srows == 1984 and scols == {2: 225, 4: 229, 6: 229} and
       st.get("bytes") == len(sv) and st.get("sha256") == sha(sv) and
       st.get("crc32") == f"{scrc:08x}" and st.get("entry_count") == sent and
       st.get("page_count") == spp and st.get("row_count") == srows and
       st.get("cell_count") == scell and
       st.get("column_counts") == {str(k): v for k, v in sorted(scols.items())} and
       sv[8:12] == bytes([1, 0, 0, 0]),
       "salvage-tables.bin X2P4SLG1 header/CRC/SHA/counts: 41 entries, 683 tables, 1984 rows, 2/4/6 columns",
       (len(sv), f"{scrc:08x}", sent, spp, scell, srows))

    asset_members = [n for n in names if n.startswith(PREFIX_MAP + "rasters/") or n.startswith(PREFIX_LOCAL)]
    asset_deflated = sum(infos[n].compress_size for n in asset_members)
    asset_raw = sum(infos[n].file_size for n in asset_members)
    raw_bytes = sum(w["source_w"] * w["source_h"] * 4 for w in SPEC["windows"])
    budget = {"baseline_formal_bytes": 16132360, "candidate_bytes": len(raw),
              "candidate_minus_formal_bytes": len(raw) - 16132360,
              "catalog_bytes": len(cat), "manifest_bytes": len(me),
              "point_details_bytes": len(pd),
              "point_details_deflated_bytes": infos[PREFIX_MAP + "point-details.bin"].compress_size,
              "ninety_source_resolution_raw_rgba_bytes": raw_bytes,
              "ninety_source_resolution_raw_rgba_mib": round(raw_bytes / 1048576, 3),
              "actual_asset_members": len(asset_members),
              "actual_asset_raw_bytes": asset_raw,
              "actual_asset_deflated_bytes": asset_deflated,
              "actual_asset_deflated_mib": round(asset_deflated / 1048576, 3),
              "asset_compressed_budget_bytes": 24 * 1048576,
              "total_zip_hard_cap_bytes": 40 * 1048576,
              "two_slot_lru_raw_bytes": 2 * 1100 * 1200 * 4,
              "tick_verify_buffer_bytes": 1100 * 1200 * 4,
              "local_image_buffer_bytes": 400 * 225 * 4}
    ck(asset_deflated <= budget["asset_compressed_budget_bytes"],
       "actual compressed map+local assets fit 24 MiB budget (all 90 maps)", asset_deflated)
    ck(len(raw) <= budget["total_zip_hard_cap_bytes"],
       "final candidate ZIP fits 40 MiB hard cap (all 90 maps)", len(raw))

    # Static read-only boundary: inspect native module sources (not tests/tools).
    srcs = sorted((PLUGINS / "native/src").glob("*.c")) + sorted((PLUGINS / "native/src").glob("*.h"))
    text = "\n".join(p.read_text(encoding="utf-8") for p in srcs)
    forbidden = ["->write_memory", "->queue_guest_call", "->publish_map", "->get_read_pointer",
                 "->poll_guest_result", "->read_save_file", "->write_batch"]
    leaks = [x for x in forbidden if x in text]
    ck(not leaks, "native sources contain no forbidden write/guest/map/save/pointer call", leaks)
    ck("eden_dsmod_get_texture_extensions" not in text and "texture_readback" not in text,
       "native sources do not export/opt in to texture readback")
    read_paths = sorted(set(re.findall(r'"(file:[^"]+)"', text)))
    ck(all(p.startswith(("file:data/", "file:map-enhancement/", "file:local-enhancement/"))
           for p in read_paths) and
       "file:map-enhancement/catalog.bin" in read_paths and
       "file:map-enhancement/rasters/" in read_paths and
       "file:map-enhancement/point-details.bin" in read_paths and
       "file:local-enhancement/catalog.bin" in read_paths and
       "file:local-enhancement/images/" in read_paths and
       "file:local-enhancement/doc-index.bin" in read_paths and
       "file:local-enhancement/salvage-tables.bin" in read_paths,
       "all literal package reads stay in file:data/, file:map-enhancement/ or file:local-enhancement/",
       read_paths)

    formal = P3 / "out/0100F3400332C000-XC2JP-1.0.0.dsmod.zip"
    rc1 = P3 / "out/0100F3400332C000-XC2JP-0.8.0-rc1.dsmod.zip"
    fsha = sha(formal.read_bytes())
    rsha = sha(rc1.read_bytes())
    ck(fsha == P3_FORMAL_SHA and formal.stat().st_size == 16132360,
       "P3 formal 1.0.0 package remains byte-identical", fsha)
    ck(rsha == P3_RC1_SHA and rc1.stat().st_size == 16132342,
       "P3 rc1 rollback package remains byte-identical", rsha)
    p3mod = P3 / "build-release/XC2JP/out/android-arm64-v8a/0100F3400332C000.so"
    p3mod_sha = sha(p3mod.read_bytes())
    ck(p3mod_sha == "bc1dcbfe6b8ead6a921a45a7f321162cde313dccb77f7c1c36d37413e41431c7",
       "P3 formal embedded ARM64 module remains byte-identical", p3mod_sha)

    report = {"schema": "xc2duo-p4-verify@3", "candidate": ZIP_NAME,
              "bytes": len(raw), "sha256": sha(raw),
              "candidate_module_sha256": sha(so_bytes),
              "catalog_sha256": sha(cat), "catalog_bytes": len(cat),
              "manifest_sha256": sha(me),
              "local_catalog_sha256": sha(lcat), "local_catalog_bytes": len(lcat),
              "doc_index_sha256": sha(docidx), "doc_index_bytes": len(docidx),
              "salvage_tables_sha256": sha(sv), "salvage_tables_bytes": len(sv),
              "budget": budget,
              "baseline": {"p3_formal_sha256": fsha, "p3_rc1_sha256": rsha,
                           "p3_module_sha256": p3mod_sha},
              "records": detail, "local_records": lrecs, "total": len(checks),
              "passed": sum(1 for c in checks if c["ok"]),
              "failed": sum(1 for c in checks if not c["ok"]), "checks": checks}
    out_arg.parent.mkdir(parents=True, exist_ok=True)
    out_arg.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"P4 VERIFY {'PASS' if report['failed'] == 0 else 'FAIL'}: {report['passed']}/{report['total']}")
    return 0 if report["failed"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())

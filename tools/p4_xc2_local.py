#!/usr/bin/env python3
"""Auditable adapter for the user-designated F:\\CodeSpace\\xc2-local resources.

This module never fabricates art.  It reads xc2-local's own packed WebP maps,
allimages metadata, media files and guide database, records source SHA-256s,
and produces deterministic plugin-readable RGBA/catalog data.
"""
from __future__ import annotations

import hashlib
import html
import io
import json
import re
from pathlib import Path


MAP_REF_RE = re.compile(r"\[\[(?:文件|图片|Image|File):([^\]|{}\n]+)", re.I)
THUMB_RE = re.compile(r"\|任务缩略图=([^\n|]+)")
THUMB_NAMED_RE = re.compile(r"^\|任务缩略图\s*=\s*(.*)$", re.M)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load_json(path: Path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def load_allimages(root: Path) -> dict[str, dict]:
    """Mirror fetch-images.cjs: cache/files*.json query.allimages, indexed by normalized name."""
    out: dict[str, dict] = {}
    cache = root / "cache"
    for p in sorted(cache.glob("files-*.json")):
        data = load_json(p)
        for rec in data.get("query", {}).get("allimages", []):
            name = str(rec.get("name", "")).strip().replace(" ", "_").lower()
            if name:
                out[name] = rec
    return out


def media_path(root: Path, rec: dict) -> tuple[Path, str | None]:
    m = re.search(r"[?&]curid=(\d+)", rec.get("descriptionshorturl", ""))
    if not m:
        return root / "__missing_curid__", None
    mime = rec.get("mime", "")
    ext = "jpg" if mime == "image/jpeg" else mime.split("/")[-1]
    if ext not in ("jpg", "png", "webp"):
        return root / "__bad_mime__", None
    return root / "media" / f"{m.group(1)}.{ext}", m.group(1)


def task_page_references(page: dict) -> list[str]:
    content = page["revisions"][0]["content"]
    title = page["title"]
    refs: list[str] = []
    for m in MAP_REF_RE.finditer(content):
        refs.append(m.group(1).strip())
    for m in THUMB_RE.finditer(content):
        refs.append(m.group(1).replace("{{PAGENAME}}", title).strip())
    # Preserve source order while removing exact duplicates.
    seen: set[str] = set()
    return [x for x in refs if x and not (x in seen or seen.add(x))]


def resolve_task_pages(root: Path) -> tuple[list[dict], dict]:
    """Return all 144 task pages with every resolved/missing media reference."""
    pages = load_json(root / "pages.json")
    images = load_allimages(root)
    resolved: list[dict] = []
    missing_counts: dict[str, int] = {}
    for page in pages:
        refs: list[dict] = []
        chosen: dict | None = None
        for name in task_page_references(page):
            rec = images.get(name.strip().replace(" ", "_").lower())
            path, curid = media_path(root, rec) if rec else (None, None)
            available = bool(rec and path and path.is_file()
                             and path.stat().st_size == int(rec.get("size", -1)))
            entry = {
                "name": name, "available": available,
                "media_file": None, "media_curid": curid,
                "source_bytes": None, "source_sha256": None,
                "width": None, "height": None, "mime": None,
            }
            if rec:
                entry.update({"width": rec.get("width"), "height": rec.get("height"),
                              "mime": rec.get("mime")})
            if available:
                data = path.read_bytes()
                entry.update({
                    "media_file": f"media/{path.name}",
                    "source_bytes": len(data),
                    "source_sha256": sha256_bytes(data),
                })
                if chosen is None:
                    chosen = {
                        "name": name, "media_file": f"media/{path.name}",
                        "media_curid": curid, "path": path,
                        "source_bytes": len(data),
                        "source_sha256": entry["source_sha256"],
                        "width": rec.get("width"), "height": rec.get("height"),
                        "mime": rec.get("mime"),
                    }
            else:
                missing_counts[name] = missing_counts.get(name, 0) + 1
            refs.append(entry)
        resolved.append({
            "id": int(page["pageid"]), "title": page["title"],
            "refs": refs, "chosen_image": chosen,
        })
    stats = {"pages": len(pages), "pages_with_image": sum(bool(x["chosen_image"]) for x in resolved),
             "available_files": sum(1 for x in resolved for r in x["refs"] if r["available"]),
             "missing_refs": sum(1 for x in resolved for r in x["refs"] if not r["available"]),
             "missing_unique_names": len(missing_counts)}
    return resolved, stats


def _split_template(s: str) -> list[str]:
    out, cur, depth = [], [], 0
    for ch in s:
        if ch == "[":
            depth += 1
        elif ch == "]":
            depth = max(0, depth - 1)
        if ch == "|" and depth == 0:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(ch)
    out.append("".join(cur).strip())
    return out


def _template_value(name: str, args: list[str]) -> str:
    name_l = name.strip().lower()
    values = [a.split("=", 1)[-1].strip() for a in args if a.strip()]
    if name_l in ("任务流程折叠", "任务步骤折叠"):
        # First two fields are the readable step and its hint; the last is a number.
        keep = [v for v in values if v and not v.isdigit()]
        return "\n".join(keep[:2])
    if "rewardrow" in name_l:
        return "、".join(v for v in values if v)
    if name_l in ("ruby", "lang", "color", "nowrap"):
        return values[0] if values else ""
    if name_l == "pagename":
        return ""
    # Infobox parameters are joined as readable "key=value" pairs; avoid template
    # machinery leaking into the local text.
    return "；".join(v for v in values if v)


def _expand_templates(text: str) -> str:
    pat = re.compile(r"\{\{([^{}]*)\}\}")
    for _ in range(40):
        new = pat.sub(lambda m: _template_value(
            _split_template(m.group(1))[0], _split_template(m.group(1))[1:]), text)
        if new == text:
            break
        text = new
    return text


def plain_text(wikitext: str, title: str) -> str:
    """Best-effort readable text of a local wiki page; never changes source bytes."""
    s = wikitext.replace("{{PAGENAME}}", title)
    s = _expand_templates(s)
    # File/category links contribute no readable body text.
    s = re.sub(r"\[\[(?:文件|图片|Image|File|分类|Category):[^\[\]]*\]\]", "", s, flags=re.I)
    s = re.sub(r"\[\[[^\]|]+\|([^\[\]]+)\]\]", lambda m: m.group(1), s)
    s = re.sub(r"\[\[([^\[\]]+)\]\]", lambda m: m.group(1).split(":", 1)[-1], s)
    s = re.sub(r"\[https?://[^\s\]]+\s*([^\]]*)\]", lambda m: m.group(1), s)
    s = re.sub(r"\[https?://[^\]]+\]", "", s)
    s = re.sub(r"(?im)^\s*==+\s*(.*?)\s*==+\s*$", lambda m: "【" + m.group(1).strip() + "】", s)
    s = re.sub(r"(?i)<br\s*/?>", "\n", s)
    s = re.sub(r"(?i)<li\b[^>]*>", "\n• ", s)
    s = re.sub(r"(?i)</?(?:p|div|ol|ul|li|table|tr|td|th|h[1-6]|dl|dt|dd)\b[^>]*>", "\n", s)
    s = re.sub(r"<[^>]+>", "", s)
    s = html.unescape(s)
    s = s.replace("'''", "").replace("''", "")
    s = re.sub(r"__[A-Z]+__", "", s)
    lines: list[str] = []
    for line in s.splitlines():
        line = re.sub(r"[ \t\u3000]+", " ", line).strip().rstrip("·").strip()
        if not line:
            if lines and lines[-1] != "":
                lines.append("")
        else:
            lines.append(line)
    while lines and lines[-1] == "":
        lines.pop()
    return "\n".join(lines).strip()


def fit_rgba(path: Path, size: tuple[int, int]) -> tuple[bytes, dict]:
    """Deterministically fit a source image into a fixed RGBA canvas (no crop)."""
    from PIL import Image

    src = Image.open(path)
    src.load()
    source_format, source_mode = src.format, src.mode
    source_size = src.size
    im = src.convert("RGBA")
    sw, sh = im.size
    tw, th = size
    scale = min(tw / sw, th / sh)
    nw, nh = max(1, round(sw * scale)), max(1, round(sh * scale))
    resized = im.resize((nw, nh), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (tw, th), (8, 20, 38, 255))
    canvas.alpha_composite(resized, ((tw - nw) // 2, (th - nh) // 2))
    return canvas.tobytes(), {
        "source_format": source_format, "source_mode": source_mode,
        "source_size": list(source_size), "resized_size": [nw, nh],
        "canvas_size": [tw, th], "offset": [(tw - nw) // 2, (th - nh) // 2],
    }


def map_rgba(path: Path, source_w: int, source_h: int) -> tuple[bytes, dict]:
    """Decode the packed WebP to straight alpha RGBA8 at its full catalog dimensions."""
    from PIL import Image

    im = Image.open(path)
    im.load()
    info = {"format": im.format, "mode": im.mode, "size": list(im.size), "frames": getattr(im, "n_frames", 1)}
    if im.size != (source_w, source_h):
        raise ValueError(f"map source size {im.size} != catalog {(source_w, source_h)}")
    rgba = im.convert("RGBA")
    alpha = rgba.getchannel("A")
    info["alpha_extrema"] = list(alpha.getextrema())
    info["alpha_bbox"] = list(alpha.getbbox()) if alpha.getbbox() else None
    data = rgba.tobytes()
    if len(data) != source_w * source_h * 4:
        raise ValueError("map RGBA size mismatch")
    return data, info

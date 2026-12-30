#!/usr/bin/env python3
"""Turn xc2-local task flow markup into grouped, numbered steps.

The source pages use a handful of layouts:

* ``== 任务流程 ==`` / ``== 任务步骤 ==`` with an ``<ol>`` list;
* ``{{任务流程折叠|step|hint|n}}`` inside an outer ``<li>`` (the hint may
  itself contain a nested ``<ol>``/``<ul>``);
* a small number of follow-up headings with wiki ``#`` lists or prose.

The old plain-text path matched every ``•`` after the first flow heading to
the end of the page, so follow-up guide sections and nested lists became
top-level steps.  This module keeps the real hierarchy: a group per source
heading, numbered top-level steps, numbered child steps, and ``–`` notes.
It reads only the page content; no task text is invented.
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field
from html.parser import HTMLParser
from typing import Union

import p4_xc2_local as xl


HEADING_RE = re.compile(r"^(={2,})\s*(.*?)\s*\1\s*$")
WIKI_LIST_RE = re.compile(r"^\s*([#*]+)\s+(.*)$")
FOLD_NAMES = {"任务流程折叠", "任务步骤折叠"}
FLOW_MARKERS = ("任务流程", "任务步骤")


@dataclass
class _List:
    ordered: bool
    items: list["_Item"] = field(default_factory=list)


@dataclass
class _Item:
    parts: list[Union[str, _List]] = field(default_factory=list)

    def add_text(self, text: str) -> None:
        if not text:
            return
        if self.parts and isinstance(self.parts[-1], str):
            self.parts[-1] += text
        else:
            self.parts.append(text)


def _split_top(text: str, sep: str) -> list[str]:
    """Split on ``sep`` outside ``[[...]]`` and ``{{...}}`` nesting."""
    out: list[str] = []
    cur: list[str] = []
    brackets = 0
    braces = 0
    i = 0
    while i < len(text):
        if text.startswith("{{", i):
            braces += 1
            cur.append("{{")
            i += 2
            continue
        if text.startswith("}}", i):
            braces = max(0, braces - 1)
            cur.append("}}")
            i += 2
            continue
        ch = text[i]
        if ch == "[":
            brackets += 1
        elif ch == "]":
            brackets = max(0, brackets - 1)
        if ch == sep and brackets == 0 and braces == 0:
            out.append("".join(cur))
            cur = []
        else:
            cur.append(ch)
        i += 1
    out.append("".join(cur))
    return out


def _template_end(text: str, start: int) -> int:
    """Return the index of the closing ``}}`` for the template at ``start``."""
    depth = 0
    i = start
    while i < len(text) - 1:
        if text.startswith("{{", i):
            depth += 1
            i += 2
        elif text.startswith("}}", i):
            depth -= 1
            if depth == 0:
                return i
            i += 2
        else:
            i += 1
    return -1


def _replace_folds(text: str) -> str:
    """Expand flow-fold templates to plain + nested-list markup.

    The implementation deliberately leaves unrelated templates untouched for
    the existing ``plain_text`` adapter, which knows how to read them.
    """
    out: list[str] = []
    i = 0
    while i < len(text):
        j = text.find("{{", i)
        if j < 0:
            out.append(text[i:])
            break
        out.append(text[i:j])
        k = _template_end(text, j)
        if k < 0:
            out.append(text[j:])
            break
        body = text[j + 2:k]
        parts = _split_top(body, "|")
        name = parts[0].strip()
        if name in FOLD_NAMES:
            vals: list[str] = []
            for arg in parts[1:]:
                arg = arg.strip()
                if not arg or arg.isdigit():
                    continue
                if "=" in arg:
                    arg = arg.split("=", 1)[-1].strip()
                vals.append(arg)
            main = vals[0] if vals else ""
            hint = vals[1] if len(vals) > 1 else ""
            block = _replace_folds(main) if main else ""
            if hint:
                block += ("<br>" if block else "") + _replace_folds(hint)
            out.append(block)
        else:
            out.append(text[j:k + 2])
        i = k + 2
    return "".join(out)


class _ListParser(HTMLParser):
    """Build a small list tree while ignoring non-list HTML tags."""

    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.root = _Item()
        self.frames: list[dict] = []

    def _top_item(self) -> _Item | None:
        if not self.frames:
            return self.root
        return self.frames[-1]["current"]

    def _add_text(self, text: str) -> None:
        target = self._top_item()
        if target is not None:
            target.add_text(text)

    def handle_starttag(self, tag: str, attrs) -> None:
        tag = tag.lower()
        if tag in ("ol", "ul"):
            target = self._top_item()
            if target is None:
                # A stray nested list after a closed item; ignore it instead of
                # attaching its steps to the document root.
                self.frames.append({"tag": tag, "list": _List(tag == "ol"), "current": None,
                                    "discard": True})
                return
            node = _List(tag == "ol")
            target.parts.append(node)
            self.frames.append({"tag": tag, "list": node, "current": None, "discard": False})
        elif tag == "li":
            if not self.frames or self.frames[-1].get("discard"):
                return
            frame = self.frames[-1]
            if frame["current"] is not None:
                frame["current"] = None
            item = _Item()
            frame["list"].items.append(item)
            frame["current"] = item
        elif tag == "br":
            self._add_text("\n")

    def handle_startendtag(self, tag: str, attrs) -> None:
        if tag.lower() == "br":
            self._add_text("\n")
        else:
            self.handle_starttag(tag, attrs)

    def _close_li(self) -> None:
        while self.frames:
            frame = self.frames[-1]
            if frame.get("discard") or not frame["list"].items:
                self.frames.pop()
                continue
            if frame["current"] is not None:
                frame["current"] = None
                return
            self.frames.pop()

    def handle_endtag(self, tag: str) -> None:
        tag = tag.lower()
        if tag == "li":
            self._close_li()
        elif tag in ("ol", "ul"):
            for idx in range(len(self.frames) - 1, -1, -1):
                if self.frames[idx]["tag"] == tag:
                    del self.frames[idx:]
                    return

    def handle_data(self, data: str) -> None:
        self._add_text(data)


def _clean_lines(raw: str, title: str) -> list[str]:
    cleaned = xl.plain_text(raw, title)
    return [line.strip() for line in cleaned.splitlines() if line.strip()]


def _wiki_blocks(text: str, title: str) -> list[tuple[str, object]]:
    """Split raw wiki text into prose blocks and single-level #/* list blocks."""
    blocks: list[tuple[str, object]] = []
    prose: list[str] = []
    i = 0
    lines = text.splitlines()

    def flush_prose() -> None:
        if not prose:
            return
        cleaned = _clean_lines("\n".join(prose), title)
        if cleaned:
            blocks.append(("text", cleaned))
        prose.clear()

    while i < len(lines):
        m = WIKI_LIST_RE.match(lines[i])
        if not m:
            prose.append(lines[i])
            i += 1
            continue
        flush_prose()
        ordered = m.group(1).startswith("#")
        node = _List(ordered)
        while i < len(lines):
            m2 = WIKI_LIST_RE.match(lines[i])
            if not m2:
                break
            item = _Item()
            item.add_text(m2.group(2).strip())
            node.items.append(item)
            i += 1
        blocks.append(("list", node))
    flush_prose()
    return blocks


def _body_blocks(body: str, title: str) -> list[tuple[str, object]]:
    prepared = _replace_folds(body)
    if re.search(r"<(?:ol|ul|li)\b", prepared, re.I):
        parser = _ListParser()
        parser.feed(prepared)
        parser.close()
        blocks: list[tuple[str, object]] = []
        for part in parser.root.parts:
            if isinstance(part, str):
                blocks.extend(_wiki_blocks(part, title))
            else:
                blocks.append(("list", part))
        return blocks
    return _wiki_blocks(prepared, title)


def _emit_item(lines: list[str], item: _Item, title: str, number: str, path: tuple[int, ...]) -> None:
    first_text = True
    emitted_any = False
    for part in item.parts:
        if isinstance(part, str):
            for line in _clean_lines(part, title):
                if first_text:
                    prefix = (number + " ") if number else "• "
                    lines.append(prefix + line)
                    first_text = False
                    emitted_any = True
                else:
                    lines.append("– " + line)
                    emitted_any = True
        else:
            _emit_list(lines, part, title, path=path, next_number=1)
            emitted_any = True
    if not emitted_any:
        lines.append(((number + " ") if number else "• ") + "（未标注步骤说明）")


def _emit_list(lines: list[str], node: _List, title: str,
               path: tuple[int, ...] = (), next_number: int = 1) -> int:
    for idx, item in enumerate(node.items, 1):
        if node.ordered:
            if path:
                number = ".".join(str(x) for x in path + (idx,))
                child_path = path + (idx,)
            else:
                number = str(next_number + idx - 1) + "."
                child_path = (next_number + idx - 1,)
        else:
            number = ""
            child_path = path + (idx,)
        _emit_item(lines, item, title, number, child_path)
    return len(node.items) if node.ordered and not path else 0


def _heading_text(raw: str, title: str) -> str:
    cleaned = _clean_lines(raw, title)
    return " ".join(cleaned) if cleaned else raw.strip()


def _sections(content: str) -> list[tuple[str, str]]:
    out: list[tuple[str, str]] = []
    heading: str | None = None
    body: list[str] = []
    for line in content.splitlines():
        m = HEADING_RE.match(line)
        if m:
            if heading is not None:
                out.append((heading, "\n".join(body)))
            heading = m.group(2).strip()
            body = []
        elif heading is not None:
            body.append(line)
    if heading is not None:
        out.append((heading, "\n".join(body)))
    return out


def task_stage_lines(wikitext: str, title: str) -> list[str]:
    """Return grouped task-flow lines, or [] when the page has no flow section."""
    sections = _sections(wikitext)
    flow_at = None
    for idx, (heading, _body) in enumerate(sections):
        if any(marker in heading for marker in FLOW_MARKERS):
            flow_at = idx
            break
    if flow_at is None:
        return []

    groups: list[tuple[str, str]] = []
    for idx in range(flow_at, len(sections)):
        heading, body = sections[idx]
        prefix = "流程分组：" if idx == flow_at else "补充分组："
        groups.append((prefix + _heading_text(heading, title), body))

    lines: list[str] = []
    for label, body in groups:
        lines.append(label)
        next_number = 1
        for kind, value in _body_blocks(body, title):
            if kind == "text":
                lines.extend(value)  # type: ignore[arg-type]
            else:
                used = _emit_list(lines, value, title, next_number=next_number)  # type: ignore[arg-type]
                next_number += used
    return lines

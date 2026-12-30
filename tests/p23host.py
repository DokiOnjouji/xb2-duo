#!/usr/bin/env python3
"""ctypes host-simulation helpers for the P2.3 module (runs inside WSL python3).

P23Host extends the inherited SimHost with a tiny synthetic guest-memory image matching the
P2.2 read-only profile (offsets from plugins-p22/native/xc2_p22_probe.c). The fixture values
are test inputs, not extra measurements. It also answers the module's
@view_zoom/@view_pan_x/@view_pan_y:mapview reads and, like the real host's DefaultView, snaps
the view to the module-published home whenever xc2.map.rst changes. This is a simulation of the
documented runtime-25 behaviour (mod_view_default.h), not an Android device.
"""
from __future__ import annotations

import ctypes as C
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import host_sim
from host_sim import IS_MAPPED, READ_MEMORY, ModuleWrapper, MockHost

W, H = 792, 830

# Mirror of native/src/xc2_app.h shared map transform (map picture pixels 1584x1660).
XC2_MAP_IMG_W, XC2_MAP_IMG_H = 1584, 1660
MAP_BX, MAP_BY, MAP_BW, MAP_BH = 44, 44, 1496, 1572


def map_content_rect(map_w, map_h):
    """Same contain-fit arithmetic as map_content_rect() in xc2_app.h."""
    mw = map_w if map_w > 0 else 1
    mh = map_h if map_h > 0 else 1
    if MAP_BW * mh <= MAP_BH * mw:
        w = MAP_BW
        h = (MAP_BW * mh + mw // 2) // mw
        h = max(1, min(h, MAP_BH))
        return (MAP_BX, MAP_BY + (MAP_BH - h) // 2, w, h)
    h = MAP_BH
    w = (MAP_BH * mw + mh // 2) // mh
    w = max(1, min(w, MAP_BW))
    return (MAP_BX + (MAP_BW - w) // 2, MAP_BY, w, h)


def map_pct_to_img(map_w, map_h, xp, yp):
    """Percent (0..100) -> rounded picture pixel, mirroring map_pct_to_img()."""
    rx, ry, rw, rh = map_content_rect(map_w, map_h)
    fx = rx + xp * 0.01 * rw
    fy = ry + yp * 0.01 * rh
    return int(fx + 0.5), int(fy + 0.5)


def pack(x, y):
    return (int(x) << 32) | (int(y) & 0xFFFFFFFF)


def _png_chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def save_png(path, w, h, rgba):
    raw = b"".join(b"\x00" + bytes(rgba[i * w * 4:(i + 1) * w * 4]) for i in range(h))
    png = (b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
           + _png_chunk(b"IDAT", zlib.compress(raw, 6)) + _png_chunk(b"IEND", b""))
    Path(path).write_bytes(png)


class SimHost(MockHost):
    def __init__(self, dualscreen_dir, title_id, build_prefix, build_suffix="0" * 48,
                 canvas_alt=True):
        super().__init__(Path(dualscreen_dir), title_id, build_prefix, build_suffix)
        self.view = (1.0, 0.0, 0.0)
        self.reset_seen = None
        # Default True keeps the legacy 1240x1080 coordinate space for the
        # existing regression helpers.  Wide-canvas cases construct Session
        # with canvas_alt=False, matching a 4:3 display2 pane (1280x960).
        self.canvas_alt = bool(canvas_alt)
        self._cb_get_i64 = host_sim.GET_I64(self._get_i64)
        self.api.get_i64 = self._cb_get_i64
        self._cb_get_f64 = host_sim.GET_F64(self._get_f64)
        self.api.get_f64 = self._cb_get_f64

    def _get_i64(self, _u, name, fallback):
        n = name.decode()
        if n == "@screen.canvas_alt":
            return 1 if self.canvas_alt else 0
        return int(fallback)

    def _get_f64(self, _u, name, fallback):
        n = name.decode()
        z, px, py = self.view
        if n == "@view_zoom:mapview":
            return z
        if n == "@view_pan_x:mapview":
            return px
        if n == "@view_pan_y:mapview":
            return py
        return float(fallback)

    @staticmethod
    def clamp_view(z, px, py):
        z = max(1.0, min(4.0, float(z)))
        maxx = max(0.0, W - W / z)
        maxy = max(0.0, H - H / z)
        return z, max(0.0, min(float(px), maxx)), max(0.0, min(float(py), maxy))

    def apply_home(self, snap):
        rst = snap.get("xc2.map.rst", 0)
        if self.reset_seen != rst:
            self.reset_seen = rst
            z = float(snap.get("xc2.map.hz", 1.0))
            cx = float(snap.get("xc2.map.hcx", 0.5))
            cy = float(snap.get("xc2.map.hcy", 0.5))
            px = (cx - 0.5 / z) * W
            py = (cy - 0.5 / z) * H
            self.view = self.clamp_view(z, px, py)
        return self.view

    def set_user_view(self, z, px, py):
        """Emulate a completed drag/pinch (the host's stored view after the gesture)."""
        self.view = self.clamp_view(z, px, py)


class FakeGuestMemory:
    """Synthetic main+heap image for the read-only P2.2 profile.

    Addresses and fixture values written by tests here are inputs to the C reader; only the
    acceptance trace replays measured coordinates.
    """
    MAIN_BASE = 0x10000000
    MAIN_SIZE = 0x01000000
    HEAP_BASE = 0x20000000
    HEAP_SIZE = 0x00600000
    ENV = HEAP_BASE + 0x0000
    FORMATION = HEAP_BASE + 0x1000
    MANAGER = HEAP_BASE + 0x2000
    OBJ = HEAP_BASE + 0x4000
    COMPONENT = HEAP_BASE + 0x5000
    FRAME = HEAP_BASE + 0x6000
    OFFS = {"env": 0x00D6CBD8, "formation": 0x00D6CC10, "manager": 0x00EACEE8}
    HANDLE = 0x123

    def __init__(self):
        self.main = bytearray(self.MAIN_SIZE)
        self.heap = bytearray(self.HEAP_SIZE)
        self.torn_map_stage = 0
        self._torn_pending = False
        self._reset_profile()
        self.set_sample(3, 0.0, 0.0, 0.0)

    def _reset_profile(self):
        self.w64(self.MAIN_BASE + self.OFFS["env"], self.ENV)
        self.w64(self.MAIN_BASE + self.OFFS["formation"], self.FORMATION)
        self.w64(self.MAIN_BASE + self.OFFS["manager"], self.MANAGER)
        self.w64(self.FORMATION + 0x268, self.HANDLE)
        slot = self.HANDLE & 0xFFF
        self.w64(self.FORMATION + 0x140, 0)
        self.w32(self.MANAGER + 0x420020 + (slot >> 5) * 4, 1 << (slot & 31))
        slot_info = self.MANAGER + 0x20 + slot * 0x420
        self.w64(slot_info + 0x08, self.HANDLE)
        self.w64(slot_info + 0x18, self.OBJ)
        self.w64(self.OBJ + 0x38, self.COMPONENT)
        self.w64(self.COMPONENT + 0x10, self.FRAME)

    def mapped(self, address, size):
        if address > 0xFFFFFFFFFFFFFFFF - size:
            return False
        return ((self.MAIN_BASE <= address and address + size <= self.MAIN_BASE + self.MAIN_SIZE) or
                (self.HEAP_BASE <= address and address + size <= self.HEAP_BASE + self.HEAP_SIZE))

    def _slice(self, address, size):
        if self.MAIN_BASE <= address and address + size <= self.MAIN_BASE + self.MAIN_SIZE:
            return self.main, address - self.MAIN_BASE
        if self.HEAP_BASE <= address and address + size <= self.HEAP_BASE + self.HEAP_SIZE:
            return self.heap, address - self.HEAP_BASE
        return None, None

    def read(self, address, size):
        buf, off = self._slice(address, size)
        if buf is None:
            return None
        data = bytes(buf[off:off + size])
        # Optional one-sample torn map read: first u32 differs, second is the real value.
        if address == self.ENV + 0x0C and size == 4 and self.torn_map_stage == 0 and self._torn_pending:
            self.torn_map_stage = 1
            self._torn_pending = False
            return struct.pack("<I", struct.unpack("<I", data)[0] ^ 0x10000)
        return data

    def w32(self, address, value):
        buf, off = self._slice(address, 4)
        struct.pack_into("<I", buf, off, value & 0xFFFFFFFF)

    def w64(self, address, value):
        buf, off = self._slice(address, 8)
        struct.pack_into("<Q", buf, off, value & 0xFFFFFFFFFFFFFFFF)

    def wf32(self, address, value):
        buf, off = self._slice(address, 4)
        struct.pack_into("<f", buf, off, float(value))

    def set_sample(self, map_id, x, y, z, *, map_ok=True, direct_ok=True,
                   cache_ok=True, cache_agree=True):
        self._torn_pending = False
        self.torn_map_stage = 0
        self.set_load()
        self.w64(self.MAIN_BASE + self.OFFS["env"], self.ENV if map_ok else 0)
        self.w32(self.ENV + 0x0C, int(map_id))
        self.w64(self.MAIN_BASE + self.OFFS["formation"], self.FORMATION)
        self.w64(self.FORMATION + 0x268, self.HANDLE)
        slot = self.HANDLE & 0xFFF
        bits = self.MANAGER + 0x420020 + (slot >> 5) * 4
        boff = bits - self.HEAP_BASE
        used = struct.unpack("<I", self.heap[boff:boff + 4])[0]
        used = (used | (1 << (slot & 31))) if direct_ok else (used & ~(1 << (slot & 31)))
        self.w32(bits, used)
        if direct_ok:
            self.wf32(self.FRAME + 0x40, x)
            self.wf32(self.FRAME + 0x44, y)
            self.wf32(self.FRAME + 0x48, z)
        if cache_ok:
            cv = (x, y, z) if cache_agree else (x + 0.5, y, z)
            self.wf32(self.FORMATION + 0x140, cv[0])
            self.wf32(self.FORMATION + 0x144, cv[1])
            self.wf32(self.FORMATION + 0x148, cv[2])
        else:
            for k in range(3):
                self.wf32(self.FORMATION + 0x140 + k * 4, float("nan"))

    def set_load(self, *, mapjump=0, end=0, with_save=0, jump_id=0, fade=0.0):
        """Set the read-only GfGameEnv load-state block at env + 8."""
        self.heap[self.ENV - self.HEAP_BASE + 8] = mapjump & 0xFF
        self.heap[self.ENV - self.HEAP_BASE + 9] = end & 0xFF
        self.heap[self.ENV - self.HEAP_BASE + 10] = with_save & 0xFF
        self.heap[self.ENV - self.HEAP_BASE + 11] = 0
        self.w32(self.ENV + 0x10, jump_id)
        self.wf32(self.ENV + 0x14, fade)

    def torn_next_map(self):
        self._torn_pending = True
        self.torn_map_stage = 0


class P23Host(SimHost):
    def __init__(self, dualscreen_dir, title_id, build_prefix, build_suffix="0" * 48,
                 canvas_alt=True):
        super().__init__(dualscreen_dir, title_id, build_prefix, build_suffix,
                         canvas_alt=canvas_alt)
        self.mem = FakeGuestMemory()
        self.api.main_base = self.mem.MAIN_BASE
        self.api.main_size = self.mem.MAIN_SIZE
        self._cb_is_mapped2 = IS_MAPPED(self._is_mapped2)
        self._cb_read_memory2 = READ_MEMORY(self._read_memory2)
        self.api.is_mapped = self._cb_is_mapped2
        self.api.read_memory = self._cb_read_memory2

    def _is_mapped2(self, _u, address, size):
        return 1 if self.mem.mapped(int(address), int(size)) else 0

    def _read_memory2(self, _u, address, output, size):
        self.memory_reads += 1
        data = self.mem.read(int(address), int(size))
        if data is None:
            return 0
        C.memmove(output, data, int(size))
        return 1


class Session:
    def __init__(self, host_so, dualscreen_dir, title_id, build_prefix, outdir,
                 *, canvas_alt=True):
        self.out = Path(outdir)
        self.out.mkdir(parents=True, exist_ok=True)
        self.host = P23Host(dualscreen_dir, title_id, build_prefix,
                            canvas_alt=canvas_alt)
        self.wrap = ModuleWrapper(Path(host_so))
        self.api = self.wrap.get_module()
        self.exts = self.wrap.get_extensions()
        if not self.api or not self.exts:
            raise RuntimeError("module getters failed")
        self.inst = ModuleWrapper.create(self.api, self.host, "{}")
        if not self.inst:
            raise RuntimeError("module create failed")
        self.snap = {}
        self.shots = {}

    def sample(self):
        self.host.snapshot.clear()
        ModuleWrapper.sample(self.api, self.inst, self.host)
        snap = dict(self.host.snapshot)
        self.host.apply_home(snap)
        self.snap = snap
        return snap

    def action(self, name, arg=0):
        return int(ModuleWrapper.on_action(self.exts, self.inst, name, arg))

    def tap(self, xy):
        self.sample()
        r = self.action("tap", pack(*xy))
        self.sample()
        return r

    def maptap(self, xy):
        self.sample()
        r = self.action("maptap", pack(*xy))
        self.sample()
        return r

    def swipe(self, name):
        self.sample()
        r = self.action(name, 0)
        self.sample()
        return r

    def image(self, key):
        return ModuleWrapper.load_image(self.exts, self.inst, self.host, key)

    def shot(self, name, with_map=False, sample=True):
        snap = self.sample() if sample else self.snap
        ui = self.image(snap["xc2.ui.src"])
        if ui is None:
            raise RuntimeError(f"ui image failed for {name}")
        w, h, rgba = ui
        if with_map and snap.get("xc2.map.on"):
            m = self.image(snap["xc2.map.src"])
            if m is None:
                raise RuntimeError(f"map image failed for {name}")
            mw, mh, mrgba = m
            buf = bytearray(rgba)
            map_x = 430 + (w - 1240)
            for yy in range(H):
                for xx in range(W):
                    si = ((yy * 2) * mw + xx * 2) * 4
                    di = ((232 + yy) * w + (map_x + xx)) * 4
                    buf[di:di + 4] = mrgba[si:si + 4]
            # fixed hint overlay (RGBA alpha over the composited map), source order matches the
            # manifest: mapview first, transparent map_hint image on top
            hint = self.image(snap["xc2.map.hint.src"])
            if hint is not None:
                hw, hh, hrgba = hint
                if hw == W and hh == H:
                    for yy in range(H):
                        for xx in range(W):
                            hi = (yy * W + xx) * 4
                            a = hrgba[hi + 3]
                            if not a:
                                continue
                            di = ((232 + yy) * w + (map_x + xx)) * 4
                            if a == 255:
                                buf[di:di + 4] = hrgba[hi:hi + 4]
                            else:
                                inv = 255 - a
                                for k in range(3):
                                    buf[di + k] = (hrgba[hi + k] * a + buf[di + k] * inv + 127) // 255
                                buf[di + 3] = 255
            rgba = bytes(buf)
        path = self.out / (name + ".png")
        save_png(path, w, h, rgba)
        self.shots[name] = path
        return path

    def state(self):
        """Parse the module's xc2.state k=v text into a dict of ints."""
        d = {}
        for part in self.snap.get("xc2.state", "").split():
            if "=" in part:
                k, v = part.split("=", 1)
                try:
                    d[k] = int(v)
                except ValueError:
                    d[k] = v
        return d


# ---- shared canvas layout (same constants as native/src/xc2_app.h) ----------------------------
def top_tab(i, ui_w=1240):
    return ((ui_w - 432) + i * 140 + 66, 52)


def map_filter(i):
    widths = [76, 184, 80, 152, 76]
    x = 16
    for k in range(i):
        x += widths[k] + 4
    return (x + widths[i] // 2, 134)


def map_ed(i):
    return (606 + i * 76 + 36, 134)


REGION_BTN = (762 + 119, 134)
FLOOR_PREV = (1008 + 19, 134)
FLOOR_BTN = (1050 + 68, 134)
FLOOR_NEXT = (1190 + 20, 134)
# pagers inside the floor picker screen (same rects as the book pager)
FLOOR_PAGER_PREV = (16 + 75, 992 + 29)
FLOOR_PAGER_NEXT = (1074 + 75, 992 + 29)
ZOOM_IN = (954 + 41, 200)
ZOOM_OUT = (1042 + 41, 200)
FIT_BTN = (1130 + 46, 200)
MAP_PREV = (16 + 61, 984 + 28)
MAP_NEXT = (292 + 61, 984 + 28)


def map_row(i):
    return (215, 236 + i * 74 + 34)


def book_ed(i):
    return (16 + i * 76 + 36, 134)


BOOK_SEARCH = (166 + 280, 134)
BOOK_CLEAR = (734 + 48, 134)
BOOK_GROUP = (838 + 192, 134)
BOOK_PREV = (16 + 75, 992 + 29)
BOOK_NEXT = (1074 + 75, 992 + 29)


def book_row(i):
    return (620, 220 + i * 76 + 35)


KB_ROWS = ["1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"]


def kb_key(ch):
    if ch == "back":
        return (75 + 9 * 110 + 50, 570 + 2 * 92 + 42)
    if ch == "clear":
        return (75 + 7 * 110 + 50, 570 + 3 * 92 + 42)
    if ch == "space":
        return (75 + 8 * 110 + 50, 570 + 3 * 92 + 42)
    if ch == "search":
        return (75 + 9 * 110 + 50, 570 + 3 * 92 + 42)
    if ch in KB_ROWS[0]:
        return (75 + KB_ROWS[0].index(ch) * 110 + 50, 570 + 42)
    if ch in KB_ROWS[1]:
        return (75 + KB_ROWS[1].index(ch) * 110 + 50, 570 + 92 + 42)
    if ch in KB_ROWS[2]:
        return (75 + KB_ROWS[2].index(ch) * 110 + 50, 570 + 2 * 92 + 42)
    if ch in KB_ROWS[3]:
        return (75 + KB_ROWS[3].index(ch) * 110 + 50, 570 + 3 * 92 + 42)
    raise KeyError(ch)


KB_BACK = (16 + 55, 108 + 28)
DETAIL_BACK = (16 + 55, 108 + 28)
DETAIL_MAPJUMP = (1104 + 60, 108 + 28)
DETAIL_TAB_LEFT = (16 + 24, 172 + 28)
DETAIL_TAB_RIGHT = (996 + 24, 172 + 28)
DETAIL_RAW = (1050 + 42, 172 + 28)
DETAIL_SPOILER = (1142 + 42, 172 + 28)
DETAIL_PREV = (16 + 80, 992 + 29)
DETAIL_NEXT = (1064 + 80, 992 + 29)


def region_tile(i):
    return (20 + (i % 4) * 303 + 145, 184 + (i // 4) * 208 + 98)


def region_back():
    return (16 + 60, 108 + 28)


def region_ed(i):
    return (1000 + i * 92 + 42, 108 + 28)


def floor_tile(i):
    return (20 + (i % 2) * 602 + 295, 232 + (i // 2) * 130 + 59)


def floor_back():
    return (16 + 60, 108 + 28)


def group_tile(i):
    return (20 + (i % 4) * 303 + 145, 184 + (i // 4) * 208 + 98)


def group_back():
    return (16 + 60, 108 + 28)


def point_row(i):
    return (620, 292 + i * 80 + 37)


POINT_BACK = (16 + 60, 108 + 28)
POINT_CENTER = (980 + 122, 108 + 28)
CLUSTER_BACK = (16 + 60, 108 + 28)
CLUSTER_PREV = (16 + 75, 992 + 29)
CLUSTER_NEXT = (1074 + 75, 992 + 29)


def cluster_row(i):
    return (620, 184 + i * 80 + 37)


FOLLOW_MAP = (80 + 130, 820 + 32)
FOLLOW_BOOK = (380 + 130, 820 + 32)

# ---- P4.3 docs home/category + wide-canvas helper geometry -------------------------------
def home_search(ui_w):
    return (ui_w - 240 + 108, 116 + 26)


def home_tile(i, ui_w):
    margin, gap, cols = 24, 16, 4
    tw = (ui_w - margin * 2 - gap * (cols - 1)) // cols
    x = margin + (i % cols) * (tw + gap)
    y = 224 + (i // cols) * (176 + 16)
    return (x + tw // 2, y + 88)


def doc_back():
    return (16 + 75, 108 + 28)


def doc_filter(i, n, ui_w):
    margin, gap = 24, 8
    cols = 4 if n > 4 else max(1, n)
    rows = 2 if n > 4 else 1
    tw = (ui_w - margin * 2 - gap * (cols - 1)) // cols
    if rows == 1:
        tw = min(tw, 220)
    return (margin + (i % cols) * (tw + gap) + tw // 2, 172 + (i // cols) * 60 + 26)


def doc_row(i, ui_w, nf=1):
    top = 292 if nf > 4 else 242
    step = 64 if nf > 4 else 68
    h = 60 if nf > 4 else 62
    return (ui_w // 2, top + i * step + h // 2)


def doc_prev():
    return (24 + 78, 944 + 28)


def doc_next(ui_w):
    return (ui_w - 180 + 78, 944 + 28)


def book_home():
    return (16 + 75, 168 + 21)


def detail_raw(ui_w):
    return (1050 + (ui_w - 1240) + 42, 172 + 28)


def detail_spoiler(ui_w):
    return (1142 + (ui_w - 1240) + 42, 172 + 28)


def detail_next(ui_w):
    return (1064 + (ui_w - 1240) + 80, 992 + 29)


def detail_mapjump(ui_w):
    return (1104 + (ui_w - 1240) + 60, 108 + 28)


def map_next(ui_w):
    return (292 + (ui_w - 1240) + 61, 984 + 28)

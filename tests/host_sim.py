#!/usr/bin/env python3
"""Minimal ctypes host simulator for the XC2-Duo P0 module ABI.

This is NOT an Android host.  It builds a fake EdenDsmodHostApi in x86_64 Linux
(WSL) and loads the x86_64 test build of the very same C source that is compiled
for android-arm64-v8a.  It proves the module's entry negotiation, create/sample
publishes, on_action state changes, on-demand read_romfs(file:...) reads and
load_image sink output; real dlopen inside Eden Duo / Peanuts remains a device test.
"""
from __future__ import annotations

import ctypes as C
import os
from pathlib import Path

ABI_VERSION = 1
ABI_HASH = 0x8D3F5B1E6A70C429
EXT_VERSION = 1
EXT_HASH = 0x719D8B206E4FA351
TEXTURE_EXT_HASH = 0x9C82904BBFCE672B

CAP_WRITE_MEMORY = 1 << 0
CAP_ROMFS_READ = 1 << 2
CAP_MAP_OUTPUT = 1 << 3
CAP_EXTENSIONS = 1 << 4
CAP_TICK_WHEN_HIDDEN = 1 << 5
CAP_NO_TICK_WHEN_HIDDEN = 1 << 6
CAP_SOURCE_PREFIXES = 1 << 7
CAP_SOURCE_BASE = 1 << 8
CAP_SOURCE_AOC = 1 << 9
CAP_SOURCE_USER = 1 << 10
CAP_SOURCE_SYSFONT = 1 << 12
CAP_TEXTURE_READBACK = 1 << 13

HOST_CAPS = (
    CAP_WRITE_MEMORY | CAP_ROMFS_READ | CAP_MAP_OUTPUT | CAP_EXTENSIONS | CAP_TICK_WHEN_HIDDEN |
    CAP_NO_TICK_WHEN_HIDDEN | CAP_SOURCE_PREFIXES | CAP_SOURCE_BASE | CAP_SOURCE_AOC |
    CAP_SOURCE_USER | CAP_SOURCE_SYSFONT
)

# --- callback types ---------------------------------------------------------------------------
GET_TICK = C.CFUNCTYPE(C.c_uint64, C.c_void_p)
GET_HEAP = C.CFUNCTYPE(C.c_uint64, C.c_void_p)
IS_MAPPED = C.CFUNCTYPE(C.c_uint32, C.c_void_p, C.c_uint64, C.c_uint64)
READ_MEMORY = C.CFUNCTYPE(C.c_uint32, C.c_void_p, C.c_uint64, C.c_void_p, C.c_size_t)
GET_READ_POINTER = C.CFUNCTYPE(C.c_void_p, C.c_void_p, C.c_uint64, C.c_size_t)
WRITE_MEMORY = C.CFUNCTYPE(C.c_uint32, C.c_void_p, C.c_uint64, C.c_void_p, C.c_size_t)
LOG = C.CFUNCTYPE(None, C.c_void_p, C.c_uint32, C.c_char_p)
BEGIN_END = C.CFUNCTYPE(None, C.c_void_p)
PUB_I64 = C.CFUNCTYPE(None, C.c_void_p, C.c_char_p, C.c_int64)
PUB_F64 = C.CFUNCTYPE(None, C.c_void_p, C.c_char_p, C.c_double)
PUB_TEXT = C.CFUNCTYPE(None, C.c_void_p, C.c_char_p, C.c_char_p)
PUB_ADDRESS = C.CFUNCTYPE(None, C.c_void_p, C.c_char_p, C.c_uint64)
PUB_MAP = C.CFUNCTYPE(None, C.c_void_p, C.c_void_p)
GUEST_CALL = C.CFUNCTYPE(C.c_uint64, C.c_void_p, C.c_void_p)
POLL_GUEST = C.CFUNCTYPE(C.c_uint32, C.c_void_p, C.c_void_p)
READ_ROMFS = C.CFUNCTYPE(C.c_size_t, C.c_void_p, C.c_char_p, C.c_uint64, C.c_void_p, C.c_size_t)
GET_I64 = C.CFUNCTYPE(C.c_int64, C.c_void_p, C.c_char_p, C.c_int64)
GET_F64 = C.CFUNCTYPE(C.c_double, C.c_void_p, C.c_char_p, C.c_double)
GET_TEXT = C.CFUNCTYPE(C.c_void_p, C.c_void_p, C.c_char_p)


class HostApi(C.Structure):
    pass


HostApi._fields_ = [
    ("abi_version", C.c_uint32),
    ("struct_size", C.c_uint32),
    ("reserved", C.c_uint32),
    ("abi_hash", C.c_uint64),
    ("capabilities", C.c_uint64),
    ("userdata", C.c_void_p),
    ("title_id", C.c_uint64),
    ("build_id", C.c_uint8 * 32),
    ("main_base", C.c_uint64),
    ("main_size", C.c_uint64),
    ("get_tick", GET_TICK),
    ("get_heap_begin", GET_HEAP),
    ("get_heap_end", GET_HEAP),
    ("is_mapped", IS_MAPPED),
    ("read_memory", READ_MEMORY),
    ("get_read_pointer", GET_READ_POINTER),
    ("write_memory", WRITE_MEMORY),
    ("log", LOG),
    ("begin_output", BEGIN_END),
    ("publish_i64", PUB_I64),
    ("publish_f64", PUB_F64),
    ("publish_text", PUB_TEXT),
    ("publish_address", PUB_ADDRESS),
    ("publish_map", PUB_MAP),
    ("end_output", BEGIN_END),
    ("queue_guest_call", GUEST_CALL),
    ("poll_guest_result", POLL_GUEST),
    ("read_romfs", READ_ROMFS),
    ("get_i64", GET_I64),
    ("get_f64", GET_F64),
    ("get_text", GET_TEXT),
]

SUPPORTS_BUILD = C.CFUNCTYPE(C.c_uint32, C.c_char_p)
CREATE = C.CFUNCTYPE(C.c_void_p, C.POINTER(HostApi), C.c_char_p)
DESTROY = C.CFUNCTYPE(None, C.c_void_p)
SAMPLE = C.CFUNCTYPE(None, C.c_void_p, C.POINTER(HostApi))
TICK = C.CFUNCTYPE(None, C.c_void_p, C.POINTER(HostApi))


class ModuleApi(C.Structure):
    pass


ModuleApi._fields_ = [
    ("abi_version", C.c_uint32),
    ("struct_size", C.c_uint32),
    ("reserved", C.c_uint32),
    ("abi_hash", C.c_uint64),
    ("title_id", C.c_uint64),
    ("name", C.c_char_p),
    ("capabilities", C.c_uint64),
    ("supports_build", SUPPORTS_BUILD),
    ("create", CREATE),
    ("destroy", DESTROY),
    ("sample", SAMPLE),
    ("tick", TICK),
]

CONFIGURE = C.CFUNCTYPE(None, C.c_void_p, C.c_void_p)
ON_ACTION = C.CFUNCTYPE(C.c_uint32, C.c_void_p, C.c_char_p, C.c_int64)
IMAGE_SINK = C.CFUNCTYPE(None, C.c_void_p, C.c_uint32, C.c_uint32, C.POINTER(C.c_uint8), C.c_size_t)
LOAD_IMAGE = C.CFUNCTYPE(C.c_uint32, C.c_void_p, C.POINTER(HostApi), C.c_char_p, C.c_void_p, IMAGE_SINK)


class ModuleExtensions(C.Structure):
    pass


ModuleExtensions._fields_ = [
    ("version", C.c_uint32),
    ("struct_size", C.c_uint32),
    ("abi_hash", C.c_uint64),
    ("configure", CONFIGURE),
    ("on_action", ON_ACTION),
    ("load_image", LOAD_IMAGE),
]

assert C.sizeof(HostApi) == 264, C.sizeof(HostApi)
assert C.sizeof(ModuleApi) == 88, C.sizeof(ModuleApi)
assert C.sizeof(ModuleExtensions) == 40, C.sizeof(ModuleExtensions)


class MockHost:
    """A read-only host with a file: source backed by an extracted dualscreen folder."""

    def __init__(self, dualscreen_dir: Path, title_id: str, build_prefix: str,
                 build_suffix: str = "0" * 48):
        self.dirscreen = Path(dualscreen_dir)
        self.tick = 0
        self.snapshot: dict[str, object] = {}
        self.logs: list[str] = []
        self.read_log: list[tuple[str, int, int]] = []
        self.memory_reads = 0
        self.memory_writes = 0
        self.map_publishes = 0
        self.guest_calls = 0

        self._cb_get_tick = GET_TICK(lambda _u: self.tick)
        self._cb_is_mapped = IS_MAPPED(lambda _u, _a, _s: 0)
        self._cb_read_memory = READ_MEMORY(self._read_memory)
        self._cb_get_read_pointer = GET_READ_POINTER(lambda _u, _a, _s: None)
        self._cb_write_memory = WRITE_MEMORY(self._write_memory)
        self._cb_log = LOG(self._log)
        self._cb_begin = BEGIN_END(lambda _u: None)
        self._cb_end = BEGIN_END(lambda _u: None)
        self._cb_pub_i64 = PUB_I64(self._pub_i64)
        self._cb_pub_f64 = PUB_F64(self._pub_f64)
        self._cb_pub_text = PUB_TEXT(self._pub_text)
        self._cb_pub_address = PUB_ADDRESS(self._pub_address)
        self._cb_pub_map = PUB_MAP(self._pub_map)
        self._cb_read_romfs = READ_ROMFS(self._read_romfs)
        self._cb_get_i64 = GET_I64(lambda _u, _n, fb: int(fb))
        self._cb_get_f64 = GET_F64(lambda _u, _n, fb: float(fb))
        self._cb_get_text = GET_TEXT(lambda _u, _n: None)

        api = HostApi()
        api.abi_version = ABI_VERSION
        api.struct_size = C.sizeof(HostApi)
        api.reserved = 0
        api.abi_hash = ABI_HASH
        api.capabilities = HOST_CAPS
        api.userdata = None
        api.title_id = int(title_id, 16)
        build_hex = (build_prefix + build_suffix)[:64]
        raw = bytes.fromhex(build_hex)
        for i, b in enumerate(raw[:32]):
            api.build_id[i] = b
        api.main_base = 0
        api.main_size = 0
        api.get_tick = self._cb_get_tick
        api.get_heap_begin = GET_HEAP(lambda _u: 0)
        api.get_heap_end = GET_HEAP(lambda _u: 0)
        api.is_mapped = self._cb_is_mapped
        api.read_memory = self._cb_read_memory
        api.get_read_pointer = self._cb_get_read_pointer
        api.write_memory = self._cb_write_memory
        api.log = self._cb_log
        api.begin_output = self._cb_begin
        api.publish_i64 = self._cb_pub_i64
        api.publish_f64 = self._cb_pub_f64
        api.publish_text = self._cb_pub_text
        api.publish_address = self._cb_pub_address
        api.publish_map = self._cb_pub_map
        api.end_output = self._cb_end
        api.read_romfs = self._cb_read_romfs
        api.get_i64 = self._cb_get_i64
        api.get_f64 = self._cb_get_f64
        api.get_text = self._cb_get_text
        self.api = api

    # callbacks -------------------------------------------------------------------------------
    def _read_memory(self, _u, _addr, _out, _size):
        self.memory_reads += 1
        return 0

    def _write_memory(self, _u, _addr, _in, _size):
        self.memory_writes += 1
        return 0

    def _log(self, _u, level, message):
        self.logs.append(f"[{int(level)}] {message.decode('utf-8', 'replace')}")

    def _pub_i64(self, _u, name, value):
        self.snapshot[name.decode("utf-8")] = int(value)

    def _pub_f64(self, _u, name, value):
        self.snapshot[name.decode("utf-8")] = float(value)

    def _pub_text(self, _u, name, value):
        self.snapshot[name.decode("utf-8")] = value.decode("utf-8")

    def _pub_address(self, _u, name, value):
        self.snapshot[name.decode("utf-8")] = int(value)

    def _pub_map(self, _u, _frame):
        self.map_publishes += 1

    def _read_romfs(self, _u, path, offset, output, size):
        try:
            raw_path = path.decode("utf-8")
        except Exception:
            return 0
        self.read_log.append((raw_path, int(offset), int(size)))
        if not raw_path.startswith("file:"):
            return 0
        rel = raw_path[5:]
        if not rel or rel.startswith("/") or "\\" in rel:
            return 0
        parts = rel.split("/")
        if any(p in ("", ".", "..") for p in parts):
            return 0
        target = self.dirscreen.joinpath(*parts)
        try:
            target.resolve().relative_to(self.dirscreen.resolve())
            data = target.read_bytes()
        except Exception:
            return 0
        off = int(offset)
        if off > len(data):
            return 0
        chunk = data[off:]
        n = len(chunk) if output is None or size == 0 else min(len(chunk), int(size))
        if output is not None and n:
            C.memmove(output, chunk[:n], n)
        return n


class ModuleWrapper:
    def __init__(self, host_so: Path):
        self.lib = C.CDLL(str(host_so))
        self.lib.eden_dsmod_get_module.argtypes = [C.c_uint32, C.c_uint64]
        self.lib.eden_dsmod_get_module.restype = C.POINTER(ModuleApi)
        self.lib.eden_dsmod_get_extensions.argtypes = [C.c_uint32, C.c_uint64]
        self.lib.eden_dsmod_get_extensions.restype = C.POINTER(ModuleExtensions)
        # The P0 module intentionally does not export the optional texture readback getter.
        fn = getattr(self.lib, "eden_dsmod_get_texture_extensions", None)
        self.has_texture_extension = fn is not None
        if fn is not None:
            fn.argtypes = [C.c_uint32, C.c_uint64]
            fn.restype = C.c_void_p

    def get_texture_extensions(self, version: int = 1, abi_hash: int = TEXTURE_EXT_HASH):
        fn = getattr(self.lib, "eden_dsmod_get_texture_extensions", None)
        if fn is None:
            return None
        return fn(version, abi_hash)

    def get_module(self, version: int = ABI_VERSION, abi_hash: int = ABI_HASH):
        ptr = self.lib.eden_dsmod_get_module(version, abi_hash)
        if not ptr:
            return None
        return ptr

    def get_extensions(self, version: int = EXT_VERSION, abi_hash: int = EXT_HASH):
        ptr = self.lib.eden_dsmod_get_extensions(version, abi_hash)
        if not ptr:
            return None
        return ptr

    @staticmethod
    def supports_build(api, build_hex: str) -> int:
        return int(api.contents.supports_build(build_hex.encode("utf-8")))

    @staticmethod
    def create(api, host: MockHost, config_json: str):
        return api.contents.create(C.byref(host.api), config_json.encode("utf-8"))

    @staticmethod
    def sample(api, inst, host: MockHost):
        api.contents.sample(inst, C.byref(host.api))

    @staticmethod
    def tick(api, inst, host: MockHost):
        api.contents.tick(inst, C.byref(host.api))

    @staticmethod
    def destroy(api, inst):
        api.contents.destroy(inst)

    @staticmethod
    def configure(exts, inst):
        exts.contents.configure(inst, None)

    @staticmethod
    def on_action(exts, inst, action: str, argument: int = 0) -> int:
        return int(exts.contents.on_action(inst, action.encode("utf-8"), int(argument)))

    @staticmethod
    def load_image(exts, inst, host: MockHost, key: str):
        """Returns (w, h, rgba_bytes) or None when the module refuses/fails the key."""
        result = []
        sink = IMAGE_SINK(lambda _recv, w, h, pixels, size: result.append((int(w), int(h), bytes(pixels[:int(size)]))))
        ok = int(exts.contents.load_image(inst, C.byref(host.api), key.encode("utf-8"), None, sink))
        if not ok:
            return None
        if not result:
            return None
        return result[0]

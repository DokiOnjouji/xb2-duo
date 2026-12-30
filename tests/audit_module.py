#!/usr/bin/env python3
"""P4 ABI audit: ARM64/host ELF exports using the existing NDK tools (runs inside WSL)."""
from __future__ import annotations

import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
NDK = Path(os.environ.get("XC2_NDK", Path.home() / "xc2duo-build/sdk/ndk/28.2.13676358"))
BIN = NDK / "toolchains/llvm/prebuilt/linux-x86_64/bin"
READELF = BIN / "llvm-readelf"
NM = BIN / "llvm-nm"
ARM = PLUGINS / "build-release/XC2JP/out/android-arm64-v8a/0100F3400332C000.so"
HOST = PLUGINS / "build-release/XC2JP/out/host/xc2_p23_host.so"
EVID = Path(os.environ.get("P4_AUDIT_OUT", str(PLUGINS / "evidence")))


def run(*args):
    p = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    return p.returncode, (p.stdout or "") + (p.stderr or "")


def names_from_nm(text):
    out = []
    for line in text.splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[-2] in {"T", "D", "B", "R", "W", "V"}:
            out.append(parts[-1])
    return sorted(set(out))


def main():
    checks = []

    def ck(cond, name, detail=""):
        ok = bool(cond)
        checks.append({"name": name, "ok": ok, "detail": str(detail)})
        print(("PASS " if ok else "FAIL ") + name + ((" :: " + str(detail)) if detail else ""))

    EVID.mkdir(exist_ok=True)
    raw = ARM.read_bytes()
    ck(raw[:4] == b"\x7fELF" and raw[4] == 2 and raw[5] == 1 and
       int.from_bytes(raw[16:18], "little") == 3 and
       int.from_bytes(raw[18:20], "little") == 183,
       "ARM64 module header: ELF64 LE ET_DYN AArch64")
    rc, hdr = run(READELF, "-h", ARM)
    ck(rc == 0 and "AArch64" in hdr and "DYN (Shared object file)" in hdr,
       "llvm-readelf confirms AArch64 DYN")
    rc, ns = run(NM, "-D", "--defined-only", ARM)
    exp = names_from_nm(ns)
    ck(rc == 0 and exp == ["eden_dsmod_get_extensions", "eden_dsmod_get_module"],
       "ARM64 dynamic exports are exactly ABI module/extensions getters", exp)
    rc, undef = run(NM, "-D", "-u", ARM)
    undef_names = sorted({line.split()[-1].split("@")[0] for line in undef.splitlines()
                          if line.strip() and len(line.split()) >= 2})
    bad_undef = [n for n in undef_names if any(x in n for x in
                 ("write_memory", "queue_guest_call", "publish_map", "get_read_pointer"))]
    ck(rc == 0 and not bad_undef, "ARM64 no forbidden host callback symbol imports", bad_undef)
    rc, dyn = run(READELF, "-d", ARM)
    needed = []
    for line in dyn.splitlines():
        if "(NEEDED)" in line and "[" in line:
            needed.append(line.split("[", 1)[1].split("]", 1)[0])
    ck(rc == 0 and sorted(needed) == ["libc.so", "libdl.so", "libm.so"],
       "ARM64 NEEDED limited to libc/libdl/libm", needed)
    ck("TEXTREL" not in dyn and "RPATH" not in dyn and "RUNPATH" not in dyn,
       "ARM64 no TEXTREL/RPATH/RUNPATH")
    rc, sec = run(READELF, "-S", ARM)
    ck(rc == 0 and ".symtab" not in sec and ".debug_info" not in sec,
       "ARM64 stripped: no .symtab or .debug_info")
    rc, prog = run(READELF, "-l", ARM)
    ck(rc == 0 and "GNU_STACK" in prog and "RWE" not in prog,
       "ARM64 no RWE load/executable stack flags")
    rc, hns = run(NM, "-D", "--defined-only", HOST)
    hexp = names_from_nm(hns)
    ck(rc == 0 and hexp == ["eden_dsmod_get_extensions", "eden_dsmod_get_module"],
       "host-sim library exports only the same two ABI getters", hexp)
    report = {
        "schema": 1,
        "arm64": {"path": str(ARM.relative_to(PLUGINS)), "bytes": len(raw),
                  "sha256": hashlib.sha256(raw).hexdigest(), "exports": exp,
                  "needed": needed, "undefined": undef_names},
        "host_sim": {"path": str(HOST.relative_to(PLUGINS)),
                     "bytes": HOST.stat().st_size,
                     "sha256": hashlib.sha256(HOST.read_bytes()).hexdigest(), "exports": hexp},
        "total": len(checks), "passed": sum(1 for c in checks if c["ok"]),
        "failed": sum(1 for c in checks if not c["ok"]), "checks": checks,
    }
    (EVID / "module-audit.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n",
                                             encoding="utf-8")
    (EVID / "elf-info.txt").write_text(
        "=== llvm-readelf -h ===\n" + hdr + "\n=== llvm-readelf -d ===\n" + dyn +
        "\n=== llvm-nm -D --defined-only (ARM64) ===\n" + ns +
        "\n=== llvm-nm -D -u (ARM64) ===\n" + undef +
        "\n=== llvm-readelf -S ===\n" + sec + "\n=== llvm-readelf -l ===\n" + prog,
        encoding="utf-8")
    print(f"P4 MODULE AUDIT {'PASS' if report['failed'] == 0 else 'FAIL'}: "
          f"{report['passed']}/{report['total']}")
    return 0 if report["failed"] == 0 else 1


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""P3 host-simulator checks for the measured windows (inherited 0.8.0 nine-window table).

These are synthetic fixture inputs driven through the compiled module.  They are
not device evidence; the real screenshots and reads live under the run evidence.
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGINS = HERE.parent
sys.path.insert(0, str(HERE))
from p23host import ModuleWrapper, Session, top_tab  # noqa: E402

TITLE = "0100F3400332C000"
PREFIX = "A1B349C65F6EC42D"
TOGGLE = (170, 840)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host-so", default=str(PLUGINS / "build-release/XC2JP/out/host/xc2_p23_host.so"))
    ap.add_argument("--dualscreen", default=str(PLUGINS / "build-release/XC2JP/pkg/dualscreen"))
    ap.add_argument("--out", default=str(HERE / "_out/XC2JP-p26"))
    args = ap.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    s = Session(args.host_so, args.dualscreen, TITLE, PREFIX, out)
    checks = []

    def ck(ok, name, detail=""):
        checks.append({"name": name, "ok": bool(ok), "detail": str(detail)})
        print(("PASS " if ok else "FAIL ") + name + ((" :: " + str(detail)) if detail else ""))

    def put(map_id, x, y, z):
        s.host.mem.set_sample(map_id, x, y, z)
        s.sample()

    s.sample()
    sn = s.snap
    ids = [sn.get("xc2.p23.map.f03"), sn.get("xc2.p23.map.f01"), sn.get("xc2.p23.map.f05"),
           sn.get("xc2.p23.map.f06"), sn.get("xc2.p23.map.c03"),
           sn.get("xc2.p23.map.f07"), sn.get("xc2.p23.map.f08"),
           sn.get("xc2.p23.map.g02"), sn.get("xc2.p23.map.g05")]
    ck(all(isinstance(v, int) and v >= 0 for v in ids) and len(set(ids)) == 9 and
       sn.get("xc2.p23.map.f03") == 1 and sn.get("xc2.p23.map.f01") == 0 and
       sn.get("xc2.p23.map.f05") == 2 and sn.get("xc2.p23.map.f06") == 3 and
       sn.get("xc2.p23.map.c03") == 15 and sn.get("xc2.p23.map.f07") >= 0 and
       sn.get("xc2.p23.map.f08") >= 0 and sn.get("xc2.p23.map.g02") >= 0 and
       sn.get("xc2.p23.map.g05") >= 0 and sn.get("xc2.follow.ready") == 1,
       "boot resolves all nine P1 map records and follow policy",
       (ids,
        sn.get("xc2.follow.ready")))
    s.tap(top_tab(2))
    s.tap(TOGGLE)
    ck(s.snap.get("xc2.p23.enabled") == 1, "experimental source enabled")

    cases = [
        ("f05", 3, 4.000, 27.423, 8.500, 2, "xc2.p23.map.f05"),
        ("f06", 3, 17.000, 37.833, 0.200, 3, "xc2.p23.map.f06"),
        ("gormott c03", 6, 158.500, -8.500, 211.000, 4, "xc2.p23.map.c03"),
        ("f07", 3, 7.000, -6.000, 12.000, 5, "xc2.p23.map.f07"),
        ("f08", 3, 68.000, -7.740, -12.000, 6, "xc2.p23.map.f08"),
        ("gormott g02 lookout", 6, -397.200, 27.430, 279.780, 7, "xc2.p23.map.g02"),
        ("gormott g05 spine", 6, 65.000, 84.100, -535.500, 8, "xc2.p23.map.g05"),
    ]
    for label, map_id, x, y, z, idx, map_key in cases:
        put(map_id, x, y, z)
        put(map_id, x, y, z)
        sn = s.snap
        ck(sn.get("xc2.p23.candidate") == idx and sn.get("xc2.p23.marker.valid") == 1 and
           sn.get("xc2.p23.marker.map") == sn.get(map_key) and
           sn.get("xc2.p23.reason_name") in ("SWITCHED", "LOCATION_UPDATED"),
           label + " interior sample confirms and draws on its own P1 map",
           (sn.get("xc2.p23.candidate"), sn.get("xc2.p23.reason_name"),
            sn.get("xc2.p23.marker.map"), sn.get(map_key)))
        s.shot("p26_follow_" + label.replace(" ", "_"), sample=False)
        # Switching between evidence windows obeys the inherited 3.5 s cooldown.
        time.sleep(3.6)

    out_cases = [
        ("f05", 3, 4.089, 27.423, 6.806, "OUTSIDE_VERIFIED"),
        ("f06", 3, 19.150, 37.390, 3.369, "OUTSIDE_VERIFIED"),
        ("gormott c03", 6, 175.000, -8.500, 211.000, "OUTSIDE_VERIFIED"),
        ("f07", 3, 9.500, -6.000, 12.000, "OUTSIDE_VERIFIED"),
        ("f08", 3, 71.000, -7.740, -12.000, "OUTSIDE_VERIFIED"),
        ("gormott g02 lookout", 6, -395.000, 27.430, 279.200, "OUTSIDE_VERIFIED"),
        ("gormott g05 spine", 6, 65.000, 84.100, -539.000, "OUTSIDE_VERIFIED"),
    ]
    for label, map_id, x, y, z, reason in out_cases:
        put(map_id, x, y, z)
        sn = s.snap
        ck(sn.get("xc2.p23.marker.valid") == 0 and sn.get("xc2.p23.classify_name") == reason and
           sn.get("xc2.follow.location") == 0,
           label + " outside evidence envelope clears immediately",
           (sn.get("xc2.p23.classify_name"), sn.get("xc2.follow.reason_name"), sn.get("xc2.p23.marker.valid")))

    put(3, 4.0, 0.0, 8.5)
    ck(s.snap.get("xc2.p23.classify_name") == "LAYER_UNVERIFIED" and
       s.snap.get("xc2.p23.marker.valid") == 0,
       "map 3 Y gap remains LAYER_UNVERIFIED")
    put(21, 515.536, -322.141, -1559.417)
    ck(s.snap.get("xc2.p23.classify_name") == "RAW_MAP_UNSUPPORTED" and
       s.snap.get("xc2.p23.marker.valid") == 0,
       "world-tree map 21 remains RAW_MAP_UNSUPPORTED")
    put(6, 159.0, -8.5, 211.0)
    put(6, 159.0, -8.5, 211.0)
    ck(s.snap.get("xc2.p23.reason_name") in ("LOCATION_UPDATED", "SWITCHED") and
       s.snap.get("xc2.p23.marker.valid") == 1,
       "two valid Gormott samples restore after cleared samples")

    failed = [c for c in checks if not c["ok"]]
    (out / "p3-windows-report.json").write_text(
        json.dumps({"checks": checks, "failed": len(failed)}, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8")
    print(f"P3 WINDOWS {'PASS' if not failed else 'FAIL'}: {len(checks)-len(failed)}/{len(checks)}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())

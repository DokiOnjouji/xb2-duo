#!/usr/bin/env python3
"""Adapt the earlier Eden nine-window *input recipe* to Peanuts Native 0.2.3 controls.

Only timing/gesture directions come from the prior log; all screenshots are newly captured
from the P4 .2 session on Peanuts.  The coordinate map below mirrors the visible Peanuts
overlay (A 1848,680; X 1737,583; B 1738,770; D-pad 470,968/792; plus 1858,915; left stick
170,682) against the Eden overlay used by the recipe.  Start state is the imported user
save at World Tree interior (unknown map), matching the recipe's 11:26:41 start.
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import p4_device as dev  # noqa: E402

SOURCE = (Path(__file__).resolve().parents[2] / "plugins-p3/evidence"
          "/20261226-1118-eden-r100-nine-window/actions.jsonl")
START = "2026-12-26T11:26:41"
END = "2026-12-26T12:05:00"


def near(x, y, cx, cy, tol=35):
    return abs(x - cx) <= tol and abs(y - cy) <= tol


def translate(args):
    """Return Peanuts args for one prior Eden display-0/2 input."""
    a = [str(x) for x in args]
    if len(a) < 4:
        return a
    disp = a[1]
    if disp == "2":
        return a
    kind = a[2]
    nums = [int(x) for x in a[3:]]
    if kind == "tap":
        return a
    if kind != "swipe":
        return a
    x1, y1, x2, y2, ms = nums[:5]
    if x1 == x2 and y1 == y2:
        if near(x1, y1, 1468, 860):
            return ["-d", "0", "tap", "1848", "680"]
        if near(x1, y1, 1375, 735):
            return ["-d", "0", "tap", "1737", "583"]
        if near(x1, y1, 1375, 970):
            return ["-d", "0", "tap", "1738", "770"]
        if near(x1, y1, 1035, 1022):
            return ["-d", "0", "tap", "1858", "915"]
        if near(x1, y1, 498, 948, 28):
            return ["-d", "0", "tap", "470", "968"]
        if near(x1, y1, 498, 780, 28):
            return ["-d", "0", "tap", "470", "792"]
        if near(x1, y1, 587, 852, 30):
            return ["-d", "0", "tap", "587", "852"]
        if near(x1, y1, 1670, 450, 35):
            return ["-d", "0", "tap", "1838", "220"]
        return a
    if near(x1, y1, 192, 724, 35):
        dx, dy = x2 - 192, y2 - 724
        ex, ey = 170, 682
        if abs(dx) < 45 and dy < -35:
            ex, ey = 170, 540
        elif dx < -45 and abs(dy) < 45:
            ex, ey = 35, 682
        elif dx > 45 and abs(dy) < 45:
            ex, ey = 310, 682
        elif dx < -45 and dy < -35:
            ex, ey = 60, 580
        elif dx > 45 and dy < -35:
            ex, ey = 310, 580
        elif abs(dx) < 45 and dy > 35:
            ex, ey = 170, 810
        return ["-d", "0", "swipe", str(170), str(682), str(ex), str(ey), str(ms)]
    return a


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    rows = [json.loads(line) for line in SOURCE.read_text(encoding="utf-8").splitlines() if line.strip()]
    events = [r for r in rows if START <= r.get("at", "") < END and r.get("kind") in ("input", "shot")]
    if not events:
        raise SystemExit("no replay events")
    if args.dry_run:
        seen = {}
        for ev in events:
            if ev["kind"] == "input":
                k = (tuple(map(str, ev["args"])), tuple(translate(ev["args"])))
                seen[k] = seen.get(k, 0) + 1
        for (src, dst), n in sorted(seen.items(), key=lambda x: -x[1]):
            print(n, src, "=>", dst)
        return 0
    t0 = datetime.fromisoformat(events[0]["at"])
    real0 = time.monotonic()
    done = {"input": 0, "shot": 0, "errors": []}
    log = (dev.RUN / "replay-peanuts-adapted.log").open("a", encoding="utf-8")
    for idx, ev in enumerate(events):
        orig = datetime.fromisoformat(ev["at"])
        target = real0 + (orig - t0).total_seconds()
        delay = target - time.monotonic()
        if delay > 0:
            time.sleep(delay)
        msg = f"{idx + 1}/{len(events)} {ev['at'][11:23]} {ev['kind']}"
        try:
            if ev["kind"] == "input":
                mapped = translate(ev["args"])
                rc, out, err = dev.shell("input " + " ".join(mapped))
                dev.action({"kind": "p4-peanuts-replay-input", "source_at": ev["at"],
                            "source_args": ev["args"], "mapped_args": mapped, "rc": rc})
                done["input"] += 1
                msg += " " + " ".join(mapped) + f" rc={rc} lag={time.monotonic() - target:.2f}s"
            else:
                displays = ev.get("displays") or [0, 2]
                recs = dev.shot("p4p-" + ev["label"], displays)
                done["shot"] += 1
                msg += " " + ev["label"] + f" bytes={[r['bytes'] for r in recs]} lag={time.monotonic() - target:.2f}s"
        except Exception as exc:
            done["errors"].append({"index": idx, "event": ev, "error": repr(exc)})
            msg += f" ERROR {exc!r}"
        print(msg, flush=True)
        log.write(msg + "\n")
        log.flush()
    done["schema"] = "xc2duo-p4-peanuts-adapted-replay@1"
    done["source_recipe"] = SOURCE.as_posix()
    done["source_range"] = [START, END]
    done["elapsed_seconds"] = round(time.monotonic() - real0, 1)
    (dev.RUN / "analysis/peanuts-nine-window-replay.json").write_text(
        json.dumps(done, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    log.close()
    print("DONE", json.dumps(done, ensure_ascii=False), flush=True)
    return 0 if not done["errors"] else 1


if __name__ == "__main__":
    raise SystemExit(main())

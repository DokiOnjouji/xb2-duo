#!/usr/bin/env python3
"""Replay the normal-input timeline from the earlier Eden 1.0.0 nine-window run.

Only prior *input timing and coordinates* are reused as a navigation recipe.  Every screenshot
written by this script is newly captured from the P4 .2 session; no prior image is copied or
reported as P4 evidence.  The replay starts at the point where the current Eden save was left:
f08 arrival (matches 2026-12-26 11:28:30 state).
"""
from __future__ import annotations

import json
import sys
import time
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import p4_device as dev  # noqa: E402

SOURCE = (Path(__file__).resolve().parents[2] / "plugins-p3/evidence"
          "/20261226-1118-eden-r100-nine-window/actions.jsonl")
START = "2026-12-26T11:28:31"
END = "2026-12-26T12:05:00"


def main() -> int:
    rows = [json.loads(line) for line in SOURCE.read_text(encoding="utf-8").splitlines() if line.strip()]
    events = [r for r in rows if START <= r.get("at", "") < END and r.get("kind") in ("input", "shot")]
    if not events:
        raise SystemExit("no replay events")
    t0 = datetime.fromisoformat(events[0]["at"])
    real0 = time.monotonic()
    done = {"input": 0, "shot": 0, "errors": []}
    log = (dev.RUN / "replay-eden-r100.log").open("a", encoding="utf-8")
    for idx, ev in enumerate(events):
        orig = datetime.fromisoformat(ev["at"])
        target = real0 + (orig - t0).total_seconds()
        delay = target - time.monotonic()
        if delay > 0:
            time.sleep(delay)
        msg = f"{idx + 1}/{len(events)} {ev['at'][11:23]} {ev['kind']}"
        try:
            if ev["kind"] == "input":
                args = [str(x) for x in ev["args"]]
                rc, out, err = dev.shell("input " + " ".join(args))
                dev.action({"kind": "p4-replay-input", "source_at": ev["at"], "args": args, "rc": rc})
                done["input"] += 1
                msg += " " + " ".join(args) + f" rc={rc} lag={time.monotonic() - target:.2f}s"
            else:
                displays = ev.get("displays") or [0, 2]
                recs = dev.shot("p4-" + ev["label"], displays)
                done["shot"] += 1
                msg += " " + ev["label"] + f" bytes={[r['bytes'] for r in recs]} lag={time.monotonic() - target:.2f}s"
        except Exception as exc:  # preserve all remaining timeline evidence
            done["errors"].append({"index": idx, "event": ev, "error": repr(exc)})
            msg += f" ERROR {exc!r}"
        print(msg, flush=True)
        log.write(msg + "\n")
        log.flush()
    done["schema"] = "xc2duo-p4-eden-replay@1"
    done["source_recipe"] = SOURCE.as_posix()
    done["source_range"] = [START, END]
    done["elapsed_seconds"] = round(time.monotonic() - real0, 1)
    (dev.RUN / "analysis/eden-nine-window-replay.json").write_text(
        json.dumps(done, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    log.close()
    print("DONE", json.dumps(done, ensure_ascii=False), flush=True)
    return 0 if not done["errors"] else 1


if __name__ == "__main__":
    raise SystemExit(main())

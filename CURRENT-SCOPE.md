# Current delivery scope (P4.17, updated 2026-12-30 HKT)

The latest user instruction is binding and supersedes the earlier `.16` scope lock:

- **Implement in this version:** local manual treasure-chest opened/unopened state with the confirmed
  P4.16 five-column chest table, plus zoom-out clustering / zoom-in splitting into independent offline points.
- **Zoom:** aggregate below 1.80×, split to one marker per visible offline point at/above 1.80×, collapse
  back only at/below 1.70× (hysteresis). No 16/32/64 adaptive grid, no zoom bar, no extra APK, no player
  position, runtime coordinates, game memory or save access.
- **Chest table:** five columns `掉落物 / 数量 / 场景技能等级要求 / 出现条件 / 标记打开`; skill, condition and
  mark-open are chest-level merged cells drawn once per chest, never repeated per drop row. Each chest has
  its own toggle button; the old shared bottom manual footer and prev/next selector are removed.
- **Collect tables:** keep the confirmed P4.15 nine-column per-type tables unchanged.
- **Do not touch:** docs pages, quests/enemies/collect/salvage documentation indexes, `point-details.bin`,
  90 basemap rasters, location/following features. Do not restore positioning.
- **Delivery:** `.17` is an independent candidate in `out/`; `.15`, `.16`, `plugins-p3` and the frozen `.16`
  manual-only evidence remain untouched. Device acceptance must be real ADB on Peanuts QA and Eden Duo;
  host-sim and WSL remain prohibited. No handheld reboot; low-memory recovery may clear background apps only.
- The old P417 design notes are superseded by [P417-DESIGN.md](docs/P417-DESIGN.md) and
  [P417-DATA-KEYS.md](docs/P417-DATA-KEYS.md) (two-mode hysteresis, not the earlier 16/32/64 proposal).

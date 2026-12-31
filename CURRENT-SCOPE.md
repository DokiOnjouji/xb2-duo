# Current delivery scope (P4.18.26, updated 2026-12-31 HKT)

The P4.18 delivery line is implemented on the frozen P4.17 map/chest baseline.

- **Docs preview scope:** offline documentation home, category browsing, detail
  sections/tables, search, keyboard live preview, task/guide/enemy/NPC/blade/
  chest/collect/salvage/item/weapon/shop/mercenary/affinity/challenge/flower-part
  surfaces, and the docs-side chest/collect/salvage map navigation and popups.
- **Search and hidden rule:** `guide-catalog.json` hides 101 records (93 base +
  8 Torna). Every docs search entry and its paging/count/preview paths use the
  visible `doc-index` membership (8,833 records). `open_detail()` and
  `open_detail_from_map()` share the same visibility guard. The rule fails
  closed when the visible index is unavailable.
- **Map baseline:** 90 offline basemaps, 94 frozen P4.17 map package members and
  17 frozen map source/tool/spec files remain unchanged. P4.16 chest marks and
  P4.17 zoom split/re-aggregation remain in place.
- **Do not add or restore:** player position, runtime coordinate reads, memory or
  save access, follow/auto-tracking, extra APKs, 16/32/64 adaptive zoom grids,
  or task-progress/map-character tracking.
- **Validated hosts:** official Peanuts 0.2.3 (`dev.nxnative.android.peanuts`)
  and Eden Duo 1.4.2 (`dev.igawa6.edenduo`), serial order Peanuts then Eden.
  Host-sim and WSL are development aids, not release acceptance evidence.
- **Known data boundary:** item rarity is displayed only where the source record
  has a rarity field; missing source values are not fabricated. Documentation
  entries with no map point do not show an active map jump.
- **Release identity:** `.26` is candidate
  `0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip`, ZIP size 40,109,810 B,
  SHA-256 `07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11`;
  module size 237,832 B, SHA-256
  `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`.
  `.26` is attached to the new `0.0.2-rc` pre-release and the retained
  `0.01-rc` pre-release (the same accepted ZIP bytes); `.25`, `.24` and `.17`
  are documented rollback targets and are not attached.

Design and implementation references: [P418-DOCS-IA-AND-VISUAL-DESIGN.md](docs/P418-DOCS-IA-AND-VISUAL-DESIGN.md),
[P418-IA3-CONFIRMED-VISUAL-SPEC.md](docs/P418-IA3-CONFIRMED-VISUAL-SPEC.md), and the
acceptance evidence index at [evidence/README.md](evidence/README.md).

/* P4.18 documentation helpers: offline chest cluster grouping for the docs
 * collection/detail popup.  Map files/state/filters are only read, never changed. */
#ifndef XC2_DOCS18_H
#define XC2_DOCS18_H

#define D18_MAX_CLUSTER_CHESTS 16

typedef struct {
    int pid;
    int entry_id;
} D18ChestRef;

/* Enumerate the chest table entries in one 16x16 map cell (all filters ignored,
 * offline P1 map data only).  Same ordering as xm_map_cell_entries_grid_ex:
 * category, point id, entry id. */
int d18_chest_cluster(int map, int cx, int cy, D18ChestRef *out, int max);

/* Pick the map point/cluster that the docs list should open for this chest
 * entry: first referenced point whose 16x16 cell has at least two chest
 * entries; otherwise its first referenced point.  Returns 1 and fills map/cx/cy
 * when the entry has any map point; 0 when it has no map mapping. */
int d18_find_chest_cluster(int entry_id, int *map, int *cx, int *cy);

/* Same cell coordinate rule as xm_map_cell_entries_grid_ex / the map UI. */
int d18_cell_of(float x, float y, int *cx, int *cy);

/* Docs chest detail layout helpers shared by renderer and tap handler.  Width
 * measurement uses the already-loaded PFI1 font and the same pixel glyphs as
 * the docs renderer; no map state is read. */
int d18_wrap_count_px(const char *text, int maxw, int px);
int d18_chest_detail_body_h(int entry_id, int ui_w);

/* P4.18 Phase 1: docs map hub data.  Only offline P1 map tables and the
 * visible doc-index are read.  Map files and map filter state are untouched.
 * Categories: bucket 2=enemy, 3=chest, 4=collect, 5=NPC, 9=salvage. */
int d18_region_visible_count(int bucket);
int d18_region_visible_group(int bucket, int visible_index);
int d18_region_visible_groups(int bucket, int *out, int max);
int d18_entry_area_group(int entry_id);
int d18_maps_for_region(int bucket, int area_group, int edition,
                        int *maps, int *points, int *entries, int max);
int d18_map_point_doc_entries(int map, int pid, int bucket, int area_group,
                              int *ids, int max);
int d18_map_point_match(int map, int pid, int bucket, int area_group,
                        int *entry_count, int *first_entry);
int d18_map_has_target(int map, int target_id);
void d18_map_content_rect(int map, int panel_x, int panel_y, int panel_w, int panel_h,
                          int *cx, int *cy, int *cw, int *ch);

#endif

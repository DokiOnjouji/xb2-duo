/* P4.15/P4.17 unified map popup tables: nine-column collect grids and
 * five-column chest tables with chest-level skill/condition/mark cells.
 * Data comes only from the audited map-popup point-details resource; docs
 * pages never depend on this module. */
#include "xc2_p415_popup.h"
#include "xc2_app.h"
#include "xc2_p4map.h"
#include "xc2_p4docs.h"

extern int strcmp(const char *a, const char *b);
extern int snprintf(char *buf, size_t n, const char *fmt, ...);
extern void *memset(void *dst, int c, size_t n);

typedef struct {
    int pad_x, pad_y;
    int top_bar, subtitle_h;
    int sec_title_h, head_h, row_h, req_line_h, gap;
    int title_font, subtitle_font, sec_font, chest_title_font;
    int table_font, req_font, close_font;
} P415Profile;

/* From spacious (reference-like) to compact; p415_metrics selects the first
 * profile whose natural content height fits the 700px map viewport. */
static const P415Profile kProfiles[] = {
    {26, 14, 40, 24, 30, 40, 60, 24, 10, 26, 15, 20, 22, 17, 15, 16},
    {22, 12, 36, 22, 26, 34, 50, 21, 8,  22, 14, 18, 20, 16, 14, 15},
    {18, 10, 32, 20, 22, 30, 42, 19, 6,  20, 13, 16, 18, 15, 13, 14},
    {14, 8,  28, 16, 19, 26, 34, 16, 5,  18, 12, 15, 16, 14, 12, 13},
    {10, 6,  24, 14, 16, 22, 28, 14, 4,  16, 11, 13, 14, 13, 11, 12},
    {8,  3,  18, 10, 13, 17, 22, 11, 2,  13, 9,  11, 12, 11, 9,  10},
};

static int section_rank(int kind) {
    if (kind == P415_SECTION_COLLECT) return 0;
    if (kind == P415_SECTION_CHEST) return 1;
    return 2;
}

static int is_group(int entry_id, const char *name) {
    const char *g = xm_entry_group(entry_id);
    return g && g[0] && strcmp(g, name) == 0;
}

int p415_entry_kind(int entry_id) {
    if (is_group(entry_id, "采集点")) return 1;
    if (is_group(entry_id, "宝箱")) return 2;
    return 0;
}

int p415_rarity_code(const char *rarity) {
    if (!rarity || !rarity[0]) return P415_RARITY_DEFAULT;
    if (strcmp(rarity, "普通") == 0) return P415_RARITY_COMMON;
    if (strcmp(rarity, "稀有") == 0) return P415_RARITY_RARE;
    if (strcmp(rarity, "史诗") == 0) return P415_RARITY_EPIC;
    if (strcmp(rarity, "贵重品") == 0) return P415_RARITY_VALUABLE;
    if (strcmp(rarity, "金币") == 0) return P415_RARITY_VALUABLE;
    return P415_RARITY_DEFAULT;
}

static int popup_p4d_local_state(int entry_id) {
    P4dEntry de;
    if (!p4d_entry_info(entry_id, &de)) return 0;
    int hs = de.sub && de.sub[0];
    int ha = de.area && de.area[0];
    if (hs && ha) return 2;
    return (hs || ha) ? 1 : 0;
}

int p415_entry_state(int entry_id, int category) {
    (void)category;
    int kind = p415_entry_kind(entry_id);
    if (kind == 1 || kind == 2) {
        P4mPointDetail d;
        if (p4m_point_detail(entry_id, &d) && d.kind == kind) return d.status;
        return 0;
    }
    return popup_p4d_local_state(entry_id);
}

const char *p415_state_label(int state) {
    if (state == 2) return "完整";
    if (state == 1) return "部分";
    return "本地资料未收录";
}

void p415_entry_type_label(int entry_id, int category, char *buf, size_t cap) {
    const char *base = xm_category_name(category);
    if (!base) base = "";
    if (!buf || cap == 0) return;
    buf[0] = 0;
    const char *sub = 0;
    int kind = p415_entry_kind(entry_id);
    if (kind == 1 || kind == 2) {
        P4mPointDetail d;
        if (p4m_point_detail(entry_id, &d) && d.kind == kind && d.sub_len > 0) sub = d.sub;
    } else {
        P4dEntry de;
        if (p4d_entry_info(entry_id, &de) && de.sub && de.sub[0]) sub = de.sub;
    }
    if (sub && sub[0] && strcmp(sub, base) != 0)
        snprintf(buf, cap, "%s · %s", base, sub);
    else
        snprintf(buf, cap, "%s", base);
}

void p415_collect_label(int entry_id, char *buf, size_t cap) {
    if (!buf || cap == 0) return;
    buf[0] = 0;
    const char *name = xm_entry_name(entry_id);
    if (!name) name = "";
    const char *slash = 0;
    for (const char *p = name; *p; ++p)
        if (*p == '/') slash = p;
    if (slash && slash[1]) name = slash + 1;
    snprintf(buf, cap, "%s", name[0] ? name : "未命名条目");
}

int p415_chest_rows(int entry_id, P415ChestRow *rows, int max_rows) {
    if (!rows || max_rows <= 0) return 0;
    P4mPointDetail d;
    if (!p4m_point_detail(entry_id, &d) || d.kind != 2 || d.item_count <= 0) return 0;
    int nr = 0;
    for (int i = 0; i < d.item_count && nr < max_rows; ++i) {
        P4mPointItemView it;
        if (!p4m_point_item(&d, i, &it)) continue;
        rows[nr].qty = it.qty ? it.qty : "";
        rows[nr].item = it;
        ++nr;
    }
    return nr;
}

int p415_section_table_rows(const P415Section *sec) {
    if (!sec) return 0;
    return sec->rows > 0 ? sec->rows : 1;
}

static int section_before(const P415Section *a, const P415Section *b) {
    int ar = section_rank(a->kind), br = section_rank(b->kind);
    if (ar != br) return ar < br;
    char ab[96], bb[96];
    if (a->kind == P415_SECTION_COLLECT) {
        p415_collect_label(a->entry_id, ab, sizeof(ab));
        p415_collect_label(b->entry_id, bb, sizeof(bb));
    } else {
        const char *an = xm_entry_name(a->entry_id);
        const char *bn = xm_entry_name(b->entry_id);
        snprintf(ab, sizeof(ab), "%s", an ? an : "");
        snprintf(bb, sizeof(bb), "%s", bn ? bn : "");
    }
    int c = strcmp(ab, bb);
    if (c != 0) return c < 0;
    return a->entry_id < b->entry_id;
}

static int popup_entry_category(int entry_id) {
    const char *grp = xm_entry_group(entry_id);
    if (!grp || !grp[0]) return -1;
    for (int cat = 0; cat < 5; ++cat) {
        const char *name = xm_category_name(cat);
        if (name && strcmp(name, grp) == 0) return cat;
    }
    return -1;
}

static int entry_before(const XmMapCellEntry *a, const XmMapCellEntry *b) {
    if (a->category != b->category) return a->category < b->category;
    if (a->pid != b->pid) return a->pid < b->pid;
    return a->entry_id < b->entry_id;
}

static int p415_build_layout(const XmMapCellEntry *entries, int got, int total_points,
                             P415Section *sections, int max_sections, P415Summary *summary) {
    if (summary) memset(summary, 0, sizeof(*summary));
    if (max_sections < 0) max_sections = 0;
    if (!entries || got <= 0) return 0;
    P415Section tmp[P415_TABLE_MAX_SECTIONS];
    int nr = 0;
    for (int i = 0; i < got; ++i) {
        int eid = entries[i].entry_id;
        int seen = 0;
        for (int k = 0; k < nr; ++k)
            if (tmp[k].entry_id == eid) { seen = 1; break; }
        if (seen) continue;
        if (nr >= P415_TABLE_MAX_SECTIONS) break;
        int kind = p415_entry_kind(eid);
        tmp[nr].kind = kind == 1 ? P415_SECTION_COLLECT :
                       (kind == 2 ? P415_SECTION_CHEST : P415_SECTION_OTHER);
        tmp[nr].entry_id = eid;
        tmp[nr].pid = entries[i].pid;
        tmp[nr].category = entries[i].category;
        tmp[nr].rows = 1;
        ++nr;
    }
    for (int i = 1; i < nr; ++i) {
        P415Section cur = tmp[i];
        int j = i - 1;
        while (j >= 0 && section_before(&cur, &tmp[j])) {
            tmp[j + 1] = tmp[j];
            --j;
        }
        tmp[j + 1] = cur;
    }
    int collect = 0, chest = 0, other = 0, collect_rows = 0, chest_rows = 0;
    for (int i = 0; i < nr; ++i) {
        if (tmp[i].kind == P415_SECTION_COLLECT) {
            ++collect;
            P4mPointDetail d;
            int items = 0;
            if (p4m_point_detail(tmp[i].entry_id, &d) && d.kind == 1) items = d.item_count;
            int rows = (items + P415_TABLE_PAIRS - 1) / P415_TABLE_PAIRS;
            if (rows < 1) rows = 1;
            if (rows > P415_TABLE_MAX_SECTIONS) rows = P415_TABLE_MAX_SECTIONS;
            tmp[i].rows = rows;
            collect_rows += rows;
        } else if (tmp[i].kind == P415_SECTION_CHEST) {
            ++chest;
            P415ChestRow cr[P415_CHEST_MAX_ROWS];
            int rows = p415_chest_rows(tmp[i].entry_id, cr, P415_CHEST_MAX_ROWS);
            if (rows < 1) rows = 1;
            tmp[i].rows = rows;
            chest_rows += rows;
        } else {
            ++other;
        }
    }
    if (summary) {
        summary->collect = collect;
        summary->chest = chest;
        summary->other = other;
        summary->collect_rows = collect_rows;
        summary->chest_rows = chest_rows;
        summary->total_entries = nr;
        summary->points = total_points > 0 ? total_points : 0;
    }
    int n = nr < max_sections ? nr : max_sections;
    if (sections && n > 0) {
        for (int i = 0; i < n; ++i) sections[i] = tmp[i];
    }
    return n;
}

int p415_layout_grid(int map, int grid, int cx, int cy, const XmMapFilter *filter,
                     P415Section *sections, int max_sections, P415Summary *summary) {
    XmMapCellEntry entries[64];
    int total_entries = 0, total_points = 0;
    int got = xm_map_cell_entries_grid_ex(map, grid, cx, cy, filter, entries, 64,
                                          &total_entries, &total_points);
    return p415_build_layout(entries, got, total_points, sections, max_sections, summary);
}

int p415_layout_point(int map, int pid, const XmMapFilter *filter,
                      P415Section *sections, int max_sections, P415Summary *summary) {
    XmMapCellEntry entries[64];
    int got = 0;
    int ids[32];
    int ne = xm_point_entries_ex(map, pid, filter, ids, 32);
    for (int i = 0; i < ne && got < 64; ++i) {
        int cat = popup_entry_category(ids[i]);
        if (cat < 0) continue;
        entries[got].pid = pid;
        entries[got].entry_id = ids[i];
        entries[got].category = cat;
        ++got;
    }
    for (int i = 1; i < got; ++i) {
        XmMapCellEntry cur = entries[i];
        int j = i - 1;
        while (j >= 0 && entry_before(&cur, &entries[j])) {
            entries[j + 1] = entries[j];
            --j;
        }
        entries[j + 1] = cur;
    }
    return p415_build_layout(entries, got, got > 0 ? 1 : 0, sections, max_sections, summary);
}

int p415_layout(int map, int cx, int cy, const XmMapFilter *filter,
                P415Section *sections, int max_sections, P415Summary *summary) {
    return p415_layout_grid(map, 16, cx, cy, filter, sections, max_sections, summary);
}

static int profile_height(const P415Profile *p, const P415Summary *s) {
    int h = 2 * p->pad_y + p->top_bar;
    if (s->collect > 0) h += p->subtitle_h;
    h += s->collect * (p->sec_title_h + p->head_h + p->gap) +
         s->collect_rows * p->row_h;
    h += s->chest * (p->sec_title_h + p->head_h + p->gap) +
         s->chest_rows * p->row_h;
    if (s->other > 0)
        h += p->sec_title_h + p->head_h + p->gap + s->other * p->row_h;
    return h;
}

void p415_metrics_fit(int ui_w, const P415Summary *summary, int max_table_h,
                      P415Metrics *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    P415Summary empty;
    if (!summary) {
        memset(&empty, 0, sizeof(empty));
        summary = &empty;
    }
    int nprof = (int)(sizeof(kProfiles) / sizeof(kProfiles[0]));
    int chosen = nprof - 1;
    int natural = 0;
    if (max_table_h < 40) max_table_h = 40;
    if (max_table_h > XC2_TABLE_MAX_H) max_table_h = XC2_TABLE_MAX_H;
    for (int i = 0; i < nprof; ++i) {
        int h = profile_height(&kProfiles[i], summary);
        if (h <= max_table_h) {
            chosen = i;
            natural = h;
            break;
        }
        natural = h;
    }
    const P415Profile *p = &kProfiles[chosen];
    int vw = xc2_map_view_w(ui_w);
    int pw = vw - 16;
    if (pw > XC2_TABLE_MAX_W) pw = XC2_TABLE_MAX_W;
    if (pw < 320) pw = vw - 4;
    if (pw < 200) pw = 200;
    int ph = natural;
    if (ph > max_table_h) ph = max_table_h;
    if (ph < 40) ph = 40;
    out->popup_w = pw;
    out->popup_h = ph;
    out->natural_h = natural;
    out->pad_x = p->pad_x;
    out->pad_y = p->pad_y;
    out->top_bar = p->top_bar;
    out->subtitle_h = p->subtitle_h;
    out->sec_title_h = p->sec_title_h;
    out->head_h = p->head_h;
    out->row_h = p->row_h;
    out->req_line_h = p->req_line_h;
    out->gap = p->gap;
    out->table_w = pw - 2 * p->pad_x;
    out->title_font = p->title_font;
    out->subtitle_font = p->subtitle_font;
    out->sec_font = p->sec_font;
    out->chest_title_font = p->chest_title_font;
    out->table_font = p->table_font;
    out->req_font = p->req_font;
    out->close_font = p->close_font;
    out->profile = chosen;
    if (natural > ph) {
        int view_h = ph - 2 * p->pad_y;
        if (view_h < 1) view_h = 1;
        out->scroll_limit = natural - view_h;
    } else {
        out->scroll_limit = 0;
    }
}

void p415_metrics(int ui_w, const P415Summary *summary, P415Metrics *out) {
    p415_metrics_fit(ui_w, summary, XC2_TABLE_MAX_H, out);
}

void p415_col_span(const P415Metrics *m, int col, int cols, int *off, int *width) {
    int tw = m ? m->table_w : 0;
    if (cols <= 0) cols = 1;
    if (col < 0) col = 0;
    if (col > cols) col = cols;
    int a = (tw * col) / cols;
    int b = (tw * (col + 1)) / cols;
    if (off) *off = a;
    if (width) *width = b - a;
}

void p415_chest_col_span(const P415Metrics *m, int col, int *off, int *width) {
    static const int edges[P415_CHEST_COLS + 1] = {0, 31, 46, 70, 85, 100};
    int tw = m ? m->table_w : 0;
    if (col < 0) col = 0;
    if (col >= P415_CHEST_COLS) {
        if (off) *off = tw;
        if (width) *width = 0;
        return;
    }
    int a = (tw * edges[col]) / 100;
    int b = (tw * edges[col + 1]) / 100;
    if (off) *off = a;
    if (width) *width = b - a;
}

int p415_chest_button_layout(int px, int py, int scroll_off,
                             const P415Metrics *m, const P415Section *sections, int n,
                             const P415Summary *sum, P415ChestButton *out, int max) {
    if (!m || !sections || !out || max <= 0) return 0;
    int tx = px + m->pad_x;
    int y = py + m->pad_y - scroll_off + m->top_bar;
    if (sum && sum->collect > 0) y += m->subtitle_h;
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const P415Section *sec = &sections[i];
        if (sec->kind == P415_SECTION_OTHER) break;
        int rows = p415_section_table_rows(sec);
        y += m->sec_title_h;
        int grid_h = m->head_h + rows * m->row_h;
        if (sec->kind == P415_SECTION_COLLECT) {
            y += grid_h + m->gap;
            continue;
        }
        int off = 0, w = 0;
        p415_chest_col_span(m, P415_CHEST_COLS - 1, &off, &w);
        if (count < max) {
            out[count].entry_id = sec->entry_id;
            out[count].pid = sec->pid;
            out[count].x = tx + off;
            out[count].y = y + m->head_h;
            out[count].w = w;
            out[count].h = rows * m->row_h;
            ++count;
        }
        y += grid_h + m->gap;
    }
    return count;
}

void p415_close_rect(const P415Metrics *m, int px, int py,
                     int *x, int *y, int *w, int *h) {
    if (!m) return;
    int cw = 96, ch = 30;
    if (cw > m->popup_w / 5) cw = m->popup_w / 5;
    if (ch > m->top_bar - 4) ch = m->top_bar - 4;
    if (ch < 14) ch = 14;
    if (cw < 48) cw = 48;
    int cx = px + m->popup_w - m->pad_x - cw;
    int cy = py + (m->top_bar - ch) / 2;
    if (cy < py + 2) cy = py + 2;
    if (x) *x = cx;
    if (y) *y = cy;
    if (w) *w = cw;
    if (h) *h = ch;
}

int p415_scroll_limit(const P415Metrics *m) {
    return m ? m->scroll_limit : 0;
}

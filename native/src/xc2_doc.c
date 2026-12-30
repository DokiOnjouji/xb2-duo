/* Compose the displayed detail document (plain text) for a detail spec. */
#include "xc2_app.h"
#include "xc2_p4local.h"
#include "xc2_p4docs.h"

extern size_t strlen(const char *s);

static void append(char *out, int *len, int cap, const char *s) {
    if (!s || *len >= cap - 1) return;
    while (*s && *len < cap - 1) out[(*len)++] = *s++;
    out[*len] = 0;
}
static void append_ch(char *out, int *len, int cap, char c) {
    if (*len < cap - 1) {
        out[(*len)++] = c;
        out[*len] = 0;
    }
}

/* Structured blade text is a sequence of blocks whose first line is
 *   @@真实 h2 标题@@
 * followed by the deterministic readable body.  These helpers only parse the
 * module's own read-only resource; they never touch game memory. */
static const char *blade_line_end(const char *p) {
    while (p && *p && *p != '\n') ++p;
    return p;
}
static int blade_marker(const char *p, const char *e) {
    return e && p && e - p >= 5 && p[0] == '@' && p[1] == '@' && e[-1] == '@' && e[-2] == '@';
}

int xc2_blade_section_count(const char *text) {
    if (!text) return 0;
    int n = 0;
    for (const char *p = text; p && *p;) {
        const char *e = blade_line_end(p);
        if (blade_marker(p, e)) ++n;
        p = *e ? e + 1 : e;
    }
    return n;
}

int xc2_blade_section_name(const char *text, int index, char *out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (!text || index < 0) return 0;
    int n = 0;
    for (const char *p = text; p && *p;) {
        const char *e = blade_line_end(p);
        if (blade_marker(p, e)) {
            if (n++ == index) {
                int len = 0;
                for (const char *q = p + 2; q < e - 2 && len < cap - 1; ++q) out[len++] = *q;
                out[len] = 0;
                return len;
            }
        }
        p = *e ? e + 1 : e;
    }
    return 0;
}

int xc2_blade_section_body(const char *text, int index, char *out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (!text || index < 0) return 0;
    int n = 0;
    for (const char *p = text; p && *p;) {
        const char *e = blade_line_end(p);
        if (blade_marker(p, e) && n++ == index) {
            const char *b = *e ? e + 1 : e;
            const char *stop = b;
            while (stop && *stop) {
                const char *se = blade_line_end(stop);
                if (blade_marker(stop, se)) break;
                stop = *se ? se + 1 : se;
            }
            /* Do not include the next marker line, and trim only trailing blank lines. */
            while (stop > b && (stop[-1] == '\n' || stop[-1] == '\r')) --stop;
            int len = 0;
            for (const char *q = b; q < stop && len < cap - 1; ++q) out[len++] = *q;
            out[len] = 0;
            return len;
        }
        p = *e ? e + 1 : e;
    }
    return 0;
}

int xc2_detail_doc(const Xc2Spec *sp, char *out, int cap, int *has_spoiler) {
    int len = 0;
    if (!out || cap < 8) return 0;
    out[0] = 0;
    if (has_spoiler) *has_spoiler = 0;
    if (!sp) {
        append(out, &len, cap, "（没有条目）");
        return len;
    }
    Xc2EntryInfo info;
    if (!xm_entry_info(sp->detail_id, &info)) {
        append(out, &len, cap, "（条目不存在）");
        return len;
    }
    if (info.has_spoiler && has_spoiler) *has_spoiler = 1;
    const char *issue = xm_entry_issue(sp->detail_id);
    if (issue && issue[0]) {
        append(out, &len, cap, "缺文提示：");
        append(out, &len, cap, issue);
        append(out, &len, cap, "\n\n");
    }
    if (sp->detail_raw) {
        const char *raw = xm_entry_raw(sp->detail_id);
        if (raw && raw[0])
            append(out, &len, cap, raw);
        else
            append(out, &len, cap, "（本条目没有原文）");
        return len;
    }
    const char *local = p4l_text(sp->detail_id);
    if (local && local[0]) {
        P4dEntry dent;
        if (p4d_entry_info(sp->detail_id, &dent) && dent.bucket == 1 &&
            xc2_blade_section_count(local) > 0) {
            int idx = sp->detail_tab;
            if (idx < 0 || idx >= xc2_blade_section_count(local)) idx = 0;
            xc2_blade_section_body(local, idx, out, cap);
            return (int)strlen(out);
        }
        append(out, &len, cap, local);
        return len;
    }
    int ntab = xm_tab_count(sp->detail_id);
    int tab = sp->detail_tab;
    if (tab < 0 || tab >= ntab) tab = 0;
    int nb = ntab > 0 ? xm_tab_block_count(sp->detail_id, tab) : 0;
    for (int i = 0; i < nb; ++i) {
        Xc2Block b;
        if (!xm_tab_block(sp->detail_id, tab, i, &b)) continue;
        if (b.spoiler && !sp->detail_reveal) {
            if (has_spoiler) *has_spoiler = 1;
            append(out, &len, cap, "【剧透内容已遮挡】点按「剧透」按钮显示\n\n");
            continue;
        }
        if (b.title && b.title[0]) {
            append(out, &len, cap, "【");
            append(out, &len, cap, b.title);
            append(out, &len, cap, "】\n");
        }
        if (b.text && b.text[0]) append(out, &len, cap, b.text);
        if (len > 0 && out[len - 1] != '\n') append_ch(out, &len, cap, '\n');
        if (len < cap - 1) append_ch(out, &len, cap, '\n');
    }
    if (len == 0) append(out, &len, cap, "（本条目没有正文）");
    return len;
}

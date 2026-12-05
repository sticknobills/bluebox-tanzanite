/* Pads view 7a: folders in the file browser, Copy and Paste, Play (preview), the keyboard's CAPS and symbols
 * (2026-12-03). Included by pads_m4.c. Most of it lives in the second code block (pads4.ld, CAVE2). */

/* ------------------------------------------------------------------ paths */
/* Folders that never change: \Samples, \Projects, each project's folder, and its Samples folder. */
FN2 static int dir_protected(const char *p) {
    char c[4][64];
    unsigned n = 0;
    while (*p) {
        while (is_sep(*p)) p++;
        if (!*p) break;
        unsigned k = 0;
        for (; *p && !is_sep(*p); p++) if (n < 4u && k + 1u < sizeof c[0]) c[n][k++] = *p;
        if (n < 4u) c[n][k] = 0;
        n++;
    }
    if (!n) return 1;
    int proj = path_eq(c[0], "Projects");
    if (n == 1u) return proj || path_eq(c[0], "Samples");
    return proj && (n == 2u || (n == 3u && path_eq(c[2], "Samples")));
}
static int in_projects_root(struct pv_ui *u) {
    const char *f = u->folder;
    while (is_sep(*f)) f++;
    return path_eq(f, "Projects");
}
/* The highlighted row, if it is a folder: its name without the leading separator into b (256 bytes). */
FN2 static int hl_dir(struct pv_ui *u, char *b) {
    b[0] = 0;
    if (u->scanning || u->bsel >= u->list_count || !LIST_GET(FILE_LIST, u->bsel, b)) return 0;
    if (b[0] != '\\' || !b[1]) return 0;
    for (unsigned k = 0; k + 1u < 256u; k++) { b[k] = b[k + 1]; if (!b[k]) break; }
    return 1;
}
static uint32_t pads_under(struct pv_ui *u, const char *dir) {
    uint32_t m = 0;
    for (unsigned i = 0; i < PV_PADS; i++) if (u->pad[i].path[0] && path_under(u->pad[i].path, dir)) m |= 1u << i;
    return m;
}

/* ------------------------------------------------------------------ preview (Play) */
static int prev_open(void) {
    uint16_t slot = SC_SLOT_OF(CACHE, PV_PREV0);
    return slot < 64u && SC_SLOT(CACHE, slot)[SC_S_OPEN];
}
static int prev_allowed(struct pv_ui *u) {                    /* only while nothing plays or records */
    volatile struct pv_status *a = PV_STATUS;
    return a->magic == PV_MAGIC && !a->recording && !(a->playing & 0xffffu) &&
           !(PV_TRK->flags & PV_F_PLAYING) && !rec_busy(u);
}
FN2 static void prev_stop(struct pv_ui *u) {
    if (!u->pr_st) return;
    u->pr_ser = (u->pr_ser + 1u) & 0xffu;
    if (!u->pr_ser) u->pr_ser = 1;
    send(PV_MSG_PREV, u->pr_ser << 8);
    QUEUE_OPEN(STREAMER, PV_PREV0, 0, 1, 0);
    u->pr_st = 0;
}
static void prev_off(struct pv_ui *u) { prev_stop(u); if (u->pr_on) { u->pr_on = 0; u->dirty = 1; } }
static uint32_t prev_key(struct pv_ui *u) { return u->bsel | (u->scanning ? 1u << 31 : 0u); }
FN2 static void prev_toggle(struct pv_ui *u) {
    if (u->pr_on) { prev_off(u); return; }
    if (!prev_allowed(u)) { msg(u, "Stop to preview"); return; }
    u->pr_on = 1;
    u->pr_key = prev_key(u);
    u->pr_at = (GET_TICK() - 250u) | 1u;                      /* this file at once */
    u->dirty = 1;
}
/* Screen task, every pass. Each file plays once, when the selection has rested on it for 250 ms. */
FN2 static void prev_tick(struct pv_ui *u, uint32_t now) {
    if (!u->pr_on) return;
    if (!u->shown || u->mode != V_BROWSE || u->kb || u->act || u->confirm || !prev_allowed(u)) { prev_off(u); return; }
    uint32_t key = prev_key(u);
    if (key != u->pr_key) { u->pr_key = key; u->pr_at = now | 1u; prev_stop(u); return; }
    if (!u->pr_st) {
        char b[256];
        if (!u->pr_at || u->scanning || now - u->pr_at < 250u || prev_open()) return;
        u->pr_at = 0;
        if (!hl_file(u, b)) return;
        if (PV_STATUS->streams + 2u + PV_SLOTS_FOR_RECORDING > 64u) { msg(u, "Stream slots are full"); return; }
        join(u->pr_path, u->folder, b);
        u->pr_freq = (u->pr_freq & 0x7fu) + 1u;               /* the card task checks its format */
        u->rec_req = 1;
        QUEUE_OPEN(STREAMER, PV_PREV0, u->pr_path, 1, 0);
        u->pr_st = 1; u->pr_since = now;
        return;
    }
    if (u->pr_st == 1u) {
        uint32_t res = u->pr_fres;
        uint16_t slot = SC_SLOT_OF(CACHE, PV_PREV0);
        uint32_t len = prev_open() ? *(volatile uint32_t *)(SC_SLOT(CACHE, slot) + SC_S_LENGTH) : 0u;
        int got = (res & 0xffu) == u->pr_freq;
        if (got && (res >> 8) == 3u) { prev_stop(u); msg(u, "Wrong format"); return; }
        if (got && len) {
            u->pr_ser = (u->pr_ser + 1u) & 0xffu;
            if (!u->pr_ser) u->pr_ser = 1;
            u->pr_st = 2; u->pr_since = now; u->pr_sent = now; u->pr_ms = len / 48u + 400u;
            send(PV_MSG_PREV, u->pr_ser << 8 | 1u);
        } else if (now - u->pr_since > 3000u) { prev_stop(u); msg(u, "Cannot play file"); }
        return;
    }
    if (now - u->pr_since > u->pr_ms) { prev_stop(u); return; }   /* played once */
    if (now - u->pr_sent > 1000u) { u->pr_sent = now; send(PV_MSG_PREV, u->pr_ser << 8 | 1u); }
}

/* ------------------------------------------------------------------ the stock keyboard (every page that opens it) */
/* UIKeyboard's OnChildEvent (its class slot 0x0814C6EC). Stock: ^ toggles capitals until pressed again. Ours: one
 * capital, then off; ^ held 0.5 s locks (lit); a tap on a locked ^ unlocks. The digits page also shows symbols and
 * the backspace key. Symbols are only those a FAT name and the project's XML take unescaped; no '.', so no name can
 * be ".." (a folder above). */
#define KB_NATIVE ((int (*)(uint8_t *, uint16_t *))0x0813a975u)
#define KB_LAYOUT ((void (*)(uint8_t *, unsigned, unsigned))0x0813a615u)
#define BTN_TEXT ((void (*)(uint8_t *, const char *))0x0813820du)
#define BTN_ON ((void (*)(uint8_t *, unsigned))0x08138221u)
#define KB_LOWER(k) ((k)[0x1394])    /* 1 small letters; 0, as it starts, capitals (measured: emulator 2026-12-03) */
#define KB_ALPHA(k) ((k)[0x1395])
#define KB_ROW2 0x674u
#define KB_ROW3 0xc14u
#define KB_BTN 0xa0u
static void kb_slot(uint8_t *btn, unsigned slot, unsigned v) {
    (*(void (***)(uint8_t *, unsigned))btn)[slot](btn, v);
}
FN2 static void kb_layout(struct pv_ui *u, uint8_t *k) {
    KB_LAYOUT(k, KB_LOWER(k), KB_ALPHA(k));
    BTN_ON(k + KB_ROW3, u->kl_lock);
}
FN2 static void kb_symbols(uint8_t *k) {
    static const char sym[17] = "-_+=#@!,;()[]{}~";
    char t[2] = {0, 0};
    for (unsigned j = 0; j < 16u; j++) {                      /* nine keys of row 2, seven of row 3 (after ^) */
        uint8_t *btn = j < 9u ? k + KB_ROW2 + j * KB_BTN : k + KB_ROW3 + (j - 8u) * KB_BTN;
        t[0] = sym[j];
        BTN_TEXT(btn, t);                                     /* copied (UIText keeps 31 characters) */
        kb_slot(btn, 9, (uint8_t)sym[j]);
        kb_slot(btn, 11, 0);
    }
    kb_slot(k + KB_ROW3 + 8u * KB_BTN, 11, 0);                /* backspace */
}
FN2 int pads_kb_event(uint8_t *k, uint16_t *ev) {
    struct pv_ui *u = ui();
    uint32_t tag = (uint32_t)ev[6] | (uint32_t)ev[7] << 16;
    if (!u || (ev[0] != 1u && ev[0] != 2u)) return KB_NATIVE(k, ev);
    if (tag == 15u) {                                         /* ^ */
        if (ev[0] == 1u) { u->kl_kb = k; u->kl_page = *(uint8_t **)(u->root + 0x34); u->kl_at = GET_TICK() | 1u; return 1; }
        int held = !u->kl_at;                                 /* the lock came on while it was down */
        u->kl_at = 0;
        if (held) return 1;
        if (u->kl_lock) { u->kl_lock = 0; KB_LOWER(k) = 1; }
        else KB_LOWER(k) ^= 1u;
        kb_layout(u, k);
        return 1;
    }
    int r = KB_NATIVE(k, ev);
    if (ev[0] != 2u) return r;
    if (tag == 0x1001u) { if (KB_ALPHA(k)) kb_layout(u, k); else kb_symbols(k); }
    else if (tag >= 'A' && tag <= 'Z' && KB_ALPHA(k) && !KB_LOWER(k) && !u->kl_lock) { KB_LOWER(k) = 1; kb_layout(u, k); }
    return r;
}
FN2 static void kb_tick(struct pv_ui *u, uint32_t now) {
    if (u->kl_at && *(uint8_t **)(u->root + 0x34) != u->kl_page) u->kl_at = 0;   /* 7c: the page closed under the finger (review m-1) */
    if (!u->kl_at || now - u->kl_at < 500u || (int32_t)(now - u->kl_at) < 0) return;
    u->kl_at = 0;
    if (!u->kl_kb || !KB_ALPHA(u->kl_kb)) return;
    u->kl_lock = 1; KB_LOWER(u->kl_kb) = 0;
    kb_layout(u, u->kl_kb);
}

/* ------------------------------------------------------------------ card task: whole folders */
/* The next entry of the open u->dir into u->fno ("." and ".." skipped); 0 and an empty name at the end. */
static int dir_next(struct pv_ui *u) {
    for (;;) {
        int r = F_READDIR(u->dir, u->fno);
        const char *n = (const char *)(u->fno + FNO_NAME);
        if (r || !n[0]) return r;
        if (n[0] == '.' && (!n[1] || (n[1] == '.' && !n[2]))) continue;
        return 0;
    }
}
static void path_cut(char *p) { unsigned n = slen(p); while (n && !is_sep(p[n - 1])) n--; p[n ? n - 1u : 0u] = 0; }
static int path_add(char *p, const char *name) {
    if (slen(p) + 1u + slen(name) > 250u) return -6;
    sappend(p, "\\", 256);
    sappend(p, name, 256);
    return 0;
}
/* Folder u->ts and all in it, up to 16 entries a pass; base: the length of the top folder's path. */
FN2 static int tree_rm(struct pv_ui *u, int *err) {
    for (unsigned k = 0; k < 16u; k++) {
        const char *n = (const char *)(u->fno + FNO_NAME);
        int r = F_OPENDIR(u->dir, u->ts);
        if (!r) { r = dir_next(u); F_CLOSEDIR(u->dir); }
        if (!r && !n[0]) {
            r = F_UNLINK(u->ts);
            if (!r && slen(u->ts) <= u->tbase) { *err = 0; return 1; }
            if (!r) path_cut(u->ts);
        } else if (!r) {
            int isdir = (u->fno[FNO_ATTRIB] & AM_DIR) != 0;
            r = path_add(u->ts, n);
            if (!r && !isdir) { r = F_UNLINK(u->ts); path_cut(u->ts); }
        }
        if (r) { *err = r; return 1; }
    }
    return 0;
}
/* 7c: counts the files in folder job.src that are not WAV (the browser does not show them, Delete removes them), one
 * folder level a pass. The files a Mac adds (._name, .DS_Store) do not count. tidx[d]: 0 the folder's files not
 * counted yet, else the number of the next folder in it, from 1. Over 8 levels: an error, and nothing is asked. */
static int plain_name(const char *n) {
    unsigned k = slen(n);
    if (n[0] == '.' && n[1] == '_') return 0;
    if (path_eq(n, ".DS_Store")) return 0;
    return !(k > 4u && path_eq(n + k - 4u, ".wav"));
}
FN2 static int tree_count(struct pv_ui *u, int *err) {
    if (!u->tphase) {
        scopy(u->ts, u->job.src, sizeof u->ts);
        u->tother = 0; u->tdepth = 0; u->tidx[0] = 0; u->tphase = 1;
    }
    const char *n = (const char *)(u->fno + FNO_NAME);
    unsigned want = u->tidx[u->tdepth], dirs = 0;
    int r = F_OPENDIR(u->dir, u->ts), found = 0;
    if (!r) {
        for (;;) {
            r = dir_next(u);
            if (r || !n[0]) break;
            if (u->fno[FNO_ATTRIB] & AM_DIR) { if (want && ++dirs == want) { found = 1; break; } }
            else if (!want && plain_name(n)) u->tother++;
        }
        F_CLOSEDIR(u->dir);
    }
    if (!r && found) {
        u->tidx[u->tdepth]++;
        if (u->tdepth + 1u >= 8u) r = -7;
        else { r = path_add(u->ts, n); if (!r) u->tidx[++u->tdepth] = 0; }
    } else if (!r && !want) u->tidx[u->tdepth] = 1;
    else if (!r) {
        if (!u->tdepth) { u->tphase = 0; *err = 0; return 1; }
        u->tdepth--; path_cut(u->ts);
    }
    if (r) { u->tphase = 0; *err = r; return 1; }
    return 0;
}
static int job_copy(struct pv_ui *u, char *src, char *dst, uint32_t flags, int *err);
FN2 static int tree_cp(struct pv_ui *u, int *err) {
    int r = 0;
    if (u->tphase == 0) {                                     /* the copy's top folder, its name made unique */
        char base[256];
        scopy(base, u->job.dst, sizeof base);
        for (unsigned n = 1; n < 100u; n++) {
            if (n > 1u) unique_name(u->job.dst, base, n);
            r = F_MKDIR(u->job.dst);
            if (r != FR_EXIST) break;
        }
        if (r) { *err = r; return 1; }
        scopy(u->ts, u->job.src, sizeof u->ts);
        scopy(u->td, u->job.dst, sizeof u->td);
        u->tdepth = 0; u->tidx[0] = 0; u->tphase = 1;
        return 0;
    }
    if (u->tphase == 2) {                                     /* a file's pieces */
        if (!job_copy(u, u->ts, u->td, 0, &r)) return 0;
        path_cut(u->ts); path_cut(u->td);
        u->tidx[u->tdepth]++;
        u->tphase = 1;
    } else if (u->tphase == 1) {
        const char *n = (const char *)(u->fno + FNO_NAME);
        r = F_OPENDIR(u->dir, u->ts);
        if (!r) {
            for (unsigned k = 0; k <= u->tidx[u->tdepth] && !r; k++) { r = dir_next(u); if (!n[0]) break; }
            F_CLOSEDIR(u->dir);
        }
        if (!r && !n[0]) {
            if (!u->tdepth) { *err = 0; u->tphase = 0; return 1; }
            u->tdepth--; u->tidx[u->tdepth]++;
            path_cut(u->ts); path_cut(u->td);
        } else if (!r) {
            int isdir = (u->fno[FNO_ATTRIB] & AM_DIR) != 0;
            char nm[256];
            scopy(nm, n, sizeof nm);
            r = path_add(u->ts, nm);
            if (!r) { r = path_add(u->td, nm); }
            if (!r && isdir) {
                if (u->tdepth + 1u >= 8u) r = -7;
                else { r = F_MKDIR(u->td); if (!r) { u->tdepth++; u->tidx[u->tdepth] = 0; } }
            } else if (!r) u->tphase = 2;
        }
    } else {                                                  /* failed: the part copied goes again */
        int e = 0;
        if (!tree_rm(u, &e)) return 0;
        *err = u->terr; u->tphase = 0;
        return 1;
    }
    if (r) {
        u->terr = r;
        scopy(u->ts, u->job.dst, sizeof u->ts);
        u->tbase = slen(u->ts);
        u->tphase = 3;
    }
    return 0;
}

/* ------------------------------------------------------------------ File menu: New Folder, Copy, Paste, folders */
FN2 static void folder_item(struct pv_ui *u, unsigned k) {
    char name[256], path[256];
    if (k == FM_NEWDIR) {
        path[0] = 0;
        join(path, u->folder, "");                            /* ends in a separator: the keyboard opens empty */
        kb_open(u, KB_NEWDIR, path);
        return;
    }
    if (k == FM_PASTE) {
        char dst[256];
        u->menu = 0; u->dirty = 1;
        if (u->fc_dir && (path_eq(u->folder, u->fc_path) || path_under(u->folder, u->fc_path))) { msg(u, "Cannot paste in itself"); return; }
        if (slen(u->folder) + 8u + slen(base_name(u->fc_path)) > 250u) { msg(u, "Path too long"); return; }
        join(dst, u->folder, base_name(u->fc_path));
        act_start(u, ACT_PASTE, u->fc_path, dst, 0, J_UNIQUE);
        return;
    }
    int isdir = hl_dir(u, name);
    if (!isdir && !hl_file(u, name)) return;
    if (slen(u->folder) + 1u + slen(name) > 250u) { msg(u, "Path too long"); u->menu = 0; u->dirty = 1; return; }
    join(path, u->folder, name);
    if (k == FM_COPY) {
        scopy(u->fc_path, path, sizeof u->fc_path);
        u->fc_dir = (uint32_t)isdir;
        u->menu = 0; u->dirty = 1;
        msg(u, "Copied");
        return;
    }
    if (take_match(path, 1) || (k == FM_DELETE && (pads_under(u, path) || (u->clip.has && path_under(u->clip.path, path))))) {
        msg(u, "Folder in use"); u->menu = 0; u->dirty = 1; return;
    }
    if (k == FM_RENAME) { kb_open(u, KB_FRENAME, path); return; }
    if (k == FM_DELETE) {
        act_start(u, ACT_FCOUNT, path, "", 0, 0);             /* 7c: counted first, then the question (folder_done) */
    }
}
/* A path under old moves to the same place under new. Returns 0 if it would not fit. */
static int repath(char *p, const char *old, const char *new_) {
    char t[256];
    unsigned n = slen(old);
    if (slen(new_) + slen(p) - n > 250u) return 0;
    scopy(t, new_, sizeof t);
    sappend(t, p + n, sizeof t);
    scopy(p, t, 256);
    return 1;
}
FN2 static void folder_rename(struct pv_ui *u, const char *src, const char *dst) {
    uint32_t m = pads_under(u, src);
    for (unsigned i = 0; i < PV_PADS; i++) {
        char t[256];
        if (!((m >> i) & 1u)) continue;
        scopy(t, u->pad[i].path, sizeof t);
        if (!repath(t, src, dst)) { msg(u, "Path too long"); return; }
    }
    if (take_match(src, 1)) { msg(u, "Folder in use"); return; }
    act_start(u, ACT_FRENAME, src, dst, m, 0);
}
FN2 static void folder_done(struct pv_ui *u, unsigned act, int err) {
    if (act == ACT_FCOUNT) {
        if (err || !u->shown || u->mode != V_BROWSE) return;
        const char *name = base_name(u->act_src);
        char *q = put(u->confirm_text, "Del all ");
        unsigned j = 0;
        for (; name[j] && j < 8u; j++) q[j] = name[j];
        put(q + j, "?");
        u->confirm = CF_FDELETE;
        return;
    }
    if (act == ACT_FRENAME) {
        for (unsigned i = 0; i < PV_PADS; i++) {              /* every pad in it follows */
            char t[256];
            if (!((u->act_mask >> i) & 1u)) continue;
            scopy(t, u->pad[i].path, sizeof t);
            if (!err) repath(t, u->act_src, u->act_dst);
            pad_load(u, i, t, base_name(t));
        }
        if (err) return;
        if (u->clip.has && path_under(u->clip.path, u->act_src)) repath(u->clip.path, u->act_src, u->act_dst);
        if (u->pk_path[0] && path_under(u->pk_path, u->act_src)) u->pk_path[0] = 0;
    }
    if (err && act != ACT_FDELETE) return;
    if ((act == ACT_FRENAME || act == ACT_FDELETE) && u->fc_path[0] && (path_eq(u->fc_path, u->act_src) || path_under(u->fc_path, u->act_src))) u->fc_path[0] = 0;
    char want[256];
    want[0] = 0;
    if (act != ACT_FDELETE) {
        const char *p = act == ACT_PASTE ? u->job.dst : u->act_dst;
        if (act != ACT_PASTE || u->fc_dir) scopy(want, "\\", sizeof want);
        sappend(want, base_name(p), sizeof want);
    }
    rescan(u, want);
}

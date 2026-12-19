/* Pads view, interface processor: the Waveform screen (phase 4). Our own code, included by pads_m4.c.
 *
 * Built from the design note "Pads view - phase 4 design" (approved 2026-11-27) and the blackbox spec ("Pads view - blackbox
 * behaviour spec - Waveform and loops"), and its look from the blackbox manual 3.0's Waveform screen picture (p. 24):
 * value text grey R102 G102 B102 in the large font, "Start:" from x 6 and "Len:" ending at x 309 on rows 97-110; the
 * Start and End markers rows 115-214 with their triangles on rows 115-122 [measured: the manual's 320 x 240 picture].
 *
 * Rows are counted from the top as the spec does; the page draws with y up from its bottom edge (ROW_Y).
 *   Top bar rows 20-57 (the parameter pages' bar). Overview rows 58-89: the whole file. Detail view rows 90-239.
 * Clip pad, ours (design P2 (b)): Start and Length choose the part that loops; the top knobs set them, a step is the
 * detail view's samples per pixel. The whole file fits the width when the screen opens (D: the blackbox Clip pad opens
 * at 256 samples per pixel with a fixed centre playhead). The playhead moves across and the view jumps when it passes an
 * edge. One finger drags the view and it coasts after the lift; two fingers zoom; a touch on the overview centres that
 * point; after a touch the view holds still for 5 s (the blackbox's 300 screen updates, their time not established),
 * then follows the playhead again. No touch moves a marker or plays the pad. */

#define W_ROW0 90                  /* detail view, rows 90-239 */
#define W_ROWS 150
#define W_MID 164                  /* its middle row */
#define W_SCALE 120.0f             /* detail view: px per full scale, cut at 74 (spec, Peak values and scale: raw peak,
                                      as the blackbox; 2026-12-01 after 5i) */
#define W_CLIPSPP 256.0f           /* Clip pad view on load: 256 samples a pixel, the playhead fixed at x 159 (spec) */
#define W_CX 159                   /* the fixed playhead's x */
#define W_TILES 12u
#define W_TW 80                    /* columns a tile (spec, Tiles) */
enum { WT_FREE, WT_WAIT, WT_READY, WT_FAIL };
#define OV_ROW0 58                 /* overview, rows 58-89 */
#define OV_ROWS 32
#define W_HOLD_MS 5000u
#define W_SPP_MIN 1.0f
#define W_SPP_MAX 4096.0f
#define W_FIT_W 316u               /* the whole file across 316 px (spec, Zoom) */

static uint32_t pad_frames(unsigned i) {                     /* frames in pad i's open file; 0 when not open */
    if (!pad_open(i)) return 0;
    return *(volatile uint32_t *)(SC_SLOT(CACHE, SC_SLOT_OF(CACHE, PV_ID0 + i)) + SC_S_LENGTH);
}
static uint32_t ext_len(struct pv_ui *u, unsigned i) {       /* Length as shown: 0 stored means to the end */
    struct pv_ext4 *x = &u->ext[i];
    uint32_t flen = pad_frames(i);
    if (!flen) return x->len;
    uint32_t s0 = x->start < flen ? x->start : flen, room = flen - s0;
    return x->len && x->len < room ? x->len : room;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
/* 5j, as the blackbox Clip pad (spec, Zoom and following the playhead; 2026-12-01): 256 samples a pixel, the
 * playhead fixed at x 159 at every zoom, the waveform scrolling under it. On a new file the view centres frame 0; on
 * the same file it centres the last position heard (the blackbox keeps it after a stop). */
static void wave_fit(struct pv_ui *u, unsigned i) {
    uint32_t flen = pad_frames(i);
    if (u->wlpad != i || u->wlen != flen || u->wlastf >= flen) { u->wlpad = i; u->wlastf = 0; }
    u->wpad = i;
    u->wlen = flen;
    u->wspp = W_CLIPSPP;
    u->wx0 = (float)u->wlastf - (float)W_CX * u->wspp;
    u->wpend = 0;
    u->wfollow = 1;
    u->whold = 0;
    u->wvel = 0.0f;
    u->wt[0].on = 0; u->wt[1].on = 0;
    u->wdrag = 0;
}
static void wave_open(struct pv_ui *u, unsigned from) {
    u->wback = from;
    u->mode = V_WAVE;
    if (u->wpad != u->sel || u->wlen != pad_frames(u->sel)) wave_fit(u, u->sel);
    wave_need(u, u->sel);
    u->dirty = 1;
}
static void wave_clamp(struct pv_ui *u) {                    /* the centre stays inside the file (5j: the left half is
                                                                empty with frame 0 at the centre, as the blackbox) */
    float c = u->wx0 + (float)W_CX * u->wspp;
    c = clampf(c, 0.0f, u->wlen ? (float)(u->wlen - 1u) : 0.0f);
    u->wx0 = c - (float)W_CX * u->wspp;
}
static int frame_x(struct pv_ui *u, uint32_t f) {            /* screen x of frame f in the detail view */
    float x = ((float)f - u->wx0) / u->wspp;
    return x < -1000.0f ? -1000 : x > 1000.0f ? 1000 : (int)x;
}

/* The file's summary for the picture: one byte per bin of PK_BIN0 frames or more (the largest sample, either channel,
 * 0-255), for the pad Waveform shows. The card task reads the file once, PK_READS pieces a pass, and not while the card
 * is behind, a take records or a file action runs; the picture fills in as it reads. Memory: PK_BYTES, taken once, only
 * while the heap keeps PV_MEM_MARGIN free. PV_WAVE_SUMMARY 0 leaves it out. the owner chose this, option 1, on 2026-11-30. */
#ifndef PV_WAVE_SUMMARY
#define PV_WAVE_SUMMARY 1
#endif
#define PK_BYTES 131072u           /* 5n: 2 bytes a bin (highest, lowest), 43 s at 32 frames a bin; longer files get
                                      wider bins */
#define PK_BIN0 32u               /* 5n: 32 (5j-5m: 16 with one peak byte; before 64) */
#define PK_PIECE 4096u             /* 5l: 8 whole sectors, every read starting on a sector boundary (5h-5k: 4,032
                                      bytes, each read after the first 2 bytes past a boundary); a frame split
                                      between pieces is carried over in pk_carry */
#define PK_READS 4u
/* 5n: the summary's highest and lowest sample over frames f0 .. f1 - 1, each -128..127; 0 when not read yet. */
static int wave_span(struct pv_ui *u, uint32_t f0, uint32_t f1, int *lo, int *hi) {
#if PV_WAVE_SUMMARY
    if (!u->pk || u->pk_pad != u->sel || u->pk_req != u->pk_ack || !u->pk_bin) return 0;
    uint32_t b0 = f0 / u->pk_bin, b1 = (f1 > f0 ? f1 - 1u : f0) / u->pk_bin, fill = u->pk_fill;
    if (b0 >= fill) return 0;
    if (b1 >= fill) b1 = fill - 1u;
    int h = -128, l = 127;
    for (uint32_t b = b0; b <= b1; b++) {
        int bh = (int8_t)u->pk[2u * b], bl = (int8_t)u->pk[2u * b + 1u];
        if (bh > h) h = bh;
        if (bl < l) l = bl;
    }
    *lo = l; *hi = h;
    return 1;
#else
    (void)u; (void)f0; (void)f1; (void)lo; (void)hi; return 0;
#endif
}
static float wave_peak(struct pv_ui *u, uint32_t f0, uint32_t f1) {   /* the overview: the larger magnitude, 0-1 */
    int lo, hi;
    if (!wave_span(u, f0, f1, &lo, &hi)) return -1.0f;
    int m = hi > -lo ? hi : -lo;
    return (float)m * (1.0f / 128.0f);
}
#if PV_WAVE_SUMMARY
static void wave_need(struct pv_ui *u, unsigned i) {         /* screen task: the summary of pad i's file */
    if (!u->pk) {
        if (EXT_MEM_FREE() < PK_BYTES + PV_MEM_MARGIN) return;   /* EXT_MALLOC stops the unit when short */
        u->pk = (uint8_t *)EXT_MALLOC(PK_BYTES);
        if (!u->pk) return;
    }
    if (u->pk_pad == i && path_eq(u->pk_path, u->pad[i].path)) return;
    scopy(u->pk_path, u->pad[i].path, sizeof u->pk_path);
    u->pk_pad = i;
    u->pk_fill = 0;
    __asm__ volatile("" ::: "memory");
    u->pk_req = u->pk_req + 1u;                               /* last: the card task reads the path after */
}
static uint32_t pk_le(const uint8_t *b, unsigned n) { uint32_t v = 0; while (n--) v = v << 8 | b[n]; return v; }
static int8_t pk_q(int32_t v) { v = (v + (v < 0 ? -128 : 128)) / 256; return (int8_t)(v > 127 ? 127 : v < -128 ? -128 : v); }
static void pk_bin_done(struct pv_ui *u) {                   /* card task: a bin's highest and lowest, -128..127 */
    u->pk[2u * u->pk_fill] = (uint8_t)pk_q(u->pk_hi);
    u->pk[2u * u->pk_fill + 1u] = (uint8_t)pk_q(u->pk_lo);
    u->pk_fill = u->pk_fill + 1u;
    u->pk_n = 0; u->pk_hi = -32768; u->pk_lo = 32767;
}
static void pk_take(struct pv_ui *u, const uint8_t *d, uint32_t bytes) {   /* card task: frames into bins */
    uint32_t ba = u->pk_ch * u->pk_bps;
    for (uint32_t o = 0; o + ba <= bytes && u->pk_fill < u->pk_bins; o += ba) {
        for (uint32_t c = 0; c < u->pk_ch && c < 2u; c++) {
            const uint8_t *q = d + o + c * u->pk_bps;
            int32_t v = u->pk_bps == 3u ? (int32_t)((uint32_t)q[0] << 8 | (uint32_t)q[1] << 16 | (uint32_t)q[2] << 24) >> 16
                                        : (int32_t)(int16_t)(q[0] | q[1] << 8);
            if (v > u->pk_hi) u->pk_hi = v;
            if (v < u->pk_lo) u->pk_lo = v;
        }
        if (++u->pk_n == u->pk_bin) pk_bin_done(u);
    }
}
static int32_t fl(float v) { int32_t k = (int32_t)v; return (float)k > v ? k - 1 : k; }
static void pk_feed(struct pv_ui *u, const uint8_t *d, uint32_t n) {   /* card task: data bytes in file order */
    uint32_t ba = u->pk_ch * u->pk_bps;
    if (u->pk_cn) {                                           /* the rest of a frame the last piece split */
        while (u->pk_cn < ba && n) { u->pk_carry[u->pk_cn++] = *d++; n--; }
        if (u->pk_cn < ba) return;
        pk_take(u, u->pk_carry, ba);
        u->pk_cn = 0;
    }
    uint32_t m = n - n % ba;
    pk_take(u, d, m);
    for (uint32_t k = m; k < n; k++) u->pk_carry[u->pk_cn++] = d[k];
}
static void wave_card(struct pv_ui *u) {                     /* card task, every pass */
    if (!u->pk) return;
    if (u->pk_req != u->pk_ack) {                             /* a new file: open it, read its header */
        if (u->pk_open) { F_CLOSE(u->fil_p); u->pk_open = 0; }
        u->pk_ack = u->pk_req;
        u->pk_bins = 0; u->pk_bin = 0;
        char path[256];
        scopy(path, u->pk_path, sizeof path);
        unsigned got = 0;
        if (F_OPEN(u->fil_p, path, FA_READ)) return;
        u->pk_open = 1;
        if (F_READ(u->fil_p, CARD_BUF, PK_PIECE, &got) || got < 44u) { F_CLOSE(u->fil_p); u->pk_open = 0; return; }
        const uint8_t *b = (const uint8_t *)CARD_BUF;
        uint32_t ch = 0, bits = 0, doff = 0, dlen = 0;
        if (pk_le(b, 4) == 0x46464952u && pk_le(b + 8, 4) == 0x45564157u)
            for (unsigned o = 12; o + 8u <= got;) {
                uint32_t id = pk_le(b + o, 4), len = pk_le(b + o + 4, 4);
                if (id == 0x20746d66u && o + 24u <= got) { ch = pk_le(b + o + 10, 2); bits = pk_le(b + o + 22, 2); }
                if (id == 0x61746164u) { doff = o + 8u; dlen = len; break; }
                if (len > 0x100000u) break;
                o += 8u + len + (len & 1u);
            }
        if (!doff || doff > got || !ch || ch > 2u || (bits != 16u && bits != 24u)) { F_CLOSE(u->fil_p); u->pk_open = 0; return; }
        u->pk_ch = ch; u->pk_bps = bits / 8u; u->pk_doff = doff; u->pk_frames = dlen / (ch * (bits / 8u));
        uint32_t frames = dlen / (ch * u->pk_bps);
        u->pk_bin = PK_BIN0;
        while (frames / u->pk_bin >= PK_BYTES / 2u) u->pk_bin *= 2u;
        u->pk_bins = (frames + u->pk_bin - 1u) / u->pk_bin;
        u->pk_left = dlen;
        u->pk_n = 0; u->pk_hi = -32768; u->pk_lo = 32767; u->pk_cn = 0;
        uint32_t m = got - doff < dlen ? got - doff : dlen;
        pk_feed(u, b + doff, m);                              /* a frame split by the piece's end is carried over */
        u->pk_left -= m;
        return;
    }
    if (!u->pk_open) return;
    volatile struct pv_status *a = PV_STATUS;
    if ((PV_METERS->card & 1u) || (a->magic == PV_MAGIC && a->recording) || u->job.req != u->job.done) return;   /* yields */
    for (unsigned k = 0; k < PK_READS && u->pk_left && u->pk_fill < u->pk_bins; k++) {
        unsigned got = 0;
        uint32_t pc = job_pieces() > 2u ? 8u * PK_PIECE : PK_PIECE;   /* 2026-12-19: 32 KB while nothing plays */
        uint32_t want = u->pk_left < pc ? u->pk_left : pc;
        if (F_READ(u->fil_p, CARD_BUF, want, &got) || !got) { u->pk_left = 0; break; }
        uint32_t m = got < u->pk_left ? got : u->pk_left;
        pk_feed(u, (const uint8_t *)CARD_BUF, m);
        u->pk_left -= m;
    }
    if (!u->pk_left || u->pk_fill >= u->pk_bins) {
        if (u->pk_n && u->pk_fill < u->pk_bins) pk_bin_done(u);
        F_CLOSE(u->fil_p); u->pk_open = 0;
    }
}
#else
static void wave_need(struct pv_ui *u, unsigned i) { (void)u; (void)i; }
static void wave_card(struct pv_ui *u) { (void)u; }
#endif

/* A marker: the line rows 115-214, its 8-row triangle at the top pointing into the bracket (right of Start: dir 1,
 * left of End: dir -1) [measured: manual picture]. */
static void wave_marker(int x, int dir, unsigned c, void *surf) {
    static const uint8_t tri[8] = {1, 3, 5, 7, 8, 6, 4, 2};
    if (x < 0 || x > 319) return;                             /* outside the view: not drawn (spec) */
    line(x, ROW_Y(214), x, ROW_Y(115), c, surf);
    for (int k = 0; k < 8; k++) {
        int xe = x + dir * (int)tri[k];
        xe = xe < 0 ? 0 : xe > 319 ? 319 : xe;
        line(dir > 0 ? x + 1 : xe, ROW_Y(115 + k), dir > 0 ? xe : x - 1, ROW_Y(115 + k), c, surf);
    }
}
/* 5j: whether a zoom draws from tiles (spec, Data when zoomed in: the blackbox computes every column from the audio).
 * Ours draws from the summary while a column holds 4 or more of its bins, and always from 64 samples a pixel; under
 * that, and always under 16, from tiles read from the card. */
static int wave_tiles(struct pv_ui *u, float spp) {
    float b = (float)(u->pk_bin ? u->pk_bin : PK_BIN0);
    return spp < 16.0f || (spp < 128.0f && spp < 4.0f * b);   /* 5n: 128 (64 before), bins of 32 */
}
static struct wtile *tile_get(struct pv_ui *u, int32_t k, float spp) {   /* the tile for k at this zoom, any state */
    uint32_t mean = 1u;                                       /* 5n: spans at every zoom */
    (void)spp;
    for (unsigned j = 0; j < W_TILES; j++) {
        struct wtile *t = &u->wtl[j];
        if (t->state != WT_FREE && t->k == k && t->spp == spp && t->mean == mean && t->serial == u->pk_req) return t;
    }
    return 0;
}
/* 5k: a tile's columns from the stream cache, on the screen task, as the blackbox (spec, Waveform data and timing: no
 * card read of its own; the file's blocks in memory, a missing block asked for and the tile tried again 10 updates
 * later). Block K of pad i's stream holds frames K x 38,912 onward; a stereo left block names its right block
 * (descriptor +0x12) [measured: emulator, 2026-12-01]. Peak: the larger channel's largest magnitude (spec). Under 16
 * samples a pixel, ours (5m, 2026-12-01): the column's lowest and highest sample of either channel, drawn as a
 * span joined to the next column; the blackbox draws a line through each column's mean of (left + right) / 2, which
 * loses fast content and so jumped in size from the peak columns at 16 (the owner's 5l unit test). */
static volatile float *wblk(unsigned i, uint32_t K, volatile float **right, uint32_t *valid) {
    uint16_t id = (uint16_t)(PV_ID0 + i);
    for (unsigned k = 0; k < 288u; k++) {
        volatile uint8_t *d = SC_DESC(k);
        if (*(volatile uint16_t *)(d + 0x10) != id || d[0x15] || d[0x14] != 1u || *(volatile uint32_t *)(d + 4) != K) continue;
        uint32_t a = *(volatile uint32_t *)d, n = *(volatile uint32_t *)(d + 0xc);
        if (a < 0xc0000000u || a > 0xc4000000u - SC_BLOCK_FRAMES * 4u || (a & 3u) || !n) return 0;
        uint16_t pr = *(volatile uint16_t *)(d + 0x12);
        *right = 0;
        if (pr < 288u) {
            uint32_t b = *(volatile uint32_t *)SC_DESC(pr);
            if (b >= 0xc0000000u && b <= 0xc4000000u - SC_BLOCK_FRAMES * 4u && !(b & 3u)) *right = (volatile float *)b;
        }
        *valid = n < SC_BLOCK_FRAMES ? n : SC_BLOCK_FRAMES;
        return (volatile float *)a;
    }
    return 0;
}
static int tile_fill(struct pv_ui *u, unsigned i, struct wtile *t) {   /* 1 done; 0 a block missing (asked for) */
    uint32_t flen = u->wlen;
    float spp = t->spp;
    uint32_t K = 0xffffffffu, kv = 0;
    volatile float *L = 0, *R = 0;
    t->n = 0;
    for (int c = 0; c < W_TW; c++) {
        float a = (float)(t->k * W_TW + c) * spp, b = a + spp;
        if (a >= (float)flen) break;
        if (b > (float)flen) b = (float)flen;
        uint32_t f = (uint32_t)a, fe = (uint32_t)b + ((float)(uint32_t)b < b ? 1u : 0u);
        float mn = 1e9f, mx = -1e9f;
        for (; f < fe; f++) {
            uint32_t bk = f / SC_BLOCK_FRAMES, o = f - bk * SC_BLOCK_FRAMES;
            if (bk != K) {
                K = bk; R = 0; L = wblk(i, K, &R, &kv);
                if (!L) {                                     /* not cached: ask the audio side (its Prefetch reads
                                                                 4 blocks from here), one ask an update */
                    if (u->wask_upd != u->wupd) { u->wask_upd = u->wupd; send(PV_MSG_WANT, i | K << 4); }
                    return 0;
                }
            }
            if (o >= kv) return 0;                            /* still being read */
            float l = L[o], r = R ? R[o] : l;
            float lo = l < r ? l : r, hi = l < r ? r : l;
            if (lo < mn) mn = lo;
            if (hi > mx) mx = hi;
        }
        {
            float h = mx * 128.0f, q = mn * 128.0f;
            t->v[c] = (int8_t)(h > 127.0f ? 127 : h < -128.0f ? -128 : (int)(h + (h < 0.0f ? -0.5f : 0.5f)));
            t->lo[c] = (int8_t)(q > 127.0f ? 127 : q < -128.0f ? -128 : (int)(q + (q < 0.0f ? -0.5f : 0.5f)));
        }
        t->n = (uint32_t)c + 1u;
    }
    return 1;
}
/* The tiles a view needs: found or taken (a free slot, else the one needed longest ago); returns 1 when all are ready. */
static int tile_want(struct pv_ui *u, float spp, float x0) {
    uint32_t flen = u->wlen;
    int32_t g0 = fl(x0 / spp), ka = (g0 < 0 ? 0 : g0) / W_TW, kb = (g0 + 319) / W_TW;
    int all = 1;
    for (int32_t k = ka; k <= kb && g0 + 319 >= 0; k++) {
        if ((float)(k * W_TW) * spp >= (float)flen) break;
        struct wtile *t = tile_get(u, k, spp);
        if (t) { t->used = u->wupd; if (t->state != WT_READY) all = 0; continue; }
        all = 0;
        struct wtile *o = 0;
        for (unsigned j = 0; j < W_TILES; j++) {
            struct wtile *c = &u->wtl[j];
            if (c->state != WT_FREE && c->used == u->wupd) continue;
            if (c->state == WT_FREE) { o = c; break; }
            if (!o || c->used - u->wupd < o->used - u->wupd) o = c;
        }
        if (!o) continue;
        o->k = k; o->spp = spp; o->mean = 1u; o->serial = u->pk_req; o->used = u->wupd; o->at = u->wupd; o->n = 0;
        o->state = WT_WAIT;
    }
    return all;
}
/* Once an update: one waiting tile computed (slot order), or every waiting tile for 20 updates after a pinch ends
 * (spec); a tile with a block missing waits 10 updates before it is tried again. */
static void tile_run(struct pv_ui *u, unsigned i) {
    int burst = u->wburst > 0;
    if (u->wburst > 0) u->wburst--;
    for (unsigned j = 0; j < W_TILES; j++) {
        struct wtile *t = &u->wtl[j];
        if (t->serial != u->pk_req || (t->state != WT_WAIT && t->state != WT_FAIL)) continue;
        if (t->state == WT_FAIL && u->wupd - t->at < 10u) continue;
        if (tile_fill(u, i, t)) { t->state = WT_READY; u->dirty = 1; }
        else { t->state = WT_FAIL; t->at = u->wupd; }
        if (!burst) break;
    }
}
static void draw_wave(struct pv_ui *u, int *clip, void *surf) {
    unsigned i = u->sel;
    draw_padbar(u, 0, clip, surf);                           /* the parameter pages' bar, with the trigger */
    uint32_t flen = pad_frames(i);
    if (!flen) return;                                        /* missing or opening: blank, the name kept */
    if (u->wpad != i || u->wlen != flen) wave_fit(u, i);
    /* Overview: the whole file in white, rising from 5 px above its bottom, a column's peak x 27 px; the part the
     * detail view shows outlined in blue (spec, Overview drawing). */
    if (u->wov) hlines(0, ROW_Y(89), 320, OV_ROWS, C_BLUE, surf);   /* 5k: touched: filled blue (spec, colour 10), its
                                                                waveform over it (the order is not established) */
    for (int x = 0; x < 320; x++) {
        float fx = (float)flen / 320.0f;                      /* no 64-bit divide in the payload */
        uint32_t f0 = (uint32_t)(fx * (float)x), f1 = (uint32_t)(fx * (float)(x + 1));
        float pk = wave_peak(u, f0, f1 > f0 ? f1 : f0 + 1u);
        if (pk <= 0.0f) continue;
        int h = (int)(pk * 27.0f + 0.5f);
        if (h > 0) line(x, ROW_Y(89 - 5), x, ROW_Y(89 - 5) + h - 1, C_TEXT, surf);
    }
    {
        float vx0 = u->wx0 * 320.0f / (float)flen, vx1 = (u->wx0 + 320.0f * u->wspp) * 320.0f / (float)flen;
        int a = (int)clampf(vx0, 0.0f, 319.0f), b = (int)clampf(vx1, 0.0f, 319.0f);
        frame(a, ROW_Y(OV_ROW0 + OV_ROWS - 1), b - a + 1, OV_ROWS, C_BLUE, surf);
    }
    /* Detail view (spec, Detail view drawing; Peak values and scale): the raw peak x 120 px, cut at 74 px. From 16
     * samples a pixel one blue line per column, mirrored about the middle row; under 16 a line through each column's
     * mean of (left + right) / 2. Zoomed out (wave_tiles 0) the columns come from the summary; zoomed in, from the
     * tiles the card task reads, as the blackbox; a column whose tile is not ready is left empty (spec, Tiles). */
    {
        int tiles = wave_tiles(u, u->wspp);
        int32_t g0 = fl(u->wx0 / u->wspp);
        int prev = -1000;
        for (int x = 0; x < 320; x++) {
            int lo8 = 0, hi8 = 0, have = 0;
            if (!tiles) {
                float fa = u->wx0 + (float)x * u->wspp;
                if (fa >= 0.0f && fa < (float)flen) {
                    uint32_t f0 = (uint32_t)fa, f1 = (uint32_t)(fa + u->wspp);
                    have = wave_span(u, f0, f1 > f0 ? f1 : f0 + 1u, &lo8, &hi8);
                }
            } else {
                int32_t g = g0 + x, k = g >= 0 ? g / W_TW : -1;
                struct wtile *t = k >= 0 ? tile_get(u, k, u->wspp) : 0;
                uint32_t c = k >= 0 ? (uint32_t)(g - k * W_TW) : 0u;
                if (t && t->state == WT_READY && c < t->n) { hi8 = t->v[c]; lo8 = t->lo[c]; have = 1; }
            }
            if (!have) { prev = -1000; continue; }
            int hi = (int)((float)hi8 * (W_SCALE / 128.0f) + (hi8 < 0 ? -0.5f : 0.5f));
            int lo = (int)((float)lo8 * (W_SCALE / 128.0f) + (lo8 < 0 ? -0.5f : 0.5f));
            hi = hi > 74 ? 74 : hi < -74 ? -74 : hi;
            lo = lo > 74 ? 74 : lo < -74 ? -74 : lo;
            int top = hi, bot = lo;
            if (prev > -1000) {                               /* prev: the last column's span, low [15:8] high [7:0] */
                int plo = (int8_t)(uint8_t)(prev >> 8), phi = (int8_t)(uint8_t)prev;
                if (plo > top) top = plo;
                if (phi < bot) bot = phi;
            }
            line(x, ROW_Y(W_MID - bot), x, ROW_Y(W_MID - top), C_BLUE, surf);
            prev = (int)((uint32_t)(uint8_t)(int8_t)lo << 8 | (uint8_t)(int8_t)hi);
        }
    }
    /* Start and End markers and the bar between them along the bottom (rows 213-214), in our accent where the blackbox
     * draws pink (design: purple for pink, 2026-11-19). */
    uint32_t st = u->ext[i].start < flen ? u->ext[i].start : flen, en = st + ext_len(u, i);
    int xs = frame_x(u, st), xe = frame_x(u, en);
    {
        int a = xs < 0 ? 0 : xs, b = xe > 319 ? 319 : xe;
        if (b >= a) fill(a, ROW_Y(214), b - a + 1, 2, C_ACCENT, clip, surf);
    }
    wave_marker(xs, 1, C_ACCENT, surf);
    wave_marker(xe, -1, C_ACCENT, surf);
    /* Playhead: white, the view's full height, while the pad sounds (where it sits while stopped: not established). */
    volatile struct pv_wpos *wp = PV_WPOS;
    if ((wp->pad == i && wp->heard && wp->length == flen) || u->wlpad == i) {   /* 5j: also while stopped, at the last
                                                                position heard (spec: drawn whenever inside the view) */
        int px = frame_x(u, wp->pad == i && wp->heard && wp->length == flen ? wp->frame : u->wlastf);
        if (px >= 0 && px <= 319) line(px, ROW_Y(239), px, ROW_Y(W_ROW0), C_TEXT, surf);
    }
    /* Value fields, grey large text over the view: Start left, Length right-aligned [measured: manual picture]. */
    char *q = put(u->tmp, "Str: ");                          /* 5k: the code's labels, white, Len ending at x 308 (spec,
                                                                Field text, tenth pass; 5h-5j: the manual's grey) */
    fmt_u(q, st);
    text2x(u->tmp, 6, ROW_Y(112), 150, 16, C_TEXT, clip, surf);
    q = put(u->tmp, "Len: ");
    fmt_u(q, en - st);
    int w = (int)slen(u->tmp) * 12;
    text2x(u->tmp, 309 - w, ROW_Y(112), w + 2, 16, C_TEXT, clip, surf);
}

/* Once a screen update: coasting after a drag, the hold after a touch, following the playhead. */
static void wave_collect(struct pv_ui *u) {
    unsigned i = u->sel;
    uint32_t flen = pad_frames(i), now = GET_TICK();
    if (flen != u->wlen || u->wpad != i) { u->dirty = 1; return; }   /* draw_wave fits it again */
    if (!flen) return;
    wave_need(u, i);
    if (u->pk_fill != u->pk_seen && now - u->pk_drawn >= 150u) { u->pk_seen = u->pk_fill; u->pk_drawn = now; u->dirty = 1; }
    u->wupd = u->wupd + 1u;
    if (u->pk_pad == i && u->pk_req == u->pk_ack && u->pk_bins) {   /* 5k: tiles (the summary's serial names the file) */
        int ready = !wave_tiles(u, u->wspp) || tile_want(u, u->wspp, u->wx0);
        if (u->wpend && ready) {                              /* a pinch's zoom, applied when no visible tile waits;
                                                                all tiles discarded: the view blanks and fills again
                                                                (spec, Pinch zoom waits for the picture) */
            u->wspp = u->wpspp; u->wx0 = u->wpend_x0; u->wpend = 0; u->dirty = 1;
            for (unsigned j = 0; j < W_TILES; j++) u->wtl[j].state = WT_FREE;
            if (wave_tiles(u, u->wspp)) tile_want(u, u->wspp, u->wx0);
        }
        tile_run(u, i);
    } else if (u->wpend && !wave_tiles(u, u->wpspp)) { u->wspp = u->wpspp; u->wx0 = u->wpend_x0; u->wpend = 0; u->dirty = 1; }
    if (u->wvel != 0.0f && !u->wt[0].on && !u->wt[1].on) {   /* coasting, slowing to a stop */
        u->wx0 -= u->wvel * u->wspp;
        u->wvel *= 0.9f;
        if (u->wvel < 0.5f && u->wvel > -0.5f) u->wvel = 0.0f;
        wave_clamp(u);
        u->whold = now + W_HOLD_MS;
        u->dirty = 1;
    }
    volatile struct pv_wpos *wp = PV_WPOS;
    int sounds = wp->pad == i && wp->heard && wp->length == flen;
    uint32_t held = u->wt[0].on || u->wt[1].on || u->wpend || (u->whold && (int32_t)(now - u->whold) < 0);
    if (!held) u->whold = 0;
    if (sounds) { u->wlpad = i; u->wlastf = wp->frame; }       /* kept after a stop (spec: the stored position) */
    if (sounds && !held) {                                    /* 5j: the playhead fixed at x 159, the view scrolls
                                                                under it at every zoom (spec, Clip and Slicer) */
        float x0 = (float)wp->frame - (float)W_CX * u->wspp;
        if (fl(x0 / u->wspp) != fl(u->wx0 / u->wspp)) u->dirty = 1;
        u->wx0 = x0;
    }
    uint32_t pf = sounds ? (uint32_t)frame_x(u, wp->frame) + 2000u : 0u;   /* a redraw when the playhead moves a pixel */
    if (pf != u->wframe_seen) { u->wframe_seen = pf; u->dirty = 1; }
}

/* Touch. Page y: the overview is y 150-181 (rows 58-89), the detail view y 0-149 (rows 90-239). */
static void wave_centre(struct pv_ui *u, int x) {            /* overview: that point of the file to the view's centre */
    if (!u->wlen) return;
    float f = (float)u->wlen * (float)(x < 0 ? 0 : x > 319 ? 319 : x) / 320.0f;
    u->wx0 = f - 159.0f * u->wspp;
    wave_clamp(u);
    u->wvel = 0.0f;
    u->whold = GET_TICK() + W_HOLD_MS;
    u->dirty = 1;
}
static int wslot(struct pv_ui *u, unsigned id) {
    for (int k = 0; k < 2; k++) if (u->wt[k].on && u->wt[k].id == (int32_t)id) return k;
    return -1;
}
static void wave_press(struct pv_ui *u, int x, int y, unsigned id) {
    if (y >= ROW_Y(OV_ROW0 + OV_ROWS - 1) && y <= ROW_Y(OV_ROW0)) { u->wov = 1; u->wov_id = id; wave_centre(u, x); return; }
    if (y > ROW_Y(W_ROW0)) return;
    int k = !u->wt[0].on ? 0 : !u->wt[1].on ? 1 : -1;
    if (k < 0) return;
    u->wt[k].on = 1; u->wt[k].id = (int32_t)id; u->wt[k].x = x; u->wt[k].y = y;
    u->wvel = 0.0f;
    u->wx0_t = u->wx0; u->wspp_t = u->wspp;
    if (u->wt[0].on && u->wt[1].on) {                         /* two fingers: a pinch from here */
        int d = u->wt[0].x - u->wt[1].x;
        u->wpd0 = d < 0 ? -d : d;
        u->wmid0 = (u->wt[0].x + u->wt[1].x) / 2;
        u->wdrag = 2;
    } else { u->wpx0 = x; u->wlastx = x; u->wdrag = 0; }
    u->dirty = 1;                                             /* the view holds while touched */
}
static void wave_drag(struct pv_ui *u, int x, int y, unsigned id) {
    int k = wslot(u, id);
    if (k < 0) {                                              /* the overview: a drag centres too */
        if (y >= ROW_Y(OV_ROW0 + OV_ROWS - 1) && y <= ROW_Y(OV_ROW0)) wave_centre(u, x);
        return;
    }
    u->wt[k].x = x; u->wt[k].y = y;
    if (u->wdrag == 2) {
        if (!(u->wt[0].on && u->wt[1].on)) return;
        int d = u->wt[0].x - u->wt[1].x, mid = (u->wt[0].x + u->wt[1].x) / 2;
        d = d < 0 ? -d : d;
        if (d < 29 || u->wpd0 < 29) return;                   /* under 29 px apart the zoom does not change (spec) */
        float fmid = u->wx0_t + (float)u->wmid0 * u->wspp_t;  /* the view follows the fingers' midpoint */
        float sp = clampf(u->wspp_t * (float)u->wpd0 / (float)d, W_SPP_MIN, W_SPP_MAX), ox = u->wx0, os = u->wspp;
        u->wspp = sp; u->wx0 = fmid - (float)mid * sp;
        wave_clamp(u);
        u->wpspp = u->wspp; u->wpend_x0 = u->wx0; u->wpend = 1;   /* 5j: pending, applied once its tiles are ready (spec,
                                                                Pinch zoom waits for the picture) */
        u->wspp = os; u->wx0 = ox;
        return;
    }
    if (!u->wdrag && (x - u->wpx0 > 8 || u->wpx0 - x > 8)) u->wdrag = 1;   /* more than 8 px: a drag (spec) */
    if (u->wdrag == 1) {
        u->wvel = (float)(x - u->wlastx);
        u->wlastx = x;
        u->wx0 = u->wx0_t - (float)(x - u->wpx0) * u->wspp;
        wave_clamp(u);
        u->dirty = 1;
    }
}
static void wave_release(struct pv_ui *u, unsigned id) {
    if (u->wov && u->wov_id == id) { u->wov = 0; u->dirty = 1; return; }
    int k = wslot(u, id);
    if (k >= 0) u->wt[k].on = 0;
    if (u->wt[0].on || u->wt[1].on) {                         /* one finger of a pinch left: it drags from here */
        int o = u->wt[0].on ? 0 : 1;
        if (u->wdrag == 2) u->wburst = 20;                    /* 5k: a pinch ended (spec: every waiting tile for 20 updates) */
        u->wdrag = 0; u->wpx0 = u->wt[o].x; u->wlastx = u->wt[o].x; u->wx0_t = u->wx0; u->wvel = 0.0f;
        return;
    }
    if (u->wdrag != 1) u->wvel = 0.0f;                        /* only a drag coasts */
    u->wdrag = 0;
    u->whold = GET_TICK() + W_HOLD_MS;
    u->dirty = 1;
}

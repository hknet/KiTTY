/*
 * kitty_gfx.c - the kitty graphics protocol, the plain-C core (kitty_gfx.h):
 * control-data parser, chunk assembler and base64, image store, placements,
 * deletion, replies, the line-movement operations of the placement list,
 * and the cells cut out of the cell-bound (iTerm2, Sixel) pictures.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kitty_gfx.h"

/* ---- base64 ------------------------------------------------------------- */

static int b64_val(unsigned char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

/* A quad of 2-4 chars (the rest '=' or missing) to 1-3 bytes. */
static int b64_quad(const unsigned char *q, int n, unsigned char *out)
{
    int v[4], i, bytes;
    for (i = 0; i < 4; i++) {
        if (i < n && q[i] != '=') {
            v[i] = b64_val(q[i]);
            if (v[i] < 0)
                return -1;
        } else {
            v[i] = -2;
        }
    }
    if (v[0] < 0 || v[1] < 0)
        return -1;
    out[0] = (unsigned char)((v[0] << 2) | (v[1] >> 4));
    bytes = 1;
    if (v[2] >= 0) {
        out[1] = (unsigned char)(((v[1] & 15) << 4) | (v[2] >> 2));
        bytes = 2;
        if (v[3] >= 0) {
            out[2] = (unsigned char)(((v[2] & 3) << 6) | v[3]);
            bytes = 3;
        }
    }
    return bytes;
}

bool gfx_b64_feed(const unsigned char *s, size_t len, unsigned char *carry,
                  int *ncarry, unsigned char *out, size_t *outlen)
{
    size_t o = 0, i;
    unsigned char q[4];
    for (i = 0; i < len; i++) {
        unsigned char c = s[i];
        if (c != '=' && b64_val(c) < 0)
            return false;
        if (*ncarry < 3) {
            carry[(*ncarry)++] = c;
            continue;
        }
        memcpy(q, carry, 3);
        q[3] = c;
        *ncarry = 0;
        {
            int n = b64_quad(q, 4, out + o);
            if (n < 0)
                return false;
            o += (size_t)n;
        }
    }
    *outlen = o;
    return true;
}

/* The upload ended: 2 or 3 carried chars are a final unpadded group. */
static bool b64_finish(unsigned char *carry, int *ncarry, unsigned char *out,
                       size_t *outlen)
{
    int n;
    *outlen = 0;
    if (*ncarry == 0)
        return true;
    if (*ncarry == 1)
        return false;
    n = b64_quad(carry, *ncarry, out);
    *ncarry = 0;
    if (n < 0)
        return false;
    *outlen = (size_t)n;
    return true;
}

/* ---- the parser --------------------------------------------------------- */

static bool parse_uint(const unsigned char *s, size_t len, size_t *pos,
                       uint32_t *v)
{
    uint64_t acc = 0;
    size_t start = *pos;
    while (*pos < len && s[*pos] >= '0' && s[*pos] <= '9') {
        acc = acc * 10 + (uint64_t)(s[*pos] - '0');
        if (acc > UINT32_MAX)
            return false;
        (*pos)++;
    }
    if (*pos == start)
        return false;
    *v = (uint32_t)acc;
    return true;
}

static bool parse_int(const unsigned char *s, size_t len, size_t *pos,
                      int32_t *v)
{
    bool neg = false;
    uint32_t u;
    if (*pos < len && s[*pos] == '-') {
        neg = true;
        (*pos)++;
    }
    if (!parse_uint(s, len, pos, &u))
        return false;
    if (neg) {
        if (u > 2147483648u)
            return false;
        *v = u == 2147483648u ? INT32_MIN : -(int32_t)u;
    } else {
        if (u > INT32_MAX)
            return false;
        *v = (int32_t)u;
    }
    return true;
}

static void set_err(char err[GFX_ERR_MAX], const char *msg)
{
    if (err) {
        strncpy(err, msg, GFX_ERR_MAX - 1);
        err[GFX_ERR_MAX - 1] = '\0';
    }
}

bool gfx_parse(const unsigned char *s, size_t len, GfxCmd *cmd,
               char err[GFX_ERR_MAX])
{
    size_t pos = 0;

    memset(cmd, 0, sizeof(*cmd));
    cmd->a = 't';
    cmd->t = 'd';
    cmd->f = 32;
    cmd->d = 'a';
    if (err)
        err[0] = '\0';

    while (pos < len && s[pos] != ';') {
        unsigned char key = s[pos++];
        uint32_t bit;
        uint32_t *u = NULL;
        int32_t *i32 = NULL;
        char *flag = NULL;
        const char *flagset = NULL;

        if (pos >= len || s[pos] != '=') {
            set_err(err, "malformed control data: no = after key");
            return false;
        }
        pos++;
        switch (key) {
          case 'a': bit = GFX_K_a; flag = &cmd->a; flagset = "tTpdqfac"; break;
          case 't': bit = GFX_K_t; flag = &cmd->t; flagset = "dfts"; break;
          case 'o': bit = GFX_K_o; flag = &cmd->o; flagset = "z"; break;
          case 'd': bit = GFX_K_d; flag = &cmd->d;
                    flagset = "aAiInNcCfFpPqQrRxXyYzZ"; break;
          case 'f': bit = GFX_K_f; u = &cmd->f; break;
          case 'm': bit = GFX_K_m; u = &cmd->m; break;
          case 'q': bit = GFX_K_q; u = &cmd->q; break;
          case 'i': bit = GFX_K_i; u = &cmd->i; break;
          case 'I': bit = GFX_K_I; u = &cmd->I; break;
          case 'p': bit = GFX_K_p; u = &cmd->p; break;
          case 's': bit = GFX_K_s; u = &cmd->s; break;
          case 'v': bit = GFX_K_v; u = &cmd->v; break;
          case 'S': bit = GFX_K_S; u = &cmd->S; break;
          case 'O': bit = GFX_K_O; u = &cmd->O; break;
          case 'x': bit = GFX_K_x; u = &cmd->x; break;
          case 'y': bit = GFX_K_y; u = &cmd->y; break;
          case 'w': bit = GFX_K_w; u = &cmd->w; break;
          case 'h': bit = GFX_K_h; u = &cmd->h; break;
          case 'X': bit = GFX_K_X; u = &cmd->X; break;
          case 'Y': bit = GFX_K_Y; u = &cmd->Y; break;
          case 'c': bit = GFX_K_c; u = &cmd->c; break;
          case 'r': bit = GFX_K_r; u = &cmd->r; break;
          case 'C': bit = GFX_K_C; u = &cmd->C; break;
          case 'U': bit = GFX_K_U; u = &cmd->U; break;
          case 'P': bit = GFX_K_P; u = &cmd->P; break;
          case 'Q': bit = GFX_K_Q; u = &cmd->Q; break;
          case 'N': bit = GFX_K_N; u = &cmd->N; break;
          case 'z': bit = GFX_K_z; i32 = &cmd->z; break;
          case 'H': bit = GFX_K_H; i32 = &cmd->H; break;
          case 'V': bit = GFX_K_V; i32 = &cmd->V; break;
          default:
            set_err(err, "unknown key in control data");
            return false;
        }
        if (cmd->have & bit) {
            set_err(err, "duplicate key in control data");
            return false;
        }
        cmd->have |= bit;
        if (flag) {
            if (pos >= len || !strchr(flagset, s[pos]) || s[pos] == '\0') {
                set_err(err, "bad flag value in control data");
                return false;
            }
            *flag = (char)s[pos++];
        } else if (u) {
            if (!parse_uint(s, len, &pos, u)) {
                set_err(err, "bad number in control data");
                return false;
            }
        } else {
            if (!parse_int(s, len, &pos, i32)) {
                set_err(err, "bad number in control data");
                return false;
            }
        }
        if (pos < len && s[pos] == ',') {
            pos++;
            if (pos >= len || s[pos] == ';') {
                set_err(err, "trailing comma in control data");
                return false;
            }
        } else if (pos < len && s[pos] != ';') {
            set_err(err, "junk after a value in control data");
            return false;
        }
    }
    if (pos < len) {
        pos++;                              /* ';' */
        cmd->payload = s + pos;
        cmd->payload_len = len - pos;
    }
    if ((cmd->have & GFX_K_f) && cmd->f != 24 && cmd->f != 32 && cmd->f != 100) {
        set_err(err, "unknown image format");
        return false;
    }
    if (cmd->m > 1 || cmd->q > 2 || cmd->C > 1) {
        set_err(err, "value out of range in control data");
        return false;
    }
    return true;
}

/* ---- pixels ------------------------------------------------------------- */

bool gfx_to_bgra(const unsigned char *src, int bpp, size_t npx,
                 unsigned char *dst)
{
    bool opaque = true;
    size_t i;
    for (i = 0; i < npx; i++, src += bpp, dst += 4) {
        unsigned a = bpp == 4 ? src[3] : 255;
        if (a == 255) {
            dst[0] = src[2];
            dst[1] = src[1];
            dst[2] = src[0];
        } else {
            opaque = false;
            dst[0] = (unsigned char)((src[2] * a + 127) / 255);
            dst[1] = (unsigned char)((src[1] * a + 127) / 255);
            dst[2] = (unsigned char)((src[0] * a + 127) / 255);
        }
        dst[3] = (unsigned char)a;
    }
    return opaque;
}

/* ---- the store ---------------------------------------------------------- */

void gfx_store_init(GfxStore *st)
{
    memset(st, 0, sizeof(*st));
    st->next_key = 1;
    st->next_id = 1;
    st->max_side = GFX_MAX_SIDE;
    st->max_pixels = GFX_MAX_PIXELS;
    st->max_bytes = GFX_STORE_MAX_BYTES;
    st->max_images = GFX_MAX_IMAGES;
    st->max_placements = GFX_MAX_PLACEMENTS;
    st->pending_max = GFX_PENDING_MAX;
}

static void pend_free(GfxPending *p)
{
    free(p->buf);
    memset(p, 0, sizeof(*p));
}

static void pending_free(GfxStore *st)
{
    pend_free(&st->pend);
}

static void iterm_free(GfxStore *st)
{
    pend_free(&st->iterm.data);
    memset(&st->iterm, 0, sizeof(st->iterm));
}

static void img_free_pixels(GfxImage *img);

void gfx_store_free(GfxStore *st)
{
    int i;
    for (i = 0; i < st->n_imgs; i++)
        img_free_pixels(&st->imgs[i]);
    for (i = 0; i < st->n_pls; i++)
        free(st->pls[i].mask);
    free(st->imgs);
    free(st->pls);
    pending_free(st);
    iterm_free(st);
    memset(st, 0, sizeof(*st));
}

static int img_index_by_key(const GfxStore *st, uint32_t key)
{
    int i;
    for (i = 0; i < st->n_imgs; i++)
        if (st->imgs[i].key == key)
            return i;
    return -1;
}

static int img_index_by_id(const GfxStore *st, uint32_t id)
{
    int i;
    if (!id)
        return -1;
    for (i = 0; i < st->n_imgs; i++)
        if (st->imgs[i].id == id)
            return i;
    return -1;
}

/* The newest image with this number. */
static int img_index_by_number(const GfxStore *st, uint32_t number)
{
    int i, best = -1;
    if (!number)
        return -1;
    for (i = 0; i < st->n_imgs; i++)
        if (st->imgs[i].number == number &&
            (best < 0 || st->imgs[i].key > st->imgs[best].key))
            best = i;
    return best;
}

const GfxImage *gfx_image_by_id(const GfxStore *st, uint32_t id)
{
    int i = img_index_by_id(st, id);
    return i < 0 ? NULL : &st->imgs[i];
}

const GfxImage *gfx_image_by_key(const GfxStore *st, uint32_t key)
{
    int i = img_index_by_key(st, key);
    return i < 0 ? NULL : &st->imgs[i];
}

static int placements_of(const GfxStore *st, uint32_t key)
{
    int i, n = 0;
    for (i = 0; i < st->n_pls; i++)
        if (st->pls[i].image_key == key)
            n++;
    return n;
}

static size_t mask_size(int cols, int rows)
{
    return ((size_t)cols * (size_t)rows + 7) / 8;
}

/* A placement leaves the list (or is overwritten): its mask and its count
 * among the cell-bound ones go. */
static void pl_forget(GfxStore *st, GfxPlacement *pl)
{
    if (pl->mask) {
        st->mask_bytes -= mask_size(pl->mask_cols, pl->mask_rows);
        free(pl->mask);
        pl->mask = NULL;
    }
    pl->n_marked = 0;
    if (pl->cell_bound)
        st->n_cellbound--;
}

static void pl_remove(GfxStore *st, int i)
{
    pl_forget(st, &st->pls[i]);
    memmove(st->pls + i, st->pls + i + 1,
            (size_t)(st->n_pls - i - 1) * sizeof(*st->pls));
    st->n_pls--;
}

static void img_drop_placements(GfxStore *st, uint32_t key)
{
    int i;
    for (i = st->n_pls - 1; i >= 0; i--)
        if (st->pls[i].image_key == key)
            pl_remove(st, i);
}

/* An image's pixels, every frame of an animated one. */
static void img_free_pixels(GfxImage *img)
{
    if (img->frames) {
        int k;
        for (k = 0; k < img->n_frames; k++)
            free(img->frames[k]);
        free(img->frames);
        free(img->gaps);
        img->frames = NULL;
        img->gaps = NULL;
    } else {
        free(img->px);
    }
    img->px = NULL;
}

static void img_remove(GfxStore *st, int i)
{
    GfxImage *img = &st->imgs[i];
    img_drop_placements(st, img->key);
    st->bytes -= (size_t)img->w * img->h * 4 *
                 (size_t)(img->frames ? img->n_frames : 1);
    img_free_pixels(img);
    memmove(st->imgs + i, st->imgs + i + 1,
            (size_t)(st->n_imgs - i - 1) * sizeof(*st->imgs));
    st->n_imgs--;
}

/* Images nothing can reach any more: no id, no number, no placement. */
static void sweep_anonymous(GfxStore *st)
{
    int i;
    for (i = st->n_imgs - 1; i >= 0; i--)
        if (!st->imgs[i].id && !st->imgs[i].number &&
            !placements_of(st, st->imgs[i].key))
            img_remove(st, i);
}

static bool grow(void **p, int *cap, int need, size_t elem);

/* ---- relative placements ------------------------------------------------- */

/* The list is in ascending serial order: a new placement is appended with
 * the next serial, a replaced one keeps its slot and serial, a removal keeps
 * the order. Binary search: a linear one per relative placement after every
 * command made 1024 relative placements cost 0.2 ms per command. */
static int pl_index_by_serial(const GfxStore *st, unsigned long serial)
{
    int lo = 0, hi = st->n_pls - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        unsigned long s = st->pls[mid].serial;
        if (s == serial)
            return mid;
        if (s < serial)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
}

/* Links from pl up to a placement that has no parent (0 for that one). A
 * chain longer than allowed counts as too deep. */
static int rel_depth(const GfxStore *st, const GfxPlacement *pl)
{
    int d = 0;
    while (pl->parent && d <= GFX_REL_DEPTH + 1) {
        int p = pl_index_by_serial(st, pl->parent);
        if (p < 0)
            break;
        pl = &st->pls[p];
        d++;
    }
    return d;
}

/* The relative placements follow their parents: placed at the parent's
 * top-left plus their offset, and gone with a parent that has gone (and so
 * on down the chain). Run after anything that moves or deletes placements.
 * Returns whether something changed. */
static bool rel_follow(GfxStore *st)
{
    bool changed = false, any = false;
    int pass, i;
    for (i = 0; i < st->n_pls && !any; i++)
        any = st->pls[i].parent != 0;
    if (!any)
        return false;
    /* one pass per link at most: a parent placed in this pass is right
     * for its children in the next */
    for (pass = 0; pass <= GFX_REL_DEPTH + 1; pass++) {
        bool moved = false;
        for (i = st->n_pls - 1; i >= 0; i--) {
            GfxPlacement *pl = &st->pls[i];
            const GfxPlacement *par;
            int p;
            if (!pl->parent)
                continue;
            p = pl_index_by_serial(st, pl->parent);
            if (p < 0) {
                pl_remove(st, i);
                moved = changed = true;
                continue;
            }
            par = &st->pls[p];
            if (pl->screen != par->screen ||
                pl->abs_line != par->abs_line + pl->rel_v ||
                pl->col != par->col + pl->rel_h) {
                pl->screen = par->screen;
                pl->abs_line = par->abs_line + pl->rel_v;
                pl->col = par->col + pl->rel_h;
                moved = changed = true;
            }
        }
        if (!moved)
            break;
    }
    if (changed)
        sweep_anonymous(st);
    return changed;
}

/* An anonymous image (no id, no number: nothing but its placements reaches
 * it) whose every placement has scrolled into the main screen's scrollback,
 * seen from the screen shown: it can go when room is needed, as kitty
 * drops old images. Not `except`, the image being placed. */
static bool img_parked(const GfxStore *st, const GfxEnv *env,
                       const GfxImage *img, uint32_t except)
{
    int i, n = 0;
    if (img->id || img->number || img->key == except || env->screen != 0)
        return false;
    for (i = 0; i < st->n_pls; i++) {
        const GfxPlacement *pl = &st->pls[i];
        if (pl->image_key != img->key)
            continue;
        if (pl->screen != 0 || pl->abs_line + pl->rows > env->top_abs)
            return false;
        n++;
    }
    return n > 0;
}

/* The oldest-used parked anonymous image, -1: none. */
static int parked_victim(const GfxStore *st, const GfxEnv *env,
                         uint32_t except)
{
    int i, victim = -1;
    for (i = 0; i < st->n_imgs; i++)
        if (img_parked(st, env, &st->imgs[i], except) &&
            (victim < 0 || st->imgs[i].last_use < st->imgs[victim].last_use))
            victim = i;
    return victim;
}

/* The oldest-used image that may go: without placements first, then a
 * parked anonymous one. -1: none. */
static int evict_victim(const GfxStore *st, const GfxEnv *env,
                        uint32_t except)
{
    int i, victim = -1;
    for (i = 0; i < st->n_imgs; i++)
        if (!placements_of(st, st->imgs[i].key) && st->imgs[i].key != except &&
            (victim < 0 || st->imgs[i].last_use < st->imgs[victim].last_use))
            victim = i;
    if (victim >= 0)
        return victim;
    return parked_victim(st, env, except);
}

/* Room for `bytes` more pixels of the image `keep` (a new frame): others
 * go as for a new image, never keep. False when it cannot be found. */
static bool make_room_for(GfxStore *st, const GfxEnv *env, size_t bytes,
                          uint32_t keep)
{
    for (;;) {
        int victim;
        if (st->bytes + bytes <= st->max_bytes)
            return true;
        victim = evict_victim(st, env, keep);
        if (victim < 0)
            return false;
        img_remove(st, victim);
    }
}

/* Make room for one more image of `bytes`: images without placements go
 * first, then anonymous images left only in the scrollback, oldest use
 * first. False when the caps still cannot be met. */
static bool make_room(GfxStore *st, const GfxEnv *env, size_t bytes)
{
    for (;;) {
        int victim;
        if (st->bytes + bytes <= st->max_bytes && st->n_imgs < st->max_images)
            return true;
        victim = evict_victim(st, env, 0);
        if (victim < 0)
            return false;
        img_remove(st, victim);
    }
}

/* A new image in the store, no id, no number; takes px over (freed on
 * failure). NULL when the store is full. */
static GfxImage *img_insert(GfxStore *st, const GfxEnv *env,
                            unsigned char *px, int w, int h, bool opaque)
{
    size_t bytes = (size_t)w * h * 4;
    GfxImage *img;
    if (!make_room(st, env, bytes) ||
        !grow((void **)&st->imgs, &st->cap_imgs, st->n_imgs + 1,
              sizeof(*st->imgs))) {
        free(px);
        return NULL;
    }
    img = &st->imgs[st->n_imgs++];
    memset(img, 0, sizeof(*img));
    img->key = st->next_key++;
    if (!st->next_key)
        st->next_key = 1;
    img->w = w;
    img->h = h;
    img->px = px;
    img->opaque = opaque;
    img->serial = ++st->serial;
    img->last_use = ++st->tick;
    st->bytes += bytes;
    return img;
}

static uint32_t free_id(GfxStore *st)
{
    for (;;) {
        uint32_t id = st->next_id++;
        if (!st->next_id)
            st->next_id = 1;
        if (id && img_index_by_id(st, id) < 0)
            return id;
    }
}

static bool grow(void **p, int *cap, int need, size_t elem)
{
    void *n;
    int ncap;
    if (need <= *cap)
        return true;
    ncap = *cap ? *cap * 2 : 8;
    while (ncap < need)
        ncap *= 2;
    n = realloc(*p, (size_t)ncap * elem);
    if (!n)
        return false;
    *p = n;
    *cap = ncap;
    return true;
}

/* ---- placement geometry ------------------------------------------------- */

static int ceil_div(long a, int b)
{
    return (int)((a + b - 1) / b);
}

static void pl_fit(GfxPlacement *pl, int cw, int ch)
{
    long box_w, box_h;
    if (cw <= 0 || ch <= 0)
        return;
    if (pl->clipped || pl->fixed) {
        /* fixed in pixels; only the cell counts follow the cell size */
    } else if (!pl->req_c && !pl->req_r) {
        pl->dst_w = pl->src_w;
        pl->dst_h = pl->src_h;
        pl->dst_dx = pl->dst_dy = 0;
    } else if (pl->req_c && pl->req_r) {
        double sx, sy, sc;
        box_w = (long)pl->req_c * cw - pl->X;
        box_h = (long)pl->req_r * ch - pl->Y;
        sx = (double)box_w / pl->src_w;
        sy = (double)box_h / pl->src_h;
        sc = sx < sy ? sx : sy;
        pl->dst_w = (int)(pl->src_w * sc + 0.5);
        pl->dst_h = (int)(pl->src_h * sc + 0.5);
        if (pl->dst_w < 1) pl->dst_w = 1;
        if (pl->dst_h < 1) pl->dst_h = 1;
        pl->dst_dx = (int)((box_w - pl->dst_w) / 2);
        pl->dst_dy = (int)((box_h - pl->dst_h) / 2);
    } else if (pl->req_r) {
        box_h = (long)pl->req_r * ch - pl->Y;
        pl->dst_h = (int)box_h;
        pl->dst_w = (int)((double)box_h * pl->src_w / pl->src_h + 0.5);
        if (pl->dst_w < 1) pl->dst_w = 1;
        pl->dst_dx = pl->dst_dy = 0;
    } else {
        box_w = (long)pl->req_c * cw - pl->X;
        pl->dst_w = (int)box_w;
        pl->dst_h = (int)((double)box_w * pl->src_h / pl->src_w + 0.5);
        if (pl->dst_h < 1) pl->dst_h = 1;
        pl->dst_dx = pl->dst_dy = 0;
    }
    pl->cols = pl->req_c ? pl->req_c
             : ceil_div((long)pl->X + pl->dst_dx + pl->dst_w, cw);
    pl->rows = pl->req_r && !pl->clipped ? pl->req_r
             : ceil_div((long)pl->Y + pl->dst_dy + pl->dst_h, ch);
    if (pl->cols < 1) pl->cols = 1;
    if (pl->rows < 1) pl->rows = 1;
}

static bool pl_mask_fit(GfxStore *st, GfxPlacement *pl, int shift);
static void sweep_anonymous(GfxStore *st);

void gfx_rescale(GfxStore *st, int cell_w, int cell_h)
{
    int i;
    bool gone = false;
    for (i = st->n_pls - 1; i >= 0; i--) {
        pl_fit(&st->pls[i], cell_w, cell_h);
        /* the cut-out cells are text cells: they stay where they are while
         * the picture covers more or fewer of them */
        if (!pl_mask_fit(st, &st->pls[i], 0)) {
            pl_remove(st, i);
            gone = true;
        }
    }
    if (gone)
        sweep_anonymous(st);
    rel_follow(st);
}

/* ---- replies ------------------------------------------------------------ */

static void reply(GfxResult *res, const GfxCmd *c, uint32_t id, uint32_t q,
                  const char *code, const char *msg)
{
    char *b = res->reply;
    int n = 0;
    bool ok = !strcmp(code, "OK");
    res->reply[0] = '\0';
    res->reply_len = 0;
    if (q >= 2 || (q == 1 && ok))
        return;
    if (!id && !(c->have & GFX_K_I))
        return;
    n += snprintf(b + n, GFX_REPLY_MAX - (size_t)n, "\033_G");
    if (id)
        n += snprintf(b + n, GFX_REPLY_MAX - (size_t)n, "i=%lu",
                      (unsigned long)id);
    if (c->have & GFX_K_I)
        n += snprintf(b + n, GFX_REPLY_MAX - (size_t)n, "%sI=%lu",
                      id ? "," : "", (unsigned long)c->I);
    if (c->p)
        n += snprintf(b + n, GFX_REPLY_MAX - (size_t)n, ",p=%lu",
                      (unsigned long)c->p);
    if (ok)
        n += snprintf(b + n, GFX_REPLY_MAX - (size_t)n, ";OK");
    else
        n += snprintf(b + n, GFX_REPLY_MAX - (size_t)n, ";%s:%s", code, msg);
    if (n > GFX_REPLY_MAX - 3)
        n = GFX_REPLY_MAX - 3;
    b[n++] = '\033';
    b[n++] = '\\';
    b[n] = '\0';
    res->reply_len = n;
}

static void trace(const GfxEnv *env, char a, uint32_t id, const char *code)
{
    if (env->trace)
        env->trace(env->ctx, a, id, code);
}

/* ---- placing ------------------------------------------------------------ */

static const char *pl_insert(GfxStore *st, const GfxEnv *env, GfxImage *img,
                             GfxPlacement *plp, GfxResult *res,
                             const char **msg);

/* A relative placement (P/Q/H/V): finds the parent and anchors pl to it.
 * The parent is image P's placement Q; Q=0 is its newest placement without
 * an id. Returns an error code or NULL. */
static const char *rel_parent(const GfxStore *st, const GfxImage *img,
                              const GfxCmd *c, GfxPlacement *pl,
                              const char **msg)
{
    const GfxPlacement *par = NULL;
    int i, pi;
    if (!(c->have & GFX_K_P) || !c->P ||
        (pi = img_index_by_id(st, c->P)) < 0) {
        *msg = "no parent image";
        return "ENOPARENT";
    }
    for (i = 0; i < st->n_pls; i++) {
        const GfxPlacement *o = &st->pls[i];
        /* a virtual parent has no place of its own here: not one */
        if (o->image_key != st->imgs[pi].key || o->placement_id != c->Q ||
            o->virt)
            continue;
        if (!par || o->serial > par->serial)
            par = o;
    }
    if (!par) {
        *msg = "no parent placement";
        return "ENOPARENT";
    }
    /* This placement replaces one of its own ancestors (or itself): a loop. */
    if (pl->placement_id) {
        const GfxPlacement *a = par;
        int d = 0;
        for (;;) {
            if (a->image_key == img->key && a->placement_id == pl->placement_id) {
                *msg = "the placement would be its own ancestor";
                return "ECYCLE";
            }
            if (!a->parent || ++d > GFX_REL_DEPTH + 1)
                break;
            i = pl_index_by_serial(st, a->parent);
            if (i < 0)
                break;
            a = &st->pls[i];
        }
    }
    if (rel_depth(st, par) + 1 > GFX_REL_DEPTH) {
        *msg = "chain of relative placements too long";
        return "ETOODEEP";
    }
    pl->parent = par->serial;
    pl->rel_h = c->H;
    pl->rel_v = c->V;
    pl->screen = par->screen;
    pl->abs_line = par->abs_line + c->V;
    pl->col = par->col + c->H;
    pl->no_cursor = true;              /* never moves the cursor */
    return NULL;
}

/* Returns an error code or NULL. */
static const char *place(GfxStore *st, const GfxEnv *env, GfxImage *img,
                         const GfxCmd *c, GfxResult *res, const char **msg)
{
    GfxPlacement pl;
    long sx, sy, sw, sh;

    if (env->cell_w <= 0 || env->cell_h <= 0) {
        *msg = "cell size unknown";
        return "EINVAL";
    }
    sx = c->x < (uint32_t)img->w ? (long)c->x : img->w;
    sy = c->y < (uint32_t)img->h ? (long)c->y : img->h;
    sw = c->w ? (long)c->w : img->w;
    sh = c->h ? (long)c->h : img->h;
    if (sw > img->w - sx) sw = img->w - sx;
    if (sh > img->h - sy) sh = img->h - sy;
    if (sw <= 0 || sh <= 0) {
        *msg = "source rectangle outside the image";
        return "EINVAL";
    }
    memset(&pl, 0, sizeof(pl));
    pl.image_key = img->key;
    pl.image_id = img->id;
    pl.placement_id = img->id ? c->p : 0;
    pl.screen = env->screen;
    pl.abs_line = env->top_abs + env->cur_y;
    pl.col = env->cur_x;
    pl.src_x = (int)sx;
    pl.src_y = (int)sy;
    pl.src_w = (int)sw;
    pl.src_h = (int)sh;
    pl.X = c->X < (uint32_t)env->cell_w ? (int)c->X : env->cell_w - 1;
    pl.Y = c->Y < (uint32_t)env->cell_h ? (int)c->Y : env->cell_h - 1;
    pl.req_c = (int)(c->c > 10000 ? 10000 : c->c);
    pl.req_r = (int)(c->r > 10000 ? 10000 : c->r);
    pl.no_cursor = c->C == 1;
    pl.z = c->z;
    if (c->U == 1) {
        /* virtual: shown only through the placeholders in the text */
        if (c->have & (GFX_K_P | GFX_K_Q | GFX_K_H | GFX_K_V)) {
            *msg = "a virtual placement cannot be relative";
            return "EINVAL";
        }
        pl.virt = true;
        pl.no_cursor = true;
    } else if (c->have & (GFX_K_P | GFX_K_Q | GFX_K_H | GFX_K_V)) {
        const char *code = rel_parent(st, img, c, &pl, msg);
        if (code)
            return code;
    }
    pl_fit(&pl, env->cell_w, env->cell_h);
    return pl_insert(st, env, img, &pl, res, msg);
}

/* Stores pl (replacing the image's placement with the same placement id,
 * if any) and sets the cursor move. Returns an error code or NULL. */
static const char *pl_insert(GfxStore *st, const GfxEnv *env, GfxImage *img,
                             GfxPlacement *plp, GfxResult *res,
                             const char **msg)
{
    GfxPlacement pl = *plp, *slot = NULL;
    int i;

    if (pl.placement_id)
        for (i = 0; i < st->n_pls; i++)
            if (st->pls[i].image_key == img->key &&
                st->pls[i].placement_id == pl.placement_id) {
                slot = &st->pls[i];
                break;
            }
    if (slot) {
        pl.serial = slot->serial;
        pl_forget(st, slot);
    } else {
        /* full: an anonymous image left only in the scrollback goes, as
         * when the store's bytes run out */
        while (st->n_pls >= st->max_placements) {
            int v = parked_victim(st, env, img->key);
            if (v < 0)
                break;
            img_remove(st, v);                  /* moves the array */
            img = &st->imgs[img_index_by_key(st, pl.image_key)];
        }
        if (st->n_pls >= st->max_placements) {
            *msg = "too many placements";
            return "ENOSPC";
        }
        if (!grow((void **)&st->pls, &st->cap_pls, st->n_pls + 1,
                  sizeof(*st->pls))) {
            *msg = "out of memory";
            return "ENOSPC";
        }
        slot = &st->pls[st->n_pls++];
        pl.serial = ++st->serial;
    }
    *slot = pl;
    if (pl.cell_bound)
        st->n_cellbound++;
    img->last_use = ++st->tick;
    res->changed = true;
    if (!pl.no_cursor) {
        res->cur_dx = pl.cols;
        res->cur_dy = pl.rows - 1;
    }
    return NULL;
}

/* ---- transmitting ------------------------------------------------------- */

static void pending_start(GfxStore *st, const GfxCmd *c, const char *err,
                          const char *msg)
{
    pending_free(st);
    st->pend.active = true;
    st->pend.cmd = *c;
    st->pend.cmd.payload = NULL;
    st->pend.cmd.payload_len = 0;
    if (err) {
        st->pend.err_code = err;
        set_err(st->pend.err_msg, msg);
    }
}

/* Base64 into p's buffer, at most max bytes (more marks it big). */
static void pend_feed(GfxPending *p, size_t max, const unsigned char *payload,
                      size_t len)
{
    size_t need, got;
    if (p->bad || p->big || p->err_code)
        return;
    need = p->len + len / 4 * 3 + 6;
    if (need > p->cap) {
        size_t ncap = p->cap ? p->cap * 2 : 4096;
        unsigned char *n;
        while (ncap < need)
            ncap *= 2;
        if (ncap > max + 3)
            ncap = max + 3;
        if (ncap < need) {
            p->big = true;
            return;
        }
        n = realloc(p->buf, ncap);
        if (!n) {
            p->big = true;
            return;
        }
        p->buf = n;
        p->cap = ncap;
    }
    if (!gfx_b64_feed(payload, len, p->carry, &p->ncarry, p->buf + p->len,
                      &got)) {
        p->bad = true;
        return;
    }
    p->len += got;
    if (p->len > max)
        p->big = true;
}

static void pending_feed(GfxStore *st, const unsigned char *payload,
                         size_t len)
{
    pend_feed(&st->pend, st->pending_max, payload, len);
}

/* The upload ended: the carried base64 tail is added and the buffer handed
 * over (*data, the caller frees it). Returns an error code or NULL. */
static const char *pend_take(GfxPending *p, unsigned char **data,
                             size_t *datalen, const char **msg)
{
    unsigned char tailbuf[3];
    size_t tail = 0;

    *data = NULL;
    *datalen = 0;
    if (p->bad) {
        *msg = "invalid base64 payload";
        return "EINVAL";
    }
    if (p->big) {
        *msg = "too much data";
        return "EFBIG";
    }
    if (!b64_finish(p->carry, &p->ncarry, tailbuf, &tail)) {
        *msg = "invalid base64 payload";
        return "EINVAL";
    }
    if (tail) {
        if (p->len + tail > p->cap) {
            unsigned char *n = realloc(p->buf, p->len + tail);
            if (!n) {
                *msg = "out of memory";
                return "ENOSPC";
            }
            p->buf = n;
            p->cap = p->len + tail;
        }
        memcpy(p->buf + p->len, tailbuf, tail);
        p->len += tail;
    }
    *data = p->buf;
    *datalen = p->len;
    p->buf = NULL;                      /* the caller's now */
    return NULL;
}

/* A decoder's pixels against the limits (freed and NULL when over them),
 * and whether they are opaque. Returns an error code or NULL. */
static const char *decoded_check(const GfxStore *st, unsigned char **px,
                                 int w, int h, bool *opaque, const char **msg)
{
    size_t i, n;
    if (w <= 0 || h <= 0 || w > st->max_side || h > st->max_side ||
        (uint64_t)w * (uint64_t)h > st->max_pixels) {
        free(*px);
        *px = NULL;
        *msg = "image too large";
        return "EFBIG";
    }
    n = (size_t)w * h;
    *opaque = true;
    for (i = 0; i < n; i++)
        if ((*px)[i * 4 + 3] != 255) {
            *opaque = false;
            break;
        }
    return NULL;
}

static const char *frame_load(GfxStore *st, const GfxEnv *env,
                              const GfxCmd *c, unsigned char *px, int pw,
                              int ph, GfxResult *res, uint32_t *reply_id,
                              const char **msg);
static bool grow_frames(GfxImage *img);
static void frame_delete(GfxStore *st, const GfxCmd *c, bool cap,
                         GfxResult *res);

/* The last chunk arrived: decode, store, place, reply. Returns success. */
static bool pending_finish(GfxStore *st, const GfxEnv *env, uint32_t q,
                           GfxResult *res)
{
    GfxPending *p = &st->pend;
    GfxCmd c = p->cmd;
    const char *code = NULL, *msg = "";
    char errmsg[GFX_ERR_MAX];
    unsigned char *data = NULL, *px = NULL;
    size_t datalen = 0;
    int w = 0, h = 0, idx;
    bool opaque = false;
    uint32_t reply_id = c.i;
    GfxImage *img = NULL;

    if (p->err_code) {
        code = p->err_code;
        memcpy(errmsg, p->err_msg, sizeof(errmsg));
        msg = errmsg;
    } else {
        code = pend_take(p, &data, &datalen, &msg);
    }

    if (!code && c.o == 'z') {
        unsigned char *out = NULL;
        size_t outlen = 0, max_out = c.f == 100 ? st->pending_max
                      : (size_t)c.s * c.v * (c.f / 8);
        if (!data || !env->inflate(env->ctx, data, datalen, max_out, &out,
                                   &outlen) || !out) {
            code = "EINVAL";
            msg = "inflate failed";
        } else {
            free(data);
            data = out;
            datalen = outlen;
        }
    }
    if (!code && c.f == 100) {
        if (!data || datalen == 0 ||
            !env->decode_png(env->ctx, data, datalen, &px, &w, &h) || !px) {
            code = "EBADPNG";
            msg = "PNG decode failed";
        } else {
            code = decoded_check(st, &px, w, h, &opaque, &msg);
        }
    } else if (!code) {
        int bpp = (int)c.f / 8;
        size_t need = (size_t)c.s * c.v * bpp;
        if (datalen != need) {
            code = "ENODATA";
            msg = "image data size does not match s*v";
        } else {
            w = (int)c.s;
            h = (int)c.v;
            px = malloc((size_t)w * h * 4);
            if (!px) {
                code = "ENOSPC";
                msg = "out of memory";
            } else {
                opaque = gfx_to_bgra(data, bpp, (size_t)w * h, px);
            }
        }
    }
    free(data);
    pending_free(st);

    if (!code && c.a == 'q') {
        free(px);
        px = NULL;
    } else if (!code && c.a == 'f') {
        code = frame_load(st, env, &c, px, w, h, res, &reply_id, &msg);
        px = NULL;                          /* taken over */
    } else if (!code) {
        idx = -1;
        if (c.i) {
            idx = img_index_by_id(st, c.i);
            if (idx >= 0)
                img_remove(st, idx);            /* data and placements go */
        }
        img = img_insert(st, env, px, w, h, opaque);
        px = NULL;
        if (!img) {
            code = "ENOSPC";
            msg = "image store full";
        } else {
            img->id = c.i ? c.i : (c.I ? free_id(st) : 0);
            img->number = c.I;
            reply_id = img->id;
            res->changed = true;
            if (c.a == 'T')
                code = place(st, env, img, &c, res, &msg);
        }
    }
    sweep_anonymous(st);
    reply(res, &c, reply_id, q, code ? code : "OK", msg);
    trace(env, c.a, reply_id, code ? code : "OK");
    return code == NULL;
}

/* Validates a transmit command's keys; an error code or NULL. */
static const char *transmit_check(const GfxStore *st, const GfxEnv *env,
                                  const GfxCmd *c, const char **msg)
{
    if (c->t != 'd') {
        *msg = "only direct transmission (t=d) is supported";
        return "EINVAL";
    }
    if (c->o == 'z' && !env->inflate) {
        *msg = "compression is not supported";
        return "EINVAL";
    }
    if (c->f == 100 && !env->decode_png) {
        *msg = "PNG is not supported";
        return "EINVAL";
    }
    if (c->s > (uint32_t)st->max_side || c->v > (uint32_t)st->max_side) {
        *msg = "image too large";
        return "EFBIG";
    }
    if (c->f != 100) {
        if (!c->s || !c->v) {
            *msg = "zero width or height";
            return "EINVAL";
        }
        if ((uint64_t)c->s * c->v > st->max_pixels ||
            (uint64_t)c->s * c->v * 4 > st->max_bytes) {
            *msg = "image too large";
            return "EFBIG";
        }
    }
    return NULL;
}

/* ---- deleting ----------------------------------------------------------- */

/* Deletes placements that pass filt; capital modes free the images left
 * without placements. */
typedef bool (*PlFilter)(const GfxPlacement *pl, const GfxEnv *env,
                         const GfxCmd *c);

static bool on_screen(const GfxPlacement *pl, const GfxEnv *env)
{
    return pl->screen == env->screen;
}

static bool f_all(const GfxPlacement *pl, const GfxEnv *env, const GfxCmd *c)
{
    (void)c;
    return on_screen(pl, env) && pl->abs_line + pl->rows > env->top_abs;
}

static bool f_id(const GfxPlacement *pl, const GfxEnv *env, const GfxCmd *c)
{
    (void)env;
    return c->i && pl->image_id == c->i &&
           (!c->p || pl->placement_id == c->p);
}

static bool f_range(const GfxPlacement *pl, const GfxEnv *env, const GfxCmd *c)
{
    (void)env;
    return pl->image_id && pl->image_id >= c->x && pl->image_id <= c->y;
}

static bool hit_col(const GfxPlacement *pl, long x1)
{
    return pl->col <= x1 - 1 && x1 - 1 < (long)pl->col + pl->cols;
}

static bool hit_row(const GfxPlacement *pl, const GfxEnv *env, long y1)
{
    long row0 = pl->abs_line - env->top_abs;
    return row0 <= y1 - 1 && y1 - 1 < row0 + pl->rows;
}

static bool f_x(const GfxPlacement *pl, const GfxEnv *env, const GfxCmd *c)
{
    return on_screen(pl, env) && hit_col(pl, c->x);
}

static bool f_y(const GfxPlacement *pl, const GfxEnv *env, const GfxCmd *c)
{
    return on_screen(pl, env) && hit_row(pl, env, c->y);
}

static bool f_point(const GfxPlacement *pl, const GfxEnv *env, const GfxCmd *c)
{
    return on_screen(pl, env) && hit_col(pl, c->x) && hit_row(pl, env, c->y);
}

static bool f_point_z(const GfxPlacement *pl, const GfxEnv *env,
                      const GfxCmd *c)
{
    return f_point(pl, env, c) && pl->z == c->z;
}

static bool f_cursor(const GfxPlacement *pl, const GfxEnv *env,
                     const GfxCmd *c)
{
    (void)c;
    return on_screen(pl, env) && hit_col(pl, (long)env->cur_x + 1) &&
           hit_row(pl, env, (long)env->cur_y + 1);
}

static bool f_z(const GfxPlacement *pl, const GfxEnv *env, const GfxCmd *c)
{
    return on_screen(pl, env) && pl->z == c->z;
}

static void delete_filtered(GfxStore *st, const GfxEnv *env, const GfxCmd *c,
                            PlFilter filt, bool free_images, GfxResult *res)
{
    uint32_t touched[GFX_MAX_PLACEMENTS];
    int ntouched = 0, i, j;
    for (i = st->n_pls - 1; i >= 0; i--) {
        /* a virtual placement goes only by its image (i/I, r/R, n/N) */
        if (st->pls[i].virt && filt != f_id && filt != f_range)
            continue;
        if (!filt(&st->pls[i], env, c))
            continue;
        if (free_images && ntouched < GFX_MAX_PLACEMENTS)
            touched[ntouched++] = st->pls[i].image_key;
        pl_remove(st, i);
        res->changed = true;
    }
    for (i = 0; i < ntouched; i++) {
        j = img_index_by_key(st, touched[i]);
        if (j >= 0 && !placements_of(st, touched[i]))
            img_remove(st, j);
    }
}

static const char *do_delete(GfxStore *st, const GfxEnv *env, const GfxCmd *c,
                             GfxResult *res, const char **msg)
{
    char d = c->d;
    bool cap = d >= 'A' && d <= 'Z';
    int i;

    switch (d) {
      case 'a': case 'A':
        delete_filtered(st, env, c, f_all, cap, res);
        break;
      case 'i': case 'I':
        delete_filtered(st, env, c, f_id, cap, res);
        if (cap && !c->p && (i = img_index_by_id(st, c->i)) >= 0 &&
            !placements_of(st, st->imgs[i].key))
            img_remove(st, i);
        break;
      case 'n': case 'N':
        i = img_index_by_number(st, c->I);
        if (i >= 0) {
            uint32_t key = st->imgs[i].key;
            int k;
            for (k = st->n_pls - 1; k >= 0; k--)
                if (st->pls[k].image_key == key &&
                    (!c->p || st->pls[k].placement_id == c->p)) {
                    pl_remove(st, k);
                    res->changed = true;
                }
            if (cap && !placements_of(st, key))
                img_remove(st, i);
        }
        break;
      case 'r': case 'R':
        delete_filtered(st, env, c, f_range, cap, res);
        if (cap)
            for (i = st->n_imgs - 1; i >= 0; i--)
                if (st->imgs[i].id && st->imgs[i].id >= c->x &&
                    st->imgs[i].id <= c->y &&
                    !placements_of(st, st->imgs[i].key))
                    img_remove(st, i);
        break;
      case 'c': case 'C':
        delete_filtered(st, env, c, f_cursor, cap, res);
        break;
      case 'p': case 'P':
        delete_filtered(st, env, c, f_point, cap, res);
        break;
      case 'q': case 'Q':
        delete_filtered(st, env, c, f_point_z, cap, res);
        break;
      case 'x': case 'X':
        delete_filtered(st, env, c, f_x, cap, res);
        break;
      case 'y': case 'Y':
        delete_filtered(st, env, c, f_y, cap, res);
        break;
      case 'z': case 'Z':
        delete_filtered(st, env, c, f_z, cap, res);
        break;
      case 'f': case 'F':
        frame_delete(st, c, cap, res);
        break;
      default:
        *msg = "unknown deletion";
        return "EINVAL";
    }
    sweep_anonymous(st);
    return NULL;
}

/* ---- Unicode placeholders ------------------------------------------------ */

/* kitty's rowcolumn-diacritics.txt, in order: the index is the number. */
static const uint32_t gfx_diacritics[] = {
    0x0305, 0x030D, 0x030E, 0x0310, 0x0312, 0x033D, 0x033E, 0x033F, 0x0346,
    0x034A, 0x034B, 0x034C, 0x0350, 0x0351, 0x0352, 0x0357, 0x035B, 0x0363,
    0x0364, 0x0365, 0x0366, 0x0367, 0x0368, 0x0369, 0x036A, 0x036B, 0x036C,
    0x036D, 0x036E, 0x036F, 0x0483, 0x0484, 0x0485, 0x0486, 0x0487, 0x0592,
    0x0593, 0x0594, 0x0595, 0x0597, 0x0598, 0x0599, 0x059C, 0x059D, 0x059E,
    0x059F, 0x05A0, 0x05A1, 0x05A8, 0x05A9, 0x05AB, 0x05AC, 0x05AF, 0x05C4,
    0x0610, 0x0611, 0x0612, 0x0613, 0x0614, 0x0615, 0x0616, 0x0617, 0x0657,
    0x0658, 0x0659, 0x065A, 0x065B, 0x065D, 0x065E, 0x06D6, 0x06D7, 0x06D8,
    0x06D9, 0x06DA, 0x06DB, 0x06DC, 0x06DF, 0x06E0, 0x06E1, 0x06E2, 0x06E4,
    0x06E7, 0x06E8, 0x06EB, 0x06EC, 0x0730, 0x0732, 0x0733, 0x0735, 0x0736,
    0x073A, 0x073D, 0x073F, 0x0740, 0x0741, 0x0743, 0x0745, 0x0747, 0x0749,
    0x074A, 0x07EB, 0x07EC, 0x07ED, 0x07EE, 0x07EF, 0x07F0, 0x07F1, 0x07F3,
    0x0816, 0x0817, 0x0818, 0x0819, 0x081B, 0x081C, 0x081D, 0x081E, 0x081F,
    0x0820, 0x0821, 0x0822, 0x0823, 0x0825, 0x0826, 0x0827, 0x0829, 0x082A,
    0x082B, 0x082C, 0x082D, 0x0951, 0x0953, 0x0954, 0x0F82, 0x0F83, 0x0F86,
    0x0F87, 0x135D, 0x135E, 0x135F, 0x17DD, 0x193A, 0x1A17, 0x1A75, 0x1A76,
    0x1A77, 0x1A78, 0x1A79, 0x1A7A, 0x1A7B, 0x1A7C, 0x1B6B, 0x1B6D, 0x1B6E,
    0x1B6F, 0x1B70, 0x1B71, 0x1B72, 0x1B73, 0x1CD0, 0x1CD1, 0x1CD2, 0x1CDA,
    0x1CDB, 0x1CE0, 0x1DC0, 0x1DC1, 0x1DC3, 0x1DC4, 0x1DC5, 0x1DC6, 0x1DC7,
    0x1DC8, 0x1DC9, 0x1DCB, 0x1DCC, 0x1DD1, 0x1DD2, 0x1DD3, 0x1DD4, 0x1DD5,
    0x1DD6, 0x1DD7, 0x1DD8, 0x1DD9, 0x1DDA, 0x1DDB, 0x1DDC, 0x1DDD, 0x1DDE,
    0x1DDF, 0x1DE0, 0x1DE1, 0x1DE2, 0x1DE3, 0x1DE4, 0x1DE5, 0x1DE6, 0x1DFE,
    0x20D0, 0x20D1, 0x20D4, 0x20D5, 0x20D6, 0x20D7, 0x20DB, 0x20DC, 0x20E1,
    0x20E7, 0x20E9, 0x20F0, 0x2CEF, 0x2CF0, 0x2CF1, 0x2DE0, 0x2DE1, 0x2DE2,
    0x2DE3, 0x2DE4, 0x2DE5, 0x2DE6, 0x2DE7, 0x2DE8, 0x2DE9, 0x2DEA, 0x2DEB,
    0x2DEC, 0x2DED, 0x2DEE, 0x2DEF, 0x2DF0, 0x2DF1, 0x2DF2, 0x2DF3, 0x2DF4,
    0x2DF5, 0x2DF6, 0x2DF7, 0x2DF8, 0x2DF9, 0x2DFA, 0x2DFB, 0x2DFC, 0x2DFD,
    0x2DFE, 0x2DFF, 0xA66F, 0xA67C, 0xA67D, 0xA6F0, 0xA6F1, 0xA8E0, 0xA8E1,
    0xA8E2, 0xA8E3, 0xA8E4, 0xA8E5, 0xA8E6, 0xA8E7, 0xA8E8, 0xA8E9, 0xA8EA,
    0xA8EB, 0xA8EC, 0xA8ED, 0xA8EE, 0xA8EF, 0xA8F0, 0xA8F1, 0xAAB0, 0xAAB2,
    0xAAB3, 0xAAB7, 0xAAB8, 0xAABE, 0xAABF, 0xAAC1, 0xFE20, 0xFE21, 0xFE22,
    0xFE23, 0xFE24, 0xFE25, 0xFE26, 0x10A0F, 0x10A38, 0x1D185, 0x1D186,
    0x1D187, 0x1D188, 0x1D189, 0x1D1AA, 0x1D1AB, 0x1D1AC, 0x1D1AD, 0x1D242,
    0x1D243, 0x1D244
};

int gfx_diacritic(unsigned long cp)
{
    int lo = 0, hi = (int)(sizeof(gfx_diacritics) / sizeof(gfx_diacritics[0])) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (gfx_diacritics[mid] == cp)
            return mid;
        if (gfx_diacritics[mid] < cp)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
}

bool gfx_any_virtual(const GfxStore *st)
{
    int i;
    for (i = 0; i < st->n_pls; i++)
        if (st->pls[i].virt)
            return true;
    return false;
}

int gfx_placeholder_piece(const GfxStore *st, uint32_t id, uint32_t pid,
                          int prow, int pcol0, int pcol1, int vrow, int vcol0,
                          int cell_w, int cell_h, GfxVisible *out)
{
    const GfxPlacement *pl = NULL;
    const GfxImage *img;
    double bw, bh, s, ox, oy, ix0, ix1, iy0, iy1, bx, by;
    int i, ii = img_index_by_id(st, id);

    if (ii < 0 || cell_w <= 0 || cell_h <= 0 || prow < 0 || pcol0 < 0)
        return 0;
    img = &st->imgs[ii];
    /* the placement with that id, or with pid 0 the image's newest virtual one */
    for (i = 0; i < st->n_pls; i++) {
        const GfxPlacement *o = &st->pls[i];
        if (!o->virt || o->image_key != img->key)
            continue;
        if (pid ? o->placement_id == pid : (!pl || o->serial > pl->serial))
            pl = o;
        if (pid && pl)
            break;
    }
    if (!pl || !img->px || img->w <= 0 || img->h <= 0 ||
        prow >= pl->rows || pcol0 >= pl->cols)
        return 0;
    if (pcol1 >= pl->cols)
        pcol1 = pl->cols - 1;
    /* the picture in its box: scaled to fit, centred */
    bw = (double)pl->cols * cell_w;
    bh = (double)pl->rows * cell_h;
    s = bw / img->w < bh / img->h ? bw / img->w : bh / img->h;
    ox = (bw - img->w * s) / 2;
    oy = (bh - img->h * s) / 2;
    /* the run's cells in the box, cut to the picture */
    ix0 = (double)pcol0 * cell_w;
    ix1 = (double)(pcol1 + 1) * cell_w;
    iy0 = (double)prow * cell_h;
    iy1 = (double)(prow + 1) * cell_h;
    if (ix0 < ox) ix0 = ox;
    if (iy0 < oy) iy0 = oy;
    if (ix1 > ox + img->w * s) ix1 = ox + img->w * s;
    if (iy1 > oy + img->h * s) iy1 = oy + img->h * s;
    if (ix1 - ix0 < 0.5 || iy1 - iy0 < 0.5)
        return 0;
    /* the box's origin in view pixels */
    bx = (double)(vcol0 - pcol0) * cell_w;
    by = (double)(vrow - prow) * cell_h;
    memset(out, 0, sizeof(*out));
    out->img = img;
    out->pl = pl;
    out->c0 = vcol0;
    out->c1 = vcol0 + (pcol1 - pcol0);
    out->r0 = out->r1 = vrow;
    out->dx0 = (int)(bx + ix0 + 0.5);
    out->dy0 = (int)(by + iy0 + 0.5);
    out->dx1 = (int)(bx + ix1 + 0.5);
    out->dy1 = (int)(by + iy1 + 0.5);
    out->sx = (int)((ix0 - ox) / s + 0.5);
    out->sy = (int)((iy0 - oy) / s + 0.5);
    out->sw = (int)((ix1 - ox) / s + 0.5) - out->sx;
    out->sh = (int)((iy1 - oy) / s + 0.5) - out->sy;
    if (out->sx + out->sw > img->w) out->sw = img->w - out->sx;
    if (out->sy + out->sh > img->h) out->sh = img->h - out->sy;
    out->z = pl->z;
    return out->sw > 0 && out->sh > 0 && out->dx1 > out->dx0 && out->dy1 > out->dy0;
}

/* ---- animation ---------------------------------------------------------- */

/* The frame shown is px; a new one is new pixels to the painters. */
static void img_show(GfxStore *st, GfxImage *img)
{
    if (img->frames)
        img->px = img->frames[img->cur];
    img->serial = ++st->serial;
}

/* A single picture becomes frame 1 of an animation. */
static bool img_frames_init(GfxImage *img)
{
    if (img->frames)
        return true;
    img->frames = malloc(sizeof(*img->frames));
    img->gaps = malloc(sizeof(*img->gaps));
    if (!img->frames || !img->gaps) {
        free(img->frames);
        free(img->gaps);
        img->frames = NULL;
        img->gaps = NULL;
        return false;
    }
    img->frames[0] = img->px;
    img->gaps[0] = 0;                  /* the root frame: no gap of its own */
    img->n_frames = 1;
    img->cur = 0;
    return true;
}

static bool px_opaque(const unsigned char *px, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        if (px[i * 4 + 3] != 255)
            return false;
    return true;
}

/* sw x sh pixels of src (stride sstride pixels) onto dst (stride dstride)
 * at their top-lefts: replaced, or blended over (premultiplied). */
static void px_put(unsigned char *dst, int dstride, const unsigned char *src,
                   int sstride, int sw, int sh, bool replace)
{
    int x, y;
    for (y = 0; y < sh; y++) {
        unsigned char *d = dst + (size_t)y * dstride * 4;
        const unsigned char *s = src + (size_t)y * sstride * 4;
        if (replace) {
            memmove(d, s, (size_t)sw * 4);
            continue;
        }
        for (x = 0; x < sw * 4; x += 4) {
            unsigned ia = 255 - s[x + 3];
            d[x]     = (unsigned char)(s[x]     + (d[x]     * ia + 127) / 255);
            d[x + 1] = (unsigned char)(s[x + 1] + (d[x + 1] * ia + 127) / 255);
            d[x + 2] = (unsigned char)(s[x + 2] + (d[x + 2] * ia + 127) / 255);
            d[x + 3] = (unsigned char)(s[x + 3] + (d[x + 3] * ia + 127) / 255);
        }
    }
}

/* Y: the background as 0xRRGGBBAA, premultiplied BGRA into four bytes. */
static void px_rgba(uint32_t rgba, unsigned char out[4])
{
    unsigned a = rgba & 0xff;
    out[0] = (unsigned char)(((rgba >> 8) & 0xff) * a / 255);
    out[1] = (unsigned char)(((rgba >> 16) & 0xff) * a / 255);
    out[2] = (unsigned char)(((rgba >> 24) & 0xff) * a / 255);
    out[3] = (unsigned char)a;
}

/* a=f: a frame's pixels (px, pw x ph, taken over) arrived. Into frame r
 * (edited), or a new frame on frame c (or on the background Y), at x,y;
 * X=1 replaces, else blends. Returns an error code or NULL. */
static const char *frame_load(GfxStore *st, const GfxEnv *env,
                              const GfxCmd *c, unsigned char *px, int pw,
                              int ph, GfxResult *res, uint32_t *reply_id,
                              const char **msg)
{
    int i = c->i ? img_index_by_id(st, c->i) : img_index_by_number(st, c->I);
    GfxImage *img;
    unsigned char *canvas;
    size_t bytes;
    int target, cw, chh;
    bool fresh;

    if (i < 0) {
        free(px);
        *msg = "no image with this id";
        return "ENOENT";
    }
    img = &st->imgs[i];
    *reply_id = img->id;
    bytes = (size_t)img->w * img->h * 4;
    if (c->x >= (uint32_t)img->w || c->y >= (uint32_t)img->h) {
        free(px);
        *msg = "frame rectangle outside the image";
        return "EINVAL";
    }
    if (!img_frames_init(img)) {
        free(px);
        *msg = "out of memory";
        return "ENOSPC";
    }
    fresh = !(c->r >= 1 && c->r <= (uint32_t)img->n_frames);
    if (fresh) {
        if (c->c > (uint32_t)img->n_frames) {
            free(px);
            *msg = "no such base frame";
            return "EINVAL";
        }
        if (img->n_frames >= GFX_MAX_FRAMES) {
            free(px);
            *msg = "too many frames";
            return "ENOSPC";
        }
        if (!make_room_for(st, env, bytes, img->key)) {
            free(px);
            *msg = "image store full";
            return "ENOSPC";
        }
        i = img_index_by_key(st, img->key);  /* make_room moved the array */
        img = &st->imgs[i];
        canvas = malloc(bytes);
        if (!canvas || !grow_frames(img)) {
            free(canvas);
            free(px);
            *msg = "out of memory";
            return "ENOSPC";
        }
        if (c->c) {
            memcpy(canvas, img->frames[c->c - 1], bytes);
        } else {
            unsigned char bg[4];
            size_t k;
            px_rgba(c->Y, bg);
            for (k = 0; k < (size_t)img->w * img->h; k++)
                memcpy(canvas + k * 4, bg, 4);
        }
        target = img->n_frames;
        img->frames[target] = canvas;
        img->gaps[target] = c->z > 0 ? c->z : c->z < 0 ? 0 : GFX_DEFAULT_GAP;
        img->n_frames++;
        st->bytes += bytes;
    } else {
        target = (int)c->r - 1;
        canvas = img->frames[target];
        if (c->z)
            img->gaps[target] = c->z > 0 ? c->z : 0;
    }
    cw = pw < img->w - (int)c->x ? pw : img->w - (int)c->x;
    chh = ph < img->h - (int)c->y ? ph : img->h - (int)c->y;
    px_put(canvas + ((size_t)c->y * img->w + c->x) * 4, img->w, px, pw, cw, chh,
           c->X == 1);
    free(px);
    if (!px_opaque(canvas, (size_t)img->w * img->h))
        img->opaque = false;
    img->last_use = ++st->tick;
    if (target == img->cur) {
        img_show(st, img);
        res->changed = true;
    }
    return NULL;
}

/* a=a: s state (1 stop, 2 loading, 3 loop), v loops, c the frame shown,
 * r + z a frame's gap. Returns an error code or NULL. */
static const char *anim_control(GfxStore *st, const GfxEnv *env,
                                const GfxCmd *c, GfxResult *res,
                                const char **msg)
{
    int i = c->i ? img_index_by_id(st, c->i) : img_index_by_number(st, c->I);
    GfxImage *img;
    if (i < 0) {
        *msg = "no image with this id";
        return "ENOENT";
    }
    img = &st->imgs[i];
    if (!img_frames_init(img)) {
        *msg = "out of memory";
        return "ENOSPC";
    }
    if (c->r >= 1 && c->r <= (uint32_t)img->n_frames && (c->have & GFX_K_z))
        img->gaps[c->r - 1] = c->z > 0 ? c->z : 0;
    if (c->v)
        img->max_loops = c->v == 1 ? 0 : (int)c->v - 1;
    if (c->c >= 1) {
        int f = (int)(c->c > (uint32_t)img->n_frames ? img->n_frames : c->c) - 1;
        if (f != img->cur) {
            img->cur = f;
            img_show(st, img);
            res->changed = true;
        }
        img->due = env->now_ms + (unsigned long)img->gaps[img->cur];
    }
    if (c->s == 1) {
        img->anim = 0;
        img->loops = 0;
    } else if (c->s == 2 || c->s == 3) {
        if (!img->anim)
            img->due = env->now_ms + (unsigned long)img->gaps[img->cur];
        img->anim = c->s == 2 ? 'l' : 'p';
    }
    return NULL;
}

/* a=c: rectangle w x h of frame r at X,Y onto frame c at x,y (C=1 replaces,
 * else blends). Returns an error code or NULL. */
static const char *frame_compose(GfxStore *st, const GfxCmd *c,
                                 GfxResult *res, const char **msg)
{
    int i = c->i ? img_index_by_id(st, c->i) : img_index_by_number(st, c->I);
    GfxImage *img;
    uint32_t w, h;
    unsigned char *src, *dst, *tmp;
    if (i < 0) {
        *msg = "no image with this id";
        return "ENOENT";
    }
    img = &st->imgs[i];
    if (!img_frames_init(img)) {
        *msg = "out of memory";
        return "ENOSPC";
    }
    if (!c->r || !c->c || c->r > (uint32_t)img->n_frames ||
        c->c > (uint32_t)img->n_frames) {
        *msg = "no such frame";
        return "ENOENT";
    }
    w = c->w ? c->w : (uint32_t)img->w;
    h = c->h ? c->h : (uint32_t)img->h;
    if ((uint64_t)c->X + w > (uint64_t)img->w || (uint64_t)c->Y + h > (uint64_t)img->h ||
        (uint64_t)c->x + w > (uint64_t)img->w || (uint64_t)c->y + h > (uint64_t)img->h) {
        *msg = "rectangle outside the image";
        return "EINVAL";
    }
    if (c->r == c->c && c->X < c->x + w && c->x < c->X + w &&
        c->Y < c->y + h && c->y < c->Y + h) {
        *msg = "the rectangles overlap in one frame";
        return "EINVAL";
    }
    src = img->frames[c->r - 1] + ((size_t)c->Y * img->w + c->X) * 4;
    dst = img->frames[c->c - 1] + ((size_t)c->y * img->w + c->x) * 4;
    /* a copy first: source and destination may be the same frame */
    tmp = malloc((size_t)w * h * 4);
    if (!tmp) {
        *msg = "out of memory";
        return "ENOSPC";
    }
    px_put(tmp, (int)w, src, img->w, (int)w, (int)h, true);
    px_put(dst, img->w, tmp, (int)w, (int)w, (int)h, c->C == 1);
    free(tmp);
    if (!px_opaque(img->frames[c->c - 1], (size_t)img->w * img->h))
        img->opaque = false;
    if ((int)c->c - 1 == img->cur) {
        img_show(st, img);
        res->changed = true;
    }
    return NULL;
}

/* d=f/F: frame r (1 and past the last clamp to the first and last) goes;
 * the frame shown stays the same frame where it can. F on a picture with
 * one frame left: the picture goes. */
static void frame_delete(GfxStore *st, const GfxCmd *c, bool cap,
                         GfxResult *res)
{
    int i = c->i ? img_index_by_id(st, c->i) : img_index_by_number(st, c->I);
    GfxImage *img;
    int f;
    if (i < 0)
        return;
    img = &st->imgs[i];
    if (!img->frames || img->n_frames <= 1) {
        if (cap) {
            img_remove(st, i);
            res->changed = true;
        }
        return;
    }
    f = c->r == 0 ? 0 : (int)(c->r > (uint32_t)img->n_frames ? img->n_frames : c->r) - 1;
    free(img->frames[f]);
    memmove(img->frames + f, img->frames + f + 1,
            (size_t)(img->n_frames - f - 1) * sizeof(*img->frames));
    memmove(img->gaps + f, img->gaps + f + 1,
            (size_t)(img->n_frames - f - 1) * sizeof(*img->gaps));
    img->n_frames--;
    st->bytes -= (size_t)img->w * img->h * 4;
    if (img->cur > f || img->cur >= img->n_frames)
        img->cur = img->cur > f ? img->cur - 1 : img->n_frames - 1;
    img_show(st, img);
    res->changed = true;
}

/* frames and gaps one bigger (realloc), the count unchanged */
static bool grow_frames(GfxImage *img)
{
    unsigned char **f = realloc(img->frames, sizeof(*f) * (size_t)(img->n_frames + 1));
    int *g;
    if (!f)
        return false;
    img->frames = f;
    g = realloc(img->gaps, sizeof(*g) * (size_t)(img->n_frames + 1));
    if (!g)
        return false;
    img->gaps = g;
    img->px = img->frames[img->cur];
    return true;
}

/* One playing picture at now: the frame due, gapless frames passed over. */
static bool anim_step(GfxStore *st, GfxImage *img, unsigned long now)
{
    int guard;
    bool moved = false;
    if (!img->anim || !img->frames || img->n_frames < 2)
        return false;
    if ((long)(now - img->due) < 0)
        return false;
    for (guard = 0; guard <= img->n_frames; guard++) {
        int next = img->cur + 1;
        if (next >= img->n_frames) {
            if (img->anim == 'l')
                break;                 /* waits at the last frame for more */
            img->loops++;
            if (img->max_loops && img->loops >= img->max_loops) {
                img->anim = 0;         /* stops on the last frame */
                break;
            }
            next = 0;
        }
        img->cur = next;
        moved = true;
        if (img->gaps[next] > 0)
            break;
    }
    if (moved)
        img_show(st, img);
    /* far behind (a window that slept): from now, not a burst of frames */
    if ((long)(now - img->due) > 1000)
        img->due = now;
    img->due += (unsigned long)(img->gaps[img->cur] > 0 ? img->gaps[img->cur] : 1000);
    return moved;
}

bool gfx_animate(GfxStore *st, unsigned long now_ms)
{
    int i;
    bool changed = false;
    for (i = 0; i < st->n_imgs; i++)
        if (anim_step(st, &st->imgs[i], now_ms) &&
            placements_of(st, st->imgs[i].key))
            changed = true;
    return changed;
}

long gfx_anim_next(const GfxStore *st, unsigned long now_ms)
{
    int i;
    long best = -1;
    for (i = 0; i < st->n_imgs; i++) {
        const GfxImage *img = &st->imgs[i];
        long d;
        if (!img->anim || !img->frames || img->n_frames < 2)
            continue;
        if (img->anim == 'l' && img->cur == img->n_frames - 1)
            continue;                  /* waiting for frames, not for time */
        d = (long)(img->due - now_ms);
        if (d < 0)
            d = 0;
        if (best < 0 || d < best)
            best = d;
    }
    return best;
}

/* ---- the command -------------------------------------------------------- */

static bool command(GfxStore *st, const GfxEnv *env, const unsigned char *s,
                    size_t len, GfxResult *res);

bool gfx_command(GfxStore *st, const GfxEnv *env, const unsigned char *s,
                 size_t len, GfxResult *res)
{
    bool ok = command(st, env, s, len, res);
    /* a deletion or a replaced parent: the relative placements follow */
    if (rel_follow(st))
        res->changed = true;
    return ok;
}

static bool command(GfxStore *st, const GfxEnv *env, const unsigned char *s,
                    size_t len, GfxResult *res)
{
    GfxCmd c;
    char err[GFX_ERR_MAX];
    const char *code = NULL, *msg = "";
    int i;

    memset(res, 0, sizeof(*res));
    if (!gfx_parse(s, len, &c, err)) {
        reply(res, &c, c.i, c.q, "EINVAL", err);
        trace(env, c.a, c.i, "EINVAL");
        return false;
    }
    if (c.i && (c.have & GFX_K_I)) {
        reply(res, &c, c.i, c.q, "EINVAL",
              "image id and image number must not both be given");
        trace(env, c.a, c.i, "EINVAL");
        return false;
    }

    /* a continuation chunk: only m and q */
    if (st->pend.active && !(c.have & ~(GFX_K_m | GFX_K_q))) {
        uint32_t q = (c.have & GFX_K_q) ? c.q : st->pend.cmd.q;
        if (c.have & GFX_K_q)
            st->pend.cmd.q = c.q;
        pending_feed(st, c.payload, c.payload_len);
        if (c.m == 1)
            return true;
        return pending_finish(st, env, q, res);
    }
    if (st->pend.active)
        pending_free(st);                   /* aborted by another command */

    switch (c.a) {
      case 't': case 'T': case 'q': case 'f':
        if (c.a == 'q' && !c.i)
            return false;                   /* a query needs an id */
        if (c.a == 'f' && !c.i && !c.I)
            return false;                   /* a frame needs its picture */
        code = transmit_check(st, env, &c, &msg);
        pending_start(st, &c, code, msg);
        pending_feed(st, c.payload, c.payload_len);
        if (c.m == 1)
            return true;
        return pending_finish(st, env, c.q, res);
      case 'p':
        if (!c.i && !c.I)
            return false;
        i = c.i ? img_index_by_id(st, c.i) : img_index_by_number(st, c.I);
        if (i < 0) {
            code = "ENOENT";
            msg = "no image with this id";
        } else {
            GfxImage *img = &st->imgs[i];
            code = place(st, env, img, &c, res, &msg);
            reply(res, &c, img->id, c.q, code ? code : "OK", msg);
            trace(env, 'p', img->id, code ? code : "OK");
            return code == NULL;
        }
        reply(res, &c, c.i, c.q, code, msg);
        trace(env, 'p', c.i, code);
        return false;
      case 'd':
        code = do_delete(st, env, &c, res, &msg);
        if (code) {
            reply(res, &c, c.i, c.q, code, msg);
            trace(env, 'd', c.i, code);
            return false;
        }
        trace(env, 'd', c.i, "OK");
        return true;                        /* deletions are not answered */
      case 'a': case 'c':
        if (!c.i && !c.I)
            return false;
        code = c.a == 'a' ? anim_control(st, env, &c, res, &msg)
                          : frame_compose(st, &c, res, &msg);
        reply(res, &c, c.i, c.q, code ? code : "OK", msg);
        trace(env, c.a, c.i, code ? code : "OK");
        return code == NULL;
      default:
        reply(res, &c, c.i, c.q, "EINVAL", "unknown action");
        trace(env, c.a, c.i, "EINVAL");
        return false;
    }
}

bool gfx_command_cut(GfxStore *st, const GfxEnv *env, const unsigned char *s,
                     size_t len, GfxResult *res)
{
    GfxCmd c;
    size_t ctl = 0;

    memset(res, 0, sizeof(*res));
    while (ctl < len && s[ctl] != ';')
        ctl++;
    if (!gfx_parse(s, ctl, &c, NULL)) {
        /* the control data itself was cut: nothing to answer by */
        if (st->pend.active)
            pending_free(st);
        return false;
    }
    if (st->pend.active && !(c.have & ~(GFX_K_m | GFX_K_q))) {
        uint32_t q = (c.have & GFX_K_q) ? c.q : st->pend.cmd.q;
        if (c.have & GFX_K_q)
            st->pend.cmd.q = c.q;
        st->pend.big = true;
        if (c.m == 1)
            return false;
        pending_finish(st, env, q, res);
        return false;
    }
    if (st->pend.active)
        pending_free(st);
    if (c.a == 't' || c.a == 'T' || c.a == 'q') {
        if (c.a == 'q' && !c.i)
            return false;
        pending_start(st, &c, NULL, NULL);
        st->pend.big = true;
        if (c.m == 1)
            return false;
        pending_finish(st, env, c.q, res);
        return false;
    }
    reply(res, &c, c.i, c.q, "EFBIG", "too much data");
    trace(env, c.a, c.i, "EFBIG");
    return false;
}

/* ---- iTerm2 inline images (OSC 1337) ------------------------------------ */

/* The longest side a size may request, by unit: as kitty's c/r for cells. */
#define ITERM_MAX_CELLS    10000u
#define ITERM_MAX_PX       100000u
#define ITERM_MAX_PERCENT  1000u

static bool has_prefix(const unsigned char *s, size_t len, const char *p)
{
    size_t n = strlen(p);
    return len >= n && !memcmp(s, p, n);
}

static bool key_is(const unsigned char *k, size_t n, const char *name)
{
    return n == strlen(name) && !memcmp(k, name, n);
}

bool gfx_iterm_is_image(const unsigned char *s, size_t len)
{
    return has_prefix(s, len, "File=") ||
           has_prefix(s, len, "MultipartFile=") ||
           has_prefix(s, len, "FilePart=") ||
           (len == 7 && !memcmp(s, "FileEnd", 7));
}

static bool iterm_flag(const unsigned char *v, size_t n, bool *out)
{
    if (n != 1 || (v[0] != '0' && v[0] != '1'))
        return false;
    *out = v[0] == '1';
    return true;
}

/* "auto", N (cells), Npx, N% - N at least 1. */
static bool iterm_dim(const unsigned char *v, size_t n, char *unit,
                      uint32_t *val)
{
    size_t pos = 0;
    uint32_t x;
    if (key_is(v, n, "auto")) {
        *unit = 0;
        *val = 0;
        return true;
    }
    if (!parse_uint(v, n, &pos, &x) || x == 0)
        return false;
    if (pos == n && x <= ITERM_MAX_CELLS)
        *unit = 'c';
    else if (n - pos == 2 && !memcmp(v + pos, "px", 2) && x <= ITERM_MAX_PX)
        *unit = 'p';
    else if (n - pos == 1 && v[pos] == '%' && x <= ITERM_MAX_PERCENT)
        *unit = '%';
    else
        return false;
    *val = x;
    return true;
}

/* Bytes; a number too long to hold is simply huge (over every cap). */
static bool iterm_size_arg(const unsigned char *v, size_t n, uint64_t *out)
{
    uint64_t acc = 0;
    size_t i;
    if (n == 0)
        return false;
    for (i = 0; i < n; i++) {
        if (v[i] < '0' || v[i] > '9')
            return false;
        acc = acc > (UINT64_MAX - 9) / 10 ? UINT64_MAX
                                          : acc * 10 + (uint64_t)(v[i] - '0');
    }
    *out = acc;
    return true;
}

bool gfx_iterm_args(const unsigned char *s, size_t len, GfxItermArgs *a)
{
    size_t pos = 0;

    memset(a, 0, sizeof(*a));
    a->preserve = true;
    while (pos < len) {
        size_t start = pos, end, eq, klen, vlen;
        const unsigned char *v;
        bool ok = true;
        while (pos < len && s[pos] != ';')
            pos++;
        end = pos;
        if (pos < len)
            pos++;                              /* ';' */
        for (eq = start; eq < end && s[eq] != '='; eq++)
            ;
        if (eq >= end)
            continue;                           /* empty, or no '=': ignored */
        klen = eq - start;
        v = s + eq + 1;
        vlen = end - eq - 1;
        if (key_is(s + start, klen, "inline"))
            ok = iterm_flag(v, vlen, &a->inline_img);
        else if (key_is(s + start, klen, "preserveAspectRatio"))
            ok = iterm_flag(v, vlen, &a->preserve);
        else if (key_is(s + start, klen, "doNotMoveCursor"))
            ok = iterm_flag(v, vlen, &a->no_move);
        else if (key_is(s + start, klen, "width"))
            ok = iterm_dim(v, vlen, &a->w_unit, &a->w);
        else if (key_is(s + start, klen, "height"))
            ok = iterm_dim(v, vlen, &a->h_unit, &a->h);
        else if (key_is(s + start, klen, "size")) {
            ok = iterm_size_arg(v, vlen, &a->size);
            a->have_size = ok;
        }
        /* name (a base64 file name) and unknown keys: ignored */
        if (!ok)
            return false;
    }
    return true;
}

/* A requested side, in pixels; 0: auto. */
static double iterm_dim_px(char unit, uint32_t v, int cell, long screen)
{
    double px;
    switch (unit) {
      case 'c': return (double)v * cell;
      case 'p': return v;
      case '%':
        px = (double)screen * v / 100;
        return px < 1 ? 1 : px;
    }
    return 0;
}

static int iterm_round(double v, long max)
{
    if (v < 1)
        return 1;
    if (v > (double)max)
        return (int)max;
    return (int)(v + 0.5);
}

/* The drawn size of an iw x ih image: width/height as given (one side and
 * preserveAspectRatio: the other from the ratio; without it: native), both
 * with the ratio kept: the largest that fits that box, at its top left. An
 * auto width wider than the screen is brought down to the screen's. */
static void iterm_geometry(const GfxItermArgs *a, const GfxEnv *env,
                           int iw, int ih, int *dw, int *dh)
{
    long sw = (long)env->cols * env->cell_w;
    long sh = (long)env->rows * env->cell_h;
    double W = iterm_dim_px(a->w_unit, a->w, env->cell_w, sw);
    double H = iterm_dim_px(a->h_unit, a->h, env->cell_h, sh);
    double w, h;

    if (W > 0 && H > 0) {
        if (a->preserve) {
            double sx = W / iw, sy = H / ih, sc = sx < sy ? sx : sy;
            w = iw * sc;
            h = ih * sc;
        } else {
            w = W;
            h = H;
        }
    } else if (W > 0) {
        w = W;
        h = a->preserve ? W * ih / iw : ih;
    } else {
        h = H > 0 ? H : ih;
        w = H > 0 && a->preserve ? H * iw / ih : iw;
        if (sw > 0 && w > sw) {
            if (a->preserve || H <= 0)
                h = h * sw / w;
            w = (double)sw;
        }
    }
    *dw = iterm_round(w, (long)ITERM_MAX_CELLS * env->cell_w);
    *dh = iterm_round(h, (long)ITERM_MAX_CELLS * env->cell_h);
}

/* Base64 with white space skipped (a wrapped base64 from a script). */
static void iterm_feed(GfxPending *p, size_t max, const unsigned char *s,
                       size_t len)
{
    size_t i = 0, start;
    while (i < len) {
        while (i < len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' ||
                           s[i] == '\n'))
            i++;
        start = i;
        while (i < len && s[i] != ' ' && s[i] != '\t' && s[i] != '\r' &&
               s[i] != '\n')
            i++;
        if (i > start)
            pend_feed(p, max, s + start, i - start);
    }
}

static bool pl_clip(GfxPlacement *pl, int k, int cw, int ch);
static bool pl_cover(GfxStore *st, const GfxPlacement *pl);

/* mintty's ?7780 (env->crop_rows): a picture that would pass the bottom
 * margin is cut there instead of scrolling, and the cursor stays. False:
 * nothing of it is left. */
static bool pl_crop(const GfxEnv *env, GfxPlacement *pl)
{
    if (env->crop_rows <= 0)
        return true;
    pl->no_cursor = true;
    if (pl->rows <= env->crop_rows)
        return true;
    return pl_clip(pl, env->crop_rows - pl->rows, env->cell_w, env->cell_h);
}

/* An animated GIF's frames after the first (the first is px, freed or kept
 * apart), and the arrays. */
static void anim_extra_free(unsigned char **frames, int *gaps, int n)
{
    int k;
    if (!frames)
        return;
    for (k = 1; k < n; k++)
        free(frames[k]);
    free(frames);
    free(gaps);
}

/* Decodes data (PNG, JPEG, GIF, TIFF, BMP, WebP or HEIF/AVIF by its
 * signature), stores it as an anonymous image and places it at the cursor. Returns an error code or
 * NULL. */
static const char *iterm_place(GfxStore *st, const GfxEnv *env,
                               const GfxItermArgs *a, unsigned char *data,
                               size_t len, GfxResult *res, const char **msg)
{
    static const unsigned char png_sig[8] =
        { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    /* the other files, by the bytes they start with */
    static const struct {
        const char *sig;
        size_t n;
        int fmt;
        const char *msg;
    } files[] = {
        { "\xFF\xD8\xFF", 3, GFX_FILE_JPEG, "JPEG decode failed" },
        { "GIF87a", 6, GFX_FILE_GIF, "GIF decode failed" },
        { "GIF89a", 6, GFX_FILE_GIF, "GIF decode failed" },
        { "II*\0", 4, GFX_FILE_TIFF, "TIFF decode failed" },
        { "MM\0*", 4, GFX_FILE_TIFF, "TIFF decode failed" },
        { "BM", 2, GFX_FILE_BMP, "BMP decode failed" },
    };
    const char *bad = NULL, *code;
    bool decoded;
    int fmt = 0;
    size_t k;
    unsigned char *px = NULL;
    int w = 0, h = 0, dw, dh;
    bool opaque = false;
    GfxImage *img;
    GfxPlacement pl;
    unsigned char **aframes = NULL;    /* an animated GIF's frames, [0] = px */
    int *agaps = NULL, an = 0;

    if (env->cell_w <= 0 || env->cell_h <= 0) {
        *msg = "cell size unknown";
        return "EINVAL";
    }
    if (len >= sizeof(png_sig) && !memcmp(data, png_sig, sizeof(png_sig))) {
        bad = "EBADPNG";
        *msg = "PNG decode failed";
    } else {
        for (k = 0; k < sizeof(files) / sizeof(files[0]); k++)
            if (len >= files[k].n && !memcmp(data, files[k].sig, files[k].n)) {
                fmt = files[k].fmt;
                bad = "EBADIMG";
                *msg = files[k].msg;
                break;
            }
        /* WebP: RIFF <size> WEBP; HEIF and AVIF: <size> ftyp <brand> */
        if (!fmt && len >= 12 && !memcmp(data, "RIFF", 4) &&
            !memcmp(data + 8, "WEBP", 4)) {
            fmt = GFX_FILE_WEBP;
            bad = "EBADIMG";
            *msg = "WebP decode failed";
        }
        if (!fmt && len >= 12 && !memcmp(data + 4, "ftyp", 4)) {
            static const char brands[][5] = {
                "heic", "heix", "hevc", "hevx", "heim", "heis", "mif1",
                "msf1", "avif", "avis"
            };
            for (k = 0; k < sizeof(brands) / sizeof(brands[0]); k++)
                if (!memcmp(data + 8, brands[k], 4)) {
                    fmt = GFX_FILE_HEIF;
                    bad = "EBADIMG";
                    *msg = "HEIF decode failed";
                    break;
                }
        }
        if (!fmt) {
            *msg = "unknown image format";
            return "EINVAL";
        }
    }
    if (fmt ? !env->decode_file : !env->decode_png) {
        *msg = "image format not supported";
        return "EINVAL";
    }
    /* an animated GIF: every frame, played as iTerm2 plays it (for ever) */
    if (fmt == GFX_FILE_GIF && env->decode_anim &&
        env->decode_anim(env->ctx, data, len, st->max_bytes, &aframes, &agaps,
                         &an, &w, &h)) {
        px = aframes[0];
        decoded = true;
    } else
    decoded = fmt ? env->decode_file(env->ctx, fmt, data, len, &px, &w, &h)
                  : env->decode_png(env->ctx, data, len, &px, &w, &h);
    if (!decoded || !px) {
        free(px);
        return bad;
    }
    code = decoded_check(st, &px, w, h, &opaque, msg);
    if (code) {
        anim_extra_free(aframes, agaps, an);
        return code;
    }
    iterm_geometry(a, env, w, h, &dw, &dh);
    memset(&pl, 0, sizeof(pl));
    pl.screen = env->screen;
    pl.abs_line = env->top_abs + env->cur_y;
    pl.col = env->cur_x;
    pl.src_w = w;
    pl.src_h = h;
    pl.dst_w = dw;
    pl.dst_h = dh;
    pl.fixed = true;
    pl.cell_bound = true;
    pl.no_cursor = a->no_move;
    pl_fit(&pl, env->cell_w, env->cell_h);
    if (!pl_crop(env, &pl)) {
        free(px);
        anim_extra_free(aframes, agaps, an);
        *msg = "nothing left above the bottom margin";
        return "EINVAL";
    }
    /* the older pictures lose these cells first, so a picture replaced
     * frame after frame (a video) frees its image before the next is
     * stored */
    if (pl_cover(st, &pl))
        res->changed = true;
    img = img_insert(st, env, px, w, h, opaque);
    if (!img) {
        anim_extra_free(aframes, agaps, an);
        *msg = "image store full";
        return "ENOSPC";
    }
    if (aframes) {
        /* frame 1 is stored; the others too when there is room, else the
         * picture stays still */
        size_t more = (size_t)w * h * 4 * (size_t)(an - 1);
        uint32_t key = img->key;
        if (make_room_for(st, env, more, key)) {
            int k;
            img = &st->imgs[img_index_by_key(st, key)];
            img->frames = aframes;
            img->gaps = agaps;
            img->n_frames = an;
            img->cur = 0;
            for (k = 1; k < an && img->opaque; k++)
                if (!px_opaque(aframes[k], (size_t)w * h))
                    img->opaque = false;
            st->bytes += more;
            img->anim = 'p';               /* loops for ever, as in iTerm2 */
            img->due = env->now_ms + (unsigned long)agaps[0];
        } else {
            anim_extra_free(aframes, agaps, an);
            img = &st->imgs[img_index_by_key(st, key)];
        }
    }
    res->changed = true;
    pl.image_key = img->key;
    return pl_insert(st, env, img, &pl, res, msg);
}

/* Sixel pictures (kitty_sixel.c decodes them): pixels placed at the
 * cursor at their own size, anonymous like the iTerm2 images. */
const char *gfx_place_pixels(GfxStore *st, const GfxEnv *env,
                             unsigned char *px, int w, int h, bool no_cursor,
                             GfxResult *res)
{
    const char *code, *msg = "";
    bool opaque = false;
    GfxImage *img;
    GfxPlacement pl;

    memset(res, 0, sizeof(*res));
    if (env->cell_w <= 0 || env->cell_h <= 0) {
        free(px);
        code = "EINVAL";
        goto out;
    }
    code = decoded_check(st, &px, w, h, &opaque, &msg);
    if (code)
        goto out;
    memset(&pl, 0, sizeof(pl));
    pl.screen = env->screen;
    pl.abs_line = env->top_abs + env->cur_y;
    pl.col = env->cur_x;
    pl.src_w = w;
    pl.src_h = h;
    pl.dst_w = w;
    pl.dst_h = h;
    pl.fixed = true;
    pl.cell_bound = true;
    pl.no_cursor = no_cursor;
    pl_fit(&pl, env->cell_w, env->cell_h);
    if (!pl_crop(env, &pl)) {
        free(px);
        code = "EINVAL";
        goto out;
    }
    /* as for iTerm2 images: the older pictures lose these cells first */
    if (pl_cover(st, &pl))
        res->changed = true;
    img = img_insert(st, env, px, w, h, opaque);
    if (!img) {
        code = "ENOSPC";
        goto out;
    }
    res->changed = true;
    pl.image_key = img->key;
    code = pl_insert(st, env, img, &pl, res, &msg);
    if (code)
        sweep_anonymous(st);            /* the image whose placement failed */
  out:
    trace(env, 'S', 0, code ? code : "OK");
    return code;
}

/* Ends the upload in progress: decoded and placed unless it was refused on
 * the way. Returns an error code or NULL. */
static const char *iterm_finish(GfxStore *st, const GfxEnv *env,
                                GfxResult *res)
{
    GfxItermUpload *u = &st->iterm;
    const char *code, *msg = "";
    unsigned char *data = NULL;
    size_t len = 0;

    if (u->data.err_code)
        code = u->data.err_code;
    else
        code = pend_take(&u->data, &data, &len, &msg);
    if (!code)
        code = iterm_place(st, env, &u->args, data, len, res, &msg);
    free(data);
    iterm_free(st);
    sweep_anonymous(st);                /* an image whose placement failed */
    return code;
}

/* Opens an upload with these arguments, abandoning an unfinished one; File=
 * finishes it at once. A refusal is kept and reported at the end. */
static void iterm_start(GfxStore *st, const unsigned char *args, size_t alen,
                        bool cut)
{
    GfxItermUpload *u = &st->iterm;
    iterm_free(st);
    u->data.active = true;
    if (cut)
        u->data.err_code = "EFBIG";
    else if (!gfx_iterm_args(args, alen, &u->args))
        u->data.err_code = "EINVAL";
    else if (!u->args.inline_img)
        u->discard = true;
    else if (u->args.have_size && u->args.size > st->pending_max)
        u->data.err_code = "EFBIG";
}

bool gfx_iterm(GfxStore *st, const GfxEnv *env, const unsigned char *s,
               size_t len, bool cut, GfxResult *res)
{
    const char *code;

    memset(res, 0, sizeof(*res));
    if (has_prefix(s, len, "File=")) {
        const unsigned char *a = s + 5, *colon;
        colon = memchr(a, ':', len - 5);
        /* cut before the ':' - the arguments themselves are incomplete */
        iterm_start(st, a, colon ? (size_t)(colon - a) : len - 5,
                    cut || !colon);
        if (!colon && !cut)
            st->iterm.data.err_code = "EINVAL";
        if (st->iterm.discard) {
            iterm_free(st);
            trace(env, 'F', 0, "ENOTINLINE");
            return true;
        }
        if (!st->iterm.data.err_code)
            iterm_feed(&st->iterm.data, st->pending_max, colon + 1,
                       len - (size_t)(colon + 1 - s));
        code = iterm_finish(st, env, res);
        trace(env, 'F', 0, code ? code : "OK");
        return true;
    }
    if (has_prefix(s, len, "MultipartFile=")) {
        iterm_start(st, s + 14, len - 14, cut);
        return true;
    }
    if (has_prefix(s, len, "FilePart=")) {
        GfxItermUpload *u = &st->iterm;
        if (!u->data.active) {
            trace(env, 'P', 0, "ENOENT");
            return true;
        }
        if (u->discard)
            return true;
        if (cut)
            u->data.big = true;
        else
            iterm_feed(&u->data, st->pending_max, s + 9, len - 9);
        return true;
    }
    if (len == 7 && !memcmp(s, "FileEnd", 7)) {
        if (!st->iterm.data.active) {
            trace(env, 'E', 0, "ENOENT");
            return true;
        }
        if (st->iterm.discard) {
            iterm_free(st);
            trace(env, 'E', 0, "ENOTINLINE");
            return true;
        }
        code = iterm_finish(st, env, res);
        trace(env, 'E', 0, code ? code : "OK");
        return true;
    }
    return false;
}

/* ---- cells of the cell-bound pictures ---------------------------------- */

/* A new mask of cols x rows, nothing cut out, counted against the store's
 * budget; NULL when over a cap (or out of memory). */
static unsigned char *mask_new(GfxStore *st, int cols, int rows)
{
    size_t b;
    unsigned char *m;
    if (cols <= 0 || rows <= 0 ||
        (uint64_t)cols * (uint64_t)rows > GFX_MASK_MAX_CELLS)
        return NULL;
    b = mask_size(cols, rows);
    if (st->mask_bytes + b > GFX_MASKS_MAX_BYTES)
        return NULL;
    m = calloc(b, 1);
    if (m)
        st->mask_bytes += b;
    return m;
}

static bool mask_bit(const unsigned char *m, int stride, int c, int r)
{
    size_t k = (size_t)r * (size_t)stride + (size_t)c;
    return (m[k >> 3] >> (k & 7)) & 1;
}

static void mask_set(unsigned char *m, int stride, int c, int r)
{
    size_t k = (size_t)r * (size_t)stride + (size_t)c;
    m[k >> 3] |= (unsigned char)(1u << (k & 7));
}

bool gfx_cell_marked(const GfxPlacement *pl, int c, int r)
{
    if (!pl->mask || c < 0 || r < 0 || c >= pl->mask_cols ||
        r >= pl->mask_rows)
        return false;
    return mask_bit(pl->mask, pl->mask_cols, c, r);
}

static bool pl_all_marked(const GfxPlacement *pl)
{
    return (long)pl->n_marked >= (long)pl->cols * pl->rows;
}

/* The placement's cells or anchor changed (a rescale, a clip): its mask
 * follows - new row r is old row r + shift, columns as they were. False:
 * nothing of it is left (every cell cut out), or no mask can be had for the
 * new shape - the caller drops it, never shows a cut-out cell again. */
static bool pl_mask_fit(GfxStore *st, GfxPlacement *pl, int shift)
{
    unsigned char *old = pl->mask, *nm;
    int oc = pl->mask_cols, orows = pl->mask_rows, r, c, cmax;
    if (!old)
        return true;
    if (!shift && pl->cols == oc && pl->rows == orows)
        return true;
    st->mask_bytes -= mask_size(oc, orows);
    pl->mask = NULL;
    pl->n_marked = 0;
    nm = mask_new(st, pl->cols, pl->rows);
    if (!nm) {
        free(old);
        return false;
    }
    cmax = pl->cols < oc ? pl->cols : oc;
    for (r = 0; r < pl->rows; r++) {
        int ro = r + shift;
        if (ro < 0 || ro >= orows)
            continue;
        for (c = 0; c < cmax; c++)
            if (mask_bit(old, oc, c, ro)) {
                mask_set(nm, pl->cols, c, r);
                pl->n_marked++;
            }
    }
    free(old);
    pl->mask = nm;
    pl->mask_cols = pl->cols;
    pl->mask_rows = pl->rows;
    if (!pl->n_marked) {
        st->mask_bytes -= mask_size(pl->cols, pl->rows);
        free(nm);
        pl->mask = NULL;
    }
    return !pl_all_marked(pl);
}

/* Cuts cells c0..c1 of rows r0..r1 (relative to the placement's top-left,
 * clamped to it) out of placement i. 0: nothing new, 1: cut, 2: the
 * placement went (all of it cut out, or no mask to be had). */
static int pl_mark_local(GfxStore *st, int i, long r0, long r1, long c0,
                         long c1)
{
    GfxPlacement *pl = &st->pls[i];
    int r, c;
    bool any = false;
    if (r0 < 0) r0 = 0;
    if (c0 < 0) c0 = 0;
    if (r1 > pl->rows - 1) r1 = pl->rows - 1;
    if (c1 > pl->cols - 1) c1 = pl->cols - 1;
    if (r0 > r1 || c0 > c1)
        return 0;
    if (!pl->mask) {
        pl->mask = mask_new(st, pl->cols, pl->rows);
        if (!pl->mask) {
            pl_remove(st, i);           /* too big to cut: it goes whole */
            return 2;
        }
        pl->mask_cols = pl->cols;
        pl->mask_rows = pl->rows;
        pl->n_marked = 0;
    }
    for (r = (int)r0; r <= (int)r1; r++)
        for (c = (int)c0; c <= (int)c1; c++)
            if (!mask_bit(pl->mask, pl->mask_cols, c, r)) {
                mask_set(pl->mask, pl->mask_cols, c, r);
                pl->n_marked++;
                any = true;
            }
    if (pl_all_marked(pl)) {
        pl_remove(st, i);
        return 2;
    }
    return any ? 1 : 0;
}

bool gfx_mark_cells(GfxStore *st, int screen, long line0, long line1,
                    int c0, int c1)
{
    int i, k;
    bool changed = false, gone = false;
    if (!st->n_cellbound || line1 < line0 || c1 < c0)
        return false;
    for (i = st->n_pls - 1; i >= 0; i--) {
        const GfxPlacement *pl = &st->pls[i];
        if (!pl->cell_bound || pl->screen != screen)
            continue;
        if (line1 < pl->abs_line || line0 >= pl->abs_line + pl->rows ||
            c1 < pl->col || c0 >= (long)pl->col + pl->cols)
            continue;
        if (line0 <= pl->abs_line && pl->abs_line + pl->rows - 1 <= line1 &&
            c0 <= pl->col && (long)pl->col + pl->cols - 1 <= c1) {
            pl_remove(st, i);           /* every cell of it: no mask needed */
            changed = gone = true;
            continue;
        }
        k = pl_mark_local(st, i, line0 - pl->abs_line, line1 - pl->abs_line,
                          (long)c0 - pl->col, (long)c1 - pl->col);
        if (k)
            changed = true;
        if (k == 2)
            gone = true;
    }
    if (gone)
        sweep_anonymous(st);
    return changed;
}

/* A cell-bound picture is placed on pl's cells: as in xterm its pixels
 * replace what was there, so the older cell-bound pictures of that screen
 * lose those cells, one covered whole goes (its anonymous image with its
 * last placement). Whole cells: a transparent pixel of the new picture
 * does not show the old one through (xterm composites it). The kitty
 * placements are not touched. Returns whether a picture changed. */
static bool pl_cover(GfxStore *st, const GfxPlacement *pl)
{
    return gfx_mark_cells(st, pl->screen, pl->abs_line,
                          pl->abs_line + pl->rows - 1, pl->col,
                          pl->col + pl->cols - 1);
}

/* ---- line movement ------------------------------------------------------ */

void gfx_set_base(GfxStore *st, int screen, long base_abs)
{
    int i;
    for (i = st->n_pls - 1; i >= 0; i--)
        if (!st->pls[i].virt && st->pls[i].screen == screen &&
            st->pls[i].abs_line + st->pls[i].rows <= base_abs)
            pl_remove(st, i);
    sweep_anonymous(st);
    rel_follow(st);
}

void gfx_set_carry(GfxStore *st, bool on, int screen, long abs_line, int col)
{
    st->carry_on = on;
    st->carry_moved = false;
    st->carry_screen = screen;
    st->carry_abs = abs_line;
    st->carry_col = col;
}

/* the picture gfx_set_carry identified, while its line feeds run */
static bool pl_carried(const GfxStore *st, const GfxPlacement *pl)
{
    return st->carry_on && pl->screen == st->carry_screen &&
        pl->abs_line == st->carry_abs && pl->col == st->carry_col;
}

void gfx_scroll_region_sb(GfxStore *st, int screen, long top_abs_after,
                          int bot, int n)
{
    long top_before = top_abs_after - n;
    int i;
    bool gone = false;
    for (i = st->n_pls - 1; i >= 0; i--) {
        GfxPlacement *pl = &st->pls[i];
        long row0, row1;
        if (pl->screen != screen)
            continue;
        if (pl->parent || pl->virt)
            continue;         /* placed by its parent (rel_follow), or nowhere */
        row0 = pl->abs_line - top_before;
        row1 = row0 + pl->rows - 1;
        if (row1 <= bot)
            continue;         /* in the band or the scrollback: moved with its text */
        if (pl_carried(st, pl)) {
            /* just placed on the margin row: it climbs with its text */
            st->carry_moved = true;
            continue;
        }
        /* reaches below the band: kept its screen row. A cell-bound
         * picture loses its rows in the band, whose text moved away under
         * it (xterm would move that part with the text; a picture is not
         * split here) */
        if (pl->cell_bound && row0 <= bot &&
            pl_mark_local(st, i, -row0, bot - row0, 0, pl->cols - 1) == 2) {
            gone = true;
            continue;
        }
        pl->abs_line += n;
    }
    if (gone)
        sweep_anonymous(st);
    rel_follow(st);
}

/* Cuts k rows off the top (k > 0) or bottom (k < 0) of a placement; false
 * when nothing of the image is left. */
static bool pl_clip(GfxPlacement *pl, int k, int cw, int ch)
{
    long off = (long)pl->Y + pl->dst_dy;
    if (k > 0) {
        long cut = (long)k * ch - off;      /* drawn pixels lost at the top */
        if (cut >= pl->dst_h)
            return false;
        if (cut > 0) {
            long src_cut = cut * pl->src_h / pl->dst_h;
            pl->src_y += (int)src_cut;
            pl->src_h -= (int)src_cut;
            pl->dst_h -= (int)cut;
            off = 0;
        } else {
            off = -cut;
        }
        pl->Y = (int)off;
        pl->dst_dy = 0;
        pl->abs_line += k;
    } else {
        long vis = ((long)pl->rows + k) * ch - off;
        if (vis <= 0)
            return false;
        if (vis < pl->dst_h) {
            long src_keep = vis * pl->src_h / pl->dst_h;
            pl->src_h = (int)src_keep;
            pl->dst_h = (int)vis;
        }
    }
    if (pl->src_h <= 0 || pl->dst_h <= 0)
        return false;
    pl->clipped = true;
    pl_fit(pl, cw, ch);
    return true;
}

void gfx_scroll_region(GfxStore *st, int screen, long top_abs, int top,
                       int bot, int n, int cell_w, int cell_h,
                       bool to_bottom)
{
    int i;
    for (i = st->n_pls - 1; i >= 0; i--) {
        GfxPlacement *pl = &st->pls[i];
        long row0, row1;
        bool below;
        if (pl->screen != screen)
            continue;
        if (pl->parent || pl->virt)
            continue;         /* placed by its parent (rel_follow), or nowhere */
        row0 = pl->abs_line - top_abs;
        row1 = row0 + pl->rows - 1;
        /* reaching below the screen's last row: nothing is there to stay
         * behind with, it moves with the band */
        below = (to_bottom || pl_carried(st, pl)) && row1 > bot && row0 <= bot;
        if (row0 < top || (row1 > bot && !below)) {
            /* not entirely in the band: it stays. A cell-bound picture
             * loses its rows in the band, whose text moved away under it
             * (IL, DL, a region scroll; xterm would move that part with
             * the text - a picture is not split here) */
            if (pl->cell_bound && row1 >= top && row0 <= bot)
                pl_mark_local(st, i, top - row0, bot - row0, 0,
                              pl->cols - 1);
            continue;
        }
        row0 -= n;
        row1 -= n;
        if (pl_carried(st, pl)) {
            st->carry_abs -= n;    /* still the same picture after the move */
            st->carry_moved = true;
        }
        pl->abs_line -= n;
        if (row1 < top || row0 > bot) {
            pl_remove(st, i);
            continue;
        }
        if (row0 < top) {
            /* the mask's rows follow the cut (old row k is the new row 0) */
            int k = (int)(top - row0);
            if (!pl_clip(pl, k, cell_w, cell_h) || !pl_mask_fit(st, pl, k))
                pl_remove(st, i);
        } else if (row1 > bot && (n < 0 || !below)) {
            if (!pl_clip(pl, -(int)(row1 - bot), cell_w, cell_h) ||
                !pl_mask_fit(st, pl, 0))
                pl_remove(st, i);
        }
    }
    sweep_anonymous(st);
    rel_follow(st);
}

void gfx_clear_below(GfxStore *st, int screen, long abs_line)
{
    int i;
    for (i = st->n_pls - 1; i >= 0; i--)
        if (!st->pls[i].virt && st->pls[i].screen == screen && st->pls[i].abs_line >= abs_line)
            pl_remove(st, i);
    sweep_anonymous(st);
    rel_follow(st);
}

void gfx_clear_screen(GfxStore *st, int screen, long top_abs)
{
    int i;
    for (i = st->n_pls - 1; i >= 0; i--)
        if (!st->pls[i].virt && st->pls[i].screen == screen &&
            st->pls[i].abs_line + st->pls[i].rows > top_abs)
            pl_remove(st, i);
    sweep_anonymous(st);
    rel_follow(st);
}

void gfx_clear_all(GfxStore *st, int screen)
{
    int i;
    for (i = st->n_pls - 1; i >= 0; i--)
        if (!st->pls[i].virt && st->pls[i].screen == screen)
            pl_remove(st, i);
    sweep_anonymous(st);
    rel_follow(st);
}

void gfx_remap(GfxStore *st, int screen,
               void (*map)(void *ctx, long *abs_line, int *col), void *ctx)
{
    int i;
    for (i = 0; i < st->n_pls; i++) {
        GfxPlacement *pl = &st->pls[i];
        if (!pl->virt && !pl->parent && pl->screen == screen)
            map(ctx, &pl->abs_line, &pl->col);
    }
    rel_follow(st);
}

void gfx_reset(GfxStore *st)
{
    GfxStore fresh;
    gfx_store_init(&fresh);
    fresh.max_side = st->max_side;
    fresh.max_pixels = st->max_pixels;
    fresh.max_bytes = st->max_bytes;
    fresh.max_images = st->max_images;
    fresh.max_placements = st->max_placements;
    fresh.pending_max = st->pending_max;
    gfx_store_free(st);
    *st = fresh;
}

/* ---- the visible list --------------------------------------------------- */

static int vis_cmp(const void *a, const void *b)
{
    const GfxVisible *x = a, *y = b;
    if (x->z != y->z)
        return x->z < y->z ? -1 : 1;
    if (x->pl->image_id != y->pl->image_id)
        return x->pl->image_id < y->pl->image_id ? -1 : 1;
    if (x->pl->serial != y->pl->serial)
        return x->pl->serial < y->pl->serial ? -1 : 1;
    return 0;
}

/* A source edge: drawn pixel p (placement pixels) to image pixels, one
 * mapping for every piece, so two pieces meeting at p meet in the image. */
static int src_edge(long long p, long long i0, int s, int sw, int dw)
{
    return s + (int)((p - i0) * sw / dw);
}

/* One piece of a cut picture: cells ca..cb of rows ra..rb (relative to the
 * placement) into v, with the part of the image drawn there. False: no
 * pixel of the image there (the letterbox). */
static bool vis_piece(const GfxImage *img, const GfxPlacement *pl, long row0,
                      int ca, int cb, int ra, int rb, int cw, int ch,
                      GfxVisible *v)
{
    long long ix0 = (long long)pl->X + pl->dst_dx, ix1 = ix0 + pl->dst_w;
    long long iy0 = (long long)pl->Y + pl->dst_dy, iy1 = iy0 + pl->dst_h;
    long long p0 = (long long)ca * cw, p1 = (long long)(cb + 1) * cw;
    long long q0 = (long long)ra * ch, q1 = (long long)(rb + 1) * ch;
    int s0, s1, t0, t1, smax = pl->src_x + pl->src_w,
        tmax = pl->src_y + pl->src_h;
    if (p0 < ix0) p0 = ix0;
    if (p1 > ix1) p1 = ix1;
    if (q0 < iy0) q0 = iy0;
    if (q1 > iy1) q1 = iy1;
    if (p0 >= p1 || q0 >= q1 || pl->dst_w <= 0 || pl->dst_h <= 0 ||
        pl->src_w <= 0 || pl->src_h <= 0)
        return false;
    s0 = src_edge(p0, ix0, pl->src_x, pl->src_w, pl->dst_w);
    s1 = src_edge(p1, ix0, pl->src_x, pl->src_w, pl->dst_w);
    t0 = src_edge(q0, iy0, pl->src_y, pl->src_h, pl->dst_h);
    t1 = src_edge(q1, iy0, pl->src_y, pl->src_h, pl->dst_h);
    /* a piece narrower than a source pixel (a picture drawn much larger
     * than it is) still gets one, or the painters would leave a hole */
    if (s1 <= s0) {
        s1 = s0 + 1;
        if (s1 > smax) { s1 = smax; s0 = s1 - 1; }
    }
    if (t1 <= t0) {
        t1 = t0 + 1;
        if (t1 > tmax) { t1 = tmax; t0 = t1 - 1; }
    }
    v->img = img;
    v->pl = pl;
    v->c0 = pl->col + ca;
    v->c1 = pl->col + cb;
    v->r0 = (int)(row0 + ra);
    v->r1 = (int)(row0 + rb);
    v->dx0 = pl->col * cw + (int)p0;
    v->dx1 = pl->col * cw + (int)p1;
    v->dy0 = (int)(row0 * ch + q0);
    v->dy1 = (int)(row0 * ch + q1);
    v->sx = s0;
    v->sw = s1 - s0;
    v->sy = t0;
    v->sh = t1 - t0;
    v->z = pl->z;
    return true;
}

static bool row_whole(const GfxPlacement *pl, int r, int lc0, int lc1)
{
    int c;
    for (c = lc0; c <= lc1; c++)
        if (gfx_cell_marked(pl, c, r))
            return false;
    return true;
}

/* The pieces of a cut picture inside the view (rows lr0..lr1, columns
 * lc0..lc1 of it): bands of rows with nothing cut out whole, each run of
 * kept cells of the other rows on its own (rows_only: those rows left out
 * entirely). At most room into out; -1 when more are needed. */
static int vis_cut(const GfxImage *img, const GfxPlacement *pl, long row0,
                   int lr0, int lr1, int lc0, int lc1, int cw, int ch,
                   bool rows_only, GfxVisible *out, int room)
{
    int n = 0, r, c, band = -1;
#define VIS_EMIT(ca, cb, ra, rb) do {                                       \
        if (n >= room) return -1;                                           \
        if (vis_piece(img, pl, row0, ca, cb, ra, rb, cw, ch, &out[n]))      \
            n++;                                                            \
    } while (0)
    for (r = lr0; r <= lr1 + 1; r++) {
        if (r <= lr1 && row_whole(pl, r, lc0, lc1)) {
            if (band < 0)
                band = r;
            continue;
        }
        if (band >= 0) {
            VIS_EMIT(lc0, lc1, band, r - 1);
            band = -1;
        }
        if (r > lr1 || rows_only)
            continue;
        for (c = lc0; c <= lc1; c++) {
            int a;
            if (gfx_cell_marked(pl, c, r))
                continue;
            a = c;
            while (c + 1 <= lc1 && !gfx_cell_marked(pl, c + 1, r))
                c++;
            VIS_EMIT(a, c, r, r);
        }
    }
#undef VIS_EMIT
    return n;
}

static int vis_list(const GfxStore *st, int screen, long top_abs, int rows,
                    int cols, int cell_w, int cell_h, GfxVisible *out,
                    int max, bool cut)
{
    int i, n = 0;
    for (i = 0; i < st->n_pls && n < max; i++) {
        const GfxPlacement *pl = &st->pls[i];
        long row0 = pl->abs_line - top_abs;
        GfxVisible *v;
        if (pl->screen != screen || pl->virt)
            continue;
        if (row0 >= rows || row0 + pl->rows <= 0)
            continue;
        if (pl->col >= cols || pl->col + pl->cols <= 0)
            continue;
        if (cut && pl->mask && pl->n_marked && cell_w > 0 && cell_h > 0) {
            /* cells cut out: the rest in pieces, none over a cut cell */
            const GfxImage *img = gfx_image_by_key(st, pl->image_key);
            int lr0 = row0 < 0 ? (int)-row0 : 0;
            int lr1 = row0 + pl->rows - 1 < rows ? pl->rows - 1
                                                 : (int)(rows - 1 - row0);
            int lc0 = pl->col < 0 ? -pl->col : 0;
            int lc1 = pl->col + pl->cols - 1 < cols ? pl->cols - 1
                                                    : cols - 1 - pl->col;
            int room = max - n, k;
            if (room > GFX_CUT_PIECES_MAX)
                room = GFX_CUT_PIECES_MAX;
            k = vis_cut(img, pl, row0, lr0, lr1, lc0, lc1, cell_w, cell_h,
                        false, out + n, room);
            if (k < 0)                  /* too many: whole rows only */
                k = vis_cut(img, pl, row0, lr0, lr1, lc0, lc1, cell_w,
                            cell_h, true, out + n, room);
            if (k > 0)                  /* still too many: left out */
                n += k;
            continue;
        }
        v = &out[n++];
        v->img = gfx_image_by_key(st, pl->image_key);
        v->pl = pl;
        v->c0 = pl->col < 0 ? 0 : pl->col;
        v->c1 = pl->col + pl->cols - 1 < cols ? pl->col + pl->cols - 1
                                              : cols - 1;
        v->r0 = row0 < 0 ? 0 : (int)row0;
        v->r1 = row0 + pl->rows - 1 < rows ? (int)(row0 + pl->rows - 1)
                                           : rows - 1;
        v->dx0 = pl->col * cell_w + pl->X + pl->dst_dx;
        v->dy0 = (int)(row0 * cell_h) + pl->Y + pl->dst_dy;
        v->dx1 = v->dx0 + pl->dst_w;
        v->dy1 = v->dy0 + pl->dst_h;
        v->sx = pl->src_x;
        v->sy = pl->src_y;
        v->sw = pl->src_w;
        v->sh = pl->src_h;
        v->z = pl->z;
    }
    if (n > 1)
        qsort(out, (size_t)n, sizeof(*out), vis_cmp);
    return n;
}

int gfx_visible(const GfxStore *st, int screen, long top_abs, int rows,
                int cols, int cell_w, int cell_h, GfxVisible *out, int max)
{
    return vis_list(st, screen, top_abs, rows, cols, cell_w, cell_h, out,
                    max, false);
}

int gfx_visible_cut(const GfxStore *st, int screen, long top_abs, int rows,
                    int cols, int cell_w, int cell_h, GfxVisible *out,
                    int max)
{
    return vis_list(st, screen, top_abs, rows, cols, cell_w, cell_h, out,
                    max, true);
}

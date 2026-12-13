/*
 * test_wic.c - kitty/kitty_wic.c without a window: a picture written as a
 * PNG (the /screenshot path) and read back (the background image path) pixel
 * for pixel, and the refusals - a PNG handed over as a JPEG (each format only
 * through its own decoder), a cut-off file, a picture over the size limit.
 * Exit 0 = all passed; 2 = this Windows has no imaging component (XP as
 * shipped), nothing judged.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "kitty_wic.h"

static int fails = 0;

/* printf into memory of its own (free it): the paths are held in full */
static char *strf(const char *fmt, ...)
{
    size_t size = 256;
    char *s = NULL;
    int n;
    va_list ap;
    for (;;) {
        char *t = realloc(s, size);
        if (!t) {
            free(s);
            printf("FAIL  out of memory\n");
            exit(1);
        }
        s = t;
        va_start(ap, fmt);
        n = vsnprintf(s, size, fmt, ap);
        va_end(ap);
        if (n >= 0 && (size_t)n < size)
            return s;
        size = n >= 0 ? (size_t)n + 1 : size * 2;
    }
}

/* %TEMP% with its trailing backslash, in full (free it); NULL = not read */
static char *temp_dir(void)
{
    DWORD n = GetTempPathA(0, NULL), got;
    while (n) {
        char *s = malloc(n);
        if (!s)
            return NULL;
        got = GetTempPathA(n, s);
        if (got && got < n)
            return s;
        free(s);
        n = got ? got + 1 : 0;
    }
    return NULL;
}

static void check(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        fails++;
}

/* ---- GIF files built here ---------------------------------------------- */

typedef struct {
    unsigned char *b;
    size_t n, cap;
} Buf;

static void put(Buf *o, const void *p, size_t n)
{
    if (o->n + n > o->cap) {
        size_t c = o->cap ? o->cap : 4096;
        unsigned char *t;
        while (c < o->n + n)
            c *= 2;
        t = realloc(o->b, c);
        if (!t) {
            printf("FAIL  out of memory\n");
            exit(1);
        }
        o->b = t;
        o->cap = c;
    }
    memcpy(o->b + o->n, p, n);
    o->n += n;
}

static void put8(Buf *o, unsigned v)
{
    unsigned char c = (unsigned char)v;
    put(o, &c, 1);
}

static void put16(Buf *o, unsigned v)
{
    put8(o, v & 0xFF);
    put8(o, v >> 8);
}

/* LZW data of npix zero pixels, minimum code size 2 (clear 4, end 5): the
 * codes 0, 6, 7, ... stand for runs of 1, 2, 3, ... zeros, so a big frame
 * costs a few kilobytes. In sub-blocks of at most 255 bytes. */
static void gif_zeros(Buf *o, unsigned long long npix)
{
    Buf lz = { 0 };
    unsigned long acc = 0;
    int nb = 0, size = 3, nxt = 6;
    unsigned long long rest = npix - 1, prevlen = 1, fulllen = 0, ln;
    size_t i;
#define EMIT(code) do { acc |= (unsigned long)(code) << nb; nb += size;    \
        while (nb >= 8) { put8(&lz, acc & 0xFF); acc >>= 8; nb -= 8; } } while (0)
    EMIT(4);
    EMIT(0);
    while (rest > 0) {
        int c = nxt < 4096 ? nxt : 4095;
        ln = nxt < 4096 ? prevlen + 1 : fulllen;
        if (ln > rest) {
            c = 0;
            ln = 1;
        }
        EMIT(c);
        rest -= ln;
        if (nxt < 4096) {
            nxt++;
            prevlen = ln;
            if (nxt == (1 << size) && size < 12)
                size++;
            if (nxt == 4096)
                fulllen = ln;
        }
    }
    EMIT(5);
    if (nb)
        put8(&lz, acc & 0xFF);
#undef EMIT
    put8(o, 2);
    for (i = 0; i < lz.n; i += 255) {
        size_t k = lz.n - i < 255 ? lz.n - i : 255;
        put8(o, (unsigned)k);
        put(o, lz.b + i, k);
    }
    put8(o, 0);
    free(lz.b);
}

/* A GIF of sw x sh with nframes frames: frame k is fw x fh, frame
 * big_from and later bw x bh (no such frame: big_from = nframes). */
static Buf gif_build(int sw, int sh, int nframes, int fw, int fh,
                     int big_from, int bw, int bh)
{
    Buf o = { 0 };
    int k;
    put(&o, "GIF89a", 6);
    put16(&o, sw);
    put16(&o, sh);
    put8(&o, 0x80);
    put8(&o, 0);
    put8(&o, 0);
    put(&o, "\0\0\0\xff\xff\xff", 6);
    put(&o, "\x21\xff\x0bNETSCAPE2.0\x03\x01\0\0\0", 19);
    for (k = 0; k < nframes; k++) {
        int w = k >= big_from ? bw : fw, h = k >= big_from ? bh : fh;
        put(&o, "\x21\xf9\x04\0\x02\0\0\0", 8);
        put8(&o, 0x2c);
        put16(&o, 0);
        put16(&o, 0);
        put16(&o, w);
        put16(&o, h);
        put8(&o, 0);
        gif_zeros(&o, (unsigned long long)w * h);
    }
    put8(&o, 0x3b);
    return o;
}

static void free_frames(unsigned char **fr, int *gp, int n)
{
    int k;
    for (k = 0; k < n; k++)
        free(fr[k]);
    free(fr);
    free(gp);
}

/* Frames larger than the picture end the animation before they are
 * decoded. */
static void test_gif_frames(void)
{
    Buf g;
    unsigned char **fr = NULL;
    int *gp = NULL, n = 0, w = 0, h = 0;
    DWORD t0, ms;
    bool ok;

    g = gif_build(4, 4, 3, 4, 4, 3, 4, 4);
    ok = kitty_wic_decode_gif(g.b, g.n, 8192, 16u << 20, 128u << 20, 1000,
                              &fr, &gp, &n, &w, &h);
    check(ok && n == 3 && w == 4 && h == 4,
          "a 4 x 4 GIF of three 4 x 4 frames: all three decoded");
    if (ok)
        free_frames(fr, gp, n);
    free(g.b);

    g = gif_build(4, 4, 4, 4, 4, 2, 64, 64);
    ok = kitty_wic_decode_gif(g.b, g.n, 8192, 16u << 20, 128u << 20, 1000,
                              &fr, &gp, &n, &w, &h);
    check(ok && n == 2,
          "a 4 x 4 GIF with a 64 x 64 third frame: ends after two frames");
    if (ok)
        free_frames(fr, gp, n);
    free(g.b);

    g = gif_build(1, 1, 20, 8192, 8192, 0, 8192, 8192);
    t0 = GetTickCount();
    ok = kitty_wic_decode_gif(g.b, g.n, 8192, 16u << 20, 128u << 20, 1000,
                              &fr, &gp, &n, &w, &h);
    ms = GetTickCount() - t0;
    printf("NOTE  1 x 1 GIF, 20 frames of 8192 x 8192 (%u bytes): %lu ms\n",
           (unsigned)g.n, (unsigned long)ms);
    check(!ok, "a 1 x 1 GIF of 8192 x 8192 frames: not decoded");
    if (ok)
        free_frames(fr, gp, n);
    free(g.b);
}

#define W 61   /* odd: a row needs padding in a 24 bpp DIB */
#define H 37

static unsigned char pixel(int x, int y, int c)
{
    return (unsigned char)(c == 0 ? x * 4 : c == 1 ? y * 6 : (x * y) & 0xFF);
}

int main(void)
{
    char *dir, *png, *cut;
    BITMAPINFOHEADER bih;
    BYTE *bits = NULL, *back = NULL;
    HBITMAP hbm, loaded;
    BITMAP bm;
    int x, y, stride = ((W * 3) + 3) & ~3, same = 1;
    unsigned char *data, *px = NULL;
    long size;
    int w = 0, h = 0;
    FILE *fp;

    if (FAILED(CoInitialize(NULL)))
        return 1;
    if (!kitty_wic_available()) {
        printf("SKIP  no Windows Imaging Component here\n");
        return 2;
    }
    if ((dir = temp_dir()) == NULL) {
        printf("FAIL  %%TEMP%% not read (%lu)\n", GetLastError());
        return 1;
    }
    png = strf("%stest_wic_%lu.png", dir, GetCurrentProcessId());
    cut = strf("%stest_wic_%lu_cut.png", dir, GetCurrentProcessId());
    free(dir);

    /* a 24 bpp bottom-up DIB with a pattern in every channel */
    memset(&bih, 0, sizeof(bih));
    bih.biSize = sizeof(bih);
    bih.biWidth = W;
    bih.biHeight = H;
    bih.biPlanes = 1;
    bih.biBitCount = 24;
    bih.biCompression = BI_RGB;
    hbm = CreateDIBSection(NULL, (BITMAPINFO *)&bih, DIB_RGB_COLORS,
                           (void **)&bits, NULL, 0);
    if (!hbm || !bits)
        return 1;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            BYTE *p = bits + (size_t)(H - 1 - y) * stride + x * 3;
            p[0] = pixel(x, y, 0);
            p[1] = pixel(x, y, 1);
            p[2] = pixel(x, y, 2);
        }

    check(kitty_wic_save_png(hbm, png), "a bitmap is written as a PNG");
    loaded = kitty_wic_load_file(png, KITTY_WIC_PNG);
    check(loaded != NULL, "the PNG is read back");
    if (loaded && GetObject(loaded, sizeof(bm), &bm) && bm.bmBits) {
        check(bm.bmWidth == W && bm.bmHeight == H && bm.bmBitsPixel == 24,
              "... at its size, 24 bpp");
        back = bm.bmBits;
        for (y = 0; y < H && same; y++)
            if (memcmp(back + (size_t)y * stride, bits + (size_t)y * stride, W * 3))
                same = 0;
        check(same, "... pixel for pixel");
    } else {
        check(false, "... as a DIB section");
    }
    if (loaded)
        DeleteObject(loaded);

    check(kitty_wic_load_file(png, KITTY_WIC_JPG) == NULL,
          "a PNG handed over as a JPEG is refused (no other decoder tried)");

    /* the file in memory: a cut-off copy, and the size limit */
    fp = fopen(png, "rb");
    data = NULL;
    size = 0;
    if (fp && fseek(fp, 0, SEEK_END) == 0 && (size = ftell(fp)) > 0 &&
        fseek(fp, 0, SEEK_SET) == 0 && (data = malloc(size)) != NULL &&
        fread(data, 1, size, fp) != (size_t)size) {
        free(data);
        data = NULL;
    }
    if (fp)
        fclose(fp);
    check(data != NULL, "the PNG reads back as bytes");
    if (data) {
        check(kitty_wic_decode(KITTY_WIC_PNG, data, size, 4096, 1u << 20,
                               &px, &w, &h) && w == W && h == H,
              "decoding from memory gives its size");
        free(px);
        px = NULL;
        check(!kitty_wic_decode(KITTY_WIC_PNG, data, size, W - 1, 1u << 20,
                                &px, &w, &h) && px == NULL,
              "a side over the limit is refused");
        check(!kitty_wic_decode(KITTY_WIC_PNG, data, size, 4096,
                                (uint64_t)W * H - 1, &px, &w, &h) && px == NULL,
              "a picture over the pixel limit is refused");
        /* Windows' PNG decoder returns what a cut-off file holds (the rest
         * filled): either answer is fine, a crash is not */
        fp = fopen(cut, "wb");
        if (fp) {
            fwrite(data, 1, size / 2, fp);
            fclose(fp);
        }
        loaded = kitty_wic_load_file(cut, KITTY_WIC_PNG);
        printf("NOTE  a cut-off PNG is %s\n", loaded ? "decoded (Windows fills the rest)" : "refused");
        check(true, "a cut-off PNG is handled without a crash");
        if (loaded)
            DeleteObject(loaded);
        /* bytes that are no picture at all */
        {
            size_t i;
            for (i = 0; i < (size_t)size; i++)
                data[i] = (unsigned char)(i * 131 + 7);
        }
        fp = fopen(cut, "wb");
        if (fp) {
            fwrite(data, 1, size, fp);
            fclose(fp);
        }
        loaded = kitty_wic_load_file(cut, KITTY_WIC_PNG);
        check(loaded == NULL, "bytes that are no PNG are refused");
        if (loaded)
            DeleteObject(loaded);
        free(data);
    }

    test_gif_frames();

    DeleteFileA(png);
    DeleteFileA(cut);
    free(png);
    free(cut);
    DeleteObject(hbm);
    CoUninitialize();
    printf("%s - %d check(s) failed\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}

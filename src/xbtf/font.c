/* 日本語の描画・幅・行分け
 *  ゲームの文字描画関数に、日本語の字形を並べた「仮のフォント」を渡して 1 字ずつ描かせる。
 *  色・飾り・画素形式はすべてゲーム本来の処理が受け持つ。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xjp.h"
#include "minhook/include/MinHook.h"

typedef struct { uint8_t *data; int16_t w, h, depth, ncol, bpp, _e; uint32_t flags; int16_t stride, stride2; uint8_t rest[0x6c - 0x18]; } Bmp;
typedef struct {
    Bmp *bmp; int16_t cw, ch, cols, _a; uint32_t flags; void *cache; int16_t _14, gap, first, last;
    uint32_t _1c; uint8_t *wid; uint32_t widn; int16_t pen, pen2, c1, c2; uint32_t oflags;
} Font;
#if 0
_Static_assert(sizeof(Font) == 0x34, "font");
#endif
typedef struct { int cw, ch, gw, gh, dy, stride; uint8_t *bits; Bmp bmp[64]; uint8_t wid[64]; } JF;   /* cw,ch: ゲームのフォントの升。gw,gh: 字形 */
static JF g_jf[8]; static int g_nf;
uint16_t g_map[64 * 64];

typedef int(__fastcall *DRAW_t)(Font *f, void *dst, const char *s, int x, int y, int maxx, int pen, uint32_t fl);
typedef int(__fastcall *WIDTH_t)(Font *f, const char *s, uint32_t fl);
typedef int(__fastcall *WRAP_t)(char *s, char **lines, int maxl, int maxw, Font *f, int16_t *ow, int16_t *oh, uint32_t fl);
static DRAW_t o_draw; static WIDTH_t o_width; static WRAP_t o_wrap;

int font_load(void)
{
    DWORD n; uint8_t *b = read_file("font.bin", &n), *p; int i, k;
    if (!b || n < 12 + sizeof g_map || memcmp(b, "XJF1", 4)) return 0;
    g_nf = *(int *)(b + 4); if (g_nf < 1 || g_nf > 8) return 0;
    memcpy(g_map, b + 8, sizeof g_map); p = b + 8 + sizeof g_map;
    for (i = 0; i < g_nf; i++) {
        JF *j = &g_jf[i]; int *h = (int *)p;
        j->cw = h[0]; j->ch = h[1]; j->gw = h[2]; j->gh = h[3]; j->dy = h[4]; j->stride = h[5]; p += 24;
        j->bits = p; p += j->stride * (j->gh + 1) * 64;
        if (p > b + n) return 0;
        /* 1 行 = 先頭バイト 1 つ分（64 字）。升は (gw+1)x(gh+1)、字形は (1,1) から */
        for (k = 0; k < 64; k++) j->wid[k] = (uint8_t)(j->gw - 1);
    }
    return 1;
}

static int has_jp(const char *s) { for (; *s; s++) if ((uint8_t)*s >= 0x80) return 1; return 0; }
static JF *pick(const Font *f)
{
    int i, best = 0, d = 9999;
    for (i = 0; i < g_nf; i++) { int e = abs(f->ch - g_jf[i].ch) * 4 + abs(f->cw - g_jf[i].cw); if (e < d) { d = e; best = i; } }
    return &g_jf[best];
}

/* 12 ドットの字は英数字が上詰めで、和字より高く見える。2 ドット下げて下端をそろえる */
#define LOW(f) ((f)->ch == 12 && !g_en ? 2 : 0)
static int __fastcall h_draw(Font *f, void *dst, const char *s, int x, int y, int maxx, int pen, uint32_t fl)
{
    const char *t; JF *j; char buf[512]; int cx = (int16_t)x; char esc = 0;
#ifdef XJP_TEST
    test_drawn(s, f, (int16_t)maxx);
#endif
    if ((t = text_exe(s)) != 0) s = t;
    if (g_en || !has_jp(s)) return o_draw(f, dst, s, x, y + LOW(f), maxx, pen, fl);
    sub_seen(s);
    j = pick(f);
    while (*s) {
        int k = 0, r;
        if (IS_LEAD(*s) && IS_TRAIL(s[1])) {
            Font ff = *f; Bmp bb = *f->bmp; int L = (uint8_t)*s - 0x80;
            bb.data = j->bits + j->stride * (j->gh + 1) * L; bb.w = (int16_t)((j->gw + 1) * 64); bb.h = (int16_t)(j->gh + 1);
            bb.stride = bb.stride2 = (int16_t)j->stride;
            ff.bmp = &bb; ff.cw = (int16_t)(j->gw + 1); ff.ch = (int16_t)(j->gh + 1); ff.cols = 64; ff.gap = 1;
            ff.first = 0xC0; ff.last = 0xFF; ff.wid = j->wid; ff.flags &= ~0x10030u; ff.flags |= 0x20;
            if (esc) { buf[k++] = 0x1b; buf[k++] = esc; }
            buf[k++] = s[1]; buf[k] = 0; s += 2;
            r = o_draw(&ff, dst, buf, cx, y + j->dy, maxx, pen, (fl & ~0x10010u) | 0x20);
            if ((int16_t)r == (int16_t)cx) return r;     /* 右端に達した */
            cx = (int16_t)r;
        } else if ((uint8_t)*s >= 0x80) {
            cx += IS_TRAIL(*s) ? j->gw / 2 : 0; s++;     /* 流れる文字の途中で切れた字 */
        } else {
            char ne = esc; int w;
            if (esc) { buf[k++] = 0x1b; buf[k++] = esc; }
            while (*s && (uint8_t)*s < 0x80 && k < 500) {
                if (*s == 0x1b && s[1]) { ne = s[1]; buf[k++] = *s++; }
                buf[k++] = *s++;
            }
            buf[k] = 0; esc = ne;
            w = o_width(f, buf, fl);
            r = o_draw(f, dst, buf, cx, y + LOW(f), maxx, pen, fl);
            if (*s && (int16_t)r - (int16_t)cx < w - 4) return r;
            cx = (int16_t)r;
        }
    }
    return cx;
}

static int width(Font *f, const char *s, uint32_t fl)
{
    char b[1024]; int n = 0, k = 0; JF *j;
    if (g_en || !has_jp(s)) return (int16_t)o_width(f, s, fl);
    j = pick(f);
    for (; *s; s++) {
        if ((uint8_t)*s >= 0x80) n += j->gw;             /* 1 バイト = 半字分（合計で 1 字分） */
        else { b[k++] = *s; if (k == 1000) { b[k] = 0; n += 2 * (int16_t)o_width(f, b, fl); k = 0; } }
    }
    b[k] = 0;
    return n / 2 + (int16_t)o_width(f, b, fl);
}
static int __fastcall h_width(Font *f, const char *s, uint32_t fl)
{
    const char *t = text_exe(s);
    return width(f, t ? t : s, fl);
}

/* ---- 行分け ---- */
static int in(wchar_t c, const wchar_t *set) { return c && wcschr(set, c) != 0; }
static wchar_t wc(const char *s) { return IS_LEAD(*s) && IS_TRAIL(s[1]) ? g_map[((uint8_t)*s - 0x80) * 64 + (uint8_t)s[1] - 0xC0] : (uint8_t)*s < 0x80 ? *s : 0; }
#define NOHEAD L"、。，．・：；？！ー）」』】〉》〕］｝…‥々ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ”’％,.!?:;)]}%"
#define NOTAIL L"（「『【〈《〔［｛“‘([{"

#define HIRA(c) ((c) >= 0x3041 && (c) <= 0x3096)
#define KATA(c) ((c) >= 0x30A1 && (c) <= 0x30FA || (c) == 0x30FC)
static int __fastcall h_wrap(char *s, char **lines, int maxl, int maxw, Font *f, int16_t *ow, int16_t *oh, uint32_t fl)
{
    static char pool[4][32768]; static int turn; char *o, *line; const char *t = text_exe(s); char *dl[4]; char dummy[4] = "x";
    int nl = 0, best = 0, w = 0, i; int16_t dw = 0, dh = 0; const char *p; int H;
    maxl = (int16_t)maxl; maxw = (int16_t)maxw;
    if (t) p = t; else p = s;
    if (g_en || !has_jp(p)) {
#ifdef XJP_TEST
        test_line("wrap", s);
#endif
        return o_wrap(s, lines, maxl, maxw, f, ow, oh, fl);
    }
#ifdef XJP_TEST
    { char z[24]; sprintf(z, "wrapjp%d", maxw); test_line(z, p); }
#endif
    if (maxw < 24) { static char v[16]; strcpy(v, "WWWWWWWWWWWW"); return o_wrap(v, lines, maxl, maxw, f, ow, oh, fl); }   /* 通信画面の船名の欄（15 ドット）。英語でも語が入らず空になる */
    o_wrap(dummy, dl, 2, 1000, f, &dw, &dh, fl); H = dh - 1;
    turn = (turn + 1) & 3; o = line = pool[turn];
    if (strlen(p) > 16000) return o_wrap(s, lines, maxl, maxw, f, ow, oh, fl);
    lines[nl] = line; i = 0;
    while (nl < maxl) {
        /* 次の「切らないまとまり」を取る: 英数字の語、または和字 1 字＋行頭に置けない字 */
        char u[300]; int k = 0, sp = 0, uw; const char *q = p;
        while (*q == ' ') { sp++; q++; }
        if (*q == 0 || *q == '\n' || *q == '#') {
            char c = *q;
            if (w > best) best = w;
            *o++ = 0; nl++;
            if (!c) { p = q; break; }
            p = q + 1; if (nl >= maxl) break;
            line = o; lines[nl] = line; w = 0;
            continue;
        }
        for (;;) {
            wchar_t c = wc(q), n;
            int step = (uint8_t)*q >= 0x80 && IS_TRAIL(q[1]) ? 2 : 1;
            if (*q == 0x1b && q[1]) step = 2;
            if (k + step > 296) break;
            memcpy(u + k, q, step); k += step; q += step;
            if (!*q || *q == ' ' || *q == '\n' || *q == '#') break;
            n = wc(q);
            if (*(q - step) == 0x1b) continue;
            if (in(n, NOHEAD) || in(c, NOTAIL)) continue;
            if (c < 0x80 && n < 0x80 && n) continue;
            if (HIRA(c) && HIRA(n) && k < 48) {                 /* 「す。」だけが次の行に落ちないよう、文末のかな 3 字までは離さない */
                const char *r = q; int m = 0; while (HIRA(wc(r)) && m < 4) { r += 2; m++; }
                if (m < 4 && (wc(r) == 0x3002 || wc(r) == 0xFF01 || wc(r) == 0xFF1F)) continue;
            }
            if (KATA(c) && KATA(n) && k < 48) continue;        /* カタカナの語の途中では切らない */
            break;
        }
        u[k] = 0; uw = width(f, u, fl);
        if (sp && line != o) { char sb[80]; int m = sp > 64 ? 64 : sp; memset(sb, ' ', m); sb[m] = 0; uw += width(f, sb, fl); }
        if (w + uw >= maxw && o != line) {
            if (w > best) best = w;
            *o++ = 0; nl++; if (nl >= maxl) break;
            line = o; lines[nl] = line; w = 0; p += sp; continue;
        }
        if (sp && (o != line || 1)) { if (o != line || p == s || p[-1] == '\n') { memset(o, ' ', sp); o += sp; } }
        memcpy(o, u, k); o += k; p = q; *o = 0; w = width(f, line, fl);
    }
    *ow = (int16_t)best; *oh = (int16_t)(H * nl + 1);
    return nl;
}

int font_init(void)
{
    return MH_CreateHook((void *)g_addr[S_DRAW], h_draw, (void **)&o_draw) == MH_OK
        && MH_CreateHook((void *)g_addr[S_WIDTH], h_width, (void **)&o_width) == MH_OK
        && MH_CreateHook((void *)g_addr[S_WRAP], h_wrap, (void **)&o_wrap) == MH_OK;
}

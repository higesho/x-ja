/* 日本語の描画。文字列ごとに「出てくる字だけを並べた一時フォント」を作り、ゲーム自身の描画関数に渡す。
   色指定・影・はみ出しの打ち切りはゲームの処理がそのまま効く */
#include "xtjp.h"
#include <intrin.h>
#pragma intrinsic(_ReturnAddress)
#pragma pack(push, 1)
typedef struct { uint8_t *bits; int16_t w, h, bpp, a, type, b; uint32_t flags; uint8_t c[2]; int16_t pitch; uint8_t d[0x54]; } Bmp;   /* 0x6c */
typedef struct {
    Bmp *bmp; int16_t cw, ch, cols, x0a; uint32_t flags; void *pre; int16_t x14, space, first, last; uint32_t x1c;
    uint8_t *wid; uint32_t widn; uint8_t rest[0x20];
} Font;
#pragma pack(pop)
/* font.bin: "XTF1", 個数, {対象の文字高, 字の幅, 字の高さ, 送り, 縦ずれ, 字数, コード表の位置, 画素の位置} … */
typedef struct { int match, w, h, adv, yoff, n, codes, bits; } Jf;
static uint8_t *g_fb; static Jf *g_jf; static int g_jn;
typedef int(__fastcall *Draw_t)(Font *, void *, const char *, int, int, int, int, int);
typedef int(__fastcall *Width_t)(Font *, const char *, int);
typedef int(__fastcall *Split_t)(char *, char **, int, int, Font *, uint16_t *, uint16_t *, int);
static Draw_t o_Draw; static Width_t o_Width; static Split_t o_Split;

static const Jf *jf(const Font *f)
{
    int i;
    for (i = 0; i < g_jn; i++) if (g_jf[i].match == f->ch) return g_jf + i;
    return g_jf;
}
static int glyph(const Jf *j, int code)
{
    const uint16_t *c = (const uint16_t *)(g_fb + j->codes); int lo = 0, hi = j->n - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (c[m] == code) return m; if (c[m] < code) lo = m + 1; else hi = m - 1; }
    return -1;
}
#define JP(p) ((uint8_t)(p)[0] >= 0xA1 && (uint8_t)(p)[1] >= 0xA1)
static int has_jp(const char *s) { for (; *s; s++) if (JP(s)) return 1; return 0; }
static int cwid(const Font *f, int c)
{
    if (c < f->first || c > f->last) return 0;
    return (f->flags & 0x20) && f->wid ? f->wid[c - f->first] : f->cw;
}
/* 固定幅の字体では、空白で桁をそろえた表が崩れないように全角＝半角 2 字分にする */
static int g_fix;                                       /* 表の片（下の piece）を扱っている間は 1 */
static int jadv(const Font *f, const Jf *j) { int a = 2 * (f->cw + f->space); if (g_fix) return 2 * (cwid(f, '0') + f->space); return !(f->flags & 0x20) && a >= j->w && a < j->w * 2 ? a : j->adv; }
static int adv1(const Font *f, const Jf *j, const char *s, int *len)
{
    int w;
    if (*s == 0x1b && s[1]) { *len = 2; return 0; }
    if (JP(s)) { *len = 2; return jadv(f, j); }
    *len = 1; w = cwid(f, (uint8_t)*s);
    return w ? w + f->space : 0;
}
int jp_width(void *font, const char *s)
{
    const Jf *j = jf(font); int w = 0, l;
    if (*s == 0x1b && s[1] == 1) { g_fix = 1; w = jp_width(font, s + 2); g_fix = 0; return w; }
    while (*s) { w += adv1(font, j, s, &l); s += l; }
    return w;
}
static int __fastcall h_Width(Font *f, const char *s, int fl)
{
    s = ui_line(s);
    if (!s || !has_jp(s)) return o_Width(f, s, fl);
    return (uint16_t)(o_Width(f, "", fl) + jp_width(f, s));
}
static int bit(const uint8_t *b, int pitch, int x, int y) { return b[y * pitch + (x >> 3)] >> (7 - (x & 7)) & 1; }
static int __fastcall h_Draw(Font *f, void *tgt, const char *s, int x, int y, int maxw, int pen, int fl)
{
    static uint8_t bits[64 * 1024], wid[256];
    static uint16_t code[256];
    char *t, *o, buf[1024]; Font tf; Bmp tb; const Jf *j; int slot = 0x80, W, H, i, yy, dy = 0, r;
    s = ui_line(s);
#ifdef XTJP_TEST
    { extern int g_pen; g_pen = pen; glog("tgt %p: %08x %08x %08x %08x %08x %08x %08x", tgt, ((int *)tgt)[0], ((int *)tgt)[1], ((int *)tgt)[2], ((int *)tgt)[3], ((int *)tgt)[4], ((int *)tgt)[5], ((int *)tgt)[18]); }
    test_drawn(f, s, (int16_t)x, (int16_t)y, (int16_t)maxw, fl);
#endif
    if (s && *s == 0x1b && s[1] == 1) { g_fix = 1; r = h_Draw(f, tgt, s + 2, x, y, maxw, pen, fl); g_fix = 0; return r; }
    if (!s || !has_jp(s) || f->bmp->bpp > 1) return o_Draw(f, tgt, s, x, y, maxw, pen, fl);
    j = jf(f);
    t = strlen(s) < sizeof buf ? buf : (char *)malloc(strlen(s) + 1);
    W = f->cw > j->w ? f->cw : j->w; W++;
    if (j->yoff < 0) dy = -j->yoff;
    H = f->ch + dy; if (H < j->h + j->yoff + dy + 1) H = j->h + j->yoff + dy + 1;
    tf = *f; tb = *f->bmp;
    tb.w = (int16_t)(W * 16); tb.pitch = (int16_t)(W * 2); tb.h = (int16_t)(H * 14 + 1); tb.bits = bits;
    memset(bits, 0, tb.pitch * tb.h + 2);
    memset(wid, 0, sizeof wid);
    for (o = t; *s;) {
        int c = (uint8_t)*s, k, sx, sy, dx, d, g;
        if (c == 0x1b && s[1]) { *o++ = *s++; *o++ = *s++; continue; }
        if (JP(s)) { c = (uint8_t)s[0] << 8 | (uint8_t)s[1]; s += 2; } else s++;
        if (c < 0x80) { k = c; if (k < 0x20) { *o++ = (char)k; continue; } if (wid[k - 0x20]) { *o++ = (char)k; continue; } }
        else {
            for (k = 0x80; k < slot && code[k] != c; k++);
            if (k < slot) { *o++ = (char)k; continue; }
            if (slot > 0xff) continue;
            code[slot++] = (uint16_t)c;
        }
        *o++ = (char)k;
        d = k - 0x20; dx = d % 16 * W + 1; d = d / 16 * H + 1;
        if (c > 0xff) {
            const uint8_t *gb; int p = (j->w + 7) / 8;
            g = glyph(j, c); if (g < 0) { glog("no glyph %04x", c); g = glyph(j, 0xA2AE); }
            wid[k - 0x20] = (uint8_t)(jadv(f, j) - f->space);
            if (g < 0) continue;
            gb = g_fb + j->bits + g * p * j->h;
            for (yy = 0; yy < j->h; yy++) for (i = 0; i < j->w; i++)
                if (bit(gb, p, i, yy)) { int X = dx + i, Y = d + yy + j->yoff + dy; bits[Y * tb.pitch + (X >> 3)] |= 0x80 >> (X & 7); }
        } else if (c >= f->first && c <= f->last) {
            int n = cwid(f, c); wid[k - 0x20] = (uint8_t)n;
            if (n > W) n = W;
            sx = (c - f->first) % f->cols * f->cw + 1; sy = (c - f->first) / f->cols * f->ch + 1;
            for (yy = 0; yy < f->ch - 1 && sy + yy < f->bmp->h; yy++) for (i = 0; i < n && sx + i < f->bmp->w; i++)
                if (bit(f->bmp->bits, f->bmp->pitch, sx + i, sy + yy)) { int X = dx + i, Y = d + yy + dy; bits[Y * tb.pitch + (X >> 3)] |= 0x80 >> (X & 7); }
        }
    }
    *o = 0;
    tf.bmp = &tb; tf.cw = (int16_t)W; tf.ch = (int16_t)H; tf.cols = 16; tf.first = 0x20; tf.last = 0xff; tf.wid = wid; tf.widn = 255;
    tf.flags |= 0x20;
    r = o_Draw(&tf, tgt, t, x, (y - dy) & 0xffff, maxw, pen, fl & ~0x10000);
    if (t != buf) free(t);
    return r;
}
/* 行頭に置かない字（、。」）など）と行末に置かない字（「（ など） */
static int no_head(const char *p)
{
    static const char t[] = "\xA1\xA2\xA1\xA3\xA1\xA4\xA1\xA5\xA1\xA6\xA1\xA7\xA1\xA8\xA1\xA9\xA1\xAA\xA1\xBC\xA1\xC4\xA1\xBD\xA1\xD7\xA1\xD9\xA1\xCB\xA1\xD1\xA1\xD3\xA1\xC9\xA1\xC1\xA1\xF3"
        "\xA4\xA1\xA4\xA3\xA4\xA5\xA4\xA7\xA4\xA9\xA4\xC3\xA4\xE3\xA4\xE5\xA4\xE7\xA5\xA1\xA5\xA3\xA5\xA5\xA5\xA7\xA5\xA9\xA5\xC3\xA5\xE3\xA5\xE5\xA5\xE7\xA1\xB9";
    const char *q;
    if (!JP(p)) return *p && strchr(".,!?:;)]%", *p) != 0;
    for (q = t; *q; q += 2) if (q[0] == p[0] && q[1] == p[1]) return 1;
    return 0;
}
static int no_tail(const char *p)
{
    int c = (uint8_t)p[0] << 8 | (uint8_t)p[1];
    return JP(p) ? c == 0xA1D6 || c == 0xA1D8 || c == 0xA1CA || c == 0xA1D0 || c == 0xA1D2 || c == 0xA1C8 : *p == '(' || *p == '[';
}
/* 所有物などの一覧は、空白で桁をそろえた 1 行を 36 字（256 ドット）ずつの片に切って並べる。片の中では全角＝半角 2 字分に
   しないと継ぎ目に空きができ、字が 2 片に割れることもある。割れた字は次の片の頭でつなぎ、続く空白を 1 つ減らす */
static int piece(const char *s, int maxw, char *o)
{
    static int prev; static char lead; int n = (int)strlen(s), i, k = 0, sp = strstr(s, "   ") != 0, was = prev; char c = lead;
    prev = 0; lead = 0;
    if ((maxw != 256 || n > 36) && (maxw != 128 || n > 18)) return 0;
    if (strchr(s, '\n') || strchr(s, '#') || strchr(s, 0x1b) || !(sp || was || (maxw == 256 && n == 36))) return 0;
    o[k++] = 0x1b; o[k++] = 1;
    if (was && c && (uint8_t)*s >= 0xA1) o[k++] = c; else c = 0;
    for (i = 0; i < n;) {
        if (c && s[i] == ' ' && s[i + 1] == ' ') { c = 0; i++; continue; }
        if (k > 2 && i == 0) { o[k++] = s[i++]; continue; }
        if (JP(s + i)) { o[k++] = s[i++]; o[k++] = s[i++]; continue; }
        if ((uint8_t)s[i] >= 0xA1 && !s[i + 1]) { lead = s[i++]; o[k++] = ' '; continue; }
        o[k++] = s[i++];
    }
    o[k] = 0; prev = maxw == 256;
    return 1;
}
/* 折り返し。ゲームは行を 0 で区切るが、日本語は区切りの字がないので行の中身を別の場所に写して渡す */
static int __fastcall h_Split(char *s, char **line, int maxl, int maxw, Font *f, uint16_t *pw, uint16_t *ph, int fl)
{
    static char ring[8][0x4000]; static int ri;
    char *o, *e; const Jf *j; int n = 0, big = 0, pad, i, tab; uint16_t h1 = 0, w1 = 0; char z[2] = "", *zl[4];
    maxl = (int16_t)maxl; maxw = (int16_t)maxw; s = (char *)ui_line(s);
#ifdef XTJP_TEST
    if (s) glog("split %p maxl %d maxw %d len %d w %d: %.30s", _ReturnAddress(), maxl, maxw, (int)strlen(s), jp_width(f, s), s);
#endif
    if (s && maxl > 1 && piece(s, maxw, o = ring[ri = (ri + 1) & 7]) && has_jp(o)) {
        line[0] = o; o_Split(z, zl, 1, 0x4000, f, &w1, &h1, fl);
        if (pw) *pw = (uint16_t)(jp_width(f, o) + (int16_t)o_Width(f, "", fl));
        if (ph) *ph = h1;
        return 1;
    }
    if (!s || !has_jp(s) || strlen(s) > 0x3000) return o_Split(s, line, maxl, maxw, f, pw, ph, fl);
    tab = strstr(s, "   ") != 0; j = jf(f); o = ring[ri = (ri + 1) & 7]; e = o + 0x3ff0;
    pad = (int16_t)o_Width(f, "", fl);   /* 16 ビットで返る。上位にはごみが残る */
    while (n < maxl && o < e) {
        char *p = s, *brk = 0, *prev = 0; int w = 0, l, end = 0; size_t ln = strcspn(s, "\n#");
        { char *g = strstr(s, tab ? "  " : "   "); g_fix = g && g < s + ln && g > s; }      /* 空白で桁をそろえた行 */
        while (*p) {
            int a;
            if (*p == '\n' || *p == '#') { end = 1; break; }
            a = adv1(f, j, p, &l);
            if (p > s && *p != ' ' && !no_head(p) && !(prev && no_tail(prev)) && (JP(p) || p[-1] == ' ' || (prev && JP(prev)))) brk = p;
            if (w + a + pad >= maxw && p > s) break;
            w += a; prev = p; p += l;
        }
        if (*p && !end) { if (*p == ' ') brk = p; if (brk && brk > s) p = brk; }
        line[n++] = o;
        for (i = (int)(p - s); i > 0 && s[i - 1] == ' ' && !end && *p; i--);
        if (o + i + 3 >= e) i = (int)(e - o - 3);
        if (g_fix && i) { *o++ = 0x1b; *o++ = 1; line[n - 1] = o - 2; }
        memcpy(o, s, i); o[i] = 0; g_fix = 0;
        w = jp_width(f, line[n - 1]) + pad; if (w > big) big = w;
        o += i + 1;
        if (!*p) break;
        s = p + end;
        if (!end) while (*s == ' ') s++;
        if (!*s && !end) break;
    }
    o_Split(z, zl, 1, 0x4000, f, &w1, &h1, fl);
    if (pw) *pw = (uint16_t)big;
    if (ph) *ph = (uint16_t)((h1 - 1) * n + 1);
    return n;
}
int font_index(int code) { const Jf *j = g_jf + g_jn - 1; return g_jn < 1 || j->w != 16 || j->h != 16 ? 0 : code < 0 ? j->n : glyph(j, code); }   /* 16 ドットの字 */
void font_rows(int g, uint16_t *row)
{
    const uint8_t *b = g_fb + g_jf[g_jn - 1].bits + g * 32; int i;
    for (i = 0; i < 16; i++) row[i] = (uint16_t)(b[i * 2] << 8 | b[i * 2 + 1]);
}
int font_init(void)
{
    char p[MAX_PATH]; int n;
    _snprintf(p, MAX_PATH, "%sfont.bin", g_dir);
    g_fb = read_all(p, &n);
    if (!g_fb || n < 8 || memcmp(g_fb, "XTF1", 4)) return 0;
    g_jn = *(int *)(g_fb + 4); g_jf = (Jf *)(g_fb + 8);
    return hook(g_addr[S_DRAWSTR], h_Draw, (void **)&o_Draw) && hook(g_addr[S_TEXTW], h_Width, (void **)&o_Width) && hook(g_addr[S_SPLIT], h_Split, (void **)&o_Split);
}

/* 訳文・字形の差し替えと、日本語の行分け
 *  文章: ゲームは t\44xxxx.pck を先に開き、無ければ t\44xxxx.xml を読む。
 *        X3_JP\t\ に同じ番号の .xml があるときだけ .pck を「無い」ことにし、.xml を X3_JP の物へ振り替える
 *  字形: F\名前.bmp / .abc を X3_JP\f\ の物へ振り替える
 *  画像: tex\true\番号.jpg は、読んだあとに X3_JP\tex\true\番号.xor（元画像との差分）を重ねて日本語入りの画像にする
 *  行分け: 元の処理は空白でしか折れないので、禁則つきの処理に差し替える */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x3jp.h"
#include "minhook/include/MinHook.h"

/* ---- ファイルの振り替え ---- */
static void *o_load, *o_open;

static int have(const char *rel)
{
    char p[MAX_PATH + 64]; DWORD a;
    _snprintf(p, sizeof p, "%s%s", g_dir, rel); p[sizeof p - 1] = 0;
    a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* t\ と f\ のファイルだけを見る。戻り値: 使う名前。*miss=1 なら「無い」ことにする */
static const char *redirect(const char *n, int *miss)
{
    static char ring[16][96]; static LONG at;
    char rel[64], *q, *ext; int i, len;
    *miss = 0;
    if (!n || g_en) return n;
    if (!((n[0] | 32) == 't' || (n[0] | 32) == 'f') || (n[1] != '\\' && n[1] != '/')) return n;
    len = (int)strlen(n);
    if (len < 6 || len > 40) return n;
    for (i = 0; i <= len; i++) rel[i] = n[i] == '/' ? '\\' : n[i];
    ext = rel + len - 4;
    if ((n[0] | 32) == 't' && !_stricmp(ext, ".pck")) {
        strcpy(ext, ".xml");
        if (have(rel)) *miss = 1;
        return n;
    }
    if (!have(rel)) return n;
    q = ring[InterlockedIncrement(&at) & 15];
    sprintf(q, "X3_JP\\%s", rel);
    return q;
}

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = ~0u; int k;
    while (n--) { c ^= *p++; for (k = 0; k < 8; k++) c = c >> 1 ^ (0xedb88320u & (0 - (c & 1))); }
    return ~c;
}
/* 元の画像の大きさと CRC が差分の相手と合うときだけ重ねる */
static void patch_tex(const char *n, uint8_t *buf)
{
    char rel[64]; uint8_t *d; DWORD sz; uint32_t i, len; size_t l = strlen(n);
    if (!buf || g_en || l < 8 || l > 40 || _strnicmp(n, "tex", 3) || _stricmp(n + l - 4, ".jpg")) return;
    for (i = 0; i <= l; i++) rel[i] = n[i] == '/' ? '\\' : n[i];
    strcpy(rel + l - 4, ".xor");
    if (!have(rel) || !(d = read_file(rel, &sz))) return;
    len = sz > 8 ? *(uint32_t *)d : 0;
    if (len && sz == len + 8 && *(uint32_t *)g_addr[S_FSIZE] == len && crc32(buf, len) == ((uint32_t *)d)[1]) {
        for (i = 0; i < len; i++) buf[i] ^= d[8 + i];
        glog("tex %s -> JP", n);
    }
    free(d);
}
/* ---- 字形の継ぎ足し ----
 *  ゲームの f\\名前.tga / .abc を読んだあと、X3_JP\\f\\名前.jp の日本語の字形を足した物に作り替えて返す。
 *  画像は幅を広げて元の絵を上に置き、その下に日本語の字を並べる。英数字は元の字形のまま */
typedef struct { uint32_t magic, w, h, n; } JpHead;
#pragma pack(push, 1)
typedef struct { uint16_t c, x, y, w; int8_t a, adv; } JpChar;
#pragma pack(pop)
typedef struct { float u0, v0, u1, v1; int16_t a, b, c, z; } Ent;
static void *game_alloc(uint32_t nbytes)
{
    void *fn = (void *)g_addr[S_ALLOC], *r;
    *(uint32_t *)g_addr[S_FSIZE] = *(uint32_t *)g_addr[S_FSIZE2] = nbytes;
    __asm {
        push edi
        mov edi, nbytes
        push 0
        call fn
        add esp, 4
        pop edi
        mov r, eax
    }
    return r;
}
static uint32_t pow2(uint32_t v) { uint32_t r = 256; while (r < v) r *= 2; return r; }
static int font_name(const char *n, const char *ext, char *rel)    /* f\\名前.ext なら f\\名前.jp を作る */
{
    size_t i, l = strlen(n);
    if (g_en || l < 7 || l > 40 || (n[0] | 32) != 'f' || (n[1] != '\\' && n[1] != '/') || _stricmp(n + l - 4, ext)) return 0;
    for (i = 0; i <= l; i++) rel[i] = n[i] == '/' ? '\\' : n[i];
    strcpy(rel + l - 4, ".jp");
    return have(rel);
}
static uint8_t *add_glyphs(const char *n, uint8_t *b)
{
    char rel[64]; int tga = font_name(n, ".tga", rel); uint8_t *d, *r = 0; DWORD sz; JpHead *h; uint32_t len, W, H, i, x, y;
    if (!b || (!tga && !font_name(n, ".abc", rel)) || !(d = read_file(rel, &sz))) return b;
    h = (JpHead *)d; len = *(uint32_t *)g_addr[S_FSIZE];
    if (sz < sizeof *h || h->magic != 0x3146504a || sz != sizeof *h + h->n * sizeof(JpChar) + h->w * h->h) { free(d); return b; }
    W = h->w;
    if (tga) {
        uint32_t w0 = *(uint16_t *)(b + 12), h0 = *(uint16_t *)(b + 14); const uint8_t *src = b + 18 + b[0], *g = d + sizeof *h + h->n * sizeof(JpChar); uint32_t *o;
        int top = b[17] & 0x20;
        H = pow2(h0 + h->h);
        if (len < 18 + w0 * h0 * 4 || b[2] != 2 || b[16] != 32 || w0 > W || !(r = (uint8_t *)game_alloc(18 + W * H * 4))) { free(d); return b; }
        memset(r, 0, 18 + W * H * 4);
        r[2] = 2; *(uint16_t *)(r + 12) = (uint16_t)W; *(uint16_t *)(r + 14) = (uint16_t)H; r[16] = 32; r[17] = 0x28;
        o = (uint32_t *)(r + 18);
        for (y = 0; y < h0; y++) memcpy(o + y * W, src + (top ? y : h0 - 1 - y) * w0 * 4, w0 * 4);
        for (y = 0; y < h->h; y++) for (x = 0; x < W; x++) {
            uint32_t v = *g++;
            if (v) o[(h0 + y) * W + x] = (v & 15) * 17 << 24 | (v >> 4) * 0x111111;
        }
        glog("glyph %s %ux%u -> %ux%u", n, w0, h0, W, H);
    } else {
        /* u32 版=5, float x4, u16 最後の字, u16 字→番号[最後+1], u32 個数, 字ごとの表 */
        uint32_t last = *(uint16_t *)(b + 20), o0 = 22 + 2 * (last + 1), n0 = *(uint32_t *)(b + o0), nl = last, w0, h0, row, o1; Ent *e, *q; uint16_t *map; const JpChar *c = (const JpChar *)(d + sizeof *h);
        if (*(uint32_t *)b != 5 || len < o0 + 4 + n0 * sizeof(Ent)) { free(d); return b; }
        e = (Ent *)(b + o0 + 4);
        /* 元の画像の大きさ: 先頭の字（空白）は (1,1) から始まり、行の高さが分かっているので逆算できる */
        row = (uint32_t)*(float *)(b + 4);
        w0 = (uint32_t)(1 / e[*(uint16_t *)(b + 22 + 2 * ' ')].u0 + .5f); h0 = (uint32_t)(1 / e[*(uint16_t *)(b + 22 + 2 * ' ')].v0 + .5f);
        H = pow2(h0 + h->h);
        for (i = 0; i < h->n; i++) if (c[i].c > nl) nl = c[i].c;
        o1 = 22 + 2 * (nl + 1);
        if (!(r = (uint8_t *)game_alloc(o1 + 4 + (n0 + h->n) * sizeof(Ent)))) { free(d); return b; }
        memcpy(r, b, 20); *(uint16_t *)(r + 20) = (uint16_t)nl; map = (uint16_t *)(r + 22);
        memcpy(map, b + 22, 2 * (last + 1));
        for (i = last + 1; i <= nl; i++) map[i] = *(uint16_t *)(b + 22 + 2 * '?');
        *(uint32_t *)(r + o1) = n0 + h->n; q = (Ent *)(r + o1 + 4);
        for (i = 0; i < n0; i++) { q[i] = e[i]; q[i].u0 *= (float)w0 / W; q[i].u1 *= (float)w0 / W; q[i].v0 *= (float)h0 / H; q[i].v1 *= (float)h0 / H; }
        for (q += n0, i = 0; i < h->n; i++, q++) {
            q->u0 = (float)c[i].x / W; q->u1 = (float)(c[i].x + c[i].w) / W; q->v0 = (float)(h0 + c[i].y) / H; q->v1 = (float)(h0 + c[i].y + row) / H;
            q->a = c[i].a; q->b = c[i].w; q->c = c[i].adv; q->z = 0;
            map[c[i].c] = (uint16_t)(n0 + i);
        }
        glog("glyph %s %u -> %u chars, sheet %ux%u", n, n0, n0 + h->n, w0, h0);
    }
    free(d);
    return r;
}
static void *__cdecl my_load(const char *n, int flag)
{
    int miss; const char *r = redirect(n, &miss); void *p;
    glog("load %s%s", n, r != n ? " -> JP" : "");
    __asm {
        push r
        mov eax, flag
        call o_load
        add esp, 4
        mov p, eax
    }
    if (r == n) { patch_tex(n, (uint8_t *)p); p = add_glyphs(n, (uint8_t *)p); }
    return p;
}
static const char *__cdecl do_open(const char *n)
{
    int miss; const char *r = redirect(n, &miss);
    glog("open %s%s", n, miss ? " -> none" : r != n ? " -> JP" : "");
    return miss ? 0 : r;
}
__declspec(naked) static void h_load(void)      /* [esp+4]=名前, eax=旗 */
{ __asm { push ecx
          push edx
          push eax
          push [esp+16]
          call my_load
          add esp, 8
          pop edx
          pop ecx
          ret } }
__declspec(naked) static void h_open(void)      /* [esp+4]=名前, [esp+8]=モード, ecx=旗 */
{ __asm { push ecx
          push edx
          push [esp+12]
          call do_open
          add esp, 4
          pop edx
          pop ecx
          test eax, eax
          jz none
          mov [esp+4], eax
          jmp o_open
none:     ret } }

/* ---- 行分け ---- */
/* 記事や通信文の表示（スクリプトの ParseMessages）は、色やリンクの位置を文頭からのバイト数で覚え、
 *  行ごとに「行の長さ＋1（行末で消えた空白）」を足して数える。空白のない所で折る日本語ではずれるので、
 *  そういう行の終わりに MARK を付けて返し、長さを聞かれたら 1 少なく答え、切り出すときに元へ戻す。
 *  スクリプト自体を直すとゲームが「modified」と表示するので、関数の側だけで合わせる */
static int g_mark;
static void *o_getarr;
__declspec(naked) static void h_getarr(void)        /* ecx = 描く先。ParseMessages だけが -34 */
{ __asm { push eax
          xor eax, eax
          cmp cx, 0xffde
          sete al
          mov g_mark, eax
          pop eax
          jmp o_getarr } }
typedef struct {            /* ゲームの字形の構造体 */
    uint8_t p0[0x14]; uint32_t flags; uint8_t p1[8]; uint32_t first, last;
    uint8_t p2[4]; uint8_t *w; uint8_t p3[0x1c]; int8_t *c; int8_t *a; uint16_t *map;
} Font;
static void *o_wrap;

static int orig_wrap(char *s, char **ln, int *lens, int width, Font *f, int *mw, int *h, int fl)
{
    int r;
    __asm {
        push fl
        push h
        push mw
        push f
        push width
        push lens
        push ln
        mov ecx, s
        call o_wrap
        add esp, 28
        mov r, eax
    }
    return r;
}
static const uint8_t *getc8(const uint8_t *s, unsigned *c)
{
    if (s[0] < 0x80) { *c = s[0]; return s + 1; }
    if (s[0] < 0xe0) { *c = (s[0] & 31) << 6 | (s[1] & 63); return s[1] ? s + 2 : s + 1; }
    if (s[0] < 0xf0) { *c = (s[0] & 15) << 12 | (s[1] & 63) << 6 | (s[2] & 63); return !s[1] ? s + 1 : !s[2] ? s + 2 : s + 3; }
    *c = 0; return s;
}
static int in(unsigned c, const wchar_t *t) { for (; *t; t++) if (*t == c) return 1; return 0; }
static int cjk(unsigned c) { return c >= 0x2010 && c != 0xffff; }
static int can_break(unsigned a, unsigned b)     /* a の後、b の前で折れるか */
{
    static const wchar_t head[] = L"、。，．・：；？！゛゜ヽヾゝゞ々ー—―−～〜…‥’”）］｝」』】〕〉》％℃!?,.:;)]}%/ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ";
    static const wchar_t tail[] = L"（［｛「『【〔〈《‘“([{$#＃￥";
    if (a == ' ') return 1;
    if (!cjk(a) && !cjk(b)) return 0;
    if (in(b, head) || in(a, tail)) return 0;
    if ((a == 0x2026 && b == 0x2026) || (a == 0x2015 && b == 0x2015)) return 0;
    return 1;
}
static int advance(Font *f, unsigned c)
{
    if (c < f->first || c > f->last) return 0;
    c -= f->first; if (f->map) c = f->map[c];
    return f->a[c] + f->c[c];
}
static int kind(unsigned c) { return c >= 0x3041 && c < 0x30a0 ? 1 : c >= 0x30a0 && c < 0x3100 ? 2 : c >= 0x4e00 && c < 0xa000 ? 3 : 0; }
/* 会話の字幕（1 行ずつ出る）: 1 行に収まらない文は、行の長さをそろえ、句読点の後を選んで改行を入れる */
static char *even_lines(const char *s, int width, Font *f)
{
    int total = 0, n, k, x = 0, len = (int)strlen(s); unsigned c, prev; const uint8_t *p, *q; char *t, *o;
    if (strchr(s, '\n') || strchr(s, 0x1b)) return 0;
    for (p = (const uint8_t *)s; *p; p = q) { q = getc8(p, &c); if (!c || q == p) return 0; total += advance(f, c); }
    n = (total + width - 1) / width;
    if (n < 2) return 0;
    if (total + (n - 1) * 3 * advance(f, 0x3042) > n * width) n++;
    if (!(t = o = (char *)malloc(len + n + 1))) return 0;
    p = (const uint8_t *)s;
    for (k = n; k > 1; k--) {                       /* 残りを k 行に分ける */
        int goal = total / k, best = 1 << 30, bx = 0; const uint8_t *b = 0;
        for (x = 0, prev = 0, q = p; *q; ) {
            const uint8_t *r = getc8(q, &c);
            if (prev && can_break(prev, c) && x <= width && total - x <= (k - 1) * width) {
                int d = abs(x - goal) + (in(prev, L"。！？!?.") ? 0 : in(prev, L"、，…―, ") ? goal / 6 : kind(prev) != kind(c) && kind(c) != 1 ? goal / 5 : goal * 2 / 3);
                if (d < best) { best = d; b = q; bx = x; }
            }
            x += advance(f, c); prev = c; q = r;
        }
        if (!b) break;
        memcpy(o, p, b - p); o += b - p;
        while (o > t && o[-1] == ' ') o--;
        *o++ = '\n'; p = b; total -= bx;
        while (*p == ' ') { p++; total -= advance(f, ' '); }
    }
    strcpy(o, (const char *)p);
    return t;
}
/* 保存の枠の名前は台本の中の英語で、ロードの一覧にもそのまま出る。描くときだけ日本語にする */
static char *save_name(const char *s)
{
    int a = !strncmp(s, "Autosave ", 9); const char *n = s + 9; char *t;
    if ((!a && strncmp(s, "Savegame ", 9)) || !*n || strlen(n) > 4 || strspn(n, "0123456789") != strlen(n)) return 0;
    if ((t = (char *)malloc(40)) != 0) wsprintfA(t, a ? "\xe8\x87\xaa\xe5\x8b\x95\xe3\x82\xbb\xe3\x83\xbc\xe3\x83\x96 %s" : "\xe3\x82\xbb\xe3\x83\xbc\xe3\x83\x96 %s", n);
    return t;
}
static int __cdecl my_wrap(char *s, char **ln, int *le, int width, Font *f, int *mw, int *h, int fl)
{
    enum { max = 100 };
    static char *pool[16]; static LONG at;
    const uint8_t *p, *q, *start, *brk, *next; char *o, one[2] = "A", *l1[4]; int e1[4], m1, h1 = 0;
    int n = 0, x, bx, len, slot, mark = g_mark; unsigned c, prev; char col = 0, *even = 0;
    g_mark = 0;
    if (g_en || !s || !(f->flags & 0x20000)) return orig_wrap(s, ln, le, width, f, mw, h, fl);
    sub_wrap(s);
    ln[0] = s; le[0] = 0; *mw = 0; *h = 0;
    len = (int)strlen(s);
    slot = InterlockedIncrement(&at) & 15;
    free(pool[slot]); o = pool[slot] = (char *)malloc(len + max * 4 + 16);
    if (!o) return orig_wrap(s, ln, le, width, f, mw, h, fl);
    if ((even = save_name(s)) != 0) s = even;
    else if (fl == 129 && (width >= 1200 || (width > 54 && width < 66)) && (even = even_lines(s, width, f)) != 0) s = even;
    if (width > 100) width -= 2;                    /* 右端が欄の端とちょうど重なる字は、描く側が捨てる */
#ifdef X3JP_TEST
    if (!strncmp(s, "\xe3\x83\xa1\xe3\x83\x83\xe3\x82\xbb\xe3\x83\xbc\xe3\x82\xb8\xe3\x81\x8c", 18)) glog("tip wrap w %d", width);
#endif
    p = (const uint8_t *)s;
    while (*p && n < max) {
        char startcol = col, bcol = col; int hard = 0, end = 0;
        start = p; brk = 0; next = 0; x = bx = 0; prev = 0;
        for (;;) {
            if (!*p) { end = 1; break; }
            q = getc8(p, &c);
            if (!c || q == p) { p += strlen((const char *)p); end = 1; break; }
            if (c == 0x1b) { if (*q) { col = (char)*q; q = getc8(q, &c); } p = q; continue; }
            if (c == '\n') { hard = 1; break; }
            if (c == ' ') { if (prev && prev != ' ') { brk = p; bx = x; bcol = col; } }
            else if (prev && prev != ' ' && can_break(prev, c)) { brk = p; bx = x; bcol = col; }
            { int a = advance(f, c);
              if (x + a > width && prev) { if (!brk) { brk = p; bx = x; bcol = col; } next = brk; break; }
              x += a; }
            prev = c; p = q;
        }
        if (next) { p = next; x = bx; col = bcol; }
        /* 行をためる。折った行の頭には、続いている色の印を付け直す */
        ln[n] = o;
        if (startcol && n && !mark && !(start > (const uint8_t *)s && start[-1] == '\n')) { *o++ = 0x1b; *o++ = startcol; }
        memcpy(o, start, p - start); o += p - start;
        if (mark) {     /* 行末そろえは空白を広げる。日本語の行では広げない空白（字形の 2 番）にして止める */
            char *t; int jp = 0;
            for (t = ln[n]; t < o; t++) jp |= *t & 0x80;
            if (jp) for (t = ln[n]; t < o; t++) if (*t == ' ') *t = 2;
        }
        if (x > *mw) *mw = x;
        q = p;
        if (hard) { p++; col = 0; }
        else if (next) { while (*p == ' ') p++; if (*p == '\n') { p++; col = 0; } }
        if (mark && (hard || next)) {
            if (q == p) *o++ = MARK;
            else for (q++; q < p; q++) *o++ = ' ';
        }
        *o = 0; le[n] = (int)(o - ln[n]); o++;
        n++;
        if (end && !hard && !next) break;
    }
    orig_wrap(one, l1, e1, 1000, f, &m1, &h1, fl);
    *h = (h1 - 1) * n + 1;
#ifdef X3JP_TEST
    test_line("wrap", s);
#endif
    free(even);
    return n;
}
__declspec(naked) static void h_wrap(void)
{ __asm { push ebp
          mov ebp, esp
          push edx
          push [ebp+32]
          push [ebp+28]
          push [ebp+24]
          push [ebp+20]
          push [ebp+16]
          push [ebp+12]
          push [ebp+8]
          push ecx
          call my_wrap
          add esp, 32
          pop edx
          pop ebp
          ret } }

int text_init(void)
{
    return MH_CreateHook((void *)g_addr[S_LOADFILE], h_load, &o_load) == MH_OK
        && MH_CreateHook((void *)g_addr[S_OPEN], h_open, &o_open) == MH_OK
        && MH_CreateHook((void *)g_addr[S_GETARR], h_getarr, &o_getarr) == MH_OK
        && MH_CreateHook((void *)g_addr[S_WRAP], h_wrap, &o_wrap) == MH_OK;
}

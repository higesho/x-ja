/* 訳文・字形の差し替えと、日本語の行分け
 *  文章: ゲームは t\44xxxx.pck を先に開き、無ければ t\44xxxx.xml を読む。
 *        X2_JP\t\ に同じ番号の .xml があるときだけ .pck を「無い」ことにし、.xml を X2_JP の物へ振り替える
 *  字形: F\名前.bmp / .abc を X2_JP\f\ の物へ振り替える
 *  画像: tex\true\番号.jpg は、読んだあとに X2_JP\tex\true\番号.xor（元画像との差分）を重ねて日本語入りの画像にする
 *  行分け: 元の処理は空白でしか折れないので、禁則つきの処理に差し替える */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x2jp.h"
#include "minhook/include/MinHook.h"

/* ---- ファイルの振り替え ---- */
static void *o_load, *o_open;
static int g_intro;         /* 最後に読んだスクリプトが x2intro.obj（タイトルとイントロ）か */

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
    sprintf(q, "X2_JP\\%s", rel);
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
static void *__cdecl my_load(const char *n, int flag)
{
    int miss; const char *r = redirect(n, &miss); void *p;
    size_t l = n ? strlen(n) : 0;
    if (!g_en && l > 6 && (n[0] | 32) == 'l' && !_stricmp(n + l - 4, ".obj")) g_intro = l > 11 && !_stricmp(n + l - 11, "x2intro.obj");
    glog("load %s%s", n, r != n ? " -> JP" : "");
    __asm {
        push flag
        mov eax, r
        call o_load
        add esp, 4
        mov p, eax
    }
    if (r == n) patch_tex(n, (uint8_t *)p);
    return p;
}
static const char *__cdecl do_open(const char *n)
{
    int miss; const char *r = redirect(n, &miss);
    glog("open %s%s", n, miss ? " -> none" : r != n ? " -> JP" : "");
    return miss ? 0 : r;
}
__declspec(naked) static void h_load(void)
{ __asm { push ecx
          push edx
          push [esp+12]
          push eax
          call my_load
          add esp, 8
          pop edx
          pop ecx
          ret } }
__declspec(naked) static void h_open(void)
{ __asm { push ecx
          push edx
          push eax
          call do_open
          add esp, 4
          pop edx
          pop ecx
          test eax, eax
          jz none
          jmp o_open
none:     ret } }

/* ---- 行分け ---- */
/* 記事や通信文の表示（スクリプトの ParseMessages）は、色やリンクの位置を文頭からのバイト数で覚え、
 *  行ごとに「行の長さ＋1（行末で消えた空白）」を足して数える。空白のない所で折る日本語ではずれるので、
 *  そういう行の終わりに MARK を付けて返し、長さを聞かれたら 1 少なく答え、切り出すときに元へ戻す。
 *  スクリプト自体を直すとゲームが「modified」と表示するので、関数の側だけで合わせる */
#define MARK 1
static int g_mark;
static void *o_getarr, *o_se;
__declspec(naked) static void h_getarr(void)        /* eax = 描く先。ParseMessages だけが -34 */
{ __asm { push eax
          xor ecx, ecx
          cmp ax, 0xffde
          sete cl
          mov g_mark, ecx
          pop eax
          jmp o_getarr } }
typedef int(__stdcall *SeFn)(void *, void *, void *, int, int, uint8_t *);
static int __stdcall h_se(void *ret, void *a, void *vm, int fn, int argc, uint8_t *v)
{
    char *t = 0, *cut = 0; int n, r;
    if ((fn == 7 && argc == 1 || fn == 12 && (argc == 2 || argc == 3)) && v[0] == 9 && *(uint32_t *)(v + 1)
        && (t = *(char **)(*(uint32_t *)(v + 1) + 8)) != 0) {
        n = (int)strlen(t);
        if (n > 1 && t[n - 1] == MARK) {
            n--; cut = t + n;                       /* n = 本当の長さ */
            if (fn == 7) { cut--; }
            else if (argc == 3 && v[5] == 1 && v[10] == 1 && *(int *)(v + 6) + *(int *)(v + 11) == n - 1) ++*(int *)(v + 11);
        }
    }
    /* イントロは「文章の言語と音声の言語が違うとき」だけ字幕を描く。英語版は同じ番号なので、せりふの字幕が出ない。
     *  描くかどうかを決める SE_GetLanguage（関数の頭で呼ばれ、すぐ下が戻り先の印 7, 13）にだけ別の番号を答える */
    if (fn == 5 && argc == 0 && g_intro && v[0] == 7 && v[5] == 13) {
        r = ((SeFn)o_se)(ret, a, vm, fn, argc, v);
        if (((uint8_t *)vm)[0x2c] == 1) *(int *)((uint8_t *)vm + 0x2d) = 81;
        return r;
    }
    if (!cut) return ((SeFn)o_se)(ret, a, vm, fn, argc, v);
    { char keep = *cut; *cut = 0; r = ((SeFn)o_se)(ret, a, vm, fn, argc, v); *cut = keep; }
    return r;
}
typedef struct {            /* ゲームの字形の構造体 */
    uint8_t p0[0x14]; uint32_t flags; uint8_t p1[8]; uint32_t first, last;
    uint8_t p2[4]; uint8_t *w; uint8_t p3[0x1c]; int8_t *c; int8_t *a;
} Font;
static void *o_wrap;

static int orig_wrap(char *s, char **ln, int *lens, int max, int width, Font *f, int *mw, int *h, int fl)
{
    int r;
    __asm {
        push fl
        push h
        push mw
        push f
        push width
        push max
        push lens
        push ln
        mov ecx, s
        call o_wrap
        add esp, 32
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
    c -= f->first; return f->a[c] + f->c[c];
}
static int __cdecl my_wrap(char *s, char **ln, int *le, int max, int width, Font *f, int *mw, int *h, int fl)
{
    static char *pool[16]; static LONG at;
    const uint8_t *p, *q, *start, *brk, *next; char *o, one[2] = "A", *l1[4]; int e1[4], m1, h1 = 0;
    int n = 0, x, bx, len, slot, mark = g_mark; unsigned c, prev; char col = 0;
    g_mark = 0;
    if (g_en || !s || !(f->flags & 0x20000)) return orig_wrap(s, ln, le, max, width, f, mw, h, fl);
    ln[0] = s; le[0] = 0; *mw = 0; *h = 0;
    len = (int)strlen(s);
    slot = InterlockedIncrement(&at) & 15;
    free(pool[slot]); o = pool[slot] = (char *)malloc(len + max * 4 + 16);
    if (!o) return orig_wrap(s, ln, le, max, width, f, mw, h, fl);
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
    orig_wrap(one, l1, e1, 2, 1000, f, &m1, &h1, fl);
    *h = (h1 - 1) * n + 1;
#ifdef X2JP_TEST
    test_line("wrap", s);
#endif
    return n;
}
__declspec(naked) static void h_wrap(void)
{ __asm { push ebp
          mov ebp, esp
          push edx
          push [ebp+36]
          push [ebp+32]
          push [ebp+28]
          push [ebp+24]
          push [ebp+20]
          push [ebp+16]
          push [ebp+12]
          push [ebp+8]
          push ecx
          call my_wrap
          add esp, 36
          pop edx
          pop ebp
          ret } }

int text_init(void)
{
    return MH_CreateHook((void *)g_addr[S_LOADFILE], h_load, &o_load) == MH_OK
        && MH_CreateHook((void *)g_addr[S_OPEN], h_open, &o_open) == MH_OK
        && MH_CreateHook((void *)g_addr[S_WRAP], h_wrap, &o_wrap) == MH_OK
        && MH_CreateHook((void *)g_addr[S_GETARR], h_getarr, &o_getarr) == MH_OK
        && MH_CreateHook((void *)g_addr[S_SEFN], h_se, &o_se) == MH_OK;
}

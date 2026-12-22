/* 音声だけのせりふの字幕
 *  ゲームは 1 本の長い音声ファイル（mov\00144.dat）の「開始〜終了」を指定してせりふを流す。
 *  その命令を受けて、開始時刻から訳（text.txt の「S144:開始ミリ秒」）を引き、画面に出す直前の絵の下端に重ねる。
 */
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <string.h>
#include "xjp.h"
#include "minhook/include/MinHook.h"

#define MAXPG 24
static CRITICAL_SECTION g_cs;
static wchar_t g_pg[MAXPG][160]; static DWORD g_beg[MAXPG], g_end[MAXPG]; static int g_np; static int g_mov;   /* 頁と、頁の終わりの時刻 */
static volatile LONG g_ser;       /* 字幕が変わるたびに増える */

/* 同じ文が画面にも出ている場面（通信の画面・百科など）では字幕を重ねない。
 * 画面に描いた日本語の行の先頭を少しの間覚えておき、字幕の先頭と比べる */
#define SEEN 64
static struct { char s[24]; DWORD t; } g_seen[SEEN]; static int g_si; static char g_key[24]; static volatile LONG g_dup;
static volatile LONG g_high;     /* 訳の先頭の「^」= 取引画面で流れる説明。下端に「空き容量」と所持金が出るので、一覧の上の空いた帯に出す */
static int same(const char *a) { size_t n = strlen(a), m = strlen(g_key); if (n < m) m = n; return m >= (strlen(g_key) < 12 ? strlen(g_key) : 12) && m && !memcmp(a, g_key, m); }
static void keyof(char *o, const char *s)
{
    int k = 0; while (*s == ' ' || *s == '\n') s++;
    while (*s && *s != '|' && k < 20) { if (*s == 0x1b && s[1]) { s += 2; continue; } if ((uint8_t)*s >= 0x80 && s[1]) o[k++] = *s++; o[k++] = *s++; }
    o[k] = 0;
}
void sub_seen(const char *s)
{
    char b[24]; int i; DWORD now;
    if (!(uint8_t)*s) return;
    keyof(b, s); if (strlen(b) < 6) return;
    now = GetTickCount();
    for (i = 0; i < SEEN; i++) if (!strcmp(g_seen[i].s, b)) { g_seen[i].t = now; break; }
    if (i == SEEN) { i = g_si++ % SEEN; strcpy(g_seen[i].s, b); g_seen[i].t = now; }
    if (g_np && !g_dup && same(b)) g_dup = 1;
}
static int brk(wchar_t c) { return wcschr(L"。！？…」", c) != 0; }
/* 長い訳を 2 行に入る長さの頁に分ける。切る場所は 文の終わり > 読点 > 字数の順。「|」は必ず切る */
static int split(const wchar_t *s, int lim, int n)     /* n 頁目から入れ、入れた後の頁数を返す */
{
    while (*s && n < MAXPG) {
        int k = 0, cut = 0, c2 = 0; const wchar_t *p = s; int w = 0;
        for (; *p && *p != L'|'; p++) {
            w += *p < 0x80 ? 1 : 2; if (w > lim * 2) break;
            k++;
            if (brk(*p) && !(p[1] && (brk(p[1]) || p[1] == L'』'))) cut = k;
            if (*p == L'、' || *p == L' ') c2 = k;
        }
        if (*p && *p != L'|') {
            int rest = (int)wcslen(s);
            if (cut * 3 >= k) k = cut; else if (c2 * 2 >= k) k = c2; else if (cut) k = cut;
            (void)rest;
        }
        if (k > 158) k = 158;
        memcpy(g_pg[n], s, k * 2); g_pg[n][k] = 0; s += k; if (*s == L'|') s++;
        while (*s == L' ' || *s == L'\u3000') s++;
        if (k) n++;
    }
    return n;
}

typedef int(__fastcall *PF_t)(int, int, int, int, int, int, int, int, int); static PF_t o_pf;
static int __fastcall h_pf(int c, int d, int id, int m0, int s0, int ms0, int m1, int s1, int ms1)
{
    if (id == 144 || id == 244) {
        uint32_t st = (m0 * 60 + s0) * 1000 + ms0, len = (m1 * 60 + s1) * 1000 + ms1 - st, at = id == 244 && st >= 700 ? st - 700 : st;
        const char *t = id == 244 ? text_from(TEXT_VOICE + id, &at) : text_page(TEXT_VOICE + id, st); wchar_t w[2048];
        if (id == 244 && at + 300 >= st + len) t = 0;
#ifdef XJP_TEST
        glog("t=%lu voice %d:%u len %u %s", GetTickCount(), id, st, len, t ? "字幕あり" : "-");
#endif
        EnterCriticalSection(&g_cs);
        g_np = 0; g_mov = id; InterlockedIncrement(&g_ser);
        g_high = id == 144 && t && *t == '^'; if (g_high) t++;
        if (t && *t && !g_en) {
            DWORD now = GetTickCount(), t0 = 0, t1; int i;
            keyof(g_key, t); for (i = 0, g_dup = 0; i < SEEN; i++) if (g_seen[i].s[0] && now - g_seen[i].t < 1500 && same(g_seen[i].s)) g_dup = 1;
            if (len < 1200) len = 1200;
            while (t) {                      /* 144 は 1 件、244（導入の語り）は区間に入る項目を時刻どおりに並べる */
                int s0 = g_np, tot = 0, a = 0; uint32_t nx = at + 1; const char *u = id == 244 ? text_from(TEXT_VOICE + id, &nx) : 0;
                if (u && nx + 300 >= st + len) u = 0;
                t1 = u ? nx - st : len + 350;
                text_w(t, w, 2048); g_np = split(w, 70, g_np);
                for (i = s0; i < g_np; i++) tot += (int)wcslen(g_pg[i]) + 4;
                for (i = s0; i < g_np; i++) {
                    g_beg[i] = now + t0 + (DWORD)((double)(t1 - t0) * a / tot); a += (int)wcslen(g_pg[i]) + 4;
                    g_end[i] = now + t0 + (DWORD)((double)(t1 - t0) * a / tot);
                }
                t = u; at = nx; t0 = t1;
            }
        }
        LeaveCriticalSection(&g_cs);
    }
#ifdef XJP_TEST
    else glog("t=%lu MOV %d", GetTickCount(), id);
#endif
    return o_pf(c, d, id, m0, s0, ms0, m1, s1, ms1);
}
/* 音声を止める命令: 字幕も消す */
typedef int(__fastcall *ST_t)(int, int, int); static ST_t o_st;
static int __fastcall h_st(int c, int d, int id)
{
    if (id == g_mov) { EnterCriticalSection(&g_cs); g_np = 0; LeaveCriticalSection(&g_cs); }
    return o_st(c, d, id);
}

/* ---- 描画: 文字を別の面に 1 回だけ描き、毎フレームは透過転送だけ ---- */
static IDirectDrawSurface7 *g_sf; static int g_sw, g_sh, g_cur = -1; static LONG g_curser; static HFONT g_ft; static int g_fpx; static void *g_dd;
/* 映画の黒帯のようにゲームが毎回描き直さない場所もあるので、字幕の下の絵を取っておき、画面に出した後で戻す。
 * 全画面（Flip）では、Flip の後に裏の面へ回ってくるのは「裏の面の枚数」だけ前の絵なので、世代ごとに持つ */
#define GEN 4
static struct { IDirectDrawSurface7 *s; RECT r; int on; } g_un[GEN]; static int g_gen, g_pend;
typedef HRESULT(WINAPI *BLT_t)(void *, LPRECT, void *, LPRECT, DWORD, LPDDBLTFX);
typedef HRESULT(WINAPI *FLIP_t)(void *, void *, DWORD);
typedef HRESULT(WINAPI *BF_t)(void *, DWORD, DWORD, void *, LPRECT, DWORD);
static struct { void *fn; BLT_t o; } g_blt[4]; static struct { void *fn; FLIP_t o; } g_flip[4]; static struct { void *fn; BF_t o; } g_bf[4];
#define KEYC RGB(255, 0, 255)

static int CALLBACK ff(const LOGFONTW *l, const TEXTMETRICW *t, DWORD ty, LPARAM p) { *(int *)p = 1; return 0; }
static HFONT mkfont(HDC d, int px)
{
    static const wchar_t *N[] = { L"BIZ UDPゴシック", L"BIZ UDPGothic", L"Meiryo", L"Yu Gothic", L"MS PGothic" }; int i;
    for (i = 0; i < 5; i++) { LOGFONTW l = {0}; int ok = 0; l.lfCharSet = DEFAULT_CHARSET; wcscpy(l.lfFaceName, N[i]); EnumFontFamiliesExW(d, &l, ff, (LPARAM)&ok, 0); if (ok) break; }
    if (i == 5) i = 4;
    return CreateFontW(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, SHIFTJIS_CHARSET, 0, 0, NONANTIALIASED_QUALITY, 0, N[i]);
}
static int kind(wchar_t c) { return c >= 0x4E00 && c <= 0x9FFF || c == L'々' ? 1 : c >= 0x30A1 && c <= 0x30FC ? 2 : c > ' ' && c < 0x80 ? 3 : 0; }
/* 1 頁を 1〜2 行に分ける（同じくらいの長さ、行頭禁則） */
static int lines(HDC d, const wchar_t *s, int maxw, int *cut)
{
    SIZE z; int n = (int)wcslen(s), i, best = -1, bd = 1 << 30;
    GetTextExtentPoint32W(d, s, n, &z); if (z.cx <= maxw) return 1;
    for (i = 4; i < n - 1; i++) {
        SIZE a, b; int df;
        if (wcschr(L"、。，．！？…ー）」』ぁぃぅぇぉっゃゅょァィゥェォッャュョ・々％", s[i]) || wcschr(L"（「『", s[i - 1])) continue;
        if (s[i] < 0x80 && s[i - 1] < 0x80 && s[i - 1] != ' ') continue;
        GetTextExtentPoint32W(d, s, i, &a); GetTextExtentPoint32W(d, s + i, n - i, &b);
        df = abs(a.cx - b.cx); if (a.cx > maxw || b.cx > maxw) df += 100000;
        if (wcschr(L"、。！？…」\u3000", s[i - 1])) df -= maxw / 4;
        else if (kind(s[i]) && kind(s[i]) == kind(s[i - 1])) df += maxw / 3;      /* 漢字どうし・カタカナどうしの間では切りたくない */
        else if (kind(s[i])) df -= maxw / 8;                                       /* ひらがなの後ろの漢字・カタカナの前は語の切れ目 */
        else if (s[i] >= 0x3041 && s[i] <= 0x3096 && s[i - 1] >= 0x3041 && s[i - 1] <= 0x3096) df += maxw / 8;      /* ひらがなの途中 */
        if (df < bd) { bd = df; best = i; }
    }
    if (best < 0) return 1;
    *cut = best; return 2;
}
static HRESULT rawblt(IDirectDrawSurface7 *d, RECT *r, IDirectDrawSurface7 *s, RECT *q, DWORD f)
{
    int k; void *v = (*(void ***)d)[5];
    for (k = 0; k < 4; k++) if (g_blt[k].fn == v && g_blt[k].o) return g_blt[k].o(d, r, s, q, f | DDBLT_WAIT, 0);
    return IDirectDrawSurface7_Blt(d, r, s, q, f | DDBLT_WAIT, 0);
}
static void unfree(void) { int k; for (k = 0; k < GEN; k++) { if (g_un[k].s) IDirectDrawSurface7_Release(g_un[k].s); g_un[k].s = 0; g_un[k].on = 0; } g_pend = 0; }
static void undo(void *t, int back)     /* back 世代前に描いた字幕を消す */
{
    IDirectDrawSurface7 *q; int k = (g_gen - back) & (GEN - 1);
    if (back >= GEN || !g_un[k].on) return;
    g_un[k].on = 0; g_pend--;
    if (FAILED(IUnknown_QueryInterface((IUnknown *)t, &IID_IDirectDrawSurface7, (void **)&q))) return;
    rawblt(q, &g_un[k].r, g_un[k].s, 0, 0); IDirectDrawSurface7_Release(q);
}
static int render(IDirectDrawSurface7 *back, int W, int H, const wchar_t *s)
{
    int px = H * 26 / 768, sh, y, i, nl, cut = 0, lh, x, yy; HDC d; RECT r; HBRUSH br; DDSURFACEDESC2 sd; DDCOLORKEY ck; void *dd = 0;
    if (px < 14) px = 14; lh = px + px / 6; sh = lh * 2 + 8;
    if (g_sf && (g_sw != W || g_sh != sh || IDirectDrawSurface7_IsLost(g_sf) != DD_OK)) { IDirectDrawSurface7_Release(g_sf); g_sf = 0; unfree(); }
    if (!g_sf) {
        DDSURFACEDESC2 b; IDirectDraw7 *d7; HRESULT e;
        memset(&b, 0, sizeof b); b.dwSize = sizeof b; IDirectDrawSurface7_GetSurfaceDesc(back, &b);
        if (FAILED(IDirectDrawSurface7_GetDDInterface(back, &dd)) || !dd) return 0;
        e = IUnknown_QueryInterface((IUnknown *)dd, &IID_IDirectDraw7, (void **)&d7); IUnknown_Release((IUnknown *)dd); if (FAILED(e)) return 0;
        memset(&sd, 0, sizeof sd); sd.dwSize = sizeof sd; sd.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT; sd.dwWidth = W; sd.dwHeight = sh;
        sd.ddpfPixelFormat = b.ddpfPixelFormat; sd.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
        e = IDirectDraw7_CreateSurface(d7, &sd, &g_sf, 0);
        if (FAILED(e)) { sd.ddsCaps.dwCaps |= DDSCAPS_SYSTEMMEMORY; e = IDirectDraw7_CreateSurface(d7, &sd, &g_sf, 0); }
        { int k; for (k = 0; k < GEN && SUCCEEDED(e); k++) if (!g_un[k].s && FAILED(IDirectDraw7_CreateSurface(d7, &sd, &g_un[k].s, 0))) g_un[k].s = 0; }
        IDirectDraw7_Release(d7);
        if (FAILED(e)) { glog("sub surface %x", e); g_sf = 0; return 0; }
        g_sw = W; g_sh = sh;
    }
    { HRESULT e = IDirectDrawSurface7_GetDC(g_sf, &d); if (FAILED(e)) { glog("sub GetDC %x", e); return 0; } }
    if (g_fpx != px) { if (g_ft) DeleteObject(g_ft); g_ft = mkfont(d, px); g_fpx = px; }
    r.left = r.top = 0; r.right = W; r.bottom = sh; br = CreateSolidBrush(KEYC); FillRect(d, &r, br); DeleteObject(br);
    { HGDIOBJ of = SelectObject(d, g_ft); int o = px >= 34 ? 3 : 2;
      SetBkMode(d, TRANSPARENT); nl = lines(d, s, W * 94 / 100, &cut);
      for (i = 0; i < nl; i++) {
          const wchar_t *t = i ? s + cut : s; int n = nl == 1 ? (int)wcslen(s) : i ? (int)wcslen(s + cut) : cut; SIZE z;
          GetTextExtentPoint32W(d, t, n, &z); x = (W - z.cx) / 2; if (x < 4) x = 4; y = 4 + (nl == 1 ? lh : i * lh);
          SetTextColor(d, RGB(8, 8, 8));
          for (yy = -o; yy <= o; yy++) { int xx; for (xx = -o; xx <= o; xx++) if (xx * xx + yy * yy <= o * o + 1 && (xx || yy)) TextOutW(d, x + xx, y + yy, t, n); }
          SetTextColor(d, RGB(255, 255, 255)); TextOutW(d, x, y, t, n);
      }
      SelectObject(d, of); }
    GdiFlush(); IDirectDrawSurface7_ReleaseDC(g_sf, d);
    memset(&sd, 0, sizeof sd); sd.dwSize = sizeof sd;
    if (FAILED(IDirectDrawSurface7_Lock(g_sf, 0, &sd, DDLOCK_WAIT | DDLOCK_READONLY, 0))) return 0;
    ck.dwColorSpaceLowValue = sd.ddpfPixelFormat.dwRGBBitCount == 16 ? *(uint16_t *)sd.lpSurface : *(uint32_t *)sd.lpSurface;
    if (sd.ddpfPixelFormat.dwRGBBitCount == 24) ck.dwColorSpaceLowValue &= 0xffffff;
    ck.dwColorSpaceHighValue = ck.dwColorSpaceLowValue; IDirectDrawSurface7_Unlock(g_sf, 0);
    IDirectDrawSurface7_SetColorKey(g_sf, DDCKEY_SRCBLT, &ck);
    return 1;
}
static int active(void) { int n; DWORD t = GetTickCount(); n = g_np; return n && !g_dup && (LONG)(g_end[n - 1] - t) > 0; }
static void draw(void *s, const RECT *src)       /* 呼ぶたびに 1 世代進む */
{
    IDirectDrawSurface7 *q; DDSURFACEDESC2 d; int i, W, H, X = 0, Y = 0; DWORD now = GetTickCount(); RECT r; HRESULT e;
#ifdef XJP_TEST
    { static LONG l; if (active() && l != g_ser) { l = g_ser; glog("sub draw np %d src %d", g_np, src ? src->right : -1); } }
#endif
    g_gen++; { int k = g_gen & (GEN - 1); if (g_un[k].on) { g_un[k].on = 0; g_pend--; } }
    if (!active() || FAILED(IUnknown_QueryInterface((IUnknown *)s, &IID_IDirectDrawSurface7, (void **)&q))) return;
    memset(&d, 0, sizeof d); d.dwSize = sizeof d; IDirectDrawSurface7_GetSurfaceDesc(q, &d); W = d.dwWidth; H = d.dwHeight;
    /* 転送元の範囲が面の外を指していることがある（窓の画面座標のまま渡される）。そのときは面全体を使う */
    if (src && src->left >= 0 && src->top >= 0 && src->right <= W && src->bottom <= H && src->right > src->left) { X = src->left; Y = src->top; W = src->right - src->left; H = src->bottom - src->top; }
    if (W >= 320 && H >= 200) {
        EnterCriticalSection(&g_cs);
        for (i = 0; i < g_np && (LONG)(g_end[i] - now) <= 0; i++) ;
        if (i < g_np && (LONG)(now - g_beg[i]) >= 0) {
            if (g_cur != i || g_curser != g_ser || !g_sf || g_sw != W || IDirectDrawSurface7_IsLost(g_sf) != DD_OK) { if (render(q, W, H, g_pg[i])) { g_cur = i; g_curser = g_ser; } else g_cur = -1; }
            if (g_cur == i) {
                r.left = X; r.right = X + W; r.bottom = g_high ? Y + H * 133 / 768 + g_sh : g_mov == 244 ? Y + H - 2 : Y + H * 720 / 768;      r.top = r.bottom - g_sh;
#ifdef XJP_TEST
                { static LONG l; if (l != g_ser) { l = g_ser; glog("sub page %d rect %d,%d-%d,%d", i, (int)r.left, (int)r.top, (int)r.right, (int)r.bottom); } }
#endif
{ int k = g_gen & (GEN - 1);
                  if (g_un[k].on) { g_un[k].on = 0; g_pend--; }
                  if (g_un[k].s && SUCCEEDED(rawblt(g_un[k].s, 0, q, &r, 0))) { g_un[k].r = r; g_un[k].on = 1; g_pend++; } }
                e = rawblt(q, &r, g_sf, 0, DDBLT_KEYSRC);
#ifdef XJP_TEST
                { static int n; if (FAILED(e) && n++ < 5) glog("sub blt %x", e); }
#endif
            }
        }
        LeaveCriticalSection(&g_cs);
    }
    IDirectDrawSurface7_Release(q);
}
static int is_primary(void *s)
{
    IDirectDrawSurface7 *q; DDSCAPS2 c; int r = 0;
    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)s, &IID_IDirectDrawSurface7, (void **)&q))) {
        memset(&c, 0, sizeof c); IDirectDrawSurface7_GetCaps(q, &c); r = (c.dwCaps & DDSCAPS_PRIMARYSURFACE) != 0; IDirectDrawSurface7_Release(q);
    }
    return r;
}
#ifdef XJP_TEST
#define BUSY 1
#define SHOW(s, b) do { draw(s, b); test_frame(s); } while (0)
#else
#define BUSY (active() || g_pend)
#define SHOW(s, b) draw(s, b)
#endif
static IDirectDrawSurface7 *backof(void *t, int *n)
{
    DDSCAPS2 c = {0}; IDirectDrawSurface7 *q, *b = 0; DDSURFACEDESC2 d;
    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)t, &IID_IDirectDrawSurface7, (void **)&q))) {
        memset(&d, 0, sizeof d); d.dwSize = sizeof d; IDirectDrawSurface7_GetSurfaceDesc(q, &d); *n = d.dwBackBufferCount ? d.dwBackBufferCount : 1;
        c.dwCaps = DDSCAPS_BACKBUFFER; if (FAILED(IDirectDrawSurface7_GetAttachedSurface(q, &c, &b))) b = 0;
        IDirectDrawSurface7_Release(q);
    }
    return b;
}
#define MK(i) \
static HRESULT WINAPI h_blt##i(void *t, LPRECT a, void *s, LPRECT b, DWORD f, LPDDBLTFX x) { HRESULT r; int m = s && BUSY && is_primary(t); if (m) SHOW(s, b); r = g_blt[i].o(t, a, s, b, f, x); if (m) undo(s, 0); return r; } \
static HRESULT WINAPI h_bf##i(void *t, DWORD x, DWORD y, void *s, LPRECT b, DWORD f) { HRESULT r; int m = s && BUSY && is_primary(t); if (m) SHOW(s, b); r = g_bf[i].o(t, x, y, s, b, f); if (m) undo(s, 0); return r; } \
static HRESULT WINAPI h_flip##i(void *t, void *s, DWORD f) { HRESULT r; int n = 1; IDirectDrawSurface7 *b = BUSY ? backof(t, &n) : 0; if (b) SHOW(b, 0); r = g_flip[i].o(t, s, f); if (b) { undo(b, n); IDirectDrawSurface7_Release(b); } return r; }
MK(0) MK(1) MK(2) MK(3)
static void *H_blt[] = { h_blt0, h_blt1, h_blt2, h_blt3 }, *H_bf[] = { h_bf0, h_bf1, h_bf2, h_bf3 }, *H_flip[] = { h_flip0, h_flip1, h_flip2, h_flip3 };
static void hook_surface(void *s)
{
    void **vt = *(void ***)s; int i;
    for (i = 0; i < 4; i++) { if (g_blt[i].fn == vt[5]) return; if (!g_blt[i].fn) break; }
    if (i == 4) return;
    g_blt[i].fn = vt[5]; g_bf[i].fn = vt[7]; g_flip[i].fn = vt[11];
    MH_CreateHook(vt[5], H_blt[i], (void **)&g_blt[i].o); MH_CreateHook(vt[7], H_bf[i], (void **)&g_bf[i].o); MH_CreateHook(vt[11], H_flip[i], (void **)&g_flip[i].o);
    MH_EnableHook(vt[5]); MH_EnableHook(vt[7]); MH_EnableHook(vt[11]);
    glog("surface vt hooked %d", i);
}
typedef HRESULT(WINAPI *CS_t)(void *, void *, void **, IUnknown *);
static struct { void *fn; CS_t o; } g_csf[4];
#define MC(i) static HRESULT WINAPI h_cs##i(void *t, void *d, void **s, IUnknown *u) { HRESULT r = g_csf[i].o(t, d, s, u); if (SUCCEEDED(r) && s && *s) hook_surface(*s); return r; }
MC(0) MC(1) MC(2) MC(3)
static void *H_cs[] = { h_cs0, h_cs1, h_cs2, h_cs3 };
typedef HRESULT(WINAPI *DDC_t)(GUID *, LPDIRECTDRAW *, IUnknown *);
static DDC_t o_ddc;
static HRESULT WINAPI h_ddc(GUID *g, LPDIRECTDRAW *d, IUnknown *u)
{
    HRESULT r; int i, k; const GUID *I[4]; I[0] = &IID_IDirectDraw; I[1] = &IID_IDirectDraw2; I[2] = &IID_IDirectDraw4; I[3] = &IID_IDirectDraw7;
    if (g_sf) { EnterCriticalSection(&g_cs); IDirectDrawSurface7_Release(g_sf); g_sf = 0; unfree(); LeaveCriticalSection(&g_cs); }
    r = o_ddc(g, d, u);
    if (SUCCEEDED(r)) for (i = 0; i < 4; i++) {
        void *q; if (FAILED(IDirectDraw_QueryInterface(*d, I[i], &q))) continue;
        { void *f = (*(void ***)q)[6]; for (k = 0; k < 4 && g_csf[k].fn && g_csf[k].fn != f; k++) ;
          if (k < 4 && !g_csf[k].fn) { g_csf[k].fn = f; MH_CreateHook(f, H_cs[k], (void **)&g_csf[k].o); MH_EnableHook(f); } }
        IUnknown_Release((IUnknown *)q);
    }
    glog("DirectDrawCreate %x", r);
    return r;
}

void sub_init(void)
{
    InitializeCriticalSection(&g_cs);
    MH_CreateHook((void *)g_addr[S_PLAYFROM], h_pf, (void **)&o_pf);
    MH_CreateHook((void *)g_addr[S_STOPMOVIE], h_st, (void **)&o_st);
    iat_hook(GetModuleHandleA(0), "ddraw.dll", "DirectDrawCreate", h_ddc, (void **)&o_ddc);
}

/* 字幕
 *  1) 会話: ゲームは「文章の言語と音声の言語が違うとき」だけ字幕を入れた状態で始まる。英語版は同じ番号なので、
 *     その判定で呼ばれる SE_GetLanguage にだけ別の番号を答える（t/%d.xml を読むほうの呼び出しには手を触れない）
 *  2) 全画面ムービー: MOV_PlayMovie / StopMovie / FreeMovie の番号を見て、X3_JP\movie.txt の文を時刻に合わせて画面に重ねる
 */
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <d3d9.h>
#include "x3jp.h"
#include "minhook/include/MinHook.h"

typedef struct { int id; DWORD a, b; const WCHAR *t; } Line;
static Line *g_ln; static int g_nl;
static volatile LONG g_mov; static volatile DWORD g_t0;

static void load_lines(void)
{
    DWORD n; uint8_t *b = read_file("movie.txt", &n); WCHAR *w, *p, *q; int k, cap = 0;
    if (!b) return;
    k = MultiByteToWideChar(CP_UTF8, 0, (char *)b, -1, 0, 0);
    w = (WCHAR *)malloc(k * 2 + 2); if (!w) return;
    MultiByteToWideChar(CP_UTF8, 0, (char *)b, -1, w, k); free(b);
    for (p = w; *p == 0xfeff; p++);
    while (*p) {
        WCHAR *f[4]; int i = 1;
        for (q = p; *q && *q != '\n'; q++);
        if (*q) *q++ = 0;
        if (*p != '#') {
            f[0] = p;
            for (; *p && i < 4; p++) if (*p == '\t') { *p = 0; f[i++] = p + 1; }
            if (i == 4) {
                for (p = f[3]; *p; p++) { if (*p == '|') *p = '\n'; if (*p == '\r') *p = 0; }
                if (g_nl == cap) { cap = cap ? cap * 2 : 256; g_ln = (Line *)realloc(g_ln, cap * sizeof *g_ln); if (!g_ln) { g_nl = 0; return; } }
                g_ln[g_nl].id = _wtoi(f[0]); g_ln[g_nl].a = (DWORD)(_wtof(f[1]) * 1000); g_ln[g_nl].b = (DWORD)(_wtof(f[2]) * 1000); g_ln[g_nl++].t = f[3];
            }
        }
        p = q;
    }
    glog("movie.txt %d", g_nl);
}

/* ---- スクリプト命令 ---- */
typedef int(__stdcall *SeFn)(uint8_t *, void *, uint8_t *, int, int, uint8_t *);
static SeFn o_se;
enum { F_LEN = 7, F_SUB = 12 };                      /* SE_StringLen, SE_SubString の番号 */
static int __stdcall h_se(uint8_t *ret, void *a, uint8_t *vm, int fn, int argc, uint8_t *v)
{
    int r, sub = 0, n1; char *t, *cut = 0, keep = 0;
    if (fn == 5 && argc == 0) {                     /* vm+0x20 = 実行中の命令の番号、ret+0x10 = 命令の数、ret+8 = 先頭（16 ビットずつ） */
        uint32_t ip = *(uint32_t *)(vm + 0x20) + 2, n = *(uint32_t *)(ret + 0x10); const uint8_t *c = *(const uint8_t **)(ret + 8);
        if (c && ip + 8 < n) {
            c += ip * 2;                            /* t/%d.xml を読むほうは「ldstk 1; push 10000」、字幕の判定は「push0; push1; callmeth」と続く */
            sub = c[0] + c[1] == 9 && !(c[0] && c[1]) && c[2] + c[3] == 10 && !(c[2] && c[3]);
#ifdef X3JP_TEST        /* 試験用: 字幕を切った状態で始める */
            if (GetEnvironmentVariableA("X3JP_NOSUB", 0, 0)) sub = 0;
#endif
            glog("GetLanguage ip %u: %02x%02x %02x%02x %02x%02x %02x%02x sub %d", ip, c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], sub);
        }
    }
#ifdef X3JP_TEST
    if (argc > 0 && v[0] == 9 && *(uint32_t *)(v + 1)) {
        const char *t = *(char **)(*(uint32_t *)(v + 1) + 8); static char seen[1024];
        if (t && *t && t[strlen(t) - 1] == MARK && (unsigned)fn < 1024 && !seen[fn]) { seen[fn] = 1; glog("MARK fn %d argc %d", fn, argc); }
    }
#endif
    /* 記事の行の終わりの印（MARK）: 長さは 1 少なく答え、切り出すときは元へ戻す（text.c の「行分け」の説明） */
    if ((fn == F_LEN && argc == 1 || fn == F_SUB && (argc == 2 || argc == 3)) && v[0] == 9 && *(uint32_t *)(v + 1)
        && (t = *(char **)(*(uint32_t *)(v + 1) + 8)) != 0 && (n1 = (int)strlen(t)) > 1 && t[n1 - 1] == MARK) {
        n1--; cut = t + n1;
        if (fn == F_LEN) cut--;
        else if (argc == 3 && v[5] == 1 && v[10] == 1 && *(int *)(v + 6) + *(int *)(v + 11) == n1 - 1) ++*(int *)(v + 11);
        keep = *cut; *cut = 0;
    }
    r = o_se(ret, a, vm, fn, argc, v);
    if (cut) *cut = keep;
    if (sub && vm[0x2c] == 1) *(int *)(vm + 0x2d) = 81;
    /* 会話の字幕は 1 行ずつ出る。1 行の時間は「声の長さ / (行の数 - 1)」なので、最後の行は声が終わってから一瞬しか出ない。
     *  行の数を数える SE_ArraySize の答えを、その計算の所だけ 1 増やして、行の数で割らせる */
    if (argc == 1 && vm[0x2c] == 1 && *(int *)(vm + 0x2d) > 1) {
        static const uint8_t pat[] = { 5, 1, 10, 0x4b, 0x33, 0, 0, 5, 1, 10, 0x3f, 0x2a, 2, 0x2c, 6, 19, 5, 2, 0x41 };
        uint32_t ip = *(uint32_t *)(vm + 0x20) + 2, n = *(uint32_t *)(ret + 0x10), i; const uint8_t *c = *(const uint8_t **)(ret + 8);
        if (c && ip + sizeof pat < n) {
            for (c += ip * 2, i = 0; i < sizeof pat && (!pat[i] || c[i * 2] + c[i * 2 + 1] == pat[i]); i++);
            if (i == sizeof pat) { glog("subtitle lines %d", *(int *)(vm + 0x2d)); ++*(int *)(vm + 0x2d); }
        }
    }
    return r;
}
/* ゲームの字幕が出るムービーでは、movie.txt の字幕は出さない（二重になる）。字幕の文は、出す前に必ず行分けに来る */
void sub_wrap(const char *s)
{
    if (!g_mov) return;
    glog("wrap in movie %d: %u ms len %d", (int)g_mov, GetTickCount() - g_t0, (int)strlen(s));
    if ((s[0] & 0x80) && strlen(s) >= 12) g_mov = 0;
}
typedef int(__cdecl *MvFn)(void *, void *, int, int, uint8_t *);
static MvFn o_mv;
static int __cdecl h_mv(void *ret, void *ctx, int fn, int argc, uint8_t *v)
{
    int id = argc > 0 ? *(int *)(v + 1) : 0, r, i;
#ifdef X3JP_TEST        /* 試験用: オープニングの代わりに別のムービーを流す */
    { char e[16]; if (argc > 0 && id == 8030 && GetEnvironmentVariableA("X3JP_MOV", e, 16)) { *(int *)(v + 1) = id = atoi(e); } }
#endif
    if ((fn == 2 || fn == 3) && id == g_mov || fn == 9) g_mov = 0;     /* 9 = 声の一覧の読み直し。Esc で飛ばしてタイトルへ戻るときは止める命令が来ない */
    r = o_mv(ret, ctx, fn, argc, v);
#ifdef X3JP_TEST
    { static int lf = -1, li; if (fn != lf || id != li) { lf = fn; li = id; glog("MOV fn %d argc %d id %d type %d -> r %d [%d]", fn, argc, id, argc > 0 ? v[0] : -1, r, *(int *)((uint8_t *)ctx + 0x2d)); } }
#endif
    if (fn == 1) for (i = 0; i < g_nl; i++) if (g_ln[i].id == id) { g_t0 = GetTickCount(); g_mov = id; break; }
    return r;
}

/* ---- 描画 ---- */
static IDirect3DTexture9 *g_tex; static IDirect3DDevice9 *g_dev; static const WCHAR *g_cur; static int g_tw, g_th, g_sw, g_sh;
static int make_tex(IDirect3DDevice9 *d, const WCHAR *t, int sw, int sh)
{
    BITMAPINFO bi = {0}; uint32_t *px; HDC dc; HBITMAP bm; HFONT f; RECT r; int fh, rad, x, y, i, j; D3DLOCKED_RECT lr; HGDIOBJ ob, of;
    if (g_tex && g_dev == d) IDirect3DTexture9_Release(g_tex);
    g_tex = 0; g_dev = d; g_cur = t; g_sw = sw; g_sh = sh;
    fh = sh / 25; if (fh > sw / 32) fh = sw / 32; if (fh < 14) fh = 14;
    rad = fh / 14; if (rad < 1) rad = 1; if (rad > 4) rad = 4;
    g_tw = sw; g_th = fh * 3 + fh / 2;
    dc = CreateCompatibleDC(0);
    bi.bmiHeader.biSize = 40; bi.bmiHeader.biWidth = g_tw; bi.bmiHeader.biHeight = -g_th; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(dc, &bi, 0, (void **)&px, 0, 0);
    if (!bm) { DeleteDC(dc); return 0; }
    ob = SelectObject(dc, bm);
    f = CreateFontW(-fh, 0, 0, 0, FW_BOLD, 0, 0, 0, SHIFTJIS_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Meiryo"); of = SelectObject(dc, f);
    SetTextColor(dc, 0xffffff); SetBkMode(dc, TRANSPARENT);
    SetRect(&r, 0, 0, g_tw, g_th); DrawTextW(dc, t, -1, &r, DT_CENTER | DT_NOPREFIX | DT_WORDBREAK | DT_CALCRECT);
    i = g_th - (r.bottom - r.top) - rad; if (i < rad) i = rad;
    SetRect(&r, 0, i, g_tw, g_th); DrawTextW(dc, t, -1, &r, DT_CENTER | DT_NOPREFIX | DT_WORDBREAK); GdiFlush();
    if (SUCCEEDED(IDirect3DDevice9_CreateTexture(d, g_tw, g_th, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_tex, 0)) && SUCCEEDED(IDirect3DTexture9_LockRect(g_tex, 0, &lr, 0, 0))) {
        for (y = 0; y < g_th; y++) for (x = 0; x < g_tw; x++) {
            int c = px[y * g_tw + x] & 255, m = c;
            for (j = -rad; j <= rad && m < 255; j++) for (i = -rad; i <= rad; i++) {
                int u = x + i, w = y + j, e;
                if (i * i + j * j > rad * rad + 1 || u < 0 || w < 0 || u >= g_tw || w >= g_th) continue;
                e = px[w * g_tw + u] & 255; if (e > m) m = e;
            }
            i = m ? c * 255 / m : 0;
            ((uint32_t *)((char *)lr.pBits + y * lr.Pitch))[x] = (uint32_t)m << 24 | i * 0x10101;
        }
        IDirect3DTexture9_UnlockRect(g_tex, 0);
    } else if (g_tex) { IDirect3DTexture9_Release(g_tex); g_tex = 0; }
    SelectObject(dc, of); SelectObject(dc, ob); DeleteObject(f); DeleteObject(bm); DeleteDC(dc);
    return g_tex != 0;
}
void sub_draw(IDirect3DDevice9 *d)
{
    int id = g_mov, i; DWORD t; IDirect3DSurface9 *bb = 0; D3DSURFACE_DESC sd; IDirect3DStateBlock9 *sb = 0; const WCHAR *s = 0;
    if (!id) { if (g_tex && g_dev == d) { IDirect3DTexture9_Release(g_tex); g_tex = 0; g_cur = 0; } return; }
    t = GetTickCount() - g_t0;
    for (i = 0; i < g_nl; i++) if (g_ln[i].id == id && t >= g_ln[i].a && t < g_ln[i].b) { s = g_ln[i].t; break; }
    if (!s || FAILED(IDirect3DDevice9_GetBackBuffer(d, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return;
    IDirect3DSurface9_GetDesc(bb, &sd);
    if (s == g_cur && g_tex && g_dev == d && g_sw == (int)sd.Width && g_sh == (int)sd.Height || make_tex(d, s, sd.Width, sd.Height)) {
        if (SUCCEEDED(IDirect3DDevice9_CreateStateBlock(d, D3DSBT_ALL, &sb))) {
            IDirect3DSurface9 *rt = 0, *ds = 0; float y0 = (float)(sd.Height - sd.Height / 40 - g_th) - 0.5f, x1 = g_tw - 0.5f, y1 = y0 + g_th;
            struct { float x, y, z, w; DWORD c; float u, v; } q[4] = { {-0.5f, y0, 0, 1, ~0u, 0, 0}, {x1, y0, 0, 1, ~0u, 1, 0}, {-0.5f, y1, 0, 1, ~0u, 0, 1}, {x1, y1, 0, 1, ~0u, 1, 1} };
            D3DVIEWPORT9 vp = {0}; vp.Width = sd.Width; vp.Height = sd.Height; vp.MaxZ = 1;
            IDirect3DDevice9_GetRenderTarget(d, 0, &rt); IDirect3DDevice9_GetDepthStencilSurface(d, &ds);
            IDirect3DDevice9_SetRenderTarget(d, 0, bb); IDirect3DDevice9_SetDepthStencilSurface(d, 0); IDirect3DDevice9_SetViewport(d, &vp);
            IDirect3DDevice9_SetPixelShader(d, 0); IDirect3DDevice9_SetVertexShader(d, 0); IDirect3DDevice9_SetFVF(d, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
            IDirect3DDevice9_SetTexture(d, 0, (IDirect3DBaseTexture9 *)g_tex);
#define RS(a, b) IDirect3DDevice9_SetRenderState(d, D3DRS_##a, b)
#define TS(n, a, b) IDirect3DDevice9_SetTextureStageState(d, n, D3DTSS_##a, b)
#define SS(a, b) IDirect3DDevice9_SetSamplerState(d, 0, D3DSAMP_##a, b)
            RS(ZENABLE, 0); RS(ZWRITEENABLE, 0); RS(ALPHATESTENABLE, 0); RS(ALPHABLENDENABLE, 1); RS(SRCBLEND, D3DBLEND_SRCALPHA); RS(DESTBLEND, D3DBLEND_INVSRCALPHA); RS(BLENDOP, D3DBLENDOP_ADD);
            RS(SEPARATEALPHABLENDENABLE, 0); RS(CULLMODE, D3DCULL_NONE); RS(FOGENABLE, 0); RS(LIGHTING, 0); RS(STENCILENABLE, 0); RS(SCISSORTESTENABLE, 0); RS(COLORWRITEENABLE, 15); RS(SRGBWRITEENABLE, 0); RS(FILLMODE, D3DFILL_SOLID); RS(CLIPPLANEENABLE, 0);
            TS(0, COLOROP, D3DTOP_SELECTARG1); TS(0, COLORARG1, D3DTA_TEXTURE); TS(0, ALPHAOP, D3DTOP_SELECTARG1); TS(0, ALPHAARG1, D3DTA_TEXTURE); TS(0, TEXCOORDINDEX, 0); TS(0, TEXTURETRANSFORMFLAGS, 0); TS(1, COLOROP, D3DTOP_DISABLE); TS(1, ALPHAOP, D3DTOP_DISABLE);
            SS(MINFILTER, D3DTEXF_POINT); SS(MAGFILTER, D3DTEXF_POINT); SS(MIPFILTER, D3DTEXF_NONE); SS(SRGBTEXTURE, 0);
            if (SUCCEEDED(IDirect3DDevice9_BeginScene(d))) { IDirect3DDevice9_DrawPrimitiveUP(d, D3DPT_TRIANGLESTRIP, 2, q, sizeof q[0]); IDirect3DDevice9_EndScene(d); }
            if (rt) { IDirect3DDevice9_SetRenderTarget(d, 0, rt); IDirect3DSurface9_Release(rt); }
            IDirect3DDevice9_SetDepthStencilSurface(d, ds); if (ds) IDirect3DSurface9_Release(ds);
            IDirect3DStateBlock9_Apply(sb); IDirect3DStateBlock9_Release(sb);
        }
    }
    IDirect3DSurface9_Release(bb);
}

#ifdef X3JP_TEST        /* 試験版は同じフックに、撮影と窓の扱いを足す */
void test_present(IDirect3DDevice9 *), test_pp(D3DPRESENT_PARAMETERS *), test_dev(IDirect3DDevice9 *);
#define T_(x) x
#else
#define T_(x)
#endif
typedef HRESULT(WINAPI *Pr_t)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
typedef HRESULT(WINAPI *Cdv_t)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
typedef IDirect3D9 *(WINAPI *D9_t)(UINT);
static Pr_t o_pr; static Cdv_t o_cdv; static D9_t o_d9;
static HRESULT WINAPI h_pr(IDirect3DDevice9 *t, const RECT *a, const RECT *b, HWND w, const RGNDATA *c) { sub_draw(t); T_(test_present(t);) return o_pr(t, a, b, w, c); }
static HRESULT WINAPI h_cdv(IDirect3D9 *t, UINT a, D3DDEVTYPE ty, HWND f, DWORD fl, D3DPRESENT_PARAMETERS *p, IDirect3DDevice9 **o)
{
    HRESULT r;
    T_(test_pp(p);)
    r = o_cdv(t, a, ty, f, fl, p, o);
    T_(if (SUCCEEDED(r)) test_dev(*o);)
    if (SUCCEEDED(r) && !o_pr) { void *k = (*(void ***)*o)[17]; if (MH_CreateHook(k, h_pr, (void **)&o_pr) == MH_OK) MH_EnableHook(k); }
    return r;
}
static IDirect3D9 *WINAPI h_d9(UINT v)
{
    IDirect3D9 *d = o_d9(v);
    if (d && !o_cdv) { void *k = (*(void ***)d)[16]; if (MH_CreateHook(k, h_cdv, (void **)&o_cdv) == MH_OK) MH_EnableHook(k); }
    return d;
}
int d3d_init(HMODULE exe) { return iat_hook(exe, "d3d9.dll", "Direct3DCreate9", h_d9, (void **)&o_d9); }

int sub_init(HMODULE exe)
{
    load_lines();
    if (g_nl T_(|| 1)) d3d_init(exe);
    return MH_CreateHook((void *)g_addr[S_SEFN], h_se, (void **)&o_se) == MH_OK
        && MH_CreateHook((void *)g_addr[S_MVFN], h_mv, (void **)&o_mv) == MH_OK;
}

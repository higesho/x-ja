/* DirectDraw: 表の面へ写す直前の絵を subs_present に渡す（窓は Blt、全画面は Flip） */
#include "xtjp.h"
#ifdef XTJP_TEST
void test_present(void *s);
#else
#define test_present(s) ((void)0)
#endif
void *g_dd; uint32_t g_ddsz;            /* 面を作った DirectDraw と、その構造体の大きさ */
static void *g_prim;
static HRESULT(WINAPI *o_Blt)(void *, RECT *, void *, RECT *, DWORD, void *);
static HRESULT WINAPI h_Blt(void *t, RECT *d, void *s, RECT *sr, DWORD f, void *fx)
{
    HRESULT r;
    if (t != g_prim || !s) return o_Blt(t, d, s, sr, f, fx);
    subs_present(s); test_present(s);
    r = o_Blt(t, d, s, sr, f, fx);
    subs_restore(s, 0);
    return r;
}
static HRESULT(WINAPI *o_Flip)(void *, void *, DWORD);
static HRESULT WINAPI h_Flip(void *t, void *o, DWORD f)
{
    DWORD caps[4] = {4}; void *b = 0; HRESULT r;
    if (!((HRESULT(WINAPI *)(void *, DWORD *, void **))(*(void ***)t)[12])(t, caps, &b) && b) {
        subs_present(b); test_present(b);
    } else b = 0;
    r = o_Flip(t, o, f);
    if (b) { subs_restore(b, 1); ((ULONG(WINAPI *)(void *))(*(void ***)b)[2])(b); }
    return r;
}
typedef HRESULT(WINAPI *CS_t)(void *, DWORD *, void **, void *);
static CS_t o_CS[4]; static void *a_CS[4]; static int n_CS;
static HRESULT cs(int i, void *dd, DWORD *d, void **out, void *u)
{
    HRESULT r = o_CS[i](dd, d, out, u);
    if (!r && d && (d[26] & 0x200)) {
        void **vt = *(void ***)*out;
        g_prim = *out; g_dd = dd; g_ddsz = d[0]; subs_lost();
        if (!o_Blt) hook((uint32_t)vt[5], h_Blt, (void **)&o_Blt);
        if (!o_Flip) hook((uint32_t)vt[11], h_Flip, (void **)&o_Flip);
        glog("primary %p desc %x caps %08lx", g_prim, g_ddsz, d[26]);
    }
    return r;
}
#define CSF(i) static HRESULT WINAPI h_CS##i(void *a, DWORD *b, void **c, void *d) { return cs(i, a, b, c, d); }
CSF(0) CSF(1) CSF(2) CSF(3)
static void ddhook(void *dd)
{
    static void *f[4] = {h_CS0, h_CS1, h_CS2, h_CS3}; void *a = (*(void ***)dd)[6]; int i;
    for (i = 0; i < n_CS; i++) if (a_CS[i] == a) return;
    if (n_CS < 4) { a_CS[n_CS] = a; if (hook((uint32_t)a, f[n_CS], (void **)&o_CS[n_CS])) n_CS++; }
}
static HRESULT(WINAPI *o_QI)(void *, const GUID *, void **);
static HRESULT WINAPI h_QI(void *t, const GUID *g, void **o)
{
    HRESULT r = o_QI(t, g, o);
    if (!r && (g->Data1 == 0x6C14DB80 || g->Data1 == 0xB3A6F3E0 || g->Data1 == 0x9c59509a || g->Data1 == 0x15e65ec0)) ddhook(*o);
    return r;
}
static HRESULT(WINAPI *o_DDC)(GUID *, void **, void *);
static HRESULT WINAPI h_DDC(GUID *g, void **o, void *u)
{
    HRESULT r = o_DDC(g, o, u);
    if (!r) { ddhook(*o); if (!o_QI) hook((uint32_t)(*(void ***)*o)[0], h_QI, (void **)&o_QI); }
    return r;
}
int dd_init(void) { return iat_hook(GetModuleHandleA(0), "DDRAW.dll", "DirectDrawCreate", h_DDC, (void **)&o_DDC); }

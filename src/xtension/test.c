/* 試験版だけに入る記録・操作の受け口（リリース版には入らない） */
#ifdef XTJP_TEST
#include "xtjp.h"
#include <intrin.h>
#include "minhook/include/MinHook.h"
static FILE *g_log, *g_drawn; static CRITICAL_SECTION g_cs; static int g_csok;
typedef struct { int mx, my, btn; uint8_t dik[256]; int on; } Io;
static Io *g_io;
void glog(const char *fmt, ...)
{
    va_list ap; char p[MAX_PATH];
    if (!g_csok) { InitializeCriticalSection(&g_cs); g_csok = 1; }
    EnterCriticalSection(&g_cs);
    if (!g_log) { _snprintf(p, MAX_PATH, "%sxtjp.log", g_gamedir); g_log = _fsopen(p, "w", 0x40); }
    if (g_log) { va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap); fputc('\n', g_log); fflush(g_log); }
    LeaveCriticalSection(&g_cs);
}
int g_pen;
/* 描いた文字列を初出だけ記録: 文字高 x y 上限 幅 本文(EUC-JP) */
void test_drawn(void *font, const char *s, int x, int y, int maxw, int flags)
{
    static uint32_t seen[65536]; uint32_t h = 2166136261u; const char *p; int k, fh = ((int16_t *)font)[3], w;
    char b[MAX_PATH];
    if (!s || !*s) return;
    for (p = s; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    h = (h ^ fh) * 16777619u; if (!h) h = 1;
    for (k = h & 65535; seen[k]; k = (k + 1) & 65535) if (seen[k] == h) return;
    seen[k] = h;
    { static int nn; int16_t *b16 = 0; if (nn++ < 6) glog("draw fh %d x %d y %d max %d pen %08x flags %x", fh, x, y, maxw, g_pen, flags); }
    if (!g_drawn) { _snprintf(b, MAX_PATH, "%sdrawn.txt", g_gamedir); g_drawn = _fsopen(b, "w", 0x40); if (!g_drawn) return; }
    w = jp_width(font, s);
    fprintf(g_drawn, "%d\t%d\t%d\t%d\t%d\t%s\t", fh, x, y, maxw, w, x + w > maxw ? "OVER" : "");
    for (p = s; *p; p++) if (*p == '\n') fputs("\\n", g_drawn); else if (*p == 0x1b) fputs("^", g_drawn); else fputc(*p, g_drawn);
    fputc('\n', g_drawn); fflush(g_drawn);
}
/* ---- 窓 ---- */
static HWND g_wnd;
/* XTJP_REAL: ふだんの画面で動かす。窓は画面の外に置き、前面には出さず、マウスも動かさず、音も消す */
static int g_real, g_full;   /* XTJP_FULL: 全画面のまま試す（100 秒で必ず終わる） */
static DWORD WINAPI bye(void *x) { Sleep(100000); ExitProcess(0); return 0; }
static HWND g_dlg; static INT_PTR g_dres; static int g_dend;
#define OFFX 20000
static BOOL WINAPI n_SFW(HWND h) { return TRUE; }
static HWND WINAPI n_SAW(HWND h) { return h; }
static HWND WINAPI n_SF(HWND h) { return h; }
static BOOL WINAPI n_SCP(int x, int y) { return TRUE; }
static BOOL(WINAPI *o_SW)(HWND, int);
static BOOL WINAPI h_SW(HWND h, int c) { return o_SW(h, c ? SW_SHOWNOACTIVATE : 0); }
static BOOL(WINAPI *o_SWP)(HWND, HWND, int, int, int, int, UINT);
static BOOL WINAPI h_SWP(HWND h, HWND a, int x, int y, int w, int t, UINT f) { if (h == g_wnd) { x = OFFX; y = 0; } return o_SWP(h, a, x, y, w, t, f | SWP_NOACTIVATE | SWP_NOZORDER); }
static BOOL(WINAPI *o_ED)(HWND, INT_PTR);
static BOOL WINAPI h_ED(HWND h, INT_PTR r) { if (h == g_dlg) { g_dres = r; g_dend = 1; return TRUE; } return o_ED(h, r); }
static DWORD WINAPI mute(void *x)
{
    static const GUID ce = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}}, ie = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}}, sm = {0xBFA971F1, 0x4D5E, 0x40BB, {0x93, 0x5E, 0x96, 0x70, 0x39, 0xBF, 0xBE, 0xE4}};
    void *e = 0, *d = 0, *m = 0, *v = 0; HMODULE o = LoadLibraryA("ole32.dll"); HRESULT r;
    ((HRESULT(WINAPI *)(void *, DWORD))GetProcAddress(o, "CoInitializeEx"))(0, 0);
#define VT(p, i, ...) ((HRESULT(WINAPI *)(void *, __VA_ARGS__))(*(void ***)p)[i])
    r = ((HRESULT(WINAPI *)(const GUID *, void *, DWORD, const GUID *, void **))GetProcAddress(o, "CoCreateInstance"))(&ce, 0, 1, &ie, &e);
    if (!r) r = VT(e, 4, int, int, void **)(e, 0, 0, &d);
    if (!r) r = VT(d, 3, const GUID *, DWORD, void *, void **)(d, &sm, 1, 0, &m);
    if (!r) r = VT(m, 4, const GUID *, DWORD, void **)(m, 0, 0, &v);
    if (!r) r = VT(v, 5, BOOL, void *)(v, TRUE, 0);
    glog("mute %08lx", r); Sleep(INFINITE); return 0;
}
static HWND(WINAPI *o_CW)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static HWND WINAPI h_CW(DWORD ex, LPCSTR c, LPCSTR t, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l)
{
    char b[64]; HWND r;
    sprintf(b, "XTJP TEST %lu", GetCurrentProcessId());
    if (g_real && !g_full && !p) { r = o_CW(ex | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, c, b, st & ~WS_VISIBLE, OFFX, 0, w, h, p, m, i, l); g_wnd = r; o_SW(r, SW_SHOWNOACTIVATE); PostMessageA(r, WM_ACTIVATEAPP, 1, 0); PostMessageA(r, WM_ACTIVATE, 1, 0); PostMessageA(r, WM_SETFOCUS, 0, 0); }
    else r = o_CW(ex, c, p ? t : b, st, x, y, w, h, p, m, i, l);
    glog("CreateWindowEx %s %s %dx%d st=%08lx -> %p", (DWORD)c > 0xffff ? c : "#", t ? t : "", w, h, st, r);
    if (!p) g_wnd = r;
    return r;
}
static INT_PTR(WINAPI *o_DB)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);
static DLGPROC g_dp;
static INT_PTR CALLBACK dlg(HWND h, UINT m, WPARAM w, LPARAM l)
{
    INT_PTR r = g_dp ? g_dp(h, m, w, l) : 0;
    if (m == WM_INITDIALOG) { char b[64]; ui_dialog(h); sprintf(b, "XTJP TEST DLG %lu", GetCurrentProcessId()); SetWindowTextA(h, b); }
    return r;
}
/* XTJP_DLG="106 110 …": その番号のダイアログを画面の外に開いて dlg番号.bmp に写す */
static void dlg_shots(HINSTANCE in, const char *x)
{
    while (*x) {
        int id = strtol(x, (char **)&x, 10); MSG g; RECT r; DWORD t0; HDC d; HBITMAP b; uint32_t *px; BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER)}}; HWND h; char p[MAX_PATH]; FILE *f; BITMAPFILEHEADER bh = {0x4d42};
        HRSRC q = FindResourceA(in, (LPCSTR)id, (LPCSTR)5); DWORD n, *c;
        while (*x == ' ') x++;
        if (!q) continue;
        n = SizeofResource(in, q); c = malloc(n + 4); memcpy(c, LoadResource(in, q), n); c[c[0] >> 16 == 0xffff ? 3 : 0] &= ~WS_VISIBLE; g_dp = 0;
        h = CreateDialogIndirectParamA(in, (void *)c, 0, dlg, 0); if (!h) { glog("dlg %d failed %lu", id, GetLastError()); continue; }
        SetWindowPos(h, 0, OFFX, 2000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW);
        for (t0 = GetTickCount(); GetTickCount() - t0 < 300;) { while (PeekMessageA(&g, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&g); DispatchMessageA(&g); } Sleep(10); }
        GetWindowRect(h, &r); bi.bmiHeader.biWidth = r.right - r.left; bi.bmiHeader.biHeight = r.bottom - r.top; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        d = CreateCompatibleDC(0); b = CreateDIBSection(d, &bi, 0, (void **)&px, 0, 0); SelectObject(d, b); PrintWindow(h, d, 2); GdiFlush();
        sprintf(p, "%sdlg%d.bmp", g_gamedir, id); f = fopen(p, "wb"); n = bi.bmiHeader.biWidth * bi.bmiHeader.biHeight * 4; bh.bfOffBits = 54; bh.bfSize = 54 + n; fwrite(&bh, 14, 1, f); fwrite(&bi.bmiHeader, 40, 1, f); fwrite(px, n, 1, f); fclose(f);
        DeleteDC(d); DeleteObject(b); DestroyWindow(h);
    }
}
static INT_PTR WINAPI h_DB(HINSTANCE i, LPCSTR t, HWND p, DLGPROC f, LPARAM l)
{
    INT_PTR r; glog("DialogBox %d", (int)t); g_dp = f;
    if (g_real && getenv("XTJP_DLG")) { dlg_shots(i, getenv("XTJP_DLG")); ExitProcess(0); }
    if (g_real) {
        HRSRC q = FindResourceA(i, t, (LPCSTR)5); DWORD n = SizeofResource(i, q), *c = malloc(n + 4); MSG g; char *x = getenv("XTJP_CLICK");
        memcpy(c, LoadResource(i, q), n); c[c[0] >> 16 == 0xffff ? 3 : 0] &= ~WS_VISIBLE; g_dend = 0;
        g_dlg = CreateDialogIndirectParamA(i, (void *)c, p, dlg, l);
        if (GetDlgItem(g_dlg, 1109) && !g_full) { SendDlgItemMessageA(g_dlg, 1109, 0xF5, 0, 0); while (x && *x) { SendDlgItemMessageA(g_dlg, strtol(x, &x, 10), 0xF5, 0, 0); if (*x) x++; } }
        PostMessageA(g_dlg, WM_COMMAND, 1, (LPARAM)GetDlgItem(g_dlg, 1));
        while (!g_dend && GetMessageA(&g, 0, 0, 0) > 0) if (!IsDialogMessageA(g_dlg, &g)) { TranslateMessage(&g); DispatchMessageA(&g); }
        DestroyWindow(g_dlg); free(c); glog("DialogBox %d -> %d", (int)t, (int)g_dres); return g_dres;
    }
    r = o_DB(i, t, p, dlg, l); glog("DialogBox %d -> %d", (int)t, (int)r);
    return r;
}
static int(WINAPI *o_MB)(HWND, LPCSTR, LPCSTR, UINT);
static int WINAPI h_MB(HWND h, LPCSTR t, LPCSTR c, UINT f) { glog("MessageBox [%s] %s", c ? c : "", t ? t : ""); return IDOK; }
static HANDLE(WINAPI *o_CF)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static HANDLE WINAPI h_CF(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES q, DWORD c, DWORD f, HANDLE t)
{
    HANDLE h = o_CF(p, a, s, q, c, f, t); if (!strstr(p, ".dat")) glog("open %s %s", p, h == INVALID_HANDLE_VALUE ? "x" : "ok"); return h;
}
static BOOL(WINAPI *o_GCP)(LPPOINT);
static BOOL WINAPI h_GCP(LPPOINT p) { if (g_io && g_io->on) { p->x = g_io->mx; p->y = g_io->my; return TRUE; } return o_GCP(p); }
/* ---- DirectInput ---- */
typedef struct { DWORD ofs, data, time, seq; } Od;
static struct { void *dev; int kind; } g_dev[16]; static int g_ndev;
static int kind(void *d) { int i; for (i = 0; i < g_ndev; i++) if (g_dev[i].dev == d) return g_dev[i].kind; return 0; }
static HRESULT(WINAPI *o_State)(void *, DWORD, void *); static HRESULT(WINAPI *o_Data)(void *, DWORD, void *, DWORD *, DWORD); static HRESULT(WINAPI *o_Acq)(void *);
static HRESULT WINAPI h_State(void *d, DWORD n, void *p)
{
    HRESULT r = o_State(d, n, p); int k = kind(d);
    if (k == 1 && n == 256) { memcpy(p, g_io->dik, 256); return 0; }
    if (k == 2 && n >= 16) {
        static int lx, ly; memset(p, 0, n); ((LONG *)p)[0] = g_io->mx - lx; ((LONG *)p)[1] = g_io->my - ly; lx = g_io->mx; ly = g_io->my;
        ((uint8_t *)p)[12] = g_io->btn & 1 ? 0x80 : 0; ((uint8_t *)p)[13] = g_io->btn & 2 ? 0x80 : 0; return 0;
    }
    return r;
}
static HRESULT WINAPI h_Data(void *d, DWORD sz, void *p, DWORD *n, DWORD fl)
{
    static uint8_t last[256]; static int lx, ly, lb; static DWORD seq; int k = kind(d); DWORD cap = n ? *n : 0, c = 0; int i;
    HRESULT r = o_Data(d, sz, p, n, fl);
    if (!k || !n) return r;
#define PUT(o, v) if (c < cap && p) { Od *e = (Od *)((char *)p + c * sz); e->ofs = (o); e->data = (DWORD)(v); e->time = GetTickCount(); e->seq = ++seq; c++; }
    if (k == 1) for (i = 0; i < 256; i++) { if (last[i] != g_io->dik[i]) { PUT(i, g_io->dik[i]) last[i] = g_io->dik[i]; } }
    if (k == 2) {
        if (g_io->mx != lx) { PUT(0, g_io->mx - lx) lx = g_io->mx; }
        if (g_io->my != ly) { PUT(4, g_io->my - ly) ly = g_io->my; }
        for (i = 0; i < 2; i++) if ((g_io->btn ^ lb) >> i & 1) { PUT(12 + i, g_io->btn >> i & 1 ? 0x80 : 0) }
        lb = g_io->btn;
    }
    *n = c; return 0;
}
static HRESULT WINAPI h_Acq(void *d) { o_Acq(d); return 0; }
static HRESULT(WINAPI *o_CD)(void *, const GUID *, void **, void *);
static HRESULT WINAPI h_CD(void *di, const GUID *g, void **out, void *u)
{
    HRESULT r = o_CD(di, g, out, u); int k = g->Data1 == 0x6F1D2B61 ? 1 : g->Data1 == 0x6F1D2B60 ? 2 : 0;
    glog("DI CreateDevice %08lx kind %d -> %08lx", g->Data1, k, r);
    if (!r && k && g_ndev < 16) {
        void **vt = *(void ***)*out; g_dev[g_ndev].dev = *out; g_dev[g_ndev++].kind = k;
        if (!o_State) { hook((uint32_t)vt[9], h_State, (void **)&o_State); hook((uint32_t)vt[10], h_Data, (void **)&o_Data); hook((uint32_t)vt[7], h_Acq, (void **)&o_Acq); }
    }
    return r;
}
static HRESULT(WINAPI *o_DIC)(HINSTANCE, DWORD, void **, void *);
static HRESULT WINAPI h_DIC(HINSTANCE i, DWORD v, void **o, void *u)
{
    HRESULT r = o_DIC(i, v, o, u); glog("DirectInputCreate %08lx -> %08lx", v, r);
    if (!r && !o_CD) hook((uint32_t)(*(void ***)*o)[3], h_CD, (void **)&o_CD);
    return r;
}
/* ---- DirectDraw: 表の面へ写す直前の絵を保存する ---- */
static int save_surf(void *surf, const char *name)
{
    void **vt = *(void ***)surf; HDC dc, m; HBITMAP b, ob; BITMAPFILEHEADER fh = {0x4D42}; BITMAPINFOHEADER bi = {sizeof bi}; void *bits; char p[MAX_PATH]; FILE *f; DWORD d[32] = {0x7c};
    HRESULT r;
    d[0] = 0x6c; r = ((HRESULT(WINAPI *)(void *, void *))vt[22])(surf, d);
    if (r) { d[0] = 0x7c; r = ((HRESULT(WINAPI *)(void *, void *))vt[22])(surf, d); }
    if (r) { glog("desc %08lx", r); return 0; }
    bi.biHeight = -(LONG)d[2]; bi.biWidth = d[3];
    if ((r = ((HRESULT(WINAPI *)(void *, HDC *))vt[17])(surf, &dc)) != 0) { glog("GetDC %08lx", r); return 0; }
    bi.biPlanes = 1; bi.biBitCount = 32; m = CreateCompatibleDC(NULL); b = CreateDIBSection(m, (BITMAPINFO *)&bi, 0, &bits, NULL, 0); ob = SelectObject(m, b);
    BitBlt(m, 0, 0, bi.biWidth, -bi.biHeight, dc, 0, 0, SRCCOPY); ((HRESULT(WINAPI *)(void *, HDC))vt[26])(surf, dc);
    _snprintf(p, MAX_PATH, "%s%s", g_gamedir, name); f = fopen(p, "wb");
    if (f) { int n = bi.biWidth * -bi.biHeight * 4; fh.bfOffBits = sizeof fh + sizeof bi; fh.bfSize = fh.bfOffBits + n; fwrite(&fh, 1, sizeof fh, f); fwrite(&bi, 1, sizeof bi, f); fwrite(bits, 1, n, f); fclose(f); }
    SelectObject(m, ob); DeleteObject(b); DeleteDC(m); return 1;
}
#define SHOTREQ (((uint8_t *)g_io)[600])
void test_present(void *s)
{
    static int n; if (!n++) glog("first frame");
    if (SHOTREQ) { int ok = save_surf(s, "shot.bmp"); SHOTREQ = 0; if (!ok) glog("shot failed"); }
}
static LONG WINAPI veh(EXCEPTION_POINTERS *e)
{
    static int n; DWORD c = e->ExceptionRecord->ExceptionCode, *s = (DWORD *)e->ContextRecord->Esp; char b[1024]; int i, o = 0;
    if ((c == 0xC0000005 || c == 0xC0000094 || c == 0xC00000FD || c == 0xC0000374) && n++ < 10) {
        for (i = 0; i < 200 && o < 900; i++) if (s[i] > 0x401000 && s[i] < 0x493000) o += sprintf(b + o, " %lx", s[i]);
        glog("EXC %08lx eip=%08lx eax=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx:%s", c, e->ContextRecord->Eip, e->ContextRecord->Eax, e->ContextRecord->Ecx, e->ContextRecord->Edx, e->ContextRecord->Esi, e->ContextRecord->Edi, o ? b : "");
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
void test_init(void)
{
    HMODULE x = GetModuleHandleA(0); char nm[64]; HANDLE m; 
    sprintf(nm, "XTJP_IO_%s", getenv("XTJP_ID") ? getenv("XTJP_ID") : "0");
    m = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 4096, nm);
    g_io = MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, 4096);
    AddVectoredExceptionHandler(1, veh);
    g_real = getenv("XTJP_REAL") != 0; g_full = getenv("XTJP_FULL") != 0; if (g_full) CreateThread(0, 0, bye, 0, 0, 0);
    if (g_real) {
        HMODULE us = GetModuleHandleA("user32.dll"); void *z;
        if (!g_full) {
        hook((uint32_t)GetProcAddress(us, "SetForegroundWindow"), n_SFW, &z); hook((uint32_t)GetProcAddress(us, "SetActiveWindow"), n_SAW, &z);
        hook((uint32_t)GetProcAddress(us, "SetFocus"), n_SF, &z); hook((uint32_t)GetProcAddress(us, "SetCursorPos"), n_SCP, &z);
        hook((uint32_t)GetProcAddress(us, "ShowWindow"), h_SW, (void **)&o_SW); hook((uint32_t)GetProcAddress(us, "SetWindowPos"), h_SWP, (void **)&o_SWP);
        }
        iat_hook(x, "USER32.dll", "EndDialog", h_ED, (void **)&o_ED);
        CreateThread(0, 0, mute, 0, 0, 0); if (g_io) g_io->on = 1;
    }
    iat_hook(x, "USER32.dll", "CreateWindowExA", h_CW, (void **)&o_CW);
    iat_hook(x, "USER32.dll", "DialogBoxParamA", h_DB, (void **)&o_DB);
    iat_hook(x, "USER32.dll", "MessageBoxA", h_MB, (void **)&o_MB);
    iat_hook(x, "USER32.dll", "GetCursorPos", h_GCP, (void **)&o_GCP);
    iat_hook(x, "KERNEL32.dll", "CreateFileA", h_CF, (void **)&o_CF);
    iat_hook(x, "DINPUT.dll", "DirectInputCreateA", h_DIC, (void **)&o_DIC);
    glog("test hooks ready %s", GetCommandLineA());
}
#endif

/* テスト版だけの機能（XJP_TEST）
 *  - 窓の名前を「XBTFJP-TEST <pid>」にする。前面化・実カーソルの操作はしない
 *  - XBTF_JP\cmd.txt の命令を実行する: shot 名前 / key VK [ms] / down VK / up VK / click x y / move x y / wait ms / char c
 *  - DirectDraw の Blt / Flip の直前に描画面を BMP に保存する
 */
#ifdef XJP_TEST
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include "xjp.h"
#include "minhook/include/MinHook.h"

HWND g_hwnd; static char g_title[64]; static volatile LONG g_req; static char g_name[MAX_PATH]; static int g_mx = 320, g_my = 240;
static volatile LONG g_frames; static volatile uint8_t g_down[256];

static int offx(void) { return GetSystemMetrics(SM_XVIRTUALSCREEN) - 3000; }
static BOOL WINAPI h_sw(HWND h, int c) { if (h == g_hwnd && g_hwnd) { glog("ShowWindow %d", c); c = c == SW_HIDE ? SW_HIDE : SW_SHOWNOACTIVATE; } return ShowWindow(h, c); }
static BOOL WINAPI h_swp(HWND h, HWND a, int x, int y, int w, int hh, UINT f) { if (h == g_hwnd && g_hwnd) { x = offx(); y = 0; f |= SWP_NOACTIVATE | SWP_NOZORDER; } return SetWindowPos(h, a, x, y, w, hh, f); }
typedef HWND(WINAPI *CW_t)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static CW_t o_cw;
static HWND WINAPI h_cw(DWORD ex, LPCSTR c, LPCSTR n, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE hi, LPVOID l)
{
    int main = !p && HIWORD(c) && !strcmp(c, "X"); HWND r;
    if (main) { ex |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW; st &= ~(WS_VISIBLE | WS_POPUP); x = offx(); y = 0; }
    r = o_cw(ex, c, main ? g_title : n, st, x, y, w, h, p, m, hi, l);
    glog("CreateWindow %s '%s' %dx%d st=%x -> %p", HIWORD(c) ? c : "#", n ? n : "", w, h, st, r);
    if (main) { g_hwnd = r; ShowWindow(r, SW_SHOWNOACTIVATE); PostMessageA(r, WM_ACTIVATEAPP, 1, 0); PostMessageA(r, WM_ACTIVATE, 1, 0); }
    return r;
}
static BOOL WINAPI h_gcp(LPPOINT p) { p->x = g_mx; p->y = g_my; if (g_hwnd) ClientToScreen(g_hwnd, p); return TRUE; }
static BOOL WINAPI h_scp(int x, int y) { POINT p; p.x = x; p.y = y; if (g_hwnd) { ScreenToClient(g_hwnd, &p); g_mx = p.x; g_my = p.y; } return TRUE; }

/* ---- 撮影 ---- */
static void save(HDC dc, int w, int h)
{
    BITMAPINFO bi = {0}; void *bits; HDC m = CreateCompatibleDC(0); HBITMAP b; BITMAPFILEHEADER fh = {0}; FILE *f;
    bi.bmiHeader.biSize = 40; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    b = CreateDIBSection(m, &bi, 0, &bits, 0, 0); SelectObject(m, b); BitBlt(m, 0, 0, w, h, dc, 0, 0, SRCCOPY); GdiFlush();
    f = fopen(g_name, "wb");
    if (f) { fh.bfType = 0x4d42; fh.bfOffBits = 54; fh.bfSize = 54 + w * h * 4; fwrite(&fh, 14, 1, f); fwrite(&bi, 40, 1, f); fwrite(bits, 4, w * h, f); fclose(f); }
    DeleteDC(m); DeleteObject(b);
}
static void cap7(IDirectDrawSurface7 *s)
{
    DDSURFACEDESC2 d; HDC dc; HRESULT r;
    memset(&d, 0, sizeof d); d.dwSize = sizeof d;
    IDirectDrawSurface7_GetSurfaceDesc(s, &d);
    if (d.dwWidth < 320) return;
    r = IDirectDrawSurface7_GetDC(s, &dc);
    if (FAILED(r)) { glog("GetDC %x", r); return; }
    save(dc, d.dwWidth, d.dwHeight); IDirectDrawSurface7_ReleaseDC(s, dc); g_req = 0;
}
void test_frame(void *s) {
    { static int sl = -1; char e[8]; if (sl < 0) sl = GetEnvironmentVariableA("XJP_SLOW", e, 8) ? atoi(e) : 0; if (sl) Sleep(sl); }
    static DWORD t0; static LONG n0; DWORD t = GetTickCount();
    InterlockedIncrement(&g_frames);
    if (t - t0 > 10000) { if (t0) glog("fps %.1f", (g_frames - n0) * 1000.0 / (t - t0)); t0 = t; n0 = g_frames; }
    if (g_req && s) { IDirectDrawSurface7 *q; if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)s, &IID_IDirectDrawSurface7, (void **)&q))) { cap7(q); IDirectDrawSurface7_Release(q); } }
}
/* ---- 描いた文字の記録（同じ文は 1 回だけ） ---- */
static uint32_t g_seen[1 << 16];
static void rec(const char *tag, const char *s)
{
    static FILE *f; uint32_t h = 2166136261u; const char *p; wchar_t w[4096]; char u[12000]; int k;
    for (p = tag; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    for (p = s; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    if (g_seen[h >> 16] == h) return; g_seen[h >> 16] = h;
    if (!f) { char n[MAX_PATH]; sprintf(n, "%sdrawn.txt", g_dir); f = fopen(n, "ab"); }
    if (!f) return;
    text_w(s, w, 4096); for (k = 0; w[k]; k++) { if (w[k] == '\n') w[k] = L'|'; if (w[k] == 0x1b) w[k] = L'^'; }
    k = WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, 0, 0); if (k) fprintf(f, "%s\t%s\n", tag, u); fflush(f);
}
void test_line(const char *tag, const char *s) { rec(tag, s); }
void test_drawn(const char *s, const void *font, int maxx) { char t[32]; sprintf(t, "draw%d/%d", ((short *)font)[3], maxx); rec(t, s); }

/* ---- DirectInput: 押したことにしたキーだけを返す（実際のキーボード・マウスは使わない） ---- */
#include <dinput.h>
typedef HRESULT(WINAPI *GS_t)(void *, DWORD, void *); typedef HRESULT(WINAPI *GD_t)(void *, DWORD, void *, DWORD *, DWORD); typedef HRESULT(WINAPI *AQ_t)(void *); typedef HRESULT(WINAPI *SCL_t)(void *, HWND, DWORD);
typedef HRESULT(WINAPI *CD_t)(void *, const GUID *, void **, IUnknown *);
typedef HRESULT(WINAPI *DIC_t)(HINSTANCE, DWORD, void **, IUnknown *);
static GS_t o_gs; static GD_t o_gd; static AQ_t o_aq; static SCL_t o_scl; static CD_t o_cd; static DIC_t o_dic; static void *g_kbd;
static struct { uint8_t k, d; } g_q[64]; static volatile LONG g_qh, g_qt;
static int dik(int vk) { int s = MapVirtualKeyA(vk, 0); if ((vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE) s |= 0x80; return s & 255; }
static HRESULT WINAPI h_gs(void *t, DWORD n, void *p)
{
    int i; static int once;
    if (once < 6) { once++; glog("GetDeviceState %p size %d kbd=%d", t, n, t == g_kbd); }
    memset(p, 0, n);
    if (n == 256) for (i = 1; i < 256; i++) if (g_down[i]) ((uint8_t *)p)[dik(i)] = 0x80;
    return 0;
}
static HRESULT WINAPI h_gd(void *t, DWORD cb, void *p, DWORD *n, DWORD f)
{
    DWORD k = 0, m = *n; static DWORD sq; static int once;
    if (once < 6) { once++; glog("GetDeviceData %p cb %d n %d kbd=%d", t, cb, m, t == g_kbd); }
    if (t == g_kbd) while (k < m && g_qh != g_qt) { if (p) { DIDEVICEOBJECTDATA *o = (void *)((char *)p + cb * k); memset(o, 0, cb); o->dwOfs = g_q[g_qh & 63].k; o->dwData = g_q[g_qh & 63].d; o->dwTimeStamp = GetTickCount(); o->dwSequence = ++sq; } k++; g_qh++; }
    *n = k; return 0;
}
static HRESULT WINAPI h_aq(void *t) { o_aq(t); return 0; }
static HRESULT WINAPI h_scl(void *t, HWND h, DWORD f) { return o_scl(t, h, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE); }
static HRESULT WINAPI h_cd(void *t, const GUID *g, void **d, IUnknown *u)
{
    HRESULT r = o_cd(t, g, d, u); glog("DI CreateDevice %08x -> %x", g->Data1, r);
    if (SUCCEEDED(r)) { void **vt = *(void ***)*d; if (g->Data1 == 0x6f1d2b61) g_kbd = *d;
        if (!o_gs) { MH_CreateHook(vt[7], h_aq, (void **)&o_aq); MH_CreateHook(vt[9], h_gs, (void **)&o_gs); MH_CreateHook(vt[10], h_gd, (void **)&o_gd); MH_CreateHook(vt[13], h_scl, (void **)&o_scl); MH_EnableHook(MH_ALL_HOOKS); } }
    return r;
}
static HRESULT WINAPI h_dic(HINSTANCE h, DWORD v, void **d, IUnknown *u)
{
    HRESULT r = o_dic(h, v, d, u); glog("DirectInputCreate %x", r);
    if (SUCCEEDED(r) && !o_cd) { MH_CreateHook((*(void ***)*d)[3], h_cd, (void **)&o_cd); MH_EnableHook(MH_ALL_HOOKS); }
    return r;
}

/* ---- ダイアログ ---- */
static HWND g_dlg;
static BOOL CALLBACK ew(HWND h, LPARAM l)
{ DWORD p; char c[40]; GetWindowThreadProcessId(h, &p); GetClassNameA(h, c, 40); if (p == GetCurrentProcessId() && !strcmp(c, "#32770") && IsWindowVisible(h) && IsWindowEnabled(h) && !g_dlg) g_dlg = h; return TRUE; }
static HWND dlg(void) { g_dlg = 0; EnumWindows(ew, 0); return g_dlg; }
static void dshot(void)
{
    HWND h = dlg(); RECT r; HDC s, m; HBITMAP b; if (!h) { glog("no dialog"); return; }
    GetWindowRect(h, &r); s = GetDC(0); m = CreateCompatibleDC(s); b = CreateCompatibleBitmap(s, r.right - r.left, r.bottom - r.top); SelectObject(m, b);
    PrintWindow(h, m, 2); save(m, r.right - r.left, r.bottom - r.top); DeleteDC(m); DeleteObject(b); ReleaseDC(0, s);
}

/* ---- 命令 ---- */
static void key(int vk, int down)
{
    UINT sc = MapVirtualKeyA(vk, 0); LPARAM lp = 1 | (sc << 16);
    if (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN || vk == VK_PRIOR || vk == VK_NEXT || vk == VK_HOME || vk == VK_END || vk == VK_INSERT || vk == VK_DELETE) lp |= 1 << 24;
    if (!down) lp |= 0xC0000000;
    if (g_down[vk] != down) { g_q[g_qt & 63].k = dik(vk); g_q[g_qt & 63].d = down ? 0x80 : 0; g_qt++; }
    g_down[vk] = down; PostMessageA(g_hwnd, down ? WM_KEYDOWN : WM_KEYUP, vk, lp);
}
static void mouse(UINT m, WPARAM w) { PostMessageA(g_hwnd, m, w, MAKELPARAM(g_mx, g_my)); }
typedef SHORT(WINAPI *GKS_t)(int); static GKS_t o_gks;
static SHORT WINAPI h_gks(int k) { return g_down[k & 255] ? (SHORT)0x8000 : 0; }
static DWORD WINAPI th(LPVOID x)
{
    char p[MAX_PATH], d[MAX_PATH]; sprintf(p, "%scmd.txt", g_dir); sprintf(d, "%scmd.done", g_dir);
    for (;;) {
        FILE *f; char l[512]; Sleep(50);
        if (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES || !(f = fopen(p, "r"))) continue;
        while (fgets(l, sizeof l, f)) {
            char c[32] = "", a[256] = ""; int n = 0; sscanf(l, "%31s %255s %d", c, a, &n);
            if (!strcmp(c, "shot")) { int i; sprintf(g_name, "%scapture\\%s.bmp", g_dir, a); g_req = 1; for (i = 0; i < 100 && g_req; i++) Sleep(50); if (g_req) glog("shot timeout"); }
            else if (!strcmp(c, "dshot")) { sprintf(g_name, "%scapture\\%s.bmp", g_dir, a); dshot(); }
            else if (!strcmp(c, "dclick")) { HWND h = dlg(); if (h) PostMessageA(GetDlgItem(h, atoi(a)), BM_CLICK, 0, 0); else glog("no dialog"); }
            else if (!strcmp(c, "dcheck")) { HWND h = dlg(); if (h) SendMessageA(GetDlgItem(h, atoi(a)), BM_SETCHECK, n, 0); }
            else if (!strcmp(c, "dkey")) { HWND h = dlg(); if (h) { PostMessageA(h, WM_KEYDOWN, strtol(a, 0, 0), 1); PostMessageA(h, WM_KEYUP, strtol(a, 0, 0), 0xC0000001); } }
            else if (!strcmp(c, "key")) { int v = strtol(a, 0, 0); key(v, 1); Sleep(n ? n : 80); key(v, 0); Sleep(80); }
            else if (!strcmp(c, "down")) key(strtol(a, 0, 0), 1);
            else if (!strcmp(c, "up")) key(strtol(a, 0, 0), 0);
            else if (!strcmp(c, "char")) PostMessageA(g_hwnd, WM_CHAR, (uint8_t)a[0], 1);
            else if (!strcmp(c, "move")) { g_mx = atoi(a); g_my = n; mouse(WM_MOUSEMOVE, 0); }
            else if (!strcmp(c, "click")) { g_mx = atoi(a); g_my = n; mouse(WM_MOUSEMOVE, 0); Sleep(120); mouse(WM_LBUTTONDOWN, MK_LBUTTON); Sleep(150); mouse(WM_LBUTTONUP, 0); Sleep(80); }
            else if (!strcmp(c, "wait")) Sleep(atoi(a));
            else if (!strcmp(c, "active")) { PostMessageA(g_hwnd, WM_ACTIVATEAPP, 1, 0); PostMessageA(g_hwnd, WM_ACTIVATE, 1, 0); PostMessageA(g_hwnd, WM_SETFOCUS, 0, 0); }
        }
        fclose(f); DeleteFileA(p); f = fopen(d, "w"); if (f) { fprintf(f, "ok %ld", g_frames); fclose(f); }
    }
}
/* 試験中は音を出さない（このプロセスの音声セッションだけをミュートする）。前面に出てしまったら記録する */
#pragma comment(lib, "ole32.lib")
#include <mmdeviceapi.h>
#include <audiopolicy.h>
static DWORD WINAPI mute(LPVOID x)
{
    static const GUID CE = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } }, IE = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } }, IM = { 0xBFA971F1, 0x4D5E, 0x40BB, { 0x93, 0x5E, 0x96, 0x70, 0x39, 0xBF, 0xBE, 0xE4 } };
    IMMDeviceEnumerator *en; IMMDevice *dv; IAudioSessionManager *sm; ISimpleAudioVolume *v; int fg = 0;
    Sleep(300); CoInitialize(0);
    if (SUCCEEDED(CoCreateInstance(&CE, 0, CLSCTX_ALL, &IE, (void **)&en)) && SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dv)) &&
        SUCCEEDED(IMMDevice_Activate(dv, &IM, CLSCTX_ALL, 0, (void **)&sm)) && SUCCEEDED(IAudioSessionManager_GetSimpleAudioVolume(sm, 0, 0, &v))) glog("mute %x", ISimpleAudioVolume_SetMute(v, 1, 0));
    for (;;) { DWORD p = 0; Sleep(100); GetWindowThreadProcessId(GetForegroundWindow(), &p); if (p == GetCurrentProcessId() && fg++ < 5) glog("!!! 前面に出た"); }
}
/* ダイアログも画面の外に置き、フォーカスを渡さない */
static LRESULT CALLBACK cbt(int c, WPARAM w, LPARAM l)
{
    if (c == HCBT_ACTIVATE) return 1;
    if (c == HCBT_CREATEWND) { CREATESTRUCTA *s = ((CBT_CREATEWNDA *)l)->lpcs; if (!(s->style & WS_CHILD)) { s->x = offx(); s->y = 0; } }
    return CallNextHookEx(0, c, w, l);
}
static LONG WINAPI veh(EXCEPTION_POINTERS *e)
{
    static int n; DWORD c = e->ExceptionRecord->ExceptionCode; uint32_t *sp = (uint32_t *)e->ContextRecord->Esp; int i;
    if ((c == 0xC0000005 || c == 0xC0000094) && n++ < 20) { glog("EXC %x at %08x eax=%08x ecx=%08x edx=%08x", c, e->ContextRecord->Eip, e->ContextRecord->Eax, e->ContextRecord->Ecx, e->ContextRecord->Edx);
        for (i = 0; i < 200; i++) if (!IsBadReadPtr(sp + i, 4) && sp[i] > 0x401000 && sp[i] < 0x4ae000) glog("  sp+%x %08x", i * 4, sp[i]); }
    return EXCEPTION_CONTINUE_SEARCH;
}
void test_init(void)
{
    HMODULE e = GetModuleHandleA(0); char p[MAX_PATH];
    sprintf(g_title, "XBTFJP-TEST %lu", GetCurrentProcessId()); sprintf(p, "%scapture", g_dir); CreateDirectoryA(g_dir, 0); CreateDirectoryA(p, 0);
    glog("test start"); SetWindowsHookExA(WH_CBT, cbt, 0, GetCurrentThreadId()); AddVectoredExceptionHandler(1, veh);
    iat_hook(e, "user32.dll", "CreateWindowExA", h_cw, (void **)&o_cw);
    iat_hook(e, "user32.dll", "GetCursorPos", h_gcp, 0); iat_hook(e, "user32.dll", "SetCursorPos", h_scp, 0);
    iat_hook(e, "user32.dll", "ShowWindow", h_sw, 0); iat_hook(e, "user32.dll", "SetWindowPos", h_swp, 0);
    CloseHandle(CreateThread(0, 0, mute, 0, 0, 0));
    iat_hook(e, "user32.dll", "GetAsyncKeyState", h_gks, (void **)&o_gks); iat_hook(e, "user32.dll", "GetKeyState", h_gks, (void **)&o_gks);
    iat_hook(e, "dinput.dll", "DirectInputCreateA", h_dic, (void **)&o_dic);
    CloseHandle(CreateThread(0, 0, th, 0, 0, 0));
}
#endif

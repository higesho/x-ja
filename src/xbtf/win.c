/* 起動画面・設定画面・確認窓（Windows の部品）の日本語化 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xjp.h"

typedef INT_PTR(WINAPI *DBP_t)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);
typedef int(WINAPI *MB_t)(HWND, LPCSTR, LPCSTR, UINT);
typedef BOOL(WINAPI *SWT_t)(HWND, LPCSTR);
typedef LRESULT(WINAPI *SM_t)(HWND, UINT, WPARAM, LPARAM);
typedef BOOL(WINAPI *TO_t)(HDC, int, int, LPCSTR, int);
static DBP_t o_dbp; static MB_t o_mb; static SWT_t o_swt; static SM_t o_sm; static TO_t o_to;

/* 訳があれば（または独自符号なら）UTF-16 にして返す */
static int conv(const char *s, wchar_t *w, int n)
{
    const char *t; const uint8_t *p; int hit = 0;
    if (!s) return 0;
    if ((t = text_exe(s)) != 0) { text_w(t, w, n); return 1; }
    /* 高い側のバイトが全部独自符号の組になっているときだけ。Windows の返す日本語（CP932 の機器名など）はそのまま通す */
    for (p = (const uint8_t *)s; *p; p++) if (*p >= 0x80) { if (!IS_LEAD(*p) || !IS_TRAIL(p[1])) return 0; hit = 1; p++; }
    if (hit) text_w(s, w, n);
    return hit;
}

static HFONT g_font;
static BOOL CALLBACK each(HWND h, LPARAM lp)
{
    char a[1024]; wchar_t w[2048];
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, 0);
    if (GetWindowTextA(h, a, sizeof a) > 0 && text_exe(a)) { text_w(text_exe(a), w, 2048); SetWindowTextW(h, w); }   /* すでに日本語なら触らない */
#ifdef XJP_TEST
    else if (a[0]) test_line("dlg", a);
#endif
    return TRUE;
}
typedef struct { DLGPROC f; LPARAM lp; } Arg;
static DLGPROC g_stack[16]; static int g_sp;
static INT_PTR CALLBACK dlgproc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    DLGPROC f = (DLGPROC)GetPropA(h, "xjp");
    INT_PTR r;
    if (!f) { if (m != WM_INITDIALOG || !g_sp) return FALSE; f = g_stack[g_sp - 1]; SetPropA(h, "xjp", (HANDLE)f); }
    r = f(h, m, wp, lp);
    if (m == WM_INITDIALOG) {
        if (!g_font) {
            HDC d = GetDC(0); int dpi = GetDeviceCaps(d, LOGPIXELSY); ReleaseDC(0, d);
            g_font = CreateFontW(-MulDiv(8, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, SHIFTJIS_CHARSET, 0, 0, 0, 0, L"MS UI Gothic");
        }
#ifdef XJP_TEST
        SetWindowPos(h, 0, GetSystemMetrics(SM_XVIRTUALSCREEN) - 3000, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
#endif
        each(h, 0); EnumChildWindows(h, each, 0);
    }
    if (m == WM_NCDESTROY) RemovePropA(h, "xjp");
    return r;
}
static INT_PTR WINAPI h_dbp(HINSTANCE hi, LPCSTR t, HWND par, DLGPROC f, LPARAM lp)
{
    INT_PTR r;
    glog("dialog %d", (int)(uintptr_t)t);
    if (g_sp >= 16) return o_dbp(hi, t, par, f, lp);
    g_stack[g_sp++] = f; r = o_dbp(hi, t, par, dlgproc, lp); g_sp--;
    return r;
}
static int WINAPI h_mb(HWND h, LPCSTR t, LPCSTR c, UINT f)
{
    wchar_t a[2048], b[512];
#ifdef XJP_TEST
    test_line("msgbox", t ? t : ""); 
#endif
    if (!conv(t, a, 2048)) { if (!t) return o_mb(h, t, c, f); MultiByteToWideChar(1252, 0, t, -1, a, 2048); }
    if (!conv(c, b, 512)) { b[0] = 0; if (c) MultiByteToWideChar(1252, 0, c, -1, b, 512); }
#ifdef XJP_TEST
    if (!GetEnvironmentVariableA("XJP_BOX", 0, 0)) { glog("msgbox を出さずに OK を返す"); return IDOK; }
#endif
    return MessageBoxW(h, a, b, f);
}
static BOOL WINAPI h_swt(HWND h, LPCSTR t)
{
    wchar_t w[2048];
    if (conv(t, w, 2048)) return SetWindowTextW(h, w);
#ifdef XJP_TEST
    if (t) test_line("settext", t);
#endif
    return o_swt(h, t);
}
/* 一覧に入れる項目 */
static LRESULT WINAPI h_sm(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    wchar_t w[1024];
    if ((m == LB_ADDSTRING || m == LB_INSERTSTRING || m == CB_ADDSTRING || m == CB_INSERTSTRING || m == WM_SETTEXT) && lp) {
        if (conv((LPCSTR)lp, w, 1024)) return SendMessageW(h, m, wp, (LPARAM)w);
#ifdef XJP_TEST
        test_line("list", (LPCSTR)lp);
#endif
    }
    return o_sm(h, m, wp, lp);
}
static BOOL WINAPI h_to(HDC d, int x, int y, LPCSTR s, int n)
{
    char b[1024]; wchar_t w[1024];
    if (n > 0 && n < 1024) { memcpy(b, s, n); b[n] = 0; if (conv(b, w, 1024)) return TextOutW(d, x, y, w, lstrlenW(w)); 
#ifdef XJP_TEST
        test_line("textout", b);
#endif
    }
    return o_to(d, x, y, s, n);
}

void win_init(void)
{
    HMODULE e = GetModuleHandleA(0);
    iat_hook(e, "user32.dll", "DialogBoxParamA", h_dbp, (void **)&o_dbp);
    iat_hook(e, "user32.dll", "MessageBoxA", h_mb, (void **)&o_mb);
    iat_hook(e, "user32.dll", "SetWindowTextA", h_swt, (void **)&o_swt);
    iat_hook(e, "user32.dll", "SendMessageA", h_sm, (void **)&o_sm);
    iat_hook(e, "gdi32.dll", "TextOutA", h_to, (void **)&o_to);
}

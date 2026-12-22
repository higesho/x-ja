/* 設定ダイアログ（Windows の部品）と、画面に出る引用句の日本語化。ui.tsv の「英文<TAB>訳」で引く */
#include "xtjp.h"
typedef struct { char *en; WCHAR *w; char *euc; } Ui;
static Ui *g_u; static int g_un;
static int trim(const char *s) { int n = (int)strlen(s); while (n && (s[n - 1] == ' ' || s[n - 1] == '\n' || s[n - 1] == '\r')) n--; return n; }
static const Ui *find(const char *s)
{
    int n = trim(s), i;
    if (n) for (i = 0; i < g_un; i++) if (!strncmp(g_u[i].en, s, n) && !g_u[i].en[n]) return g_u + i;
    return 0;
}
/* ゲームが描く文。引用句と、その作者名（- で始まる）だけを調べる */
const char *ui_line(const char *s)
{
    const Ui *u;
    if (!s || !g_un || (*s != '-' && strlen(s) < 14) || (*s == '-' && (uint8_t)(s[1] | 32) - 'a' > 25u)) return s;
    return (u = find(s)) ? u->euc : s;
}
static BOOL CALLBACK child(HWND h, LPARAM l)
{
    char c[32], t[512]; const Ui *u;
    GetClassNameA(h, c, 32);
    if (l) SendMessageW(h, WM_SETFONT, l, 0);
    if (_stricmp(c, "Button") && _stricmp(c, "Static")) return TRUE;
    if (GetWindowTextA(h, t, sizeof t) > 0) {
        char *a, *b; for (a = b = t; *a; a++) if (*a != '\r') *b++ = *a; *b = 0;
        if ((u = find(t)) != 0) SetWindowTextW(h, u->w);
    }
    return TRUE;
}
void ui_dialog(HWND h)
{
    static HFONT f; char t[256]; const Ui *u; HFONT old = (HFONT)SendMessageA(h, WM_GETFONT, 0, 0); LOGFONTW lf;
    if (!g_un) return;
    if (!f && old && GetObjectW(old, sizeof lf, &lf)) { lf.lfCharSet = SHIFTJIS_CHARSET; lf.lfQuality = CLEARTYPE_QUALITY; wcscpy(lf.lfFaceName, L"MS UI Gothic"); f = CreateFontIndirectW(&lf); }
    if (GetWindowTextA(h, t, sizeof t) > 0 && (u = find(t)) != 0) SetWindowTextW(h, u->w);
    EnumChildWindows(h, child, (LPARAM)f);
}
/* ダイアログを開く関数を受け、最初の準備が終わったところで文字を差し替える。ダイアログの中から別のものを開くので、手続きは窓ごとに覚える */
static INT_PTR(WINAPI *o_Dlg)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM); static DLGPROC g_new;
static INT_PTR CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    DLGPROC p = (DLGPROC)GetPropA(h, "XTJP"); INT_PTR r;
    if (!p) { p = g_new; SetPropA(h, "XTJP", (HANDLE)p); }
    r = p(h, m, w, l);
    if (m == WM_INITDIALOG) ui_dialog(h);
    if (m == WM_NCDESTROY) RemovePropA(h, "XTJP");
    return r;
}
static INT_PTR WINAPI h_Dlg(HINSTANCE i, LPCSTR t, HWND p, DLGPROC f, LPARAM l) { g_new = f; return o_Dlg(i, t, p, f ? proc : f, l); }
int ui_init(void)
{
    char p[MAX_PATH], *b, *l; int n;
    _snprintf(p, MAX_PATH, "%sui.tsv", g_dir);
    if (!(b = (char *)read_all(p, &n))) return 0;
    g_u = (Ui *)calloc(n / 4 + 1, sizeof(Ui));
    l = b; if (!strncmp(l, "\xEF\xBB\xBF", 3)) l += 3;
    while (*l) {
        char *e = l + strcspn(l, "\r\n"), *nx = e + strspn(e, "\r\n"), *j, *a, *c; int k;
        *e = 0; j = strchr(l, '\t');
        if (*l != '#' && j) {
            for (a = c = l; *a; a++) if (a[0] == '\\' && a[1] == 'n') { *c++ = '\n'; a++; } else *c++ = *a;
            *c = 0; j = strchr(l, '\t'); *j++ = 0;
            l[trim(l)] = 0; g_u[g_un].en = _strdup(l);
            k = MultiByteToWideChar(CP_UTF8, 0, j, -1, 0, 0); g_u[g_un].w = (WCHAR *)malloc(k * 2); MultiByteToWideChar(CP_UTF8, 0, j, -1, g_u[g_un].w, k);
            k = (int)strlen(j) * 2 + 2; g_u[g_un].euc = (char *)malloc(k); u8_to_euc(j, (int)strlen(j), g_u[g_un].euc, k);
            g_un++;
        }
        l = nx;
    }
    free(b); glog("ui.tsv: %d", g_un);
#ifdef XTJP_TEST
    if (getenv("XTJP_EN")) g_un = 0;
#endif
    return iat_hook(GetModuleHandleA(0), "USER32.dll", "DialogBoxParamA", h_Dlg, (void **)&o_Dlg);
}

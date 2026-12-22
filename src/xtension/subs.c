/* 音声だけのせりふの字幕。ゲームは長い音声ファイルの「開始〜終了」を指定して再生するので、
   その時刻で subs.tsv（動画番号<TAB>開始 ms<TAB>終了 ms<TAB>訳）を引き、画面の下に描く */
#include "xtjp.h"
extern void *g_dd; extern uint32_t g_ddsz;
typedef struct { int mov, s, e; WCHAR *t; } Sub;
static Sub *g_s; static int g_n;
static volatile struct { int mov, from, to; DWORD t0; } g_cur = {-1};
static void *g_surf, *g_save; static RECT g_rc; static int g_drawn; static int g_sw, g_sh, g_key = -1;
static HFONT g_font; static int g_fh;
typedef int(__fastcall *Play_t)(void *, void *, int, int, int, int, int, int, int);
typedef int(__fastcall *Stop_t)(void *, void *, int);
static Play_t o_Play; static Stop_t o_Stop;

static int cmp(const void *a, const void *b) { const Sub *x = a, *y = b; return x->mov != y->mov ? (x->mov < y->mov ? -1 : 1) : (x->s > y->s) - (x->s < y->s); }
static int has(int mov) { int i; for (i = 0; i < g_n; i++) if (g_s[i].mov == mov) return 1; return 0; }
/* オープニングを途中で飛ばすと停止は呼ばれず、次の曲が始まる。無線（144）は曲と同時に鳴るので消さない */
static void else_stop(int mov) { if (g_cur.mov >= 0 && g_cur.mov != 144 && !has(mov)) g_cur.mov = -1; }
/* 無線の表にその開始時刻があるか。宙域名などをつなげる部品は表になく、前の字幕を残す */
static int at(int f) { int i; for (i = 0; i < g_n; i++) if (g_s[i].mov == 144 && g_s[i].s >= f - 3 && g_s[i].s <= f + 3) return 1; return 0; }
static int __fastcall h_Play(void *a, void *b, int mov, int m, int s, int ms, int em, int es, int ems)
{
    int r = o_Play(a, b, mov, m, s, ms, em, es, ems);
#ifdef XTJP_TEST
    { static int lm, lf; int f = (m * 60 + s) * 1000 + ms; if (lm != mov || lf != f) glog("play %d from %d to %d", mov, f, (em * 60 + es) * 1000 + ems); lm = mov; lf = f; }
#endif
    else_stop(mov);
    if (has(mov) && (mov != 144 || at((m * 60 + s) * 1000 + ms))) { g_cur.mov = -1; g_cur.from = (m * 60 + s) * 1000 + ms; g_cur.to = (em * 60 + es) * 1000 + ems; g_cur.t0 = GetTickCount(); g_cur.mov = mov; }
    return r;
}
static int __fastcall h_Stop(void *a, void *b, int mov)
{
    if (g_cur.mov == mov) g_cur.mov = -1;
    return o_Stop(a, b, mov);
}
/* 音声の一覧をたどり、その番号がまだ鳴っているかを見る（一覧の場所は再生関数の中の「mov edx, [一覧]」から取る） */
static int playing(int mov)
{
    const uint8_t *f = (const uint8_t *)g_addr[S_PLAYFROM]; void **n; int i;
    for (i = 0; i < 64 && !(f[i] == 0x8b && f[i + 1] == 0x15); i++);
    if (i == 64 || !(n = *(void ***)*(uint32_t *)(f + i + 2))) return 1;
    for (n = (void **)n[0]; n && n[0]; n = (void **)n[0]) if ((int)n[4] == mov) {
#ifdef XTJP_TEST
        static DWORD last; void **o = (void **)n[10], *mp = o ? o[0x118 / 4] : 0; double p = -1;
        if (mp && GetTickCount() - last > 2000) { last = GetTickCount(); ((HRESULT(WINAPI *)(void *, double *))(*(void ***)mp)[9])(mp, &p); glog("pos %d %.2f fl %x", mov, p, (uint32_t)n[12]); }
#endif
        return ((uint32_t)n[12] & 2) != 0;
    }
    return 0;
}
/* 今の字幕。声が終わっても少しの間は残す */
static int now(int *pos)
{
    int i, t, best = -1;
    if (g_cur.mov < 0) return -1;
    t = g_cur.from + (int)(GetTickCount() - g_cur.t0);
    if (t < g_cur.from + 80) return -1;            /* 音声の準備ができるまで、ゲームは毎フレーム再生を頼み直す */
    if (g_cur.mov != 144 && !playing(g_cur.mov)) { glog("voice %d ended at %d", g_cur.mov, t); g_cur.mov = -1; return -1; }
    if (g_cur.mov != 144 && g_cur.to > g_cur.from && t > g_cur.to + 700) { g_cur.mov = -1; return -1; }
    for (i = 0; i < g_n; i++) {
        if (g_s[i].mov != g_cur.mov || g_s[i].s < g_cur.from - 3) continue;
        if (g_s[i].s > t + 3) break;
        if (g_s[i].e + 700 > t) { if (best >= 0 && g_s[i].s > g_cur.from + 3 && g_s[i].mov == 144) break; best = i; }
        if (g_s[i].mov == 144) break;              /* 無線は 1 回の再生が 1 つのせりふ */
    }
    if (best >= 0) *pos = t - g_s[best].s;
    return best;
}
static int no_head(WCHAR c) { return c && wcschr(L"、。，．・：；？！ー…―」』）】〉》’”〜々ぁぃぅぇぉっゃゅょァィゥェォッャュョヵヶ,.!?)]%", c) != 0; }
static int no_tail(WCHAR c) { return c && wcschr(L"「『（【〈《‘“([", c) != 0; }
static int alnum(WCHAR c) { return c > 0x20 && c < 0x7f; }
/* s から幅 w に収まる 1 行の字数 */
static int line_len(HDC dc, const WCHAR *s, int n, int w)
{
    int fit = 0, i; SIZE z;
    GetTextExtentExPointW(dc, s, n, w, &fit, 0, &z);
    if (fit >= n) return n;
    if (fit < 1) return 1;
    for (i = fit; i > fit / 2; i--) if (!no_head(s[i]) && !no_tail(s[i - 1]) && !(alnum(s[i]) && alnum(s[i - 1]))) return i;
    return fit;
}
static int lines(HDC dc, const WCHAR *s, int n, int w, int *at)
{
    int k = 0, p = 0;
    while (p < n && k < 60) { at[k++] = p; p += line_len(dc, s + p, n - p, w); while (p < n && s[p] == ' ') p++; }
    at[k] = n;
    return k;
}
/* 2 行で 1 ページ。文の切れ目で改ページし、時間は字数で割り当てる。frac は 0〜1 */
static int page(HDC dc, const WCHAR *t, int w, double frac, int *a, int *b)
{
    int n = (int)wcslen(t), pg[128][2], k = 0, s = 0, e = 0, at[64], i, c;
    while (s < n && k < 120) {
        int end = s;
        for (e = s; e < n;) {
            while (e < n && !wcschr(L"。！？", t[e])) e++;
            while (e < n && wcschr(L"。！？」』）", t[e])) e++;
            if (lines(dc, t + s, e - s, w, at) > 2) break;
            end = e;
        }
        if (end == s) { lines(dc, t + s, n - s, w, at); end = s + at[2]; if (end <= s) end = n; }
        pg[k][0] = s; pg[k++][1] = end; s = end;
    }
    if (!k) return 0;
    for (i = 0, c = (int)(frac * n); i < k - 1 && pg[i][1] <= c; i++);
    *a = pg[i][0]; *b = pg[i][1];
    return 1;
}
#define REL(p) (((ULONG(WINAPI *)(void *))(*(void ***)(p))[2])(p))
#define BLT(t, r, s, sr, f, x) ((HRESULT(WINAPI *)(void *, RECT *, void *, RECT *, DWORD, void *))(*(void ***)(t))[5])(t, r, s, sr, f, x)
void subs_lost(void) { g_surf = 0; g_save = 0; g_key = -1; g_drawn = 0; }
/* 表示し終えた直後に呼ぶ。黒帯などゲームが毎フレーム描き直さない所に字幕が残らないように、下地を戻す。
   Flip は裏の面が入れ替わるので、保存した下地ではなく黒で消す */
void subs_restore(void *back, int flip)
{
    DWORD fx[25] = {100};
    if (!g_drawn) return;
    if (flip) BLT(back, &g_rc, 0, 0, 0x01000400, fx); else BLT(back, &g_rc, g_save, 0, 0x01000000, 0);
    g_drawn = 0;
}
static void *mksurf(int W, int H)
{
    DWORD d[32] = {0}; void *s = 0; HRESULT q;
    d[0] = g_ddsz; d[1] = 7; d[2] = H; d[3] = W; d[26] = 0x40;
    if ((q = ((HRESULT(WINAPI *)(void *, DWORD *, void **, void *))(*(void ***)g_dd)[6])(g_dd, d, &s, 0)) != 0) { glog("sub surface %08lx", q); return 0; }
    return s;
}
static void render(const Sub *q, int a, int b, int W, int H)
{
    BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER)}}; uint32_t *p; HDC m = CreateCompatibleDC(0), dc; HBITMAP bm; HGDIOBJ of, ob; void **vt; int x, y, k, i, at[64], lh = g_fh * 5 / 4; uint8_t *c;
    bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(m, &bi, 0, (void **)&p, 0, 0); ob = SelectObject(m, bm); of = SelectObject(m, g_font);
    SetTextColor(m, 0xffffff); SetBkMode(m, TRANSPARENT);
    k = lines(m, q->t + a, b - a, W - 8, at); if (k > 2) k = 2;
    for (i = 0; i < k; i++) {
        int l = at[i + 1] - at[i]; SIZE z; while (l > 0 && q->t[a + at[i] + l - 1] == ' ') l--;
        GetTextExtentPoint32W(m, q->t + a + at[i], l, &z);
        TextOutW(m, (W - z.cx) / 2, 3 + (2 - k) * lh + i * lh, q->t + a + at[i], l);
    }
    GdiFlush();
    /* 真っ黒＝透明。字のまわり 2 ドットだけ、ほぼ黒で縁を取る */
    c = (uint8_t *)calloc(W * H, 1);
    for (y = 2; y < H - 2; y++) for (x = 2; x < W - 2; x++) if ((p[y * W + x] & 0xff) > 40) { int dx, dy; for (dy = -2; dy <= 2; dy++) for (dx = -2; dx <= 2; dx++) if (dx * dx + dy * dy < 7) c[(y + dy) * W + x + dx] = 1; }
    for (i = 0; i < W * H; i++) { uint32_t v = p[i] & 0xff; p[i] = c[i] ? (v < 9 ? 0x080808 : v * 0x010101) : 0; }
    free(c);
    vt = *(void ***)g_surf;
    if (!((HRESULT(WINAPI *)(void *, HDC *))vt[17])(g_surf, &dc)) { BitBlt(dc, 0, 0, W, H, m, 0, 0, SRCCOPY); ((HRESULT(WINAPI *)(void *, HDC))vt[26])(g_surf, dc); }
    SelectObject(m, of); SelectObject(m, ob); DeleteObject(bm); DeleteDC(m);
}
static int size_of(void *s, int *w, int *h)
{
    DWORD d[32] = {0}; HRESULT(WINAPI *f)(void *, void *) = (*(void ***)s)[22];
    d[0] = g_ddsz;
    if (f(s, d)) { d[0] = g_ddsz == 0x6c ? 0x7c : 0x6c; if (f(s, d)) return 0; }
    *h = d[2]; *w = d[3]; return *w >= 320 && *h >= 200;
}
void subs_present(void *back)
{
    int i, pos, w, h, W, H, a, b, key; double fr; HDC m; HGDIOBJ of; RECT r; HRESULT q;
    if (!g_n || (i = now(&pos)) < 0 || !size_of(back, &w, &h)) return;
    if (g_fh != (h / 28 < 14 ? 14 : h / 28)) {
        if (g_font) DeleteObject(g_font);
        g_fh = h / 28 < 14 ? 14 : h / 28; g_key = -1;
        g_font = CreateFontW(-g_fh, 0, 0, 0, FW_BOLD, 0, 0, 0, SHIFTJIS_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"XTJP Sub");
    }
    W = w * 7 / 8 & ~3; H = g_fh * 5 / 2 + 8;
    if (g_surf && (g_sw != W || g_sh != H)) { REL(g_surf); REL(g_save); g_surf = g_save = 0; }
    if (!g_surf) {
        DWORD ck[2] = {0, 0};
        if (!(g_surf = mksurf(W, H))) return;
        if (!(g_save = mksurf(W, H))) { REL(g_surf); g_surf = 0; return; }
        ((HRESULT(WINAPI *)(void *, DWORD, DWORD *))(*(void ***)g_surf)[29])(g_surf, 8, ck);
        g_sw = W; g_sh = H; g_key = -1;
    }
    fr = g_s[i].e > g_s[i].s ? (double)pos / (g_s[i].e - g_s[i].s) : 0; if (fr > .999) fr = .999;
    m = CreateCompatibleDC(0); of = SelectObject(m, g_font); a = page(m, g_s[i].t, W - 8, fr, &a, &b) ? a : -1; SelectObject(m, of); DeleteDC(m);
    if (a < 0) return;
    key = i << 12 | a;
    if (key != g_key) { render(g_s + i, a, b, W, H); g_key = key; glog("sub %d %d %d", g_s[i].mov, g_s[i].s, a); }
    r.left = (w - W) / 2; r.right = r.left + W; r.bottom = h - h / 64; r.top = r.bottom - H;
    q = BLT(g_save, 0, back, &r, 0x01000000, 0);
    if (!q) q = BLT(back, &r, g_surf, 0, 0x01008000, 0);
    if (!q) { g_rc = r; g_drawn = 1; }
    else if (q == (HRESULT)0x887601C2) { REL(g_surf); REL(g_save); subs_lost(); }
    else glog("sub blt %08lx", q);
}
int subs_init(void)
{
    char p[MAX_PATH], *b, *l; int n;
    if (!g_addr[S_PLAYFROM]) return 0;
    _snprintf(p, MAX_PATH, "%sfont.ttf", g_dir); AddFontResourceExA(p, FR_PRIVATE, 0);
    _snprintf(p, MAX_PATH, "%ssubs.tsv", g_dir);
    b = (char *)read_all(p, &n);
    if (!b) return 0;
    g_s = (Sub *)malloc((n / 8 + 1) * sizeof(Sub));
    l = b; if (!strncmp(l, "\xEF\xBB\xBF", 3)) l += 3;
    while (*l) {
        char *e = l + strcspn(l, "\r\n"), *nx = e + strspn(e, "\r\n"); int m, s, t, k = 0;
        *e = 0;
        if (*l != '#' && sscanf(l, "%d\t%d\t%d%n", &m, &s, &t, &k) >= 3 && l[k] == '\t' && l[k + 1]) {
            int c = MultiByteToWideChar(CP_UTF8, 0, l + k + 1, -1, 0, 0);
            g_s[g_n].mov = m; g_s[g_n].s = s; g_s[g_n].e = t; g_s[g_n].t = (WCHAR *)malloc(c * 2);
            MultiByteToWideChar(CP_UTF8, 0, l + k + 1, -1, g_s[g_n++].t, c);
        }
        l = nx;
    }
    free(b);
    qsort(g_s, g_n, sizeof(Sub), cmp);
    glog("subs.tsv: %d", g_n);
#ifdef XTJP_TEST
    if (getenv("XTJP_EN")) g_n = 0;
#endif
    dd_init();
    if (g_addr[S_STOPMOV]) hook(g_addr[S_STOPMOV], h_Stop, (void **)&o_Stop);
    return hook(g_addr[S_PLAYFROM], h_Play, (void **)&o_Play);
}

/* X-Tension日本語化 DLL（winmm.dll の代理）
 *  ゲームのファイルは書き換えない。DLL を消せば英語に戻る。 */
#define XTJP_SIGS_TABLE
#include "xtjp.h"
#include "minhook/include/MinHook.h"
void proxy_init(void);
char g_dir[MAX_PATH], g_gamedir[MAX_PATH];
uint32_t g_addr[S_COUNT];
static uint32_t g_text_lo, g_text_hi;

uint8_t *read_all(const char *path, int *n)
{
    FILE *f = fopen(path, "rb"); long sz; uint8_t *b;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    b = (uint8_t *)malloc(sz + 2); sz = (long)fread(b, 1, sz, f); b[sz] = 0; b[sz + 1] = 0; fclose(f);
    if (n) *n = sz;
    return b;
}
int iat_hook(HMODULE mod, const char *dll, const char *fn, void *nf, void **old)
{
    uint8_t *b = (uint8_t *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; d->Name; d++) {
        IMAGE_THUNK_DATA *ot, *t; DWORD pr;
        if (_stricmp((char *)(b + d->Name), dll) || !d->OriginalFirstThunk) continue;
        ot = (IMAGE_THUNK_DATA *)(b + d->OriginalFirstThunk); t = (IMAGE_THUNK_DATA *)(b + d->FirstThunk);
        for (; ot->u1.AddressOfData; ot++, t++) {
            if (IMAGE_SNAP_BY_ORDINAL(ot->u1.Ordinal)) continue;
            if (strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + ot->u1.AddressOfData))->Name, fn)) continue;
            VirtualProtect(t, 4, PAGE_READWRITE, &pr);
            if (old) *old = (void *)t->u1.Function;
            t->u1.Function = (DWORD)nf;
            VirtualProtect(t, 4, pr, &pr);
            return 1;
        }
    }
    return 0;
}
int hook(uint32_t a, void *nf, void **old)
{
    return MH_CreateHook((void *)a, nf, old) == MH_OK && MH_EnableHook((void *)a) == MH_OK;
}
/* "8b 54 ?? ..." を .text から探す。一致がちょうど 1 か所なら種類に応じた位置、なければ 0 */
static uint32_t sig_find(const Sig *g)
{
    uint8_t b[160], m[160]; int n = 0, hits = 0, k = -1, i; const char *p = g->pat; uint32_t a, hit = 0, r;
    while (*p && n < 160) {
        if (*p == ' ') { p++; continue; }
        if (p[0] == '?') { b[n] = 0; m[n++] = 0; p += 2; continue; }
        { char h[3]; h[0] = p[0]; h[1] = p[1]; h[2] = 0; b[n] = (uint8_t)strtoul(h, 0, 16); m[n++] = 1; p += 2; }
    }
    for (i = 0; i < n; i++) if (m[i]) { k = i; break; }
    if (k < 0) return 0;
    for (a = g_text_lo; a + n <= g_text_hi; a++) {
        const uint8_t *c = (const uint8_t *)a;
        if (c[k] != b[k]) continue;
        for (i = 0; i < n; i++) if (m[i] && c[i] != b[i]) break;
        if (i < n) continue;
        if (++hits > 1) break;
        hit = a;
    }
    if (hits != 1) { glog("sig %s: %d hits", g->name, hits); return 0; }
    r = hit + g->off;
    if (g->kind == 1) return *(uint32_t *)r;
    if (g->kind == 2) {
        if (*(uint8_t *)r != 0xe8) return 0;
        r = r + 5 + *(int32_t *)(r + 1);
        return (r >= g_text_lo && r < g_text_hi) ? r : 0;
    }
    return r;
}
static int resolve(void)
{
    HMODULE exe = GetModuleHandleA(0);
    IMAGE_NT_HEADERS *h = (IMAGE_NT_HEADERS *)((char *)exe + ((IMAGE_DOS_HEADER *)exe)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(h);
    int i, ok = 1;
    for (i = 0; i < h->FileHeader.NumberOfSections; i++)
        if (!strncmp((char *)sec[i].Name, ".text", 8)) { g_text_lo = (uint32_t)exe + sec[i].VirtualAddress; g_text_hi = g_text_lo + sec[i].Misc.VirtualSize; }
    if (!g_text_lo) return 0;
    for (i = 0; i < S_COUNT; i++) {
        g_addr[i] = sig_find(&g_sigs[i]);
        glog("sig %-10s %08x", g_sigs[i].name, g_addr[i]);
        if (!g_addr[i] && i < S_PLAYFROM) ok = 0;   /* 字幕用の位置は、なくても本文の日本語化は続ける */
    }
    return ok;
}
static void init(void)
{
    char *p;
    GetModuleFileNameA(GetModuleHandleA(0), g_gamedir, MAX_PATH);
    p = strrchr(g_gamedir, '\\'); if (p) p[1] = 0;
    _snprintf(g_dir, MAX_PATH, "%sX-Tension_JP\\", g_gamedir);
    glog("xtjp test start");
    if (!resolve()) { glog("not X-Tension, patch disabled"); return; }
    MH_Initialize();
    if (!font_init() || !text_init()) glog("data files missing, patch disabled");
    title_init();
    ui_init();
    subs_init();
#ifdef XTJP_TEST
    test_init();
#endif
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID x)
{
    if (r == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); proxy_init(); init(); }
    return TRUE;
}

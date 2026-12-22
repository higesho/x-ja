/* 本文（T/44001.txt など）を読んだ直後に、番号ごとの訳を差し込んだ中身へ取り替える。文字コードは EUC-JP */
#include "xtjp.h"
typedef struct { int file, id, off; } Ent;
static Ent *g_ent; static int g_n;
static char *g_pool;
typedef uint8_t *(__fastcall *LoadFile_t)(const char *, uint32_t);
typedef uint8_t *(__fastcall *Alloc_t)(uint32_t, uint32_t);
static LoadFile_t o_LoadFile;

int u8_to_euc(const char *u, int n, char *out, int cap)
{
    WCHAR *w = (WCHAR *)malloc((n + 1) * 2); int m = MultiByteToWideChar(CP_UTF8, 0, u, n, w, n + 1), i, o = 0;
    for (i = 0; i < m && o + 3 < cap; i++) {
        WCHAR c = w[i]; char b[4]; int k; BOOL bad = FALSE;
        if (c < 0x80) { out[o++] = (char)c; continue; }
        if (c == 0x2014) c = 0x2015;      /* — */
        if (c == 0xFF5E) c = 0x301C;      /* ～ */
        k = WideCharToMultiByte(20932, 0, &c, 1, b, 4, "?", &bad);
        if (c == 0x301C) { b[0] = (char)0xA1; b[1] = (char)0xC1; k = 2; bad = 0; }
        if (c == 0xFF0D || c == 0x2212) { b[0] = (char)0xA1; b[1] = (char)0xDD; k = 2; bad = 0; }
        if (k == 2 && !bad) { out[o++] = b[0]; out[o++] = b[1]; }
        else { glog("no EUC code: U+%04X", c); out[o++] = (char)0xA2; out[o++] = (char)0xAE; }
    }
    out[o] = 0; free(w);
    return o;
}
static int cmp(const void *a, const void *b)
{
    const Ent *x = a, *y = b;
    return x->file != y->file ? (x->file < y->file ? -1 : 1) : (x->id > y->id) - (x->id < y->id);
}
static const char *find(int file, int id)
{
    Ent k, *e; k.file = file; k.id = id;
    e = bsearch(&k, g_ent, g_n, sizeof(Ent), cmp);
    return e ? g_pool + e->off : 0;
}
/* 番号 "本文" の並びを写しながら、訳のある番号の本文だけ取り替える（区切りの規則はゲームと同じ） */
static uint8_t *rebuild(int file, const uint8_t *s, int n, int *outn)
{
    int cap = n * 2 + 0x20000, o = 0, i = 0, hit = 0;
    uint8_t *d = (uint8_t *)malloc(cap);
    while (i < n) {
        int j = i, id = 0, q;
        const char *t;
        while (j < n && (s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n')) j++;
        q = j;
        while (q < n && s[q] >= '0' && s[q] <= '9') id = id * 10 + s[q++] - '0';
        if (q > j) while (q < n && s[q] != '"' && s[q] != '\n') q++;
        if (q > j && q < n && s[q] == '"' && (t = find(file, id)) != 0) {
            int e = q + 1, l = (int)strlen(t);
            while (e < n && s[e] != '"' && s[e] != '\n') e++;
            if (o + (q - i) + l + 8 > cap) break;
            memcpy(d + o, s + i, q - i + 1); o += q - i + 1;
            memcpy(d + o, t, l); o += l;
            d[o++] = '"'; hit++;
            i = e < n && s[e] == '"' ? e + 1 : e;
        }
        while (i < n && s[i] != '\n' && o < cap) d[o++] = s[i++];
        if (i < n) d[o++] = s[i++];
    }
    glog("text %d: %d -> %d bytes, %d replaced", file, n, o, hit);
    *outn = o;
    return d;
}
/* スクリプト（L/001.obj）の文字列。末尾の STRG 部分に「隣り合う 2 バイトの和の反転」で入っている。
   元の長さを超えない訳だけ、その場で差し替えて暗号化し直す（script.tsv: 英文<TAB>訳） */
static int unesc(char *s) { char *o = s, *p = s; for (; *p; p++) if (*p == '\\' && p[1] == 'n') { *o++ = '\n'; p++; } else if (*p == '\\' && p[1] == '0' && p[2] == '3' && p[3] == '3') { *o++ = 27; p += 3; } else *o++ = *p; *o = 0; return (int)(o - s); }
static void script_patch(uint8_t *b, int n)
{
    char p[MAX_PATH], *t, *l; uint8_t *s, *d; int i, m, k, hit = 0;
    for (i = n - 5; i > 0 && memcmp(b + i, "STRG", 4); i--);
    if (i <= 0) return;
    _snprintf(p, MAX_PATH, "%sscript.tsv", g_dir);
    if (!(t = (char *)read_all(p, 0))) return;
    s = b + i + 4; m = n - i - 5; d = (uint8_t *)malloc(m + 1);
    for (k = 0; k < m; k++) d[k] = (uint8_t)~(s[k + 1] + s[k]);
    d[m] = 0;
    if (memcmp(d, "SetMasterVolume", 16)) glog("script strings: unknown layout");
    else for (l = t; *l;) {
        char *e = l + strcspn(l, "\r\n"), *nx = e + strspn(e, "\r\n"), *j, buf[4096]; int a, c, q;
        *e = 0; j = strchr(l, '\t');
        if (*l == '@') { }
        else if (*l != '#' && j && j - l < 2000) {
            *j++ = 0; a = unesc(l); unesc(j); c = u8_to_euc(j, (int)strlen(j), buf, sizeof buf);
            for (q = 0; q < m; q += (int)strlen((char *)d + q) + 1) if (!strcmp((char *)d + q, l)) break;
            if (q < m && c <= a) { memset(d + q, 0, a); memcpy(d + q, buf, c); hit++; q += a; } else glog("script string: %s (%d > %d)", q < m ? "too long" : "not found", c, a);
            (void)a;
        }
        l = nx;
    }
    for (k = 0; k < m; k++) s[k + 1] = (uint8_t)(~d[k] - s[k]);
    glog("script: %d strings", hit);
    free(d); free(t);
}
static uint8_t *__fastcall h_LoadFile(const char *path, uint32_t fl)
{
    uint8_t *r = o_LoadFile(path, fl), *d, *g;
    int file = 0, n, k = 0;
#ifdef XTJP_TEST
    if (path && (!r || _strnicmp(path, "TEX", 3))) glog("load %s -> %p", path, r);
#endif
    if (!r && (d = title_file(path, &n)) != 0) {       /* 3D の大見出しの字 */
        if ((g = ((Alloc_t)g_addr[S_ALLOC])(n + 1, fl)) != 0) { memcpy(g, d, n); g[n] = 0; *(int *)g_addr[S_FILESIZE] = n; *(int *)g_addr[S_ALLOCSIZE] = n + 1; }
        return g;
    }
    if (r && path && _strnicmp(path, "L", 1) == 0 && !_stricmp(path + 1 + strspn(path + 1, "/\\"), "001.obj")) {
        script_patch(r, *(int *)g_addr[S_FILESIZE]);
        return r;
    }
    if (!r || !path || (path[0] != 'T' && path[0] != 't') || sscanf(path + 1, "%*[/\\]%d%n", &file, &k) < 1 || !k || _stricmp(path + 1 + k, ".txt")) return r;
    d = rebuild(file, r, *(int *)g_addr[S_FILESIZE], &n);
    g = ((Alloc_t)g_addr[S_ALLOC])(n + 1, fl);
    if (g) {
        memcpy(g, d, n); g[n] = 0;
        *(int *)g_addr[S_FILESIZE] = n; *(int *)g_addr[S_ALLOCSIZE] = n + 1;
        r = g;
    }
    free(d);
    return r;
}
static void menu_init(void)
{
    char p[MAX_PATH], *t, *l, buf[256];
    _snprintf(p, MAX_PATH, "%sscript.tsv", g_dir);
    if (!(t = (char *)read_all(p, 0))) return;
    for (l = t; *l;) {
        char *e = l + strcspn(l, "\r\n"), *nx = e + strspn(e, "\r\n"), *j = strchr(l, '\t');
        if (*l == '@' && j && j < e && e - j < 80) { u8_to_euc(j + 1, (int)(e - j - 1), buf, sizeof buf); title_menu(atoi(l + 1), buf); }
        l = nx;
    }
    free(t);
}
int text_init(void)
{
    char p[MAX_PATH], *b, *l; int n, o = 0, cap;
    _snprintf(p, MAX_PATH, "%stext.tsv", g_dir);
    b = (char *)read_all(p, &n);
    if (!b) return 0;
    cap = n * 2 + 16; g_pool = (char *)malloc(cap); g_ent = (Ent *)malloc((n / 4 + 1) * sizeof(Ent));
    l = b;
    if (!strncmp(l, "\xEF\xBB\xBF", 3)) l += 3;
    while (*l) {
        char *e = l + strcspn(l, "\r\n"), *nx = e + strspn(e, "\r\n"), *t; int file, id, k = 0;
        *e = 0;
        if (*l != '#' && sscanf(l, "%d\t%d%n", &file, &id, &k) >= 2 && l[k] == '\t') {
            t = l + k + 1;
            g_ent[g_n].file = file; g_ent[g_n].id = id; g_ent[g_n++].off = o;
            o += u8_to_euc(t, (int)(e - t), g_pool + o, cap - o) + 1;
        }
        l = nx;
    }
    free(b);
    qsort(g_ent, g_n, sizeof(Ent), cmp);
    menu_init();
    glog("text.tsv: %d entries", g_n);
#ifdef XTJP_TEST
    if (getenv("XTJP_EN")) g_n = 0;
#endif
    return hook(g_addr[S_LOADFILE], h_LoadFile, (void **)&o_LoadFile);
}

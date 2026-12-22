/* 訳文: XBTF_JP\text.txt を読み、テキスト表（T/<頁>.txt）を読み込み時にメモリ上で差し替える
 *  text.txt は UTF-8。1 行 1 件: 「頁:番号<TAB>訳」、exe 内の文は「#英文のハッシュ<TAB>訳」
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xjp.h"
#include "minhook/include/MinHook.h"

typedef struct { uint32_t page, id; const char *s; } Ent;   /* page 0 = exe 内の文（id = ハッシュ） */
static Ent *g_ent; static int g_n;
extern uint16_t g_map[64 * 64];
static uint16_t *g_rev;   /* UTF-16 -> 独自符号 */

static uint32_t fnv(const char *s) { uint32_t h = 2166136261u; while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return h; }
static int cmp(const void *a, const void *b)
{
    const Ent *x = a, *y = b;
    if (x->page != y->page) return x->page < y->page ? -1 : 1;
    return x->id < y->id ? -1 : x->id > y->id;
}
static const char *find(uint32_t page, uint32_t id)
{
    Ent k, *e; k.page = page; k.id = id;
    e = bsearch(&k, g_ent, g_n, sizeof(Ent), cmp);
    return e ? e->s : 0;
}
const char *text_page(int page, uint32_t id) { return find(page, id); }
/* その頁で、番号が *id 以上のいちばん小さい項目（*id に番号を返す） */
const char *text_from(int page, uint32_t *id)
{
    int a = 0, b = g_n;
    while (a < b) { int m = (a + b) / 2; if (g_ent[m].page < (uint32_t)page || (g_ent[m].page == (uint32_t)page && g_ent[m].id < *id)) a = m + 1; else b = m; }
    if (a >= g_n || g_ent[a].page != (uint32_t)page) return 0;
    *id = g_ent[a].id; return g_ent[a].s;
}

/* 英語版のセーブには、画面に出す文（品物・船・施設の名前など）が英語のまま記録されている。
 * 表を差し替えるときに元の英文と訳の組を覚えておき、描くときに英文が来たら訳に替える */
#define DN 8192
static struct { uint32_t h; const char *s; } g_dyn[DN]; static int g_dn;
static const char *dyn_find(uint32_t h) { uint32_t i = h & (DN - 1); while (g_dyn[i].s) { if (g_dyn[i].h == h) return g_dyn[i].s; i = (i + 1) & (DN - 1); } return 0; }
static void dyn_add(const char *q, const char *e, const char *ja)
{
    static char b[4096]; int k = 0, in = 0, al = 0; uint32_t h, i;
    for (; q < e && k < 4090; q++) {                /* ゲームの読み取りと同じ: 引用符の中だけ、( ) は飛ばす */
        if (*q == '"') { in = !in; continue; }
        if (!in) continue;
        if (*q == '\\' && q + 1 < e) { q++; b[k++] = *q == 'n' ? '\n' : *q; continue; }
        if (*q == '(') { while (q < e && *q != ')') q++; continue; }
        if (*q == '%') return;
        if ((*q | 32) >= 'a' && (*q | 32) <= 'z') al++;
        b[k++] = *q;
    }
    while (k && (b[k - 1] == ' ' || b[k - 1] == '\r' || b[k - 1] == '\n')) k--;
    b[k] = 0; if (k < 3 || k > 1000 || al < 3 || g_dn > DN * 3 / 4) return;
    h = fnv(b); if (dyn_find(h)) return;
    for (i = h & (DN - 1); g_dyn[i].s; i = (i + 1) & (DN - 1)) ;
    g_dyn[i].h = h; g_dyn[i].s = ja; g_dn++;
}

/* 前後の空白を除いて引く（ゲームの文は末尾に空白を付けていることがある） */
const char *text_exe(const char *en)
{
    char b[1024]; size_t n = strlen(en);
    if (g_en || !n || n >= sizeof b) return 0;
    memcpy(b, en, n + 1);
    while (n && (b[n - 1] == ' ' || b[n - 1] == '\r' || b[n - 1] == '\n')) b[--n] = 0;
    {
        static char mix[8][256]; static int m; uint32_t h = fnv(b); const char *r = find(0, h); size_t k = n;
        if (r || (r = dyn_find(h)) != 0) return r;
        /* 「名前 数字」（貨物室の空きなど）: 名前だけ替える */
        while (k && strchr("0123456789 |\n", b[k - 1])) k--;
        if (k < 3 || k == n) return 0;
        while (k < n && b[k] != ' ') k++;
        if (k == n || strlen(en) - k > 60) return 0;
        b[k] = 0; if (!(r = dyn_find(fnv(b))) || strlen(r) > 180) return 0;
        m = (m + 1) & 7; strcpy(mix[m], r); strcat(mix[m], en + k); return mix[m];
    }
}

int text_w(const char *s, wchar_t *o, int n)
{
    int k = 0;
    while (*s && k < n - 1) {
        uint8_t c = (uint8_t)*s++;
        if (IS_LEAD(c) && IS_TRAIL(*s)) o[k++] = g_map[(c - 0x80) * 64 + ((uint8_t)*s++ - 0xC0)];
        else if (c < 0x80) o[k++] = c;
        else { wchar_t w; char t = (char)c; if (MultiByteToWideChar(1252, 0, &t, 1, &w, 1)) o[k++] = w; }
    }
    o[k] = 0;
    return k;
}

int text_load(void)
{
    DWORD n; int i, cap = 0, ok = 0; wchar_t *w; char *o; int wn; wchar_t *p;
    char *u = (char *)read_file("text.txt", &n);
    if (!u) return 0;
    g_rev = calloc(65536, 2);
    for (i = 0; i < 64 * 64; i++) if (g_map[i]) g_rev[g_map[i]] = (uint16_t)i;
    w = malloc((n + 1) * 2); wn = MultiByteToWideChar(CP_UTF8, 0, u, n, w, n); w[wn] = 0; free(u);
    for (i = 0; i < wn; i++) if (w[i] == '\n') cap++;
    g_ent = malloc((cap + 2) * sizeof(Ent)); o = malloc(wn * 2 + 16);
    p = w; if (*p == 0xFEFF) p++;
    while (*p) {
        uint32_t page = 0, id = 0; wchar_t *e; int voice = *p == 'S';
        if (voice) p++;
        if (*p == '#') { id = wcstoul(p + 1, &e, 16); }
        else { page = wcstoul(p, &e, 10); if (*e == ':') id = wcstoul(e + 1, &e, 10); else page = 0; }
        if (voice && page) page += TEXT_VOICE;
        if (e > p && *e == '\t' && (page || *p == '#')) {
            g_ent[g_n].page = page; g_ent[g_n].id = id; g_ent[g_n++].s = o;
            for (e++; *e && *e != '\r' && *e != '\n'; e++) {
                wchar_t c = *e;
                if (!page && c == '\\' && e[1] == 'n') { *o++ = '\n'; e++; continue; }
                /* 表の文では「"」は終わり、「( )」は読み飛ばしの印なので全角にする */
                if (page && c == '"') c = 0x201D;
                if (page && c == '(') c = 0xFF08;
                if (page && c == ')') c = 0xFF09;
                if (c < 0x80) *o++ = (char)c;
                else if (g_rev[c]) { *o++ = (char)(0x80 + (g_rev[c] >> 6)); *o++ = (char)(0xC0 + (g_rev[c] & 63)); }
                else { glog("no glyph U+%04X", c); *o++ = '?'; }
            }
            *o++ = 0; ok++; p = e;
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    free(w);
    qsort(g_ent, g_n, sizeof(Ent), cmp);
    glog("text: %d entries", ok);
    return ok > 0;
}

/* ---- ファイル読み込みの差し込み ---- */
typedef uint8_t *(__fastcall *LOAD_t)(const char *name, int flags);
typedef void *(__fastcall *ALLOC_t)(int size, int flags);
static LOAD_t o_load;

/* ゲームの読み取り（LoadText）と同じ規則で「番号 "文"」をたどり、文だけを差し替える */
static char *rebuild(const char *s, int n, int page, int *outn)
{
    const char *e = s + n, *p = s; size_t cap = n * 2 + 65536, k = 0; char *o = malloc(cap); int hit = 0, tot = 0;
#define PUT(a, l) do { size_t l_ = (l); if (k + l_ + 16 > cap) { cap = (cap + l_) * 2; o = realloc(o, cap); } memcpy(o + k, (a), l_); k += l_; } while (0)
    while (p < e) {
        const char *ls = p; uint32_t id = 0; const char *q, *t; int has = 0;
        while (p < e && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        PUT(ls, p - ls); ls = p;
        if (p >= e) break;
        if (*p == '#' || (*p == '/' && p + 1 < e && p[1] == '/') || *p < '0' || *p > '9') {
            while (p < e && *p != '\n') p++;
            PUT(ls, p - ls); continue;
        }
        while (p < e && *p >= '0' && *p <= '9') id = id * 10 + (*p++ - '0');
        while (p < e && *p != '"' && *p != '\n') p++;
        PUT(ls, p - ls);
        if (p >= e || *p == '\n') continue;
        /* 文の終わり: 閉じ引用符のあと、空白だけを挟んで次の「"」があれば続き */
        q = p;
        for (;;) {
            p++;
            while (p < e && *p != '"' && *p != '\n') { if (*p == '\\') p++; p++; }
            if (p >= e) break;
            p++;
            t = p; while (t < e && (*t == ' ' || *t == '\t' || *t == '\r' || *t == '\n')) t++;
            if (t < e && *t == '"') { p = t; continue; }
            break;
        }
        if (p > e) p = e;
        tot++;
        if (id && (t = text_page(page, id)) != 0) { PUT("\"", 1); PUT(t, strlen(t)); PUT("\"\r\n", 3); has = 1; hit++; if (strcmp(t, "-")) dyn_add(q, p, t); }
        if (!has) PUT(q, p - q);
    }
    o[k] = 0; *outn = (int)k;
    glog("T/%d: %d of %d replaced", page, hit, tot);
    return o;
}

static uint8_t *__fastcall h_load(const char *name, int flags)
{
    uint8_t *r = o_load(name, flags); int page, n; char *b; uint8_t *g;
    int *size = (int *)g_addr[S_FSIZE], *asz = (int *)g_addr[S_FALLOC];
#ifdef XJP_TEST
    if (!r || name[0] == 'T') if (name[0] != 'T' || name[1] != 'e') glog("load %s -> %p %d", name, r, *size);
#endif
#ifdef XJP_TEST
    /* 試験用: 「チートが有効か」の判定（語番地 0x7d7dd の 6 24 33 7 df74）を飛び越えさせる */
    if (r && getenv("XJP_CHEAT") && (name[0] == 'L' || name[0] == 'l') && strstr(name, "001.")) {
        uint8_t *c = r + 8 + 0x7d7dd * 2; static const uint8_t was[] = { 0,6, 0,0x24, 0,0x33, 0,7, 0xdf,0x74 }, now[] = { 0,0x31, 0,7, 0xd7,0xe2 };
        if (!memcmp(c, was, 10)) { memcpy(c, now, 6); glog("cheat on"); } else glog("cheat: 別の版");
        { static const uint8_t f[] = { 0,9, 0,5, 0,2, 0,0x37, 0x20,0x1c }, w[] = { 0,0x31, 0,7, 0xd9,0xd4 },
              g[] = { 0,10, 0,10, 0,1, 8,0x34, 0,0x39, 0,7, 0xcb,0xe3, 0x17,0x22, 0,0x2c, 0,5, 0,1, 0,10, 0,1, 8,0x34, 0,0x39, 0,7, 0xc1,0x25, 0x17,0x63, 0,0x2c, 0,0x2e, 0,1, 0,0x31, 0,7, 0xda,0x7f };
          c = r + 8 + 0x7d9c9 * 2; if (!memcmp(c, f, sizeof f)) { memcpy(c, w, sizeof w); memcpy(r + 8 + 0x7d9d4 * 2, g, sizeof g); glog("Shift+D = 即時着艦"); } else glog("着艦: 別の版"); }
    }
#endif
    if (!r || g_en || (name[0] != 'T' && name[0] != 't') || name[1] != '/' || (page = atoi(name + 2)) < 1000) return r;
    b = rebuild((char *)r, *size, page, &n);
    g = (uint8_t *)((ALLOC_t)g_addr[S_ALLOC])(n + 1, flags);
    if (g) { memcpy(g, b, n + 1); *size = n; *asz = n + 1; r = g; }
    free(b);
    return r;
}

/* V/*.pbd（符号化された 3D モデル）を復号して返す関数 */
typedef uint8_t *(__fastcall *LOADPBD_t)(const char *name, int flags);
static LOADPBD_t o_pbd;
static uint8_t *__fastcall h_pbd(const char *name, int flags)
{
    uint8_t *r = o_pbd(name, flags), *g; int n; char *b, *p = (char *)name;
    int *size = (int *)g_addr[S_FSIZE], *asz = (int *)g_addr[S_FALLOC];
    if (!r || g_en || (*p != 'V' && *p != 'v') || p[1] != '/') return r;
#ifdef XJP_TEST
    glog("pbd %s", name);
#endif
    b = menu_model((char *)r, *size, atoi(p + 2), &n);
    if (!b) return r;
    glog("model %s %d -> %d", name, *size, n);
    g = (uint8_t *)((ALLOC_t)g_addr[S_ALLOC])(n + 1, 0);
    if (g) { memcpy(g, b, n + 1); *size = n; *asz = n + 1; r = g; }
    free(b);
    return r;
}

int text_init(void)
{
    MH_CreateHook((void *)g_addr[S_LOADPBD], h_pbd, (void **)&o_pbd);
    return MH_CreateHook((void *)g_addr[S_LOADFILE], h_load, (void **)&o_load) == MH_OK;
}

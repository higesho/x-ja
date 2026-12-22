/* メインメニューの文字（start game など）は単語ごとの 3D モデル（V/00458.pbd …）で、材質 0 の面が文字。
   読み込まれたモデルの本文から材質 0 の面を除き、menu.txt の日本語の面を足す。ほかの面と材質は元のまま */
#include "xjp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *g_m;

void menu_load(void) { DWORD n; g_m = (char *)read_file("menu.txt", &n); }

/* 行頭が「-1; -1; -1;」（頂点の終わり）か */
static int is_end(const char *p) { int a, b, c; return sscanf(p, " %d ; %d ; %d", &a, &b, &c) == 3 && a == -1 && b == -1 && c == -1; }

typedef struct { int x, y; } P;
typedef struct { double uv[8]; P *v; int cv; const char *ft; } Row;

/* menu.txt の 1 行（番号<TAB>係数 8 個<TAB>頂点<TAB>面）を読む。なければ 0 */
static int row_get(const char *key, Row *r)
{
    char *m, *p, *vt, *ft; int k, l = (int)strlen(key);
    for (m = g_m; m && strncmp(m, key, l); m = strchr(m, '\n'), m = m ? m + 1 : 0);
    if (!m) return 0;
    for (p = m + l, k = 0; k < 8; k++) r->uv[k] = strtod(p, &p);     /* 模様の座標の係数: 通常・選択中 */
    if (*p != '\t') return 0;
    vt = p + 1; ft = strchr(vt, '\t'); if (!ft) return 0;
    for (r->cv = 0, p = vt; p < ft; p++) if (*p == ',') r->cv++;
    r->v = malloc((r->cv + 1) * sizeof *r->v); r->ft = ft + 1;
    for (p = vt, k = 0; k < r->cv; k++) { r->v[k].x = strtol(p, &p, 10); p++; r->v[k].y = strtol(p, &p, 10); while (*p == ' ') p++; }
    return 1;
}

/* src（長さ n、0 終端とは限らない）を差し替えた本文を返す。対象外なら 0。
   V/00061 は 11 語の見出しが 1 語ずつ別の形で並ぶので、「00061.0」〜の行を形ごとに使う。
   見出しの後ろの板（左右の端 |x|>34100 の点を含む面）は残す */
char *menu_model(const char *src, int n, int id, int *out)
{
    char key[16], *o, *w, *s, *p, *e; int nv = 0, k, added = 0, endv = 0, done = 0, body = 0, multi = 0, cap; double *t4; Row r;
    static int sx[4096]; const int zt = -45;
    if (!g_m) return 0;
    sprintf(key, "%05d\t", id);
    if (!row_get(key, &r)) { sprintf(key, "%05d.0\t", id); if (!row_get(key, &r)) return 0; multi = 1; }
    cap = n + 4096 + (multi ? 12 * 200000 : r.cv * 1040);
    s = malloc(n + 1); o = malloc(cap);
    memcpy(s, src, n); s[n] = 0;
    w = o;
    for (p = s; *p; p = e) {
        int a, b, c, q; char *t = p;
        e = strchr(p, '\n'); e = e ? e + 1 : p + strlen(p);
        while (*t == ' ' || *t == '\t') t++;
        if (w - o > cap - (int)(e - p) - 200000 && multi) { free(s); free(r.v); free(o); return 0; }
        if (endv && !strncmp(t, "-99", 3)) {            /* 形の終わり。同じファイルに次の形が続く */
            if (added) done++;
            endv = added = nv = 0; body++;
            if (multi) { sprintf(key, "%05d.%d\t", id, body); free(r.v); r.v = 0; if (!row_get(key, &r)) { r.v = 0; r.cv = 0; } }
        } else if (!endv && *t == '-' && is_end(t)) {
            endv = 1; for (k = 0; k < r.cv; k++) w += sprintf(w, "%d; %d; %d;\r\n", r.v[k].x, r.v[k].y, multi ? zt : 0);
        } else if (!endv && (*t == '-' || (*t >= '0' && *t <= '9')) && sscanf(t, "%d ; %d ; %d", &a, &b, &c) == 3) { if (nv < 4096) sx[nv] = a; nv++; }
        else if (endv && r.cv && *t == '0' && sscanf(t, "%d ; %d ; %d ; %d", &q, &a, &b, &c) == 4 && q == 0
              && !(multi && (unsigned)a < 4096 && (unsigned)b < 4096 && (unsigned)c < 4096 && (abs(sx[a]) > 34100 || abs(sx[b]) > 34100 || abs(sx[c]) > 34100))) {
            if (!added) {
                const char *f = r.ft; added = 1; t4 = r.uv + (done && !multi ? 4 : 0);
                while (*f >= '0' && *f <= '9') {
                    int i[3], j; for (j = 0; j < 3; j++) { i[j] = strtol(f, (char **)&f, 10); if (*f == ',') f++; }
                    while (*f == ' ') f++;
                    if (i[0] >= r.cv || i[1] >= r.cv || i[2] >= r.cv) continue;
                    w += sprintf(w, "0; %d; %d; %d; -25;\t1;", nv + i[0], nv + i[1], nv + i[2]);
                    for (j = 0; j < 3; j++) w += sprintf(w, " %.6f;%.6f;", (multi ? r.v[i[j]].y : r.v[i[j]].x) * t4[0] * 1e-6 + t4[1], (multi ? r.v[i[j]].x : r.v[i[j]].y) * t4[2] * 1e-6 + t4[3]);
                    w += sprintf(w, "\r\n");
                }
            }
            continue;
        }
        memcpy(w, p, e - p); w += e - p;
    }
    free(s); free(r.v);
    if (!done) { free(o); return 0; }
#ifdef XJP_TEST
    { char fn[32]; FILE *fp; sprintf(fn, "_m%05d.txt", id); fp = fopen(fn, "wb"); if (fp) { fwrite(o, 1, w - o, fp); fclose(fp); } }
#endif
    *w = 0; *out = (int)(w - o); return o;
}

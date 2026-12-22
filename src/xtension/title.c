/* 3D の大見出し。ゲームは 1 字ごとに小さな板（V/00600〜00695）を並べる。日本語の字には、
   字の番号に応じた架空の立体（V/20000〜）を割り当て、読み込みのときに中身を渡す。画像は番号に上限があって
   足せないので、16 ドットの字を四角形の集まりにし、元の字の画像（226）の白い点を貼る */
#include "xtjp.h"
#define BODY0 20000
#define UV "0.96875;0.82031; 0.96875;0.82031; 0.96875;0.82031; "   /* 226 の中の白い点 */
static int g_n;
typedef void *(__fastcall *T1_t)(const char *, const int *, int);
typedef void *(__fastcall *T2_t)(const char *, const int *, int, int);
static T1_t o_T1; static T2_t o_T2;

/* 2 バイトの字を、空いている 1 バイトの番号に付け替える */
static const char *remap(const char *s, const int *tb, char *out, int cap, int *nt)
{
    static const uint8_t slot[] = {1,2,3,4,5,6,7,8,0x0b,0x0c,0x0e,0x0f,0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1c,0x1d,0x1e,0x1f,
        0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x8b,0x8c,0x8d,0x8e,0x8f,0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0x9b,0x9c,0x9d,0x9e,0x9f,0xa0};
    int code[sizeof slot], n = 0, o = 0, i, g;
    memcpy(nt, tb, 512 * 4);
    while (*s && o < cap - 1) {
        if (!((uint8_t)s[0] >= 0xA1 && (uint8_t)s[1] >= 0xA1)) { out[o++] = *s++; continue; }
        g = font_index((uint8_t)s[0] << 8 | (uint8_t)s[1]); s += 2;
        if (g < 0 || g >= g_n) continue;
        for (i = 0; i < n && code[i] != g; i++);
        if (i == n) { if (n == sizeof slot) continue; code[n++] = g; nt[slot[i]] = BODY0 + g; nt[256 + slot[i]] = nt[256 + 'A'] * 7 / 4; }
        out[o++] = (char)slot[i];
    }
    out[o] = 0;
    return out;
}
static int has_jp(const char *s) { for (; s && *s; s++) if ((uint8_t)s[0] >= 0xA1 && (uint8_t)s[1] >= 0xA1) return 1; return 0; }
static void *__fastcall h_T1(const char *s, const int *tb, int fl) { char b[512]; int nt[512]; return has_jp(s) ? o_T1(remap(s, tb, b, sizeof b, nt), nt, fl) : o_T1(s, tb, fl); }
static void *__fastcall h_T2(const char *s, const int *tb, int fl, int w) { char b[2048]; int nt[512]; return has_jp(s) ? o_T2(remap(s, tb, b, sizeof b, nt), nt, fl, w) : o_T2(s, tb, fl, w); }

/* 16 ドットの字を長方形にまとめる。r = 左, 上, 右, 下 */
static int rects(int g, int (*r)[4], int x0)
{
    uint16_t row[16]; int x, y, w, h, i, nr = 0;
    font_rows(g, row);
    for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) {
        if (!(row[y] & 0x8000 >> x) || nr >= 128) continue;
        for (w = 1; x + w < 16 && row[y] & 0x8000 >> (x + w); w++);
        for (h = 1; y + h < 16; h++) { for (i = 0; i < w && row[y + h] & 0x8000 >> (x + i); i++); if (i < w) break; }
        for (i = 0; i < h; i++) row[y + i] &= (uint16_t)~((0xffff0000u >> w & 0xffff) >> x);
        r[nr][0] = x0 + x; r[nr][1] = y; r[nr][2] = x0 + x + w; r[nr++][3] = y + h;
    }
    return nr;
}
/* 起動画面のメニュー（V/00458 など）。文字も板も立体なので、日本語の字で丸ごと作り直す。script.tsv の「@番号<TAB>訳」 */
static struct { int id; char t[64]; } g_menu[16]; static int g_mn;
void title_menu(int id, const char *euc) { if (g_mn < 16 && strlen(euc) < 64) { g_menu[g_mn].id = id; strcpy(g_menu[g_mn++].t, euc); } }
static int menu_id(const char *path)
{
    int id = 0, k = 0, i;
    if (!path || !g_n || _strnicmp(path, "V", 1) || sscanf(path + 1, "%*[/\\]%d%n", &id, &k) != 1 || (_stricmp(path + 1 + k, ".bod") && _stricmp(path + 1 + k, ".pbd"))) return -1;
    for (i = 0; i < g_mn; i++) if (g_menu[i].id == id) return i;
    return -1;
}
static uint8_t *menu_body(int m, int *n)
{
    static char *t; static int r[1024][4]; const char *s = g_menu[m].t; int nr = 0, x = 0, g, i, k, o = 0, b;
    if (!t) t = (char *)malloc(0x80000);
    for (; s[0] && s[1] && nr < 1024 - 128; s += 2) if ((g = font_index((uint8_t)s[0] << 8 | (uint8_t)s[1])) >= 0) { nr += rects(g, r + nr, x); x += 17; }
    o += sprintf(t + o, "MATERIAL3: 0;139; 0;0;0;  0;0;0;  0;0;0; 1;100;0;0; 1;0;0; 100; 0;0; 0;0; \r\nMATERIAL3: 1;140; 0;0;0;  0;0;0;  0;0;0; 1;100;0;0; 1;0;0; 100; 0;0; 0;0; \r\n\r\n");
    for (b = 0; b < 2; b++) {          /* 1 つ目がふつうの状態、2 つ目が選んだ状態 */
        const int sx = 700, sy = 600; double px[4], py[4]; int q = nr * 4;
        static const int P[2][4] = {{100000, 3743, 62500, 6250}, {100000, 2814, 93750, 10000}};
        o += sprintf(t + o, "%d;\r\n\r\n", b ? 5 : 20000);
        for (i = 0; i < nr; i++) for (k = 0; k < 4; k++) {
            int y = 8 * sy - r[i][k > 1 ? 1 : 3] * sy - (k > 1 ? 0 : 150);
            o += sprintf(t + o, "%d; %d; 0; /%d\r\n", r[i][k == 1 || k == 2 ? 2 : 0] * sx + (k == 1 || k == 2 ? 300 : 0) - x * sx / 2 + y / 3, y, i * 4 + k);
        }
        for (i = 0; i < 2; i++) for (k = 0; k < 4; k++) o += sprintf(t + o, "%d; %d; 0; /\r\n", k == 1 || k == 2 ? P[b][i * 2] : -P[b][i * 2], k > 1 ? P[b][i * 2 + 1] : -P[b][i * 2 + 1]);
        o += sprintf(t + o, "-1;  -1;   -1; / end\r\n/----- Part %d: (0 / -1 / 1)\"B_Button0%d\"\r\n", b * 3, b + 1);
        for (i = 0; i < nr; i++) {
            for (k = 0; k < 4; k++) {
                int y = 8 * sy - r[i][k > 1 ? 1 : 3] * sy - (k > 1 ? 0 : 150), X = r[i][k == 1 || k == 2 ? 2 : 0] * sx + (k == 1 || k == 2 ? 300 : 0) - x * sx / 2 + y / 3;
                px[k] = b ? 0.210835 + (X + 25286) * 1.549e-6 : 0.195965 + (X + 25286) * 2.137e-6;
                py[k] = b ? 0.745209 - (y - 478) * 1.0015e-5 : 0.742964 - (y - 499) * 1.412e-5;
            }
            k = i * 4;
            o += sprintf(t + o, "%d; %d; %d; %d; -25;\t1; %f;%f; %f;%f; %f;%f; /\r\n", b, k, k + 2, k + 1, px[0], py[0], px[2], py[2], px[1], py[1]);
            o += sprintf(t + o, "%d; %d; %d; %d; -25;\t1; %f;%f; %f;%f; %f;%f; /\r\n", b, k + 3, k + 2, k, px[3], py[3], px[2], py[2], px[0], py[0]);
        }
        for (i = 0; i < 2; i++, q += 4) o += sprintf(t + o, "/----- Part %d: (1 / %d / 0)\"part0%d\"\r\n%d; %d; %d; %d; -25;\t4; 0.025000;0.970731; 0.475000;0.520732; 0.475000;0.970732; /\r\n%d; %d; %d; %d; -25;\t4; 0.475000;0.520732; 0.025000;0.970731; 0.025000;0.520731; /\r\n",
            b * 3 + i + 1, b * 3, (b ? 4 : 2) - i, b, q, q + 2, q + 1, b, q + 2, q, q + 3);
        o += sprintf(t + o, "-99; 0000000000010001;\r\n-99; 0000000000000000; /end\r\n%s", b ? "" : "\r\n/ ---- Next Body of Bodyarray! ---\r\n");
    }
    *n = o;
    return (uint8_t *)t;
}
typedef void *(__fastcall *Pbd_t)(const char *, int);
static Pbd_t o_Pbd;
static void *__fastcall h_Pbd(const char *path, int fl) { return menu_id(path) >= 0 ? 0 : o_Pbd(path, fl); }   /* 圧縮版を「ない」ことにすると .bod を読みに来る */
/* 架空の板の中身。自分の担当でなければ 0 */
uint8_t *title_file(const char *path, int *n)
{
    static char t[0x8000]; int id = 0, k = 0, i, nr, o, R = 11190, r[128][4];
    if ((i = menu_id(path)) >= 0) return menu_body(i, n);
    if (!g_n || !path || _strnicmp(path, "V", 1) || sscanf(path + 1, "%*[/\\]%d%n", &id, &k) != 1 || id < BODY0 || id >= BODY0 + g_n || _stricmp(path + 1 + k, ".bod")) return 0;
    nr = rects(id - BODY0, r, 0);
    o = sprintf(t, "MATERIAL3: 0;226; 0;0;0;  0;0;0;  229;229;229; 0;100;25;5; 0;0;0; 100; 0;0; 0;0; \r\n\r\n1000; / size\r\n\r\n");
    /* 大きさは外形で決まるので、どの字でも同じになるように四隅の点を必ず入れる */
    o += sprintf(t + o, "%d; %d; 0; /0\r\n%d; %d; 0; /1\r\n", -R, -R, R, R);
    for (i = 0; i < nr; i++) for (k = 0; k < 4; k++)
        o += sprintf(t + o, "%d; %d; 0; /%d\r\n", r[i][k == 1 || k == 2 ? 2 : 0] * R / 8 - R, R - r[i][k > 1 ? 1 : 3] * R / 8, i * 4 + k + 2);
    o += sprintf(t + o, "-1;  -1;   -1; / end\r\n/----- Part 0: (0 / -1 / 0)\"B\"\r\n");
    for (i = 0; i < nr; i++) { k = i * 4 + 2;
        o += sprintf(t + o, "0; %d; %d; %d; -25;\t1; " UV "/(0)\r\n0; %d; %d; %d; -25;\t1; " UV "/(1)\r\n", k, k + 2, k + 1, k + 3, k + 2, k); }
    o += sprintf(t + o, "-99; 0000000000010001;\r\n-99; 0000000000000000; /end\r\n");
    *n = o;
    return (uint8_t *)t;
}
int title_init(void)
{
    if (!g_addr[S_TEXT3D] || !g_addr[S_TEXT3DML]) return 0;
    g_n = font_index(-1);
    if (g_addr[S_PBD]) hook(g_addr[S_PBD], h_Pbd, (void **)&o_Pbd);
    return hook(g_addr[S_TEXT3D], h_T1, (void **)&o_T1) && hook(g_addr[S_TEXT3DML], h_T2, (void **)&o_T2);
}

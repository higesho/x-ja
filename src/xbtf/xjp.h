/* X: Beyond the Frontier 日本語化 DLL 共通ヘッダ */
#pragma once
#include <windows.h>
#include <stdint.h>
#include "sigs.h"

/* ゲーム内の位置は固定値を持たず、起動時に .text をパターン検索して求める（sigs.h） */
extern uint32_t g_addr[S_COUNT];
extern char g_dir[MAX_PATH];      /* ...\XBTF_JP\ */
extern char g_gamedir[MAX_PATH];
extern int g_en;                  /* 試験版だけ: 英語のまま動かす */

void wr_mem(uint32_t a, const void *p, int n);
int iat_hook(HMODULE mod, const char *dll, const char *fn, void *nf, void **old);
uint8_t *read_file(const char *name, DWORD *n);

/* text.c */
#define IS_LEAD(c)  ((uint8_t)(c) >= 0x81 && (uint8_t)(c) <= 0xBF)
#define IS_TRAIL(c) ((uint8_t)(c) >= 0xC0)
extern uint16_t g_map[64 * 64];   /* 独自符号 -> UTF-16 */
int  text_load(void);
int  text_init(void);
const char *text_page(int page, uint32_t id);
const char *text_from(int page, uint32_t *id);
const char *text_exe(const char *en);           /* exe 内の英文 -> 訳（独自符号）。なければ 0 */
int  text_w(const char *s, wchar_t *o, int n);  /* 独自符号 -> UTF-16 */

#define TEXT_VOICE 100000               /* 「S144:開始ミリ秒」の頁番号 = TEXT_VOICE + 144 */

/* sub.c */
void sub_init(void);
void sub_seen(const char *s);

/* menu.c */
void menu_load(void);
char *menu_model(const char *src, int n, int id, int *out);

/* font.c */
int  font_load(void);
int  font_init(void);

/* win.c */
void win_init(void);

#ifdef XJP_TEST
void glog(const char *fmt, ...);
void test_init(void); void test_frame(void *surface);
void test_drawn(const char *s, const void *font, int w);
void test_line(const char *tag, const char *s);
#else
#define glog(...) ((void)0)
#endif

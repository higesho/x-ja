/* X-Tension 日本語化 DLL 共通ヘッダ */
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sigs.h"
/* ゲーム内の位置は固定値を持たず、起動時に .text をパターン検索して求める（sigs.h） */
extern uint32_t g_addr[S_COUNT];
extern char g_dir[MAX_PATH];     /* ...\X-Tension\X-Tension_JP\ */
extern char g_gamedir[MAX_PATH]; /* ...\X-Tension\ */
uint8_t *read_all(const char *path, int *n);
int  iat_hook(HMODULE mod, const char *dll, const char *fn, void *nf, void **old);
int  hook(uint32_t a, void *nf, void **old);
int  u8_to_euc(const char *u, int n, char *out, int cap);
int  text_init(void);
int  font_init(void);
int  font_index(int code);            /* EUC の字 → 字の番号。負なら字数 */
void font_rows(int g, uint16_t *row);
int  title_init(void);               /* 3D の大見出し */
const char *ui_line(const char *s);
void ui_dialog(HWND h);
int ui_init(void);
void title_menu(int id, const char *euc);
uint8_t *title_file(const char *path, int *n);
int  subs_init(void);                /* 音声だけのせりふの字幕 */
void subs_present(void *back);
void subs_restore(void *back, int flip);
void subs_lost(void);
int  dd_init(void);
int  jp_width(void *font, const char *s);
#ifdef XTJP_TEST
void glog(const char *fmt, ...);
void test_init(void);
void test_drawn(void *font, const char *s, int x, int y, int maxw, int flags);
#else
#define glog(...) ((void)0)
#endif

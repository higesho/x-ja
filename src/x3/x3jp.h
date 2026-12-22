/* X3: Reunion 日本語化 DLL 共通ヘッダ */
#pragma once
#include <windows.h>
#include <stdint.h>
#include "sigs.h"

/* ゲーム内の位置は固定値を持たず、起動時に .text をパターン検索して求める（sigs.h） */
extern uint32_t g_addr[S_COUNT];
extern char g_dir[MAX_PATH];      /* ...\\X3_JP\\ */
extern char g_gamedir[MAX_PATH];
extern int g_en;                  /* 試験版だけ: 英語のまま動かす */

void wr_mem(uint32_t a, const void *p, int n);
int iat_hook(HMODULE mod, const char *dll, const char *fn, void *nf, void **old);
uint8_t *read_file(const char *name, DWORD *n);

/* text.c */
int  text_init(void);
int sub_init(HMODULE exe);

#ifdef X3JP_TEST
void glog(const char *fmt, ...);
void test_init(void);
void test_line(const char *tag, const char *s);
#else
#define glog(...) ((void)0)
#endif
#define MARK 1              /* 空白のない所で折った行の終わりの印（text.c が付け、sub.c が外す） */
void sub_wrap(const char *s);

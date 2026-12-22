/* 検索式フックのパターン（tools/mksig.py が X3.EXE の .text から作る。手で直さない）
   pat: 伏せ字付きバイト列、off: 一致位置から目的の位置までの距離
   kind 0: その位置、1: その位置の 4 バイト値（即値のアドレス）、2: その位置の call の行き先 */
#pragma once
typedef struct { const char *name, *pat; int off, kind; } Sig;
enum { S_ALLOC, S_FSIZE2, S_LOADFILE, S_OPEN, S_FSIZE, S_WRAP, S_GETARR, S_SEFN, S_MVFN, S_COUNT };
#ifdef X3JP_SIGS_TABLE
static const Sig g_sigs[S_COUNT] = {
    { "ALLOC", "53 8b 5c 24 08 f7 c3 00 08 00 00 55 56 74 49 f7", 0, 0 },   /* 00479ab0 */
    { "FSIZE2", "f8 a3 ?? ?? ?? ?? e8 ?? ?? ?? ?? 8b d8 83 c4 04 85 db", 2, 1 },   /* 0044e5e7 */
    { "LOADFILE", "51 53 8b 5c 24 0c 56 57 8b f8 68 ?? ?? ?? ?? 53", 0, 0 },   /* 0044e5b0 */
    { "OPEN", "6a ff 64 a1 00 00 00 00 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 a1 ?? ?? ?? ?? 81 88", 0, 0 },   /* 0044e370 */
    { "FSIZE", "8b c7 8b cb e8 ?? ?? ?? ?? 85 c0 a3 ?? ?? ?? ?? ?? ?? ?? ?? 8b f8 a3 ?? ?? ?? ?? e8", 12, 1 },   /* 0044e5dc */
    { "WRAP", "51 8b 44 24 0c 8b 54 24 18 53 8b 5c 24 0c 55 56", 0, 0 },   /* 00440ef0 */
    { "GETARR", "81 ec 28 03 00 00 53 55 8b ac 24 34 03 00 00 56", 0, 0 },   /* 004b9e60 */
    { "SEFN", "55 8b ec 83 e4 f0 6a ff 68 ?? ?? ?? ?? 64 a1 00 00 00 00 50 8b 45 14 64", 0, 0 },   /* 0048fd40 */
    { "MVFN", "8b 44 24 0c 83 f8 0d 56 8b 74 24 0c 8b 56 08 57", 0, 0 },   /* 00498d10 */
};
#endif

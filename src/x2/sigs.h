/* 検索式フックのパターン（tools/mksig.py が X2.exe 1.5 の .text から作る。手で直さない）
   pat: 伏せ字付きバイト列、off: 一致位置から目的の位置までの距離
   kind 0: その位置、1: その位置の 4 バイト値（即値のアドレス）、2: その位置の call の行き先 */
#pragma once
typedef struct { const char *name, *pat; int off, kind; } Sig;
enum { S_LOADFILE, S_OPEN, S_FSIZE, S_WRAP, S_GETARR, S_SEFN, S_COUNT };
#ifdef X2JP_SIGS_TABLE
static const Sig g_sigs[S_COUNT] = {
    { "LOADFILE", "56 57 bf ?? ?? ?? ?? 8b f0 e8 ?? ?? ?? ?? 8b f8 85 ff 75 03", 0, 0 },   /* 1.5 004a6dc0 */
    { "OPEN", "53 56 6a 14 8b d8 e8 ?? ?? ?? ?? 8b f0 83 c4 04", 0, 0 },   /* 1.5 004a6f50 */
    { "FSIZE", "a3 ?? ?? ?? ?? 75 30 8b 37 8b 5f 04 57 e8 ?? ?? ??", 1, 1 },   /* 1.5 004a6de2 */
    { "WRAP", "8b 44 24 18 8b 54 24 1c 53 8b 5c 24 0c 55 8b 6c", 0, 0 },   /* 1.5 004b3920 */
    { "GETARR", "81 ec 28 03 00 00 53 55 56 57 8b bc 24 48 03 00", 0, 0 },   /* 1.5 00456d90 */
    { "SEFN", "55 8b ec 83 e4 f8 6a ff 68 ?? ?? ?? ?? ?? ?? ?? 00 00 00 50 64 89 25 00 00 00 00 ?? ?? ?? ?? 00 00 a1 ?? ??", 0, 0 },   /* 1.5 00471bb0 */
};
#endif

/* 検索式フックのパターン（tools/mksig.py が X.exe 2.3 の .text から作る。手で直さない）
   pat: 伏せ字付きバイト列、off: 一致位置から目的の位置までの距離
   kind 0: その位置、1: その位置の 4 バイト値（即値のアドレス）、2: その位置の call の行き先 */
#pragma once
typedef struct { const char *name, *pat; int off, kind; } Sig;
enum { S_DRAW, S_WIDTH, S_WRAP, S_LOADFILE, S_LOADPBD, S_ALLOC, S_PLAYFROM, S_STOPMOVIE, S_FSIZE, S_FALLOC, S_COUNT };
#ifdef XJP_SIGS_TABLE
static const Sig g_sigs[S_COUNT] = {
    { "DRAW", "83 ec 18 53 56 57 8b 7c 24 3c 8b f1 0b 7e 0c 8b", 0, 0 },   /* 2.3 00433220 */
    { "WIDTH", "83 ec 08 66 8b 41 1a 53 55 0f b7 69 18 56 57 8b", 0, 0 },   /* 2.3 00433870 */
    { "WRAP", "83 ec 0c 0f bf 44 24 24 53 55 56 57 33 ff 89 54", 0, 0 },   /* 2.3 00433970 */
    { "LOADFILE", "53 56 8b da 57 ba ?? ?? ?? ?? 8b f9 e8 ?? ?? ?? ?? 8b f0 85 f6 74 50 8b", 0, 0 },   /* 2.3 0043b430 */
    { "LOADPBD", "56 33 f6 57 ba ?? ?? ?? ?? 89 35 ?? ?? ?? ?? e8 ?? ?? ?? ?? 8b f8 3b fe", 0, 0 },   /* 2.3 0043e980 */
    { "ALLOC", "53 56 57 8b f9 8d 4f 07 c1 e9 03 03 c9 03 c9 03", 0, 0 },   /* 2.3 00465320 */
    { "PLAYFROM", "81 ec 34 01 00 00 53 55 56 57 8b bc 24 48 01 00", 0, 0 },   /* 2.3 00448280 */
    { "STOPMOVIE", "a1 ?? ?? ?? ?? 53 56 8b 30 83 3e 00 57 8b fa 8b", 0, 0 },   /* 2.3 00447ed0 */
    { "FSIZE", "c8 a3 ?? ?? ?? ?? e8 ?? ?? ?? ?? 8b f8 85 ff 75 32 a1", 2, 1 },   /* 2.3 0043b45c */
    { "FALLOC", "a3 ?? ?? ?? ?? 85 c0 74 22 8b d3 8b c8 a3 ?? ?? ??", 1, 1 },   /* 2.3 0043b44f */
};
#endif

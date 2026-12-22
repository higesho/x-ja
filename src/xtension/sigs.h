/* 検索式フックのパターン（tools/mksig.py が X-TENSION.exe の .text から作る。手で直さない）
   pat: 伏せ字付きバイト列、off: 一致位置から目的の位置までの距離
   kind 0: その位置、1: その位置の 4 バイト値（即値のアドレス）、2: その位置の call の行き先 */
#pragma once
typedef struct { const char *name, *pat; int off, kind; } Sig;
enum { S_LOADFILE, S_ALLOC, S_FILESIZE, S_ALLOCSIZE, S_DRAWSTR, S_TEXTW, S_SPLIT, S_PLAYFROM, S_TEXT3D, S_TEXT3DML, S_PBD, S_STOPMOV, S_COUNT };
#ifdef XTJP_SIGS_TABLE
static const Sig g_sigs[S_COUNT] = {
    { "LOADFILE", "83 ec 30 53 56 8b da 57 ba ?? ?? ?? ?? 8b f9 e8", 0, 0 },   /* Steam 00453560 */
    { "ALLOC", "53 56 57 8b f9 8d 4f 07 c1 e9 03 03 c9 03 c9 03", 0, 0 },   /* Steam 00462680 */
    { "FILESIZE", "?? ?? ?? ?? 55 56 89 4c 24 28 89 44 24 10 89 44", 0, 1 },   /* Steam 00435f25 */
    { "ALLOCSIZE", "c4 cc 00 00 00 c3 8b 0d ?? ?? ?? ?? 53 56 57 c6 44 01 ff 00 8b f8 33 db", 8, 1 },   /* Steam 00402224 */
    { "DRAWSTR", "83 ec 1c 0f b7 44 24 30 53 56 57 8b 7c 24 40 8b", 0, 0 },   /* Steam 0044d6d0 */
    { "TEXTW", "83 ec 08 66 8b 41 1a 53 55 0f b7 69 18 56 57 8b", 0, 0 },   /* Steam 0044dd60 */
    { "SPLIT", "83 ec 10 53 55 0f bf 6c 24 30 56 33 c0 57 89 54", 0, 0 },   /* Steam 0044de30 */
    { "PLAYFROM", "81 ec 38 01 00 00 a1 ?? ?? ?? ?? 33 c4 89 84 24", 0, 0 },   /* Steam 00433140 */
    { "TEXT3D", "83 ec 14 53 55 56 8b f1 8a 06 33 db 57 8b fa 89", 0, 0 },   /* Steam 00449f70 */
    { "TEXT3DML", "81 ec b8 01 00 00 53 55 8b da 57 89 5c 24 30 8b", 0, 0 },   /* Steam 00449c70 */
    { "PBD", "56 33 f6 57 ba ?? ?? ?? ?? 89 35 ?? ?? ?? ?? e8 ?? ?? ?? ?? 8b f8 3b fe", 0, 0 },   /* Steam 004566a0 */
    { "STOPMOV", "a1 ?? ?? ?? ?? 53 56 8b 30 83 3e 00 57 8b fa 8b", 0, 0 },   /* Steam 00432d70 */
};
#endif

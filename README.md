# X シリーズ 日本語化プロジェクト

Egosoft の宇宙シミュレーション、X シリーズを日本語で遊べるようにする、非公式のファンメイド日本語化プロジェクトです。
開発元・販売元とは関係ありません。

- サイト（作品の紹介・入れ方）: https://higesho.github.io/x-ja/
- ダウンロード: [リリース](https://github.com/higesho/x-ja/releases)

## 作品一覧

| 作品 | 状態 | ダウンロード |
|---|---|---|
| X: Beyond the Frontier | 公開中 | [XBTF_JP.zip](https://github.com/higesho/x-ja/releases/tag/xbtf-v1.0) |
| X-Tension | 公開中 | [X-Tension_JP.zip](https://github.com/higesho/x-ja/releases/tag/xtension-v1.0) |
| X2: The Threat | 公開中 | [X2_JP.zip](https://github.com/higesho/x-ja/releases/tag/x2-v1.0) |
| X3: Reunion | 公開中 | [X3_JP.zip](https://github.com/higesho/x-ja/releases/tag/x3-v1.0) |

入れ方と外し方は、サイトの各作品のページをご覧ください。
パッチは、ゲームのファイルを書き換えません。配布物には原作のプログラムやデータは入っていません。

## ソース

`src/xbtf/` は X: Beyond the Frontier、`src/xtension/` は X-Tension、`src/x2/` は X2: The Threat、`src/x3/` は X3: Reunion の日本語化 DLL（ゲームのフォルダに置く `winmm.dll`）のソースです。
Visual Studio 2022 の `build.bat` でビルドします（`build.bat test` は確認用の版）。フックには [MinHook](https://github.com/TsudaKageyu/minhook) を使うので、それぞれのフォルダの `minhook/` に置いてからビルドしてください。

DLL はゲームの中の位置を固定値で持たず、起動時に形で探します。

## ご意見・誤訳の報告

誤訳や不自然な訳に気づいたら、Issues で教えてください。

## クレジット・権利

- X: Beyond the Frontier、X-Tension、X2: The Threat、X3: Reunion は Egosoft の作品です。ゲームの画像・文章の権利は原作の権利者にあります。
- 東雲フォント: The Electronic Font Open Laboratory。パブリックドメインです。
- 美咲フォント: Copyright (C) 2002-2021 Num Kadoma。自由に利用・複製・再配布できるフリーソフトウエアです。
- BIZ UDゴシック・BIZ UDPゴシック: Copyright 2022 The BIZ UDGothic Project Authors。SIL Open Font License 1.1 です。
- Noto Sans CJK: Adobe。SIL Open Font License 1.1 です。
- `src/` にあるプログラムのソースは MIT ライセンスです（LICENSE）。

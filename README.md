# X68000 / Windows 11 マンデルブロ集合

このリポジトリには、開発・検証したマンデルブロ集合描画プログラムの全プロジェクト資材を格納しています。2026年11月29日に、`E:\X68_DEV\projects\mandel` と `E:\X68_DEV\projects\mandel-win11` から収録しました。

## プログラム

| 対象 | 実行ファイル | 操作・ビルド手順 |
|---|---|---|
| X68000 / Human68k | [mandel.x](mandel/mandel.x) | [X68000版 README](mandel/README.md) |
| Windows 11 x64 | [mandel-win11.exe](mandel-win11/mandel-win11.exe) | [Windows版 README](mandel-win11/README.md) |

X68000版はMC68000・elf2x68k Newlib対応のCプログラムです。512×512・65536色で描画し、ESCによる中断と終了時の画面復元に対応しています。`mandel.x.elf` にはデバッグ情報を保持しています。

Windows版は描画用・パラメータ入力用のウィンドウを別々に持つネイティブCアプリです。サイズ変更、ホイールによる拡大・縮小、クリック位置への中心移動、3種類のスムーズカラー、PNG保存、描画条件の保存・読込、PNG・設定ファイルのドロップ読込に対応しています。実行に追加のランタイムの導入は不要です。

## 収録内容

- `mandel/`：X68000版のソース、Makefile、実行ファイル、デバッグELF、テスト、ビルド検証ログ、XM6の画面画像・検証記録、ゲスト用テストバッチ。
- `mandel-win11/`：Windows版のソース、リソース、Makefile、ビルド用バッチ、実行ファイル、テスト実行ファイル、中間生成物、画面画像・検証記録。
- `mandel-win11/test-output/`：保存・再現性検証で生成したPNGと `.mandel` 設定ファイル。
- `mandel-win11/backup-*/`：各機能追加前のソース・実行ファイル・説明書のバックアップ。現在の実行ファイルは `mandel-win11/mandel-win11.exe` です。`mandel-win11-preview.exe` は開発時の旧版です。
- `SHA256SUMS.txt`：収録ファイルのSHA-256一覧（一覧ファイル自身を除く）。

## ビルドと検証

ビルドには、X68000版でelf2x68kとrun68x、Windows版でMinGW-w64 GCC・GNU Make・windresを使用します。詳細手順には開発時の `E:\X68_DEV` 配置を記載しています。別の配置では作業ディレクトリとスクリプトのパスを環境に合わせてください。

両版とも `make` でビルドし、`make check` でテストします。X68000版は `make run` と `make deploy` にも対応しています。

X68000版はXM6で描画・ESC中断・画面復元を確認済みです。Windows版は数式・座標・保存読込の自動テストとGUI操作を確認し、設定読込後のPNGが元画像と全518,400画素で一致することを確認しました。ドロップ読込機能の実際のドロップ操作は、使用した画面操作ツールの制約により未確認です。

検証の詳細は [XM6-VERIFY.txt](mandel/XM6-VERIFY.txt)、[verification.log](mandel/verification.log)、[Windows版 VERIFICATION.txt](mandel-win11/VERIFICATION.txt) を参照してください。

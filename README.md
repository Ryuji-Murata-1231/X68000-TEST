# X68000 / Windows 11 マンデルブロ集合・PCG転送ベンチマーク

このリポジトリには、開発・検証したマンデルブロ集合描画プログラムの全プロジェクト資材を格納しています。2026年11月29日に、`E:\X68_DEV\projects\mandel` と `E:\X68_DEV\projects\mandel-win11` から収録しました。

2026年12月6日に、X68000のPCG転送時間を3条件で比較する `pcgbench/` を追加しました。ソース、実行ファイル、デバッグELF、XM6の測定ログ・CSV・画面画像を収録しています。

## プログラム

| 対象 | 実行ファイル＋READMEのZIP | 実行ファイル単体 | 操作・ビルド手順 |
|---|---|---|---|
| X68000 / Human68k | [X68000版ZIP](https://github.com/Ryuji-Murata-1231/X68000-TEST/releases/latest/download/mandel-x68000.zip) | [mandel.x をダウンロード](https://github.com/Ryuji-Murata-1231/X68000-TEST/releases/latest/download/mandel.x) | [X68000版 README](mandel/README.md) |
| Windows 11 x64 | [Windows版ZIP](https://github.com/Ryuji-Murata-1231/X68000-TEST/releases/latest/download/mandel-win11-x64.zip) | [mandel-win11.exe をダウンロード](https://github.com/Ryuji-Murata-1231/X68000-TEST/releases/latest/download/mandel-win11.exe) | [Windows版 README](mandel-win11/README.md) |
| X68000 PCG転送ベンチマーク | [PCGベンチマークZIP](https://github.com/Ryuji-Murata-1231/X68000-TEST/releases/latest/download/pcgbench-x68000.zip) | [pcgbench.x をダウンロード](https://github.com/Ryuji-Murata-1231/X68000-TEST/releases/latest/download/pcgbench.x) | [PCGベンチマーク README](pcgbench/README.md) |

実行ファイルは [最新のRelease](https://github.com/Ryuji-Murata-1231/X68000-TEST/releases/latest) から配布しています。ZIPには各版の実行ファイルと、その版の操作説明 `README.md` が入っています。ZIPを利用する場合は、ダウンロード後に展開してから起動してください。ZIPと単体の実行ファイルの照合には、同じReleaseにある [release-SHA256SUMS.txt](https://github.com/Ryuji-Murata-1231/X68000-TEST/releases/latest/download/release-SHA256SUMS.txt) を利用できます。

X68000版はMC68000・elf2x68k Newlib対応のCプログラムです。512×512・65536色で描画し、ESCによる中断と終了時の画面復元に対応しています。`mandel.x.elf` にはデバッグ情報を保持しています。

Windows版は描画用・パラメータ入力用のウィンドウを別々に持つネイティブCアプリです。サイズ変更、ホイールによる拡大・縮小、クリック位置への中心移動、3種類のスムーズカラー、PNG保存、描画条件の保存・読込、PNG・設定ファイルのドロップ読込に対応しています。実行に追加のランタイムの導入は不要です。

## ダウンロードと起動方法

### X68000版（Human68k）

1. 上の **mandel.x をダウンロード** から実行ファイルを保存します。
2. ファイルを実機のHuman68kディスク、またはXM6などのエミュレーターから読めるドライブへコピーします。この開発環境では `E:\X68_DEV\shared` にコピーすると、XM6の `A:` ドライブから利用できます。
3. Human68kのコマンドプロンプトで、保存したドライブ・ディレクトリに移動し、次を入力します。

   ```text
   mandel
   ```

4. 中心座標、r、反復上限、発散判定半径を順に入力します。Enterだけなら表示中の値を使います。

集合全体を表示する場合は、引数を付けて起動することもできます。

```text
mandel -0.5 0 1.1 500 2
```

描画中は **ESC** で中断できます。描画完了・中断後に任意のキーを押すと元の画面へ戻ります。MC68000では計算に時間がかかるため、まず上限を64回にした `mandel -0.5 0 1.1 64 2` で試すこともできます。

実行にはHuman68kと512×512・65536色モードに対応したX68000環境が必要です。Windowsで動かす場合はXM6などを使用してください。詳細は [X68000版の操作説明](mandel/README.md) を参照してください。

### Windows 11版（x64）

1. 上の **mandel-win11.exe をダウンロード** から、任意のフォルダーへ実行ファイルを保存します。
2. 保存した `mandel-win11.exe` をダブルクリックします。インストール作業は不要で、実行ファイル単体で起動できます。
3. 描画ウィンドウとパラメータ入力ウィンドウが開き、初期値で自動的に描画します。**全体表示** を押すと集合全体を表示できます。

パラメータを変更して **描画** を押すと再描画します。描画画面上のホイールで拡大・縮小、左クリックで中心移動、**ESC** で中断できます。終了する場合は、どちらかのウィンドウの **×** を押してください。

**PNG保存** で画像を、**設定保存** で描画条件を保存できます。**設定読込** または描画ウィンドウへのPNG・設定ファイルのドロップで条件を復元できます。詳細は [Windows版の操作説明](mandel-win11/README.md) を参照してください。

### PCG転送ベンチマーク（Human68k）

1. 上の **PCGベンチマークZIP** をダウンロードし、展開します。`pcgbench.x` と `README.md` の2ファイルが入っています。
2. `pcgbench.x` を実機またはXM6から読めるドライブへコピーし、Human68kで実行します。

   ```text
   PCGBENCH --bytes 512 --samples 128 --csv PCG512.CSV > PCG512.LOG
   ```

既定値は512バイト・各条件128回です。同期なしDISP=1、VBLANK内DISP=1、VBLANK内で転送中だけDISP=0の3条件を比較します。VBLANK待ちと転送区間を分けて計測し、桁あふれ・VBLANK外の試行を無効として扱います。ESCで中断でき、部分CSVを残して元の画面モードへ戻ります。Timer-Dが未使用の環境が必要です。

XM6・10MHzで測定・ESC・復元を確認しました。**XM6の数値は実機の速度差を証明しません。実機でも同じ条件で測定してください。** 詳しい測定条件・数値は [README](pcgbench/README.md)、証拠は [検証記録](pcgbench/VERIFICATION.md) を参照してください。

## 画面画像

### X68000 PCG転送ベンチマーク：測定中

![PCG転送ベンチマーク：128スプライトを表示しVBLANK内DISP=1で計測中](pcgbench/evidence/xm6-running.png)

### X68000版：XM6での描画画面

![X68000版：XM6でマンデルブロ集合の全体を描画した画面](mandel/xm6-normal.png)

### Windows 11版：描画ウィンドウ

![Windows 11版：オーシャン配色でマンデルブロ集合を描画したウィンドウ](mandel-win11/preview-drawing.png)

### Windows 11版：パラメータ入力ウィンドウ

![Windows 11版：描画条件、サイズ、配色、PNG保存、設定保存・読込の操作画面](mandel-win11/preview-parameters.png)

## 収録内容

- `mandel/`：X68000版のソース、Makefile、実行ファイル、デバッグELF、テスト、ビルド検証ログ、XM6の画面画像・検証記録、ゲスト用テストバッチ。
- `pcgbench/`：PCG転送ベンチマークのソース、Makefile、実行ファイル、デバッグELF、テスト、測定ログ・CSVと独立再集計スクリプト、XM6画面画像・検証記録。
- `mandel-win11/`：Windows版のソース、リソース、Makefile、ビルド用バッチ、実行ファイル、テスト実行ファイル、中間生成物、画面画像・検証記録。
- `mandel-win11/test-output/`：保存・再現性検証で生成したPNGと `.mandel` 設定ファイル。
- `mandel-win11/backup-*/`：各機能追加前のソース・実行ファイル・説明書のバックアップ。現在の実行ファイルは `mandel-win11/mandel-win11.exe` です。`mandel-win11-preview.exe` は開発時の旧版です。
- `SHA256SUMS.txt`：収録ファイルのSHA-256一覧（一覧ファイル自身を除く）。

## ビルドと検証

ビルドには、X68000版でelf2x68kとrun68x、Windows版でMinGW-w64 GCC・GNU Make・windresを使用します。詳細手順には開発時の `E:\X68_DEV` 配置を記載しています。別の配置では作業ディレクトリとスクリプトのパスを環境に合わせてください。

両版とも `make` でビルドし、`make check` でテストします。X68000版は `make run` と `make deploy` にも対応しています。

## リリースの自動化

更新した実行ファイルとREADMEをコミットし、`v1.2.0` のようなタグを送信すると、GitHub Actionsがマンデルブロ集合2版とPCGベンチマークのZIP作成・内容確認・Releases登録を自動実行します。READMEのダウンロードリンクは最新の安定版を参照します。PCGベンチマーク追加前のタグでは、従来の2版だけを梱包します。

手動実行、公開せずZIP作成だけを確認する方法、ローカルからの実行方法は [RELEASING.md](RELEASING.md) を参照してください。コンパイルは従来の開発環境で行い、更新した実行ファイルをタグに含めます。

## 動作確認の記録

X68000版はXM6で描画・ESC中断・画面復元を確認済みです。Windows版は数式・座標・保存読込の自動テストとGUI操作を確認し、設定読込後のPNGが元画像と全518,400画素で一致することを確認しました。ドロップ読込機能の実際のドロップ操作は、使用した画面操作ツールの制約により未確認です。

検証の詳細は [XM6-VERIFY.txt](mandel/XM6-VERIFY.txt)、[verification.log](mandel/verification.log)、[Windows版 VERIFICATION.txt](mandel-win11/VERIFICATION.txt) を参照してください。

# リリース手順

マンデルブロ集合のX68000版・Windows版と、PCG転送ベンチマークの実行ファイルとREADMEをZIP化し、GitHub Releasesへ登録する処理を [Release packages](.github/workflows/release.yml) で自動化しています。タグの送信で自動実行され、Actions画面からの手動実行も可能です。GitHub Actionsでは自動発行される `GITHUB_TOKEN` を使うため、追加のSecret登録は不要です。PCGベンチマーク追加前のタグは従来の2版だけを梱包します。

## 更新版を公開する

1. 更新するプロジェクト（`mandel/`、`mandel-win11/`、`pcgbench/`）の開発環境で `make` と `make check` を実行します。グラフィックスなどの確認は従来どおりXM6・Windowsで行います。PCGの計時はrun68xでは検査できないため、XM6または実機を使います。
2. 更新したソース・実行ファイル・各版の `README.md` をコミットし、`main` へ送信します。
3. 新しいバージョンタグを付けて送信します。例えば次のとおりです。使用済みのタグは変更せず、新しい番号を使ってください。

   ```sh
   git tag v1.1.0
   git push origin v1.1.0
   ```

4. [ActionsのRelease packages](https://github.com/Ryuji-Murata-1231/X68000-TEST/actions/workflows/release.yml) で成功を確認します。ZIP3本・実行ファイル単体3本・ハッシュ一覧がReleaseに自動登録されます。

このワークフローは**コミット済みの実行ファイルの梱包・配布**を担当します。コンパイルは実行しません。ソースだけを更新しても実行ファイルは変わらないため、タグを付ける前に更新版の実行ファイルもコミットしてください。ZIPに入るREADMEも、そのタグに保存した各版のものです。

タグ形式は `v1.1.0` のような `v数字.数字.数字` です。`v1.1.0-rc.1` などのプレリリースにも対応し、その場合はGitHubのPre-releaseとして登録します。

## Releaseに登録するファイル

| ファイル | 内容 |
|---|---|
| `mandel-x68000.zip` | `mandel.x` とX68000版の `README.md` の2ファイル |
| `mandel-win11-x64.zip` | `mandel-win11.exe` とWindows版の `README.md` の2ファイル |
| `pcgbench-x68000.zip` | `pcgbench.x` とPCGベンチマークの `README.md` の2ファイル |
| `mandel.x` | X68000版の実行ファイル単体 |
| `mandel-win11.exe` | Windows版の実行ファイル単体 |
| `pcgbench.x` | PCGベンチマークの実行ファイル単体 |
| `release-SHA256SUMS.txt` | 上記6ファイルのSHA-256一覧（PCG追加前のタグは4ファイル） |

ZIP名はバージョンによらず固定です。トップREADMEの `releases/latest/download/...` リンクは、以後の安定版Releaseも自動的に参照します。従来の `v1.0.0` のバージョン付きZIPとハッシュ一覧も保持しています。

ZIPはルート直下に2ファイルを置き、タイムスタンプと権限を固定して作成します。ZIP内の内容と元のGitオブジェクトが一致することを確認してから登録します。

Python・zlibの版が異なると、同じ内容でも圧縮後のZIPのバイト列は変わる場合があります。配布物の照合にはReleaseに添付した `release-SHA256SUMS.txt` を使用してください。

## 手動実行・作成のみの確認

1. Actionsの **Release packages → Run workflow** を開き、ブランチに `main` を選びます。
2. `tag` に、既にGitHubへ送信したタグを指定します。自動化追加前の `v1.0.0` も指定できます。
3. `publish` を **false** にすると、テスト・ZIP作成・内容確認だけを実行します。Releaseへの登録は行いません。生成物は実行結果のArtifactsに14日間保存されます。
4. Releaseへ登録する場合は `publish` を **true** にします。

新しいバージョンタグをGitHubへ送信すると、自動公開が始まります。送信前に内容を確認したい場合は、ローカルでタグを付け、下記のスクリプトを `--publish` なしで実行してZIPを確認してからタグを送信してください。

GitHub CLIからも実行できます。

```sh
# 作成・確認のみ
gh workflow run release.yml --ref main -f tag=v1.1.0 -f publish=false

# Releaseへ登録
gh workflow run release.yml --ref main -f tag=v1.1.0 -f publish=true
```

同じReleaseを再実行した場合、内容が一致する既存添付は保持し、不足分だけを追加します。名前が同じで内容が異なる添付がある場合は、上書きせずにエラーで止まります。その場合は内容を確認し、更新版には新しいタグを使ってください。既存のRelease本文は変更しません。新しいReleaseの場合は配布ファイルの説明も自動生成します。

## ローカルから同じ処理を実行する

Python 3.10以降とGitを使用します。公開する場合はGitHub CLIも必要です。スクリプトの追加パッケージは不要です。

```sh
python -m unittest discover -s tools -p test_release.py -v
python tools/release.py --tag v1.1.0 --output dist

# gh auth login 済みの環境から公開する場合
python tools/release.py --tag v1.1.0 --output dist --publish
```

ローカル実行でも作業フォルダーの編集中ファイルは使わず、タグに保存したファイルを読み取ります。公開時はリモートタグのコミットとの一致を確認します。生成先の `dist/` はGit管理から除外しています。

## 自動化の検証記録

2026年11月29日に、ローカルとGitHub Actionsで5件のテストを通しました。タグの内容を使うこと、ZIP内容・再現性、無効タグの拒否、既存添付の照合・保持、初回Release作成のコマンド分岐を検証しています。

- [公開なしの実行](https://github.com/Ryuji-Murata-1231/X68000-TEST/actions/runs/46267856744)：テスト、ZIP作成、Actions成果物保存が成功。
- [公開ありの実行](https://github.com/Ryuji-Murata-1231/X68000-TEST/actions/runs/46267918087)：既存の `v1.0.0` に固定名ZIP2本と `release-SHA256SUMS.txt` を追加。従来の添付5件は同じIDのまま保持。
- 同じ公開あり実行を再実行し、追加0件で成功。新規Release作成の分岐は自動テストで確認し、検証用の新しいバージョンは公開していません。
- 最新Releaseのリンクから5ファイルをダウンロードし、Release側のSHA-256と照合。両ZIPの実行ファイル・READMEが `v1.0.0` のGitオブジェクトと一致し、ハッシュ一覧4件とも一致することを確認。

参考：[GitHub Actionsの手動実行](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manually-run-a-workflow)、[GitHub CLIのRelease作成](https://cli.github.com/manual/gh_release_create)。

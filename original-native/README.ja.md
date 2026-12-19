# PvZ 2 SHUTTLE 26.11.1 t3 デスクトップ版

[English](README.en.md) · [简体中文](README.zh-CN.md) · **日本語**

**[t3 をダウンロード](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t3)** · 26.11.1 の APK と 460.9 の OBB をお持ちの場合は標準版を選べます。完全オフライン版には両方のファイルが含まれています。

Windows x64 と Intel Mac は初回起動時から署名を確認して変換済みのコードを読み込みます。Windows ARM64 と Apple シリコンではゲームコードを直接実行します。戦闘中に `A` を押すとアイテムをまとめて回収できます。

**t3 の変更点** Windows x64 と Intel Mac でショップを開くと強制終了する既知の問題を修正しました。メモリに余裕がない場合は、ランチャーで「低内存模式」を選択してください。標準画質、上限 30 FPS で動作し、テクスチャの展開に使うメモリを抑えます。チェックを外すと通常の設定に戻せます。

**オンラインサービスの障害** テスト時に 26.11 の設定とステージのリクエストはウェブページに転送され、メインデータの取得は HTTP 500 で失敗しました。無効なデータは破棄し、有効なキャッシュを保持します。手元のオフラインコンテンツはプレイできます。新規ダウンロードとオンラインイベントにはサーバーの復旧が必要です。完全オフライン版に含まれるゲームデータは APK と OBB です。

原作 [Plants vs. Zombies 2](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) は PopCap Games 開発、EA 発売 · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) は李子、华人天下游、明非的小樱花（CZ）が制作 · [デスクトップ版と各コンポーネントの作者](CREDITS.md)

![古代エジプトの 5 日目。最上段にヒマワリを植えた場面](screenshots/egypt-day-5.jpg)

## ダウンロード

| お使いのパソコン | 標準版 | 完全オフライン版 |
| --- | --- | --- |
| Windows 10 / 11 · Intel / AMD x64 | [.exe · 401.4 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) | [.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64.exe) + [-1.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-1.bin) + [-2.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-2.bin) · 2.48 GB |
| Windows 10 / 11 · ARM64（Snapdragon など） | [.exe · 297.2 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) | [.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64.exe) + [-1.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-1.bin) + [-2.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-2.bin) · 2.38 GB |
| Apple M シリーズ搭載 Mac · macOS 14 以降 | [.pkg · 12.4 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg) | [.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg) · 2.09 GB |
| Intel 搭載 Mac · macOS 15 以降 | [.pkg · 102.7 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg) | [.dmg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.dmg) + [.002.dmgpart](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.002.dmgpart) · 2.18 GB |

**自分の環境に合う行からどちらか一方を選びます。** Windows の完全オフライン版は `.exe` と **2 個の `.bin`** を同じフォルダに保存し、名前を変えずに `.exe` を実行します。Apple シリコン版は `.pkg` を開きます。Intel Mac 版は `.dmg` と `.002.dmgpart` を同じフォルダに置き、`.dmg` を開いて中のインストーラーを実行します。[SHA-256 チェックサム](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t3/SHA256SUMS.txt)

t1 または t2 から更新する場合は、セーブをバックアップしてゲームを終了し、ランチャーで更新を確認するか、上の表から手動でインストールしてください。

**r9 または r9.2 からの更新**ではセーブをバックアップし、ゲームを終了して t3 を手動でインストールしてください。Windows では元のインストール先を選ぶと検証済みのデータを再利用できます。以前のランチャーは `t3` タグを認識しない場合があります。

Windows では「設定 → システム → バージョン情報」の「システムの種類」を確認してください。Mac では「 → この Mac について」でチップまたはプロセッサを確認できます。

## ハードウェアと空き容量

| OS と 64 ビット CPU | グラフィックス API | 推奨メモリ | ダウンロード前の推奨空き容量 |
| --- | --- | ---: | ---: |
| Windows 10 / 11 · Intel または AMD x64 | Direct3D 11 | 16 GB | 8 GB |
| Windows 10 / 11 · ARM64 | Direct3D 11 | 8 GB | 6 GB |
| macOS 14 以降 · Apple M シリーズ | Metal | 8 GB | 6 GB |
| macOS 15 以降 · Intel x86_64 | Metal で画面を作成できない場合は OpenGL を試行 | 16 GB | 10 GB |

CPU に合うインストーラーと、表の API に対応した GPU とドライバーが必要です。32 ビット版はありません。メモリと空き容量は新規インストール時の目安です。メモリとビデオメモリの最低容量は未確認です。

- インストール後の APK と OBB は合計約 2.15 GB です。本体とダウンロード、一時ファイルの空き容量も必要です。標準版は選択したファイルをコピーし、元のファイルを残します。
- Intel Mac ではシステムディスクに一時ファイルとスワップ用の空きも必要です。

## インストールと起動

Windows のスタートメニューまたは Mac の「アプリケーション」から **PvZ 2 SHUTTLE** を開きます。ランチャーで解像度とフレームレート上限を選び、ゲームを開始します。セーブ管理、公式のお知らせ、GitHub の更新確認も利用できます。

Windows はどちらの版にも WebView2 のインストーラーが含まれ、必要に応じて実行されます。下の動画は標準版の手順です。

標準版を新規にインストールする際は 26.11.1 の APK と main.460 OBB を選択してください。両方のファイルを検証し、460.1 または 460.2 のコピーを端末上で 460.9 に更新できます。

<details>
<summary>初回インストールの手順を見る · 1 分</summary>

![初回インストールの手順を見る · 1 分](guides/install.ja.webp)

[MP4 をダウンロード](https://github.com/MosesMuxiXie/pvz2-shuttle-native/raw/refs/tags/original-native-26.11.1-r4/original-native/guides/install.ja.mp4) · Windows の手順は 0:15、Mac は 0:38 からです。

</details>

Android 版のアイコンは選んだ APK から読み込みます。Windows ではスタートメニューとゲームウィンドウに、Mac では起動中の Dock と `~/Applications` 内の起動用エイリアスに表示されます。

Mac アプリにはアドホック署名を使用しています。インストーラーは未署名・未公証です。

## 起動時のログ

強制終了した場合は、端末内の `shuttle-startup.log`、`shuttle-runtime.log`、`shuttle-memory.log`、`shuttle-network.log`、`shuttle-last-session.json` と、作成されていれば `shuttle-crash.log` を保管してください。再起動後は `shuttle-startup.previous.log` も確認してください。

ランチャーでログを開いたり、診断の概要を端末に書き出したりできます。Windows で更新に失敗した場合は `shuttle-launcher.log` も確認してください。

| 環境 | ログの場所 |
| --- | --- |
| Windows x64 / ARM64 | `%LOCALAPPDATA%\PvZ2SHUTTLE\OriginalNative` |
| Intel Mac / Apple シリコン搭載 Mac | Finder で `⌘⇧G` を押し、`~/Library/Logs/PvZ2SHUTTLE-OriginalNative/` を入力します。エラー画面の **Show Log** からも開けます。 |

Windows ではゲームの開始時にログを作成します。古いログが使用中の場合は `shuttle-startup.fallback.log` を確認してください。ログは自動送信されません。共有する前にユーザー名やパスなどの個人情報を確認してください。

## Android のセーブデータを引き継ぐ

Windows ではゲームを終了し、スタートメニューから **SHUTTLE Save Management** を開きます。Mac ではゲームメニューの **Save Management…** を選び、再起動します。

**Restore Save** で `pp.dat`、`ppshuttle.dat`、または `pp.dat.bak` を選ぶと、その続きから遊べます。復元前のセーブは `pp.before-import.dat` に保存されます。現在の進行状況を書き出すには **Back Up Save** を選びます。

## 操作

- クリックでタップ、ドラッグでスワイプします。
- **Mac のフルスクリーン** — メニューバーの **Window → Enter Full Screen** を選ぶか、`Control-Command-F` を押します。ゲーム画面がディスプレイ全体に広がり、ポインター操作も連動します。

| キー | 操作 |
| --- | --- |
| `1` `2` `3` `4` | 上から 1～4 番目のカードを選択 |
| `Q` `W` `E` `R` | 上から 5～8 番目のカードを選択 |
| `A` | バトル中にサン、コイン、ジェム、プラントフード、芽をまとめて回収（t1 から） |
| `F` | プラントフードを選択 |
| `D` | シャベルを選択 |
| `V` | 早送りを切り替え |
| `Space` | 一時停止メニューを開く |
| `Enter` | ポインターの位置をタップ |
| `Esc` | Android の「戻る」 |

A を押すたびに一度だけ回収します。一時停止中や文字入力中は無効です。ほかのキーは r8 から使えます。テンキーの `1～8` でもカードを選べます。カードと道具は固定位置をタップするため、対応するボタンが表示されているときに使ってください。一時停止後はメニューから再開します。

次回だけ標準画質で遊ぶには、Windows の **SHUTTLE Settings** または Mac のゲームメニューで **High resolution (next launch)** をオフにします。

## Windows 11 x64 でのプレイ記録

Windows 11 x64 でショップの各カテゴリーと商品プレビュー、最初のステージのクリア、再起動後のロード、Android セーブの復元、ゾンボス戦を確認しました。Windows ARM64 と両 Mac 版のインストールと起動は GitHub Actions で検証しました。8 GB 端末での個別テストは行っていません。 [t3 の検証記録（中国語）](RELEASE-t3.zh-CN.md)

![5 日目まで進んだ古代エジプトのマップ](screenshots/egypt-map.jpg)

[ビルドと検証記録](README.md) · [ライセンス](licenses/)

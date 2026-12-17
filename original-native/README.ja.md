# PvZ 2 SHUTTLE 26.11.1 デスクトップ版

[English](README.en.md) · [简体中文](README.zh-CN.md) · **日本語**

同梱版には 26.11.1 の APK と 460.9 の OBB が含まれます。 [すべてのダウンロード](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-r9.2)

原作 [Plants vs. Zombies 2](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) は PopCap Games 開発、EA 発売 · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) は李子、华人天下游、明非的小樱花（CZ）が制作 · [デスクトップ版と各コンポーネントの作者](CREDITS.md)

![古代エジプトの 5 日目。最上段にヒマワリを植えた場面](screenshots/egypt-day-5.jpg)

## ダウンロード

| お使いのパソコン | インストーラー |
| --- | --- |
| Windows 10 / 11 · Intel または AMD の 64 ビット CPU | [Windows-x64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-Windows-x64.exe) |
| Windows 10 / 11 · Snapdragon などの ARM64 CPU | [Windows-arm64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-Windows-arm64.exe) |
| Apple M シリーズ搭載 Mac · macOS 14 以降 | [macOS-arm64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg) |
| Intel 搭載 Mac · macOS 15 以降 | [macOS-x86_64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9.2/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.pkg) |

Windows では「設定 → システム → バージョン情報」の「システムの種類」を確認してください。Mac では「 → この Mac について」でチップまたはプロセッサを確認できます。

## ハードウェアと空き容量

| OS と 64 ビット CPU | グラフィックス API | 推奨メモリ | ダウンロード前の推奨空き容量 |
| --- | --- | ---: | ---: |
| Windows 10 / 11 · Intel または AMD x64 | Direct3D 11 | 16 GB | 8 GB |
| Windows 10 / 11 · ARM64 | Direct3D 11 | 8 GB | 6 GB |
| macOS 14 以降 · Apple M シリーズ | Metal | 8 GB | 6 GB |
| macOS 15 以降 · Intel x86_64 | Metal で画面を作成できない場合は OpenGL を試行 | 16 GB | 10 GB |

CPU に合うインストーラーと、表の API に対応した GPU とドライバーが必要です。32 ビット版はありません。メモリと空き容量は新規インストール時の目安です。メモリとビデオメモリの最低容量は未確認です。

- 同梱版のダウンロードに約 2.2 GB、インストール後の APK と OBB に合計約 2.15 GB を使います。表の空き容量には両方のほか、本体、一時ファイル、キャッシュも含みます。標準版は選択した元ファイルを残してコピーを作成します。
- Windows x64 と Intel Mac は初回起動時にコードを変換します。Windows x64 での実測例では変換キャッシュ約 0.50 GB を含めて 2.85 GB でした。Intel Mac はシステムディスクに一時ファイルとスワップ用の空きも必要です。ARM64 版はどちらもゲームコードを直接実行します。

## インストールと起動

Windows のスタートメニューまたは Mac の「アプリケーション」から **PvZ 2 SHUTTLE** を開きます。ランチャーで解像度とフレームレート上限を選び、ゲームを開始します。セーブ管理、公式のお知らせ、GitHub の更新確認も利用できます。

Intel Mac と Windows x64 では、初回起動時にゲームコードを変換するため、数分かかることがあります。進行状況が表示されている間はウィンドウを閉じずにお待ちください。次回からはキャッシュを使用します。

Windows に互換性のある WebView2 Runtime がない場合、インストーラーが Microsoft から自動でダウンロードします。下の動画は標準版の説明です。

Mac 標準版では、展開した 26.11.1 APK と main.460 OBB を選択します。r8 は SHA-256 で識別し、460.1 と 460.2 のコピーをこの端末で 460.9 に更新します。上の同梱版ではファイルの選択は不要です。

<details>
<summary>初回インストールの手順を見る · 1 分</summary>

![初回インストールの手順を見る · 1 分](guides/install.ja.webp)

[MP4 をダウンロード](https://github.com/MosesMuxiXie/pvz2-shuttle-native/raw/refs/tags/original-native-26.11.1-r4/original-native/guides/install.ja.mp4) · Windows の手順は 0:15、Mac は 0:38 からです。

</details>

Android 版のアイコンは選んだ APK から読み込みます。Windows ではスタートメニューとゲームウィンドウに、Mac では起動中の Dock と `~/Applications` 内の起動用エイリアスに表示されます。

Mac アプリにはアドホック署名を使用しています。インストーラーは未署名・未公証です。

## 起動時のログ

診断機能を含むビルドでは、起動の各段階、アーキテクチャ、エラーと実行時の出力を端末に記録します。起動に失敗したら `shuttle-startup.log` を保管してください。一度再起動した場合は、同じフォルダの `shuttle-startup.previous.log` を確認してください。

Intel Mac 向け r9.2 では guest stub ページ書き込み後に命令キャッシュをフラッシュします。Intel の初回起動、キャッシュ起動、オフラインインストール後の起動テストに合格しました。今回は Intel の起動修正リリースです。初回起動時のゲームコード翻訳は引き続き行われ、最低要件は引き下げていません。r9 の旧ランチャーでは小数点付きの r9.2 を認識できない場合があるため、アップグレード時は上記の Intel Mac インストーラーを直接ダウンロードしてください。

| 環境 | ログの場所 |
| --- | --- |
| Windows x64 / ARM64 | `ShuttleNative.exe` のあるインストール先。既定は `%LOCALAPPDATA%\Programs\PvZ2SHUTTLE-OriginalNative` です。 |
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
| `A` | バトル中にサン、コイン、ジェム、プラントフード、芽をまとめて回収（r10 から） |
| `F` | プラントフードを選択 |
| `D` | シャベルを選択 |
| `V` | 早送りを切り替え |
| `Space` | 一時停止メニューを開く |
| `Enter` | ポインターの位置をタップ |
| `Esc` | Android の「戻る」 |

A を押すたびに一度だけ回収します。一時停止中や文字入力中は無効です。ほかのキーは r8 から使えます。テンキーの `1～8` でもカードを選べます。カードと道具は固定位置をタップするため、対応するボタンが表示されているときに使ってください。一時停止後はメニューから再開します。

次回だけ標準画質で遊ぶには、Windows の **SHUTTLE Settings** または Mac のゲームメニューで **High resolution (next launch)** をオフにします。

## Windows 11 x64 でのプレイ記録

Android のバックアップを復元し、古代エジプトの 5 日目でヒマワリを植えました。再起動後も同じステージに入ることができ、コインは 5,690 枚でした。Windows ARM64 はバイナリのアーキテクチャを、Mac 版 2 種はインストールを確認しました。Windows 10、Windows ARM64、Mac での実プレイは未確認です。

![5 日目まで進んだ古代エジプトのマップ](screenshots/egypt-map.jpg)

[ビルドと検証記録](README.md) · [ライセンス](licenses/)

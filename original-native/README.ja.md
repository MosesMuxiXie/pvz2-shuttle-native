# PvZ 2 SHUTTLE 26.11.1 デスクトップ版

[English](README.en.md) · [简体中文](README.zh-CN.md) · **日本語**

Android 版 SHUTTLE をパソコンで遊べます。26.11.1 の APK と 460.9 の OBB をご用意ください。

原作 [Plants vs. Zombies 2](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) は PopCap Games 開発、EA 発売 · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) は李子、华人天下游、明非的小樱花（CZ）が制作 · [デスクトップ版と各コンポーネントの作者](CREDITS.md)

![古代エジプトの 5 日目。最上段にヒマワリを植えた場面](screenshots/egypt-day-5.jpg)

## ダウンロード

| お使いのパソコン | インストーラー |
| --- | --- |
| Windows 10 / 11 · Intel または AMD の 64 ビット CPU | [Windows-x64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r4/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) |
| Windows 10 / 11 · Snapdragon などの ARM64 CPU | [Windows-arm64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r4/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) |
| Apple M シリーズ搭載 Mac · macOS 14 以降 | [macOS-arm64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r4/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg) |
| Intel 搭載 Mac · macOS 15 以降 | [macOS-x86_64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r4/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg) |

Windows では「設定 → システム → バージョン情報」の「システムの種類」を確認してください。Mac では「 → この Mac について」でチップまたはプロセッサを確認できます。 [4 種類のインストーラー](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-r4)

## インストールと起動

<details>
<summary>初回インストールの手順を見る · 1 分</summary>

![初回インストールの手順を見る · 1 分](guides/install.ja.webp)

[MP4 をダウンロード](https://github.com/MosesMuxiXie/pvz2-shuttle-native/raw/refs/tags/original-native-26.11.1-r4/original-native/guides/install.ja.mp4) · Windows の手順は 0:15、Mac は 0:38 からです。

</details>

Android 端末から APK と `main.460.com.ea.game.pvz2_shu.obb` をコピーします。

- **Windows** — インストーラーを実行し、両方のファイルを選びます。完了後、スタートメニューからゲームを起動します。
- **Mac** — `.pkg` をインストールし、「アプリケーション」から **PvZ 2 SHUTTLE** を開きます。初回起動時に両方のファイルを選びます。

Android 版のアイコンは選んだ APK から読み込みます。Windows ではスタートメニューとゲームウィンドウに、Mac では起動中の Dock と `~/Applications` 内の起動用エイリアスに表示されます。

Windows x64 は初回起動時にゲームコードを変換するため、数分かかることがあります。

OBB が読み込めない場合は、バージョンが 460.9 か確認してください。Android 版では更新後も同じファイル名を使います。 [OBB の確認方法](installer/README.md)

Mac アプリにはアドホック署名を使用しています。インストーラーは未署名・未公証です。

## 起動時のログ

診断機能を含むビルドでは、起動の各段階、アーキテクチャ、エラーと実行時の出力を端末に記録します。起動に失敗したら `shuttle-startup.log` を保管してください。一度再起動した場合は、同じフォルダの `shuttle-startup.previous.log` を確認してください。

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
- 戦闘中は `1`～`8` でカード、`S` でシャベルを選びます。スペースキーでポインターの位置をタップします。
- 一時停止ボタンが見えているときは `P` で一時停止できます。`Esc` は Android の「戻る」に相当します。
- **Mac のフルスクリーン** — メニューバーの **Window → Enter Full Screen** を選ぶか、`Control-Command-F` を押します。ゲーム画面がディスプレイ全体に広がり、ポインター操作も連動します。

次回だけ標準画質で遊ぶには、Windows の **SHUTTLE Settings** または Mac のゲームメニューで **High resolution (next launch)** をオフにします。

## Windows 11 x64 でのプレイ記録

Android のバックアップを復元し、古代エジプトの 5 日目でヒマワリを植えました。再起動後も同じステージに入ることができ、コインは 5,690 枚でした。Windows ARM64 はバイナリのアーキテクチャを、Mac 版 2 種はインストールを確認しました。Windows 10、Windows ARM64、Mac での実プレイは未確認です。

![5 日目まで進んだ古代エジプトのマップ](screenshots/egypt-map.jpg)

[ビルドと検証記録](README.md) · [ライセンス](licenses/)

# PvZ 2 SHUTTLE 26.11.1 t1 デスクトップ版

[English](README.en.md) · [简体中文](README.zh-CN.md) · **日本語**

**[t1 をダウンロード](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1)** · 26.11.1 の APK と 460.9 の OBB をお持ちの場合は標準版を選べます。完全オフライン版には両方のファイルが含まれています。

Windows x64 と Intel Mac は初回起動時から署名を確認して変換済みのコードを読み込みます。Windows ARM64 と Apple シリコンではゲームコードを直接実行します。戦闘中に `A` を押すとアイテムをまとめて回収できます。

原作 [Plants vs. Zombies 2](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) は PopCap Games 開発、EA 発売 · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) は李子、华人天下游、明非的小樱花（CZ）が制作 · [デスクトップ版と各コンポーネントの作者](CREDITS.md)

![古代エジプトの 5 日目。最上段にヒマワリを植えた場面](screenshots/egypt-day-5.jpg)

## ダウンロード

| お使いのパソコン | 標準版 | 完全オフライン版 |
| --- | --- | --- |
| Windows 10 / 11 · Intel / AMD x64 | [.exe · 437.5 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) | [.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64.exe) + [-1.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-1.bin) + [-2.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-2.bin) · 2.57 GB |
| Windows 10 / 11 · ARM64（Snapdragon など） | [.exe · 297.7 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) | [.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64.exe) + [-1.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-1.bin) + [-2.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-2.bin) · 2.43 GB |
| Apple M シリーズ搭載 Mac · macOS 14 以降 | [.pkg · 12.3 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg) | [.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg) · 2.09 GB |
| Intel 搭載 Mac · macOS 15 以降 | [.pkg · 102.1 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg) | [.dmg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.dmg) + [.002.dmgpart](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.002.dmgpart) · 2.18 GB |

**自分の環境に合う行からどちらか一方を選びます。** Windows の完全オフライン版は `.exe` と **2 個の `.bin`** を同じフォルダに保存し、名前を変えずに `.exe` を実行します。Apple シリコン版は `.pkg` を開きます。Intel Mac 版は `.dmg` と `.002.dmgpart` を同じフォルダに置き、`.dmg` を開いて中のインストーラーを実行します。[SHA-256 チェックサム](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/SHA256SUMS.txt)

**r9 または r9.2 からの更新**ではセーブをバックアップし、ゲームを終了して t1 を手動でインストールしてください。Windows では元のインストール先を選ぶと検証済みのデータを再利用できます。以前のランチャーは `t1` タグを認識しない場合があります。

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

t1 では、起動の各段階、アーキテクチャ、エラーと実行時の出力を端末に記録します。起動に失敗したら `shuttle-startup.log` を保管してください。一度再起動した場合は、同じフォルダの `shuttle-startup.previous.log` を確認してください。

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

Windows 11 x64 ではオフラインプレイ、ステージクリア、リザルト表示、再起動後のセーブ読み込みを確認しました。Windows ARM64、Apple シリコン、Intel Mac はインストール、起動、詳細ログを確認しました。これらの環境でのステージ実プレイと 8 GB 端末での個別テストは行っていません。

![5 日目まで進んだ古代エジプトのマップ](screenshots/egypt-map.jpg)

[ビルドと検証記録](README.md) · [ライセンス](licenses/)

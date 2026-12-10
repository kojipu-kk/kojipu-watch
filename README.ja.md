# Kojipu Watch

[English](README.md) | **日本語**

**Pebble Time 2** と **Pebble Round 2** 向けのワールドタイム・ウォッチフェイスです。

<p align="center"><img src="store/banner-emery.png" alt="Kojipu Watch" width="720"></p>

<table align="center"><tr>
<td align="center"><img src="store/emery-glance.gif" width="200" alt="手首を振ると: グランス"><br><sub>手首を振ると: グランス</sub></td>
<td align="center"><img src="store/emery-faces.gif" width="200" alt="1 つのウォッチフェイスで 10 の文字盤"><br><sub>1 つのウォッチフェイスで 10 の文字盤</sub></td>
<td align="center"><img src="store/gabbro-glance.gif" width="200" alt="Pebble Round 2 では"><br><sub>Pebble Round 2 では</sub></td>
</tr></table>

> **バージョン 2.0** が最初の公開リリースです。1.x は開発者の個人用ビルドで、公開されていません。

## このウォッチフェイスについて

Kojipu Watch は、もともと個人用に作られたウォッチフェイスです。KOJIPU の開発者が自分の
ために作り、その後、ほかの人にも使ってもらえるようにオープンソースとして公開することに
しました。コードの作成には AI の支援を受けましたが、デザインには使っていません。デザインの
アイデアはすべてオリジナルです。フォントは 1 文字ずつ、1 ピクセルずつ手作業でデザインした、
このウォッチフェイス専用のものです。独自のアイコンと 3 つのサイズを持ち、すべての文字が
文字盤の行の高さに合わせて作られています。

日本で KOJIPU がデザイン・制作しました。

## 文字盤

作れる文字盤の例です。それぞれレイアウト、都市、色が違います。

<table align="center"><tr><td align="center"><img src="store/screenshots/emery-01.png" width="200" alt="Everyday"><br><sub>Everyday</sub></td><td align="center"><img src="store/screenshots/emery-02.png" width="200" alt="Matrix"><br><sub>Matrix</sub></td><td align="center"><img src="store/screenshots/emery-03.png" width="200" alt="Ember"><br><sub>Ember</sub></td><td align="center"><img src="store/screenshots/emery-04.png" width="200" alt="Amber terminal"><br><sub>Amber terminal</sub></td></tr></table>
<table align="center"><tr><td align="center"><img src="store/screenshots/emery-05.png" width="200" alt="Racing red"><br><sub>Racing red</sub></td><td align="center"><img src="store/screenshots/emery-06.png" width="200" alt="Sunset"><br><sub>Sunset</sub></td><td align="center"><img src="store/screenshots/emery-07.png" width="200" alt="Ocean"><br><sub>Ocean</sub></td></tr></table>
<table align="center"><tr><td align="center"><img src="store/screenshots/emery-08.png" width="200" alt="Paper"><br><sub>Paper</sub></td><td align="center"><img src="store/screenshots/emery-09.png" width="200" alt="Trail"><br><sub>Trail</sub></td><td align="center"><img src="store/screenshots/emery-10.png" width="200" alt="Ice"><br><sub>Ice</sub></td></tr></table>

## カスタマイズ

文字盤のほとんどすべてを変更できます。プリセットごとに文字盤全体(レイアウト、項目、都市、色)を
保存でき、最大 10 個のプリセットを切り替えて使えます。

### レイアウト

- 上から下まで 8 行を自由に並べられます
- 時刻は大きくも小さくも表示できます。現在地の時刻、ホームの時刻、または特定の都市の時刻を選べます
- **時刻の行**は最大 7 つ。ほかの都市の時刻をコードと一緒に表示し、その都市の天気、昼と夜、
  午前と午後、または日付が違うときの +1/−1 を添えられます
- **場所の天気**は最大 4 つ。都市の天気、天候、気温を表示します
- **現在地の天気**、**次の予定**、**通知**、**自由なテキスト**の行
- **スロット行**: 47 の項目から 1〜3 個を横に並べた行を、好きなだけ置けます

### 項目

- **日付:** 曜日、日付、曜日と月(短い形と長い形)、日、ISO 週番号、年、完全な日付、ISO 形式の日付
- **時刻:** コンパクトなタイムゾーン(最大 6 つ)、自分のラベル付きの日付までのカウントダウン
- **天気:** アイコン、天候、気温、日の出と日の入り、今日の最高と最低気温、降水確率、
  大気質(ヨーロッパまたはアメリカの基準)。天気の行に雨の予報を表示し、振動で知らせることもできます。
  晴れの日には笑顔の太陽も選べます
- **ヘルス:** 歩数、距離、カロリー、睡眠、深い睡眠、活動時間、心拍数(グランス中はリアルタイム)、
  平均心拍数、心拍数の範囲、いつもの歩数、歩数の目標、目標までの残り歩数
- **スマートフォン:** 次の予定と開始前の振動(最大 1 時間前)、最新のアプリとタイトル付きの通知
  (Android)、バッテリー、Bluetooth・おやすみモード・充電のステータスアイコン
- **自分の項目:** アイコンと最大 50 文字のバッジ(長いときはスクロールします)

### 色

- 背景 8 色とアクセント 35 色。読みやすい組み合わせだけを選べます
- 自分の色も使えます: 背景、文字、アクセントをウォッチの 64 色から自由に選べます
- **自動で変わる**アクセント:
  - **1 時間ごと:** 毎時新しい色に変わり、同じ色が続くことはありません。好きでない色は外せます
  - **時間帯で:** 夜明け、昼、夕方、夜
  - **外の気温で:** 0 °C 未満から 32 °C 以上までの 6 段階
- すべての文字をアクセントカラーにしたり、コロンをアクセントカラーにしたり、コロンを点滅させたりできます

### 手首を振るだけで

**グランス**は 15 秒から 3 分間、次の情報を表示します:

- 秒
- リアルタイムの心拍数
- バッテリー残量
- その日の天気の詳細
- 長い文字のスクロール

毎分ちょうどに軽く振動するので、画面を見なくても短いタイマーとして使えます。

### バッテリー

- 秒の表示: オフ、グランス中だけ、常に
- おやすみモード中は**静かに**: 秒と心拍数を止め、スマートフォンからの更新も減らします
- バッテリーが 10、20、30% を下回ると**省電力モード**: 動きを抑えつつ、グランスはそのまま使えます
- 天気、心拍数、ヘルス項目の更新間隔を選べます。スマートフォンは変わったデータだけを送ります

### 単位と細部

12/24 時間表示、°C/°F、日付の順序はスマートフォンの設定に合わせるか、自分で選べます。ほかにも次を選べます:

- 先頭のゼロ(09:05 または 9:05)
- 時刻の中央揃え
- バッテリーのアイコン表示と数字表示
- 一部の項目でアイコンの代わりに文字を表示

すべての設定は Pebble アプリの設定画面から、英語または日本語で行えます。変更はその場で
プレビューされ、行ごとに設定を開けます。

<table align="center"><tr>
<td align="center"><img src="docs/images/settings-main.png" width="300" alt="設定画面: ライブプレビュー、プリセット、色"><br><sub>設定画面: ライブプレビュー、プリセット、色</sub></td>
<td align="center"><img src="docs/images/settings-row.png" width="300" alt="時刻の行: コード、都市、タイムゾーン、天気"><br><sub>時刻の行: コード、都市、タイムゾーン、天気</sub></td>
</tr></table>

「次の予定」の行はスマートフォンのカレンダーを読み込みます。自分でビルドする場合は、自分の
サーバーから読み込むこともできます。[独自のカレンダーサーバー](docs/calendar-server.ja.md)をご覧ください。

## フォント

4 つのサイズのすべての文字と、すべてのアイコンです。文字では 1 マスがウォッチの 1 ピクセル、
赤い線がベースラインです。アイコンはウォッチ上ではその 2 倍の大きさで描かれます。マップは
`python3 tools/fontc.py map`(Pillow が必要)で作ります。

<p align="center"><a href="docs/images/font-map.png"><img src="docs/images/font-map.png" width="900" alt="Kojipu Watchface フォントのすべての文字とアイコン"></a></p>

## 対応機種

Pebble Time 2(`emery`、200×228、64 色)と Pebble Round 2(`gabbro`、260×260 の丸型、64 色、心拍センサーなし: 標準で 9 行)

## ビルド

[Pebble SDK](https://developer.repebble.com/) 4.x が必要です。

```sh
pebble build
pebble install --emulator emery     # 丸型は gabbro
```

スマートフォン側のテスト: `node test/settings.test.js`(`colors` と `tz` も同様)。

フォントは `fonts/*.txt` のピクセルデータから `tools/fontc.py build` でコンパイルします
(Python 3.12、`fonttools`、`freetype-py` が必要)。フォントを変更したら
`python3 tools/embed-fonts.py` を実行し、設定画面のプレビューにも反映してください。

### ツール

| スクリプト | 内容 |
|---|---|
| `tools/build.sh` | `.pbw` をビルドしてそのパスを表示します。ストア版、または `private/` があれば自分用のビルド |
| `tools/dev-run.sh` | ビルドして、起動中のエミュレータに再起動せずにインストールします。`shot` でスクリーンショット、`stop` で停止 |
| `tools/dev-screens.sh` | 「次の予定」の各状態のスクリーンショット(表示の確認用) |
| `tools/release.sh` | バージョンを上げ、フォントを確認し、一からビルドして、バージョンの変更をコミットします |
| `tools/store-assets.sh` | エミュレータから `store/` のアプリストア用スクリーンショット、GIF、バナーを作ります |
| `tools/store-icon.py` | `store/` のアプリストア用アイコンを作ります |
| `tools/fontc.py`、`tools/embed-fonts.py`、`tools/glyph-editor.py` | フォントのコンパイラ(`map` でフォントマップを描きます)、設定画面用のコピー、エディタ |

シェルスクリプトは Linux 用です。`pebble` が `PATH` にあるか、`private/env.sh` で設定してください。

## 自分用のビルド

ストア版と自分用のビルドは、1 つのウォッチに並べて入れられます。自分用のビルドは別のアプリ ID を
持つので設定も別に保たれ、ストア版にはないもの(自分のカレンダーサーバー、自分の文字盤を
標準にする設定)を入れられます。

1. `private.example/` を `private/` にコピーします。`.gitignore` に入っているので、中身はコミットされません。
2. `private/app.json` の `uuid` に新しいアプリ ID を設定します(`uuidgen` で作れます)。必要なら
   ウォッチに表示する `name` も設定します。
3. 必要なら、カレンダーサーバーを `private/config.js`(`config.example.js` の名前を変えたもの)に、
   そのホストを `app.json` に書きます
   ([独自のカレンダーサーバー](docs/calendar-server.ja.md))。自分の文字盤は `private/preset.js` に書きます。
4. これで `tools/build.sh` が自分用のビルドを作ります。チェックアウトを `temp/private-build/` に
   コピーし、`private/` の内容を反映してビルドします。チェックアウト自体は変更されず、`private/` が
   なければビルドには何も入りません。

`tools/release.sh` も同じように自分用のビルドをリリースします。`private/release-hook.sh` で
`.pbw` をスマートフォンが読み込める場所にコピーできます。

## フォルダの構成

| フォルダ | 内容 |
|---|---|
| `src/` | ウォッチフェイス(`c/`)、スマートフォン側(`pkjs/`)、設定画面(`config.html`) |
| `fonts/` | フォントのピクセルデータ(サイズごとに 1 つのテキストファイル)とアイコン |
| `resources/fonts/` | ウォッチフェイスが使うコンパイル済みのフォント |
| `tools/` | ビルド、エミュレータ、リリース、ストア用のスクリプトと、フォントのツール |
| `private.example/` | 自分用のビルドのひな形(無視される `private/` にコピーして使います) |
| `test/` | スマートフォン側のテスト |
| `docs/` | 独自のカレンダーサーバーなどのガイドと、README の画像 |
| `store/` | アプリストア用のスクリーンショット、GIF、バナー、説明文と、リリースノート |
| `.github/workflows/publish.yml` | ストア版をビルドし、Pebble アプリストアと GitHub に公開します(手動で開始) |

## フォントの編集

すべての文字とアイコンは `fonts/` にあるピクセルデータです。変更するにはグリフエディタを起動します。

```sh
python3 tools/glyph-editor.py
```

<p align="center"><img src="docs/images/glyph-editor.png" width="900" alt="グリフエディタ: フォントマップ、文字のピクセルグリッド、プレビュー"></p>

http://127.0.0.1:7642/ を開き、サイズまたはアイコンを選んでフォントマップの文字をクリックし、
ピクセルのグリッドをクリックまたはドラッグして描きます。右側のパネルで 1:1 と 1:2 の
プレビュー(単体とサンプル文字列)を確認できます。「Save」で `fonts/` に保存され、
「Build fonts」でフォントをコンパイルして設定画面にも反映します(上の 2 つのコマンドと同じ)。
その後、いつも通りビルドしてください。

## コントリビュート

プルリクエストを歓迎します。不具合の報告、アイデア、翻訳、共同での開発も大歓迎です。
[CONTRIBUTING.md](CONTRIBUTING.md)(英語)をご覧ください。

## プライバシー

アカウント、広告、トラッキングはありません。[プライバシーポリシー](PRIVACY.ja.md)をご覧ください。

## ライセンス

- **コード:** MIT ライセンス。[LICENSE](LICENSE) をご覧ください。
- **Kojipu Watchface フォント:** SIL Open Font License 1.1(予約フォント名「Kojipu Watchface」)。
  [fonts/OFL.txt](fonts/OFL.txt) をご覧ください。`resources/fonts/` のフォントと、
  `fonts/` のソースが対象です。

ライセンス本文は英語版が正式なものです。

## クレジット

- 天気データ: [Open-Meteo.com](https://open-meteo.com/)(CC BY 4.0)
- 大気質データ: [Copernicus CAMS](https://atmosphere.copernicus.eu/)(Open-Meteo 経由)
- 地図タイル: © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors

© 2026 KOJIPU K.K.

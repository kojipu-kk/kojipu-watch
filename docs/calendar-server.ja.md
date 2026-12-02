# 独自のカレンダーサーバー

[English](calendar-server.md) | **日本語**

「次の予定」の行は、標準ではスマートフォンのカレンダーを読み込みます。自分でビルドする場合は、
代わりに自分のサーバーから読み込むこともできます。サーバーがカレンダーを持ち、ウォッチには
表示する内容だけを送ります。このガイドは自分用のビルド(README の「自分用のビルド」)のためのものです。
ストア版のアプリは常にスマートフォンのカレンダーを使います。

## 1. ビルドにサーバーを設定する

`private/` フォルダ(`private.example/` からコピーしたもの)の `config.example.js` の名前を
`config.js` に変え、URL とトークンを設定します。

```js
module.exports = {
  CAL_URL: 'https://example.com/api/calendar/next',
  CAL_TOKEN: '長いランダムな秘密の文字列'
};
```

`private/` は `.gitignore` に入っています。トークンはカレンダーの鍵なので、どのリポジトリにも
入れないでください。自分用のビルドではトークンが `.pbw` の中に入るため、その `.pbw` は自分だけで
使ってください。`private/` のないビルドには入りません。

両方の値を設定すると、設定画面の「次の予定」に **カレンダー** の選択
(「このスマートフォン」または「自分のサーバー」、標準はサーバー)と、サーバーの場合は
**カレンダーの更新** の間隔が表示されます。

## 2. ホストを許可する

`private/app.json` の `domains` に自分のホストを追加し、`internetReason` でそのホストに触れます。
自分用のビルドがこれを Internet パーミッションに加えます。ウォッチフェイスが初めて接続するとき、
スマートフォンが許可を求めることがあります。

```json
{
  "uuid": "自分のアプリ ID",
  "domains": ["example.com"],
  "internetReason": "Weather, air quality and city search from Open-Meteo, calendar events from example.com, and map tiles from OpenStreetMap for the settings page"
}
```

その後 `tools/build.sh` でビルドし(`.pbw` のパスが表示されます)、ウォッチにインストールします。
Pebble アプリから行うか、アプリの開発者接続をオンにして
`pebble install --phone <スマートフォンの IP> <.pbw>` を使います。

## 3. サーバーの応答

スマートフォンは `CAL_URL` に `GET` を送り、`Authorization: Bearer <CAL_TOKEN>` ヘッダーを
付けます。トークンが違うときは `200` 以外を返してください。スマートフォンはウォッチに何も送らず、
ウォッチは手元のカレンダーをそのまま使います。

`200` の応答は 3 つの部分からなる JSON です。表示するものがない部分は `null` にします。

```json
{
  "cur":  { "title": "DESIGN REVIEW", "start": 1796187600, "end": 1796191200 },
  "next": { "title": "TEAM CALL",     "start": 1796194800, "end": 1796196600 },
  "tmr":  { "title": "HOLIDAY",       "start": 1796227200 }
}
```

| 部分 | 内容 |
|---|---|
| `cur` | いま行われている予定 |
| `next` | 次に始まる予定。始まって 2 分以内の予定はここに残してください。ウォッチが予定していた開始時の振動がそのまま届きます |
| `tmr` | 明日の終日の予定。`start` はその日が始まる現地の午前 0 時ですが、今から 24 時間以内に収めてください。ウォッチは 24 時間以内のものだけを表示します(時計が戻る夜に関係します) |

- 時刻は Unix 秒(UTC)です。
- タイトルは印字可能な ASCII 文字だけにし、サーバー側で 39 バイトまでに切ってください。
  ウォッチはそれ以上を保持せず、フォントにほかの文字はありません。大文字が最も読みやすくなります。
- ほかのフィールドは無視されるので、サーバー独自の項目を加えても構いません。

## 4. サーバーの概要

言語やホスティングは自由です。疑似コードで書くと次のようになります。

```text
GET /api/calendar/next を受けたら:
    Authorization ヘッダーが "Bearer " + TOKEN でなければ:
        401 を返す

    events = (現在 - 2 分) より後に終わり、明日の終わりより前に始まる
             カレンダーの予定(カレンダーの API または ICS フィード)、
             辞退した予定は除き、開始時刻の順に並べる

    cur  = start <= 現在 < end の最初の時刻付きの予定
    next = start > 現在 - 2 分 の最初の時刻付きの予定
    tmr  = 明日の最初の終日の予定

    200 で返す {
        cur:  cur  があれば { title: shorten(cur.title),  start, end }、なければ null,
        next: next があれば { title: shorten(next.title), start, end }、なければ null,
        tmr:  tmr  があれば { title: shorten(tmr.title),
                              start: min(明日の現地の午前 0 時, 現在 + 24 時間) }、なければ null
    }

shorten(title):
    約 20 文字に収まるなら: 大文字にして使う
    収まらなければ、任意の AI API で言語モデルに頼む:
        "Shorten this meeting title to at most 20 characters,
         capitals, no punctuation: <title>"
    印字可能な ASCII 文字だけを残し、39 バイトまでに切る
    同じタイトルを何度も頼まないよう、答えをタイトルごとにキャッシュする
```

トークンはサーバーのコードではなく、シークレットの保管場所に置いてください。

# Your own calendar server

**English** | [日本語](calendar-server.ja.md)

By default the Next meeting row reads the phone's calendar. A build of your own can read it
from a server instead: one that has your calendar and sends the watch only what it shows.
This guide is for your own build (README, "Your own build"). The store app always uses the
phone's calendar.

## 1. Point the build at your server

In your `private/` folder (copied from `private.example/`), rename `config.example.js` to
`config.js` and set your URL and token:

```js
module.exports = {
  CAL_URL: 'https://example.com/api/calendar/next',
  CAL_TOKEN: 'a long random secret'
};
```

`private/` is in `.gitignore`: keep it out of any repo, because the token is your calendar's key.
Your build puts the token inside its `.pbw`, so keep that `.pbw` to yourself. A build without
`private/` never contains it.

With both values set, the Next meeting sheet on the settings page shows a **Calendar** choice
(This phone or My server, the server by default) and, for the server, a **Calendar updates** interval.

## 2. Allow the host

Add your host to `domains` in `private/app.json`, and name it in `internetReason`. Your build
adds them to the Internet permission. The phone may ask you to approve the host the first time
the watchface reaches it.

```json
{
  "uuid": "your own app ID",
  "domains": ["example.com"],
  "internetReason": "Weather, air quality and city search from Open-Meteo, calendar events from example.com, and map tiles from OpenStreetMap for the settings page"
}
```

Then build with `tools/build.sh`, which prints the `.pbw`'s path, and install it on your watch:
through the Pebble app, or with `pebble install --phone <phone IP> <the .pbw>` while the app's
developer connection is on.

## 3. What the server answers

The phone sends a plain `GET` to `CAL_URL` with the header
`Authorization: Bearer <CAL_TOKEN>`. Answer anything but `200` when the token is wrong:
the phone then sends the watch nothing, and the watch keeps the calendar it has.

A `200` answer is JSON with three parts, each `null` when there is nothing to show:

```json
{
  "cur":  { "title": "DESIGN REVIEW", "start": 1796187600, "end": 1796191200 },
  "next": { "title": "TEAM CALL",     "start": 1796194800, "end": 1796196600 },
  "tmr":  { "title": "HOLIDAY",       "start": 1796227200 }
}
```

| Part | What it is |
|---|---|
| `cur` | The meeting happening now |
| `next` | The next meeting to start. Keep one that started under 2 minutes ago here, so a start buzz the watch already has planned still comes |
| `tmr` | Tomorrow's all-day event. `start` is the local midnight it begins, but no later than 24 hours from now: the watch shows it only within 24 hours (this matters on the night the clocks go back) |

- Times are Unix seconds (UTC).
- Titles are printable ASCII, cut to 39 bytes by the server: the watch keeps no more, and its font
  has no other characters. Capitals read best.
- Other fields are ignored, so the server may add its own.

## 4. A server, in outline

Any language and host will do. In pseudo-code:

```text
on GET /api/calendar/next:
    if the Authorization header is not "Bearer " + TOKEN:
        answer 401

    events = your calendar's events that end after (now - 2 minutes)
             and start before the end of tomorrow (its API, or an ICS feed),
             declined ones left out, sorted by start

    cur  = the first timed event where start <= now < end
    next = the first timed event with start > now - 2 minutes
    tmr  = tomorrow's first all-day event

    answer 200 with {
        cur:  cur  ? { title: shorten(cur.title),  start, end } : null,
        next: next ? { title: shorten(next.title), start, end } : null,
        tmr:  tmr  ? { title: shorten(tmr.title),
                       start: min(tomorrow's local midnight, now + 24 hours) } : null
    }

shorten(title):
    if title fits in about 20 characters: use it in capitals
    otherwise ask a language model, through any AI API:
        "Shorten this meeting title to at most 20 characters,
         capitals, no punctuation: <title>"
    keep only printable ASCII, cut to 39 bytes
    keep the answer in a cache by title, so each title is asked once
```

Keep the token in the server's secret store, not in its code.

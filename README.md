# Kojipu Watch

**English** | [日本語](README.ja.md)

A world-time watchface for the **Pebble Time 2**, the **Pebble Round 2** and the **Pebble 2 Duo**.

<p align="center"><img src="store/banner-emery.png" alt="Kojipu Watch" width="720"></p>

<table align="center"><tr>
<td align="center"><img src="store/emery-glance.gif" width="200" alt="A wrist shake: a Glance"><br><sub>A wrist shake: a Glance</sub></td>
<td align="center"><img src="store/emery-faces.gif" width="200" alt="Ten faces, one watchface"><br><sub>Ten faces, one watchface</sub></td>
<td align="center"><img src="store/gabbro-glance.gif" width="200" alt="On the Pebble Round 2"><br><sub>On the Pebble Round 2</sub></td>
</tr></table>

> **Version 2.0** is the first public release. The 1.x versions were the developer's private
> build and were never published.

## About

Kojipu Watch started as a personal watchface. The developer at KOJIPU built it for
their own wrist, then decided to open-source it so others could use it too. AI helped
with writing the code, but not with the design: every design idea is original. Every
glyph of the font was designed by hand, pixel by pixel, specially for this watchface.
It has its own icons and three sizes, and every glyph is fitted to the height of the
face's rows.

Designed and made in Japan by KOJIPU.

## Faces

Ten of the faces you can make, each with its own layout, cities and colours.

<table align="center"><tr><td align="center"><img src="store/screenshots/emery-01.png" width="200" alt="Everyday"><br><sub>Everyday</sub></td><td align="center"><img src="store/screenshots/emery-02.png" width="200" alt="Matrix"><br><sub>Matrix</sub></td><td align="center"><img src="store/screenshots/emery-03.png" width="200" alt="Ember"><br><sub>Ember</sub></td><td align="center"><img src="store/screenshots/emery-04.png" width="200" alt="Amber terminal"><br><sub>Amber terminal</sub></td></tr></table>
<table align="center"><tr><td align="center"><img src="store/screenshots/emery-05.png" width="200" alt="Racing red"><br><sub>Racing red</sub></td><td align="center"><img src="store/screenshots/emery-06.png" width="200" alt="Sunset"><br><sub>Sunset</sub></td><td align="center"><img src="store/screenshots/emery-07.png" width="200" alt="Ocean"><br><sub>Ocean</sub></td></tr></table>
<table align="center"><tr><td align="center"><img src="store/screenshots/emery-08.png" width="200" alt="Paper"><br><sub>Paper</sub></td><td align="center"><img src="store/screenshots/emery-09.png" width="200" alt="Trail"><br><sub>Trail</sub></td><td align="center"><img src="store/screenshots/emery-10.png" width="200" alt="Ice"><br><sub>Ice</sub></td></tr></table>

## Make it yours

Almost everything on the face can be changed. Each preset is a whole face (layout, items, cities
and colours), and you can keep up to ten presets and switch between them.

### Your layout

- Eight rows that you arrange yourself, top to bottom
- The time large or small. It can show your local time, your home time or a fixed city
- Up to 7 **time rows**: another city's time with its code, and its weather, day or night,
  AM/PM, or +1/−1 when its date differs from yours
- Up to 4 **place weather** rows: a city's weather, conditions and temperature
- The **weather here**, your **next meeting**, your **notifications** and a line of **your own text**
- **Slot rows**: 1, 2 or 3 items side by side, chosen from 47 items, on as many rows as you like

### Items

- **Date:** day, date, weekday and month (short or long), day of the month, ISO week, year,
  full date, ISO date
- **Time:** compact time zones (up to 6), a countdown to a date with your own label
- **Weather:** icon, conditions, temperature, sunrise and sunset, today's high and low,
  chance of rain, air quality (European or US scale); a rain warning on the weather row, with
  an optional buzz; a smiling sun on clear days if you like
- **Health:** steps, distance, calories, sleep, deep sleep, active time, heart rate (live during
  a Glance), average heart rate, heart rate range, a typical day's steps, a steps goal, steps left
- **Phone:** the next meeting with a warning buzz (up to an hour before), notifications with the
  latest app and title (Android), battery, and status icons for Bluetooth, Do Not Disturb and
  charging
- **Your own:** a badge with an icon and up to 50 characters, which scrolls when it is long

### Colours

- 8 backgrounds and 35 accent colours. Only combinations that read well are offered
- Or your own colours: any of the watch's 64 colours for the background, text and accent
- An accent that **changes by itself**:
  - **every hour:** a new colour each hour, never the same twice in a row; you can leave
    out colours you don't like
  - **by time of day:** dawn, day, evening and night
  - **by the outside temperature:** six steps, from below 0 °C to above 32 °C
- All text in the accent colour, colons in the accent, and a blinking colon

### A shake of the wrist

A **Glance** brings up, for 15 seconds to 3 minutes:

- seconds;
- live heart rate;
- the battery level;
- the day's weather details;
- long text scrolling into view.

A light buzz marks each full minute, so you can follow a short timer without looking.

### Battery

- Seconds off, only during a Glance, or always
- **Quiet** while Do Not Disturb is on: no seconds or heart rate, and fewer phone updates
- **Low power mode** below 10, 20 or 30% battery: the face slows down and keeps the Glance
- How often the weather, heart rate and health items update. The phone sends only what has
  changed

### Units and details

12 or 24 hours, °C or °F and the date order follow your phone, or you set them. You can also
choose:

- a leading zero (09:05 or 9:05);
- a centred clock;
- the battery as an icon or a number;
- letters instead of icons for some items.

Everything is set on the settings page in the Pebble app, in English or Japanese. It previews
the face as you go, and every row opens its own settings.

<table align="center"><tr>
<td align="center"><img src="docs/images/settings-main.png" width="300" alt="The settings page: a live preview, presets and colours"><br><sub>The settings page: a live preview, presets and colours</sub></td>
<td align="center"><img src="docs/images/settings-row.png" width="300" alt="A time row: its code, city, time zone and weather"><br><sub>A time row: its code, city, time zone and weather</sub></td>
</tr></table>

The Next meeting row reads the phone's calendar. A build of your own can read it from your
own server instead: see [Your own calendar server](docs/calendar-server.md).

## The font

Every glyph in all four sizes, and every icon. In the letters one square is one watch pixel and
the red line is the baseline; the icons are drawn at twice that size on the watch. The map is
made by `python3 tools/fontc.py map` (with Pillow installed).

<p align="center"><a href="docs/images/font-map.png"><img src="docs/images/font-map.png" width="900" alt="The Kojipu Watchface font: every glyph and icon"></a></p>

## Platforms

Pebble Time 2 (`emery`, 200×228, 64 colours), Pebble Round 2 (`gabbro`, 260×260 round, 64 colours, no heart rate sensor: 9 rows by default) and Pebble 2 Duo (`flint`, 144×168, black and white, no heart rate sensor: 6 rows, the rows it has no room for kept in the preset for larger watches).

## Building

You need the [Pebble SDK](https://developer.repebble.com/) 4.x.

```sh
pebble build
pebble install --emulator emery     # or gabbro, the round one
```

Tests for the phone side: `node test/settings.test.js` (also `colors` and `tz`).

The font is compiled from the pixel grids in `fonts/*.txt` by `tools/fontc.py build`,
which needs Python 3.12 with `fonttools` and `freetype-py`. After a font change, run
`python3 tools/embed-fonts.py` so the settings page previews the same glyphs.

### Tools

| Script | What it does |
|---|---|
| `tools/build.sh` | Builds the `.pbw` and prints its path: the store app, or your own build when `private/` exists |
| `tools/dev-run.sh` | Builds and installs to a running emulator without rebooting it; `shot` takes a screenshot, `stop` stops it |
| `tools/dev-screens.sh` | Screenshots of each Next meeting state, for checking the face |
| `tools/release.sh` | Bumps the version, checks the fonts, builds from scratch and commits the bump |
| `tools/store-assets.sh` | The appstore screenshots, GIFs and banner in `store/`, from the emulator |
| `tools/store-icon.py` | The appstore icons in `store/` |
| `tools/fontc.py`, `tools/embed-fonts.py`, `tools/glyph-editor.py` | The font: compiler (`map` draws the font map), settings-page copy, editor |

The shell scripts are written for Linux, with `pebble` on the `PATH` (or set up in `private/env.sh`).

## Your own build

The store app and your own build can live side by side on one watch. Yours has its own app ID,
so it keeps its own settings, and it can carry what the store app cannot: a calendar server of
your own and your own face as the defaults.

1. Copy `private.example/` to `private/`. It is in `.gitignore`, so nothing in it is committed.
2. In `private/app.json`, set `uuid` to a new app ID (`uuidgen` makes one), and optionally a
   `name` for the watch.
3. Optionally: your calendar server in `private/config.js` (renamed from `config.example.js`)
   and its host in `app.json`
   ([Your own calendar server](docs/calendar-server.md)); your face in `private/preset.js`.
4. `tools/build.sh` now builds your own: a copy of the checkout in `temp/private-build/`
   with `private/` applied. The checkout itself is never changed, and without `private/` the
   build has none of it.

`tools/release.sh` releases your build the same way; `private/release-hook.sh` can then copy
the `.pbw` where your phone picks it up.

## What's where

| Folder | What it holds |
|---|---|
| `src/` | The watchface (`c/`), the phone side (`pkjs/`) and the settings page (`config.html`) |
| `fonts/` | The font's pixel grids, one text file per size, plus the icons |
| `resources/fonts/` | The compiled fonts the watchface uses |
| `tools/` | The build, emulator, release and store scripts, and the font tools |
| `private.example/` | The start of your own build (copied to the ignored `private/`) |
| `test/` | Tests for the phone side |
| `docs/` | Guides, such as your own calendar server, and the README's images |
| `store/` | The appstore screenshots, GIFs and banner, the description and the release notes |
| `.github/workflows/publish.yml` | Builds the store app and publishes it to the Pebble appstore and GitHub, started by hand |

## Editing the font

Every glyph and icon is a pixel grid in `fonts/`. To change one, start the glyph editor:

```sh
python3 tools/glyph-editor.py
```

and open http://127.0.0.1:7642/ .

<p align="center"><img src="docs/images/glyph-editor.png" width="900" alt="The glyph editor: the font map, a glyph's pixel grid and its previews"></p>
 Pick a size or the icons, click a glyph in the font map
and click or drag on its pixel grid; the side panel previews it at 1:1 and 1:2, alone and
in a line of sample text. Save writes the glyph back to `fonts/`, and **Build fonts**
compiles the fonts and updates the settings page (the same as the two commands above).
Then build as usual.

## Contributing

Pull requests are welcome, and so are bug reports, ideas, translations and collaborations.
See [CONTRIBUTING.md](CONTRIBUTING.md).

## Privacy

No account, no ads, no tracking. See the [privacy policy](PRIVACY.md).

## Licence

- **Code:** MIT, see [LICENSE](LICENSE).
- **Kojipu Watchface font:** SIL Open Font License 1.1 with the Reserved Font Name
  "Kojipu Watchface", see [fonts/OFL.txt](fonts/OFL.txt). This covers the compiled
  fonts in `resources/fonts/` and their sources in `fonts/`.

## Credits

- Weather data by [Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0).
- Air quality data from [Copernicus CAMS](https://atmosphere.copernicus.eu/), through Open-Meteo.
- Map tiles © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors.

© 2026 KOJIPU K.K.

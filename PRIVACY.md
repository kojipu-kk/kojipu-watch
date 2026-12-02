# Privacy policy

**English** | [日本語](PRIVACY.ja.md)

Kojipu Watch is a free watchface for the Pebble Time 2, published by KOJIPU.
It has no account, no ads, no analytics and no tracking. KOJIPU runs no server
for it and receives no data from it.

## What stays on your phone and watch

- **Your settings and presets** are stored by the Pebble app on your phone and on the watch.
- **Calendar and notifications:** when the face shows your next meeting or your
  notifications, the Pebble app reads them on your phone and sends them to the watch.
  They are never sent anywhere else.
- **Health:** steps, distance, calories, active time and heart rate are read on the watch.
- **Your location** is read on the phone only when the face needs the weather where you are:
  a weather row or item, or an accent colour that follows the temperature.

## What is sent over the internet

Only to these services, and only when the face or the settings page needs them:

| Service | What it receives | Why |
|---|---|---|
| [Open-Meteo](https://open-meteo.com/) weather and air quality | the coordinates of your location (only when the face needs the weather where you are) and of the cities and map points on your face or saved in your settings, including the built-in cities the face starts with (such as Tokyo and New York) | weather, temperatures and air quality |
| [Open-Meteo](https://open-meteo.com/) city search | the city name you type in the settings page, and the page's language | finding a city |
| [OpenStreetMap](https://www.openstreetmap.org/) map tiles | which map area the settings page shows | picking a point on the map |

Like any website, these services see your phone's IP address. Their own privacy
policies apply: [Open-Meteo](https://open-meteo.com/en/terms#privacy),
[OpenStreetMap](https://osmfoundation.org/wiki/Privacy_Policy).

You can turn off the Location permission in the Pebble app. The face may then
use one of the face's cities or map points in the watch's time zone for the local weather instead.

## Your own build

The code is open source. If you build your own copy and connect it to your own
calendar server, that copy also sends requests to the server you chose.

## Changes and contact

Changes to this policy are made in this file, and its history is public on GitHub.
Questions: open an issue in [this repository](https://github.com/kojipu-kk/kojipu-watch/issues).

Last updated: 1 December 2026

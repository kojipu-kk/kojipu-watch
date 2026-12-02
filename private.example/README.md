# Your own build

Copy this folder to `private/` (it is in `.gitignore`) and edit what you need.
`tools/build.sh` and `tools/release.sh` then make your own build. See the README, "Your own build".

| File | What it does |
|---|---|
| `app.json` | Your build's app ID (required, make one with `uuidgen`), its name on the watch, and the hosts it may reach |
| `config.example.js` | Rename to `config.js` for your own calendar server's URL and token (`docs/calendar-server.md`); without it the phone's calendar is used |
| `preset.js` | Optional: your face as the defaults, in the shape the settings page's Export gives (`module.exports = { ... }`) |
| `env.sh` | Optional: your machine's setup for the scripts |
| `release-hook.sh` | Optional: runs after a release with the `.pbw` |

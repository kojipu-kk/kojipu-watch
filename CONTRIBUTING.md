# Contributing

Pull requests are welcome, and so are ideas and collaborations. Kojipu Watch is a small
project made with care, and it gets better with more people looking at it.

## Good ways to help

- **Bug reports:** what you saw, what you expected, your phone (Android or iPhone) and the
  watchface version from the Pebble app. A photo of the watch helps.
- **Ideas:** a complication, a layout, a setting. Open an issue and describe how you would use it.
- **Translations:** the settings page is in English and Japanese, and more languages are welcome.
- **Glyphs and icons:** the font is drawn by hand in `fonts/`, with the glyph editor in `tools/`
  (see the README). New characters and icons should match the existing ones in size and style.
- **Code:** fixes and features for the watchface, the phone side or the settings page.

For anything bigger than a small fix, open an issue first, so we can agree on the approach
before you spend time on it.

## Pull requests

1. Fork the repo and make your change on a branch.
2. Run the tests: `node test/settings.test.js`, `node test/colors.test.js`,
   `node test/tz.test.js` and `node test/host.test.js` (the watch's SDK-free C code).
   For a change to what the watch draws, run `tools/golden.sh ab`: it draws the same faces
   with your change and without it in the emulator and lists every picture that differs.
3. Build it (`tools/build.sh` or `pebble build`) and check it in the emulator
   (`tools/dev-run.sh`) or on a watch.
4. After a font change, run `python3 tools/fontc.py build` and `python3 tools/embed-fonts.py`,
   and commit the compiled fonts with their sources.
5. Keep each pull request to one change, and say in it what you checked.

Commit messages follow `type: short summary`, for example `fix: badge scroll stops on a long text`
(types: `feat`, `fix`, `docs`, `copy`, `chore`, `refactor`, `perf`, `style`).

## Licence of contributions

By contributing, you agree that your code is released under the MIT licence ([LICENSE](LICENSE))
and your font work under the SIL Open Font License 1.1 ([fonts/OFL.txt](fonts/OFL.txt)), like
the rest of the project.

## Collaborations

Want to build something together: a new face, a port, a different use of the font? Open an
issue and tell us about it.

# Changelog

User-visible changes to AudioTrackCast. Versions follow
[semantic versioning](https://semver.org); see
[docs/releasing.md](docs/releasing.md).

## Unreleased

- Plugin: help button (?) next to DE/EN opens the documentation; the
  version number is larger and easier to read.
- Listener page: a small source-code link (AGPL) below the CYLVESTER logo.
- Relay: step-by-step setup guide for non-programmers, without git; releases
  include a relay zip; `npm run user:add` works on Windows; Node.js 22 or
  newer is enough.
- Release zips include the font licences and `TRADEMARKS.md`.

- **Presets:** save the link and settings under a name, load, delete, export
  and import them in the plugin, to reuse links (and printed QR codes) across
  projects and computers.
- Local mode: if the chosen port is taken by another program, the next free
  port is now really used (it failed before).
- Plugin window: larger text and window for clearer text on non-Retina
  screens.

- New design in the CYLVESTER CI for the plugin window and the listener page:
  dark first, one accent colour, Zalando Sans Expanded and Atkinson
  Hyperlegible Next.
- German and English; German is the default. The listener page has a
  language menu (globe, top right) and is ready for more languages.
- Plugin window: clear areas for level, stream, connection and access; a
  toggle switch for transmitting; a smooth stereo meter with peak hold and a
  clip indicator that stays lit until clicked; **Save QR** saves the QR code
  as a PNG.
- Listener page: no explanatory text, only short status words; "developed by
  CYLVESTER digital art support" with a link at the bottom.
- Relay: fonts, icons and styles are served as static files and no longer
  count as Worker requests; the page checks the stream status every 15 s
  (was 5 s) and not at all while the phone's screen is off.

## 0.1.0 (not yet released)

First version.

- Plugin for macOS (VST3 and Audio Unit, Apple Silicon and Intel) and Windows
  (VST3) that streams a track's stereo audio to phone browsers over WebRTC
  (Opus, 64–256 kbps).
- **Local network** mode: the plugin serves the listener page itself; phones
  on the same Wi-Fi connect directly, no internet needed.
- **Internet** mode: phones anywhere, through a relay (Cloudflare Worker,
  signaling only) that anyone can deploy to their own Cloudflare account.
- One link and QR code per plugin instance, saved with the DAW project.
- Per-person relay passwords with connect codes.

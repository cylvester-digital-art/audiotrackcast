# Changelog

User-visible changes to AudioTrackCast. Versions follow
[semantic versioning](https://semver.org); see
[docs/releasing.md](docs/releasing.md).

## Unreleased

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

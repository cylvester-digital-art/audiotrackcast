# Building from source

## Plugin

Requirements:

- CMake 3.22 or newer
- macOS: Xcode or the Command Line Tools (`xcode-select --install`)
- Windows: Visual Studio 2022 with "Desktop development with C++"
- Internet access on the first configure: JUCE 8, Opus, Mbed TLS,
  libdatachannel, cpp-httplib and QR-Code-generator are downloaded into
  `plugin/build/_deps` and linked statically.
- The listener page in `relay/public/` is built into the plugin for Local
  mode, so the plugin needs the whole repository, not only `plugin/`.

```bash
cd plugin
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target AudioTrackCast_VST3 --parallel
cmake --build build --config Release --target AudioTrackCast_AU --parallel   # macOS only
```

The plug-ins land in `plugin/build/AudioTrackCast_artefacts/Release/VST3/` and
`…/Release/AU/` and, by default, are also copied to your user plug-in folders
(`~/Library/Audio/Plug-Ins/VST3` and `…/Components` on macOS). Turn that off with
`-DAUDIOTRACKCAST_COPY_AFTER_BUILD=OFF`.

Options:

| CMake option | Default | |
|---|---|---|
| `AUDIOTRACKCAST_DEFAULT_SERVER` | empty | Relay address pre-filled in new plugin instances |
| `AUDIOTRACKCAST_COPY_AFTER_BUILD` | `ON` | Copy the plug-ins into the user plug-in folders |
| `AUDIOTRACKCAST_BUILD_AU` | `ON` | Also build the Audio Unit (macOS only) |
| `CMAKE_OSX_ARCHITECTURES` | `arm64;x86_64` | macOS architectures (universal by default) |

Check the Audio Unit with Apple's validator (no audio is played):

```bash
auval -v aufx Atc1 Cylv
```

### Dev tools

| Target | |
|---|---|
| `AudioTrackCastCli` | Streams a quiet test tone (440 Hz left, 660 Hz right) or an audio file through the same engine as the plugin, in Internet (`--server`) or Local (`--local`) mode. `--selftest` checks addressing and URL handling, and runs the Local mode server with a test listener over loopback. |
| `AudioTrackCastSnapshot` | Renders the plugin window to a PNG, without audio I/O |

### Testing without a DAW

```bash
cd relay && npm run dev
```

```bash
plugin/build/AudioTrackCastCli_artefacts/Release/AudioTrackCastCli --server "http://127.0.0.1:8787/#<your local password>"
```

It prints the listener URL. `--file song.wav` streams a file instead of the
tone, and `--seconds 30` stops after 30 seconds.

Local mode needs no relay:

```bash
plugin/build/AudioTrackCastCli_artefacts/Release/AudioTrackCastCli --local
```

## Relay

```bash
cd relay
npm install
npm test
npm run check
```

`check` bundles the Worker without deploying it.

## Releases

GitHub Actions (`.github/workflows/plugin.yml`) builds macOS (universal) and
Windows on every push to `main`. Pushing a tag publishes a release:

```bash
git tag v0.2.0
git push origin v0.2.0
```

When the signaling protocol changes incompatibly, bump `protocolVersion` in
`plugin/src/core/StreamKey.h` and `PROTOCOL_VERSION` (and, if old plugins can
no longer work, `MIN_PLUGIN_PROTOCOL`) in `relay/src/protocol.js`. See
[protocol.md](protocol.md#versioning).

## Code layout

```text
plugin/src/core/     streaming engine, shared by plugin and CLI
  StreamEngine       audio thread → FIFO → worker thread (encode + send)
  OpusStreamEncoder  resample to 48 kHz, Opus 20 ms frames
  Broadcaster        picks Local or Internet mode
  PeerHub            one WebRTC peer connection per phone, audio fan-out
  RelayLink          Internet mode: signaling with the relay
  LocalServer        Local mode: web server for the page and connection setup
  NetworkAddresses   the computer's network addresses for the local link
  SignalingSocket*   WebSocket to the relay (WinHTTP on Windows, libdatachannel elsewhere)
  StreamKey          publish key, listen id, URLs, connect codes
plugin/src/plugin/   plugin processor and window (VST3, AU)
relay/src/           Worker (routing, Durable Object) and protocol helpers
relay/public/        listener page (served by the relay and by the plugin)
```

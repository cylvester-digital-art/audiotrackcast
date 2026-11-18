# Ready-to-use builds

Copy these into your plug-in folders; nothing has to be compiled.
Installation: [docs/installing.md](../docs/installing.md).

| Folder | Contents | System |
|---|---|---|
| [`macOS/`](macOS/) | `AudioTrackCast.vst3` (VST3), `AudioTrackCast.component` (Audio Unit) | macOS 11 or newer, Apple Silicon and Intel (universal) |
| [`Windows/`](Windows/) | `AudioTrackCast.vst3` (VST3) | Windows 10 or 11, 64-bit |

Each folder has a `BUILD-INFO.txt` with the version, the source commit it was
built from, and the build date.

These are **development builds**, not a release: they follow the source on
`main` and may change at any time. They are not code-signed (see the
installation guide for the one-time confirmation on macOS).

## For maintainers

The plug-ins here are rebuilt after changes to the plugin, not on every
commit. How: [docs/releasing.md](../docs/releasing.md).

- `scripts/build-macos.sh` builds and checks the macOS plug-ins and copies them
  into `macOS/`.
- `scripts/fetch-windows-build.sh` downloads the Windows VST3 that GitHub
  Actions built and copies it into `Windows/`.

Do not edit files inside the bundles by hand; that breaks their signature.

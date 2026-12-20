# Making new builds and releases

Users install the ready-made plug-ins from [`builds/`](../builds/) and deploy
the relay straight from `relay/`. Neither needs a build step on their side.
This page is for maintainers: how to refresh those builds after changing the
code, and how to publish a release.

## Versions

| What | Where | Example |
|---|---|---|
| Plugin version | `project(AudioTrackCast VERSION …)` in `plugin/CMakeLists.txt` | `0.2.1` |
| Relay version | `"version"` in `relay/package.json` | `0.2.0` |
| Signaling protocol | `protocolVersion` in `plugin/src/core/StreamKey.h`, `PROTOCOL_VERSION` and `MIN_PLUGIN_PROTOCOL` in `relay/src/protocol.js` | `1` |

Use [semantic versioning](https://semver.org): `0.x` while things still
change. Bump the protocol only when plugin and relay can no longer talk to
each other unchanged ([protocol.md](protocol.md#versioning)); then relay owners
must update their relay.

Record user-visible changes in [CHANGELOG.md](../CHANGELOG.md) under
**Unreleased** as you go.

## Refresh the builds in `builds/`

Do this after changes to `plugin/` or `relay/public/` (the listener page is
built into the plugin for Local mode). Changes to docs or the relay Worker
alone need no new plug-in builds.

1. **Commit and push the source change.** GitHub Actions (workflow *Plugin*)
   builds macOS (universal) and Windows and runs the self-test on both.
2. When the run is green, on a Mac with the [GitHub CLI](https://cli.github.com)
   logged in:

   ```bash
   scripts/fetch-builds.sh
   ```

   It downloads both platforms from that run, checks that the macOS plug-ins
   are universal, signs them ad hoc, checks that no personal folder paths are
   inside, copies everything into `builds/` and writes `BUILD-INFO.txt`.
3. Install the macOS plug-ins from `builds/` and try them in a DAW. Check the
   Audio Unit with `auval -v aufx Atc1 Cylv` (no audio is played).
4. Commit the builds on their own:

   ```bash
   git add builds
   git commit -m "Update builds to <version> (<short commit>)"
   git push
   ```

Builds are taken from GitHub Actions, not from your own computer, so that
both platforms come from the same source commit (see `BUILD-INFO.txt`) and no
local folder paths, which contain your user name, end up in the binaries.
Local builds ([building.md](building.md)) are for testing.

Each refresh adds roughly 15 MB (compressed) to the repository's history.
That is fine during development. Once releases are published regularly,
consider keeping only the Releases page and removing `builds/`.

## Publish a release

1. Set the new version in `plugin/CMakeLists.txt`, and in `relay/package.json`
   if the relay changed (a plug-in-only release such as 0.2.1 keeps the
   relay's version).
2. In `CHANGELOG.md`, rename **Unreleased** to the version and date and add a
   new empty **Unreleased** section.
3. Commit, refresh `builds/` (above) and push.
4. Tag and push the tag:

   ```bash
   git tag -a v0.2.0 -m "AudioTrackCast 0.2.0"
   git push origin v0.2.0
   ```

   If the tagged commit's message contains `[skip ci]`, GitHub skips the tag
   build too. Then start it by hand: `gh workflow run plugin.yml --ref v0.2.0`.

   The *Plugin* workflow builds both platforms again and publishes a GitHub
   Release with `AudioTrackCast-v0.2.0-macOS.zip` and
   `AudioTrackCast-v0.2.0-Windows.zip`. Each zip contains the plug-ins, the
   licences and the installation guide.
5. Edit the release notes on GitHub from the changelog.
6. If the relay changed, say so in the release notes, so relay owners update
   ([deploy-cloudflare.md](deploy-cloudflare.md#updating)).

## Before the first public release

- Make the repository public. The **Deploy to Cloudflare** button only works
  for public repositories.
- If you move the repository, update its address in `README.md` (Deploy
  button), `docs/deploy-cloudflare.md` (clone command) and
  `AUDIOTRACKCAST_DOCS_URL` in `plugin/CMakeLists.txt` (help button).
- Turn on **Settings → Security → Private vulnerability reporting** (only
  available for public repositories); `SECURITY.md` refers to it.
- Optional: sign and notarize the macOS plug-ins with an Apple Developer ID,
  and sign the Windows plug-in, so users skip the security confirmation.

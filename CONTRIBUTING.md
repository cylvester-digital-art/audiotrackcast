# Contributing

Issues and pull requests are welcome.

- **Bugs:** say which system, DAW and mode (Local network or Internet) you
  used, and what the plugin's status line and the phone page showed.
- **Code:** see [docs/building.md](docs/building.md) for building and testing,
  and [docs/protocol.md](docs/protocol.md) for how plugin, relay and phone
  talk to each other.

Before opening a pull request:

```bash
# plugin: builds and runs the self-test (no audio is played)
cmake -S plugin -B plugin/build -DCMAKE_BUILD_TYPE=Release -DAUDIOTRACKCAST_COPY_AFTER_BUILD=OFF
cmake --build plugin/build --config Release --target AudioTrackCastCli --parallel
plugin/build/AudioTrackCastCli_artefacts/Release/AudioTrackCastCli --selftest

# relay
cd relay && npm install && npm test && npm run check
```

- Do not include changes to `builds/` in pull requests. Maintainers refresh
  the prebuilt plug-ins after merging ([docs/releasing.md](docs/releasing.md)).
- Add user-visible changes to [CHANGELOG.md](CHANGELOG.md) under
  **Unreleased**.
- Keep the docs in `docs/` in step with the code.

## Licence of contributions

Contributions to `plugin/` are licensed under AGPL-3.0-or-later, everything
else under MIT, as described in [LICENSE](LICENSE).

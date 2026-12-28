# Changelog

User-visible changes to AudioTrackCast. Versions follow
[semantic versioning](https://semver.org); see
[docs/releasing.md](docs/releasing.md).

## Unreleased

## 0.2.2 (2026-12-28)

Relay owners: update your relay to get the new listener page
([deploy-cloudflare.md](docs/deploy-cloudflare.md#updating)). Without it,
phones still restart briefly after a relay dropout. Older and newer plugins
and relays work together in any combination.

- Internet mode: phones keep playing when the plugin loses the relay or the
  relay is updated. Before, everyone was cut off for several seconds.
- Internet mode: the plugin notices within 25 s when its relay connection is
  dead, for example after a network change, and reconnects.
- Local mode: many phones can open the page at once. Before, with 30 phones
  or more, most waited 5 to 25 seconds.
- Projects above 48 kHz: ultrasonic content no longer turns into audible
  tones in the stream.
- Windows: fixed a possible crash when the plugin is removed while it is
  connected to the relay.
- The plugin no longer uses the network during a DAW's plug-in scan, only
  once a track uses it or its window is open.
- Fixed a possible crash when a DAW saves or loads a project in the
  background, and the plugin window overwriting restored settings.

## 0.2.1 (2026-12-20)

Plug-in update only. The relay is unchanged (still 0.2.0); relay owners
need not redeploy.

- macOS: fixed a possible DAW crash when AudioTrackCast is loaded together
  with other plug-ins. The plug-in exported about 3,800 internal symbols of
  its bundled libraries (libdatachannel, plog, usrsctp, libjuice, libSRTP,
  Mbed TLS, Opus), some of them weak. macOS merges weak symbols of the same
  name across all plug-ins in a host, so a plug-in with its own copy of one
  of these libraries could share AudioTrackCast's objects, such as plog's
  logger, and crash the DAW. The VST3 and the Audio Unit now export only
  their entry points. Windows was not affected.

## 0.2.0 (2026-12-11)

Relay owners: update your relay to get the new listener page
([deploy-cloudflare.md](docs/deploy-cloudflare.md#updating)). Plugin and
relay 0.1.0 and 0.2.0 work together in any combination.

- Plugin window: credits for ORCHESTRATING SMARTPHONES and the funding by
  the Cultural Office of Cologne in the footer (DE/EN).
- Listener page: the same credits above the CYLVESTER logo, and a level
  meter that shows audio is arriving.
- Listener page: a large audio on/off switch (red off, green on) replaces
  the play button; the status is a single dot in the top left corner
  (green live, grey not live, red error).
- Plugin: the Broadcast switch (formerly Transmit) and the Ready dot use the
  CI green.
- Plugin: clearer labels in German (formal "Sie") and English, e.g.
  Broadcast, Bitrate, Share, Relay server, Open in browser, Save QR code,
  Generate new link, Off air.
- Docs: how to update the plugin ([installing.md](docs/installing.md#updating)).
- Listener page: no source-code link in the footer.

## 0.1.0 (2026-12-07)

First release.

**Plugin** (macOS: VST3 and Audio Unit, Apple Silicon and Intel; Windows: VST3)

- Streams a track's stereo audio live to phone browsers over WebRTC (Opus,
  64–256 kbps), peer to peer. Audio passes through the track unchanged.
- **Local network** mode: the plugin serves the listener page itself; phones
  on the same Wi-Fi connect directly, no internet needed. If the port is
  taken, the next free one is used.
- **Internet** mode: phones anywhere, through a relay (Cloudflare Worker,
  connection setup only) that anyone can deploy to their own Cloudflare
  account.
- One link and QR code per plugin instance, saved with the DAW project.
- **Presets:** save the link and settings under a name; load, delete, export
  and import them, to reuse links (and printed QR codes) across projects and
  computers.
- **Save QR:** the QR code as a black-and-white PNG for printing or
  projecting.
- Window in the CYLVESTER CI, dark first, in German (default) and English:
  areas for level, stream, connection and access; transmit switch; smooth
  stereo meter with peak hold and a clip indicator held until clicked; help
  button (?) opening the documentation.

**Listener page**

- Dark, minimal page for concerts: play button, short status words, no
  explanations. German (default) and English via the globe menu, ready for
  more languages.
- "developed by CYLVESTER digital art support" and a source-code link at
  the bottom.

**Relay**

- Step-by-step setup guide for non-programmers, without git; a relay zip in
  every release.
- Per-person relay passwords with connect codes.
- Static files don't count as Worker requests; the page checks the stream
  status every 15 s and not while the phone's screen is off.

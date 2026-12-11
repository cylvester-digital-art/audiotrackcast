# AudioTrackCast

<p align="center">
  <img src="docs/images/plugin-window.png" alt="The AudioTrackCast plugin window: level meter, broadcast switch, bitrate, connection settings, QR code and link" width="840">
</p>

Stream the audio of a DAW track to smartphones, live. Put the AudioTrackCast plugin
(VST3 or Audio Unit) on a track, show the QR code, and listeners hear that track in their phone's
browser. No app needed.

Audio goes **peer to peer** (WebRTC) from the plugin straight to each phone,
in one of two modes:

- **Local network:** phones on the same Wi-Fi as the computer connect to the
  plugin directly. Nothing to set up, no internet needed:
  [docs/local-network.md](docs/local-network.md).
- **Internet:** phones anywhere. A small Cloudflare Worker, the *relay*, only
  introduces the two sides. It never carries audio, so running one costs
  nothing on Cloudflare's free plan.

```text
DAW track ─► AudioTrackCast plugin ──signaling only──► relay (Cloudflare Worker) ◄── phone browser
                    │                                                             ▲
                    └───────────── direct WebRTC audio (Opus, stereo) ────────────┘
```

- One plugin instance = one link = one QR code. The link is saved with your
  DAW project, so printed QR codes keep working.
- Latency is typically 80–200 ms.
- Made for one to tens of listeners per stream. The plugin uploads one stream
  per phone, about 130 kbit/s each at the default quality.
- VST3 for macOS (Apple Silicon and Intel) and Windows, Audio Unit for macOS
  (Logic Pro, GarageBand).

## How do you want to use it?

### Just listen
Scan the QR code someone shows you and tap **Play**.

### Stream to phones in the same room
1. Install the plugin: copy the ready-made files from [`builds/`](builds/)
   into your plug-in folders ([docs/installing.md](docs/installing.md)).
2. Insert it on a track. It starts in **Local network** mode and shows a QR
   code right away. Phones on the same Wi-Fi scan it. Details and
   troubleshooting: [docs/local-network.md](docs/local-network.md).

### Use the plugin with someone else's relay
1. Install the plugin: [docs/installing.md](docs/installing.md).
2. Paste the **connect code** the relay owner sent you into the plugin's
   **Relay server** field. It fills in the address and your password.

### Host your own relay
1. Deploy the relay to your own Cloudflare account (free, about 15
   minutes, no programming): follow the step-by-step guide
   **[docs/deploy-cloudflare.md](docs/deploy-cloudflare.md)**. You need
   Node.js and a few terminal commands, all shown there; git is not needed.
   Or, with a GitHub account, click

   [![Deploy to Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/cylvester-digital-art/audiotrackcast/tree/main/relay)
2. Install the plugin ([docs/installing.md](docs/installing.md)) and enter
   your relay address and password.
3. Optionally give other people access, each with their own revocable
   password: [docs/shared-relay.md](docs/shared-relay.md).

> **Forking?** Replace `cylvester-digital-art/audiotrackcast` with your repository's path
> in the button link above, the clone command in
> [docs/deploy-cloudflare.md](docs/deploy-cloudflare.md), and
> `AUDIOTRACKCAST_DOCS_URL` in `plugin/CMakeLists.txt` (help button). If you
> run a modified plugin for others, AGPL-3.0 section 13 asks you to offer
> them your source code, e.g. with a link on the listener page
> (`relay/public/listen.html`).

### Build from source
Only needed to change the code: [docs/building.md](docs/building.md).

## Using the plugin

1. Insert **AudioTrackCast** on a track. Audio passes through unchanged.
2. Under **Connection**, choose **Local network** (same Wi-Fi) or **Internet**. For
   Internet, enter the relay address (or a connect code).
3. When the status shows **Ready**, listeners can scan the QR code (or you
   send them the link with **Copy link**).
4. The counter shows how many phones are listening.

The window is in German by default; switch with **DE / EN** at the top right.
The choice applies to all AudioTrackCast windows.

| Area | Control | What it does |
|---|---|---|
| Level | Meter, clip indicator | Input level of the track (left/right). The bar above lights up when the signal reaches 0 dBFS and stays lit until you click it. |
| Stream | Broadcast switch | Starts and stops streaming (can be automated) |
| | Bitrate | 64–256 kbps; 128 is plenty for most music |
| Connection | Local network / Internet | Same Wi-Fi, or anywhere through a relay |
| | Network, Port | Local only; see [docs/local-network.md](docs/local-network.md) |
| | Relay server, Password | Internet only |
| Share | QR code, link | What listeners open |
| | Copy link, Open in browser | Copy the link, or open the listener page yourself |
| | Save QR code | Saves the QR code as a black-and-white PNG (about 1600 px) for printing or projecting |
| | Generate new link | Gives this track a new link; old QR codes stop working |

The listener page is German by default too; listeners can switch to English
with the globe at the top right. Adding a language: `relay/public/assets/i18n.js`
(page) and `plugin/src/plugin/Strings.cpp` (plugin).

### Presets: reuse a link, e.g. for printed QR codes

A link stays the same as long as the plugin keeps its secret stream key. The
key is saved in your DAW project, and in **presets**, so you can reuse a link
(and every printed QR code for it) in other projects and on other computers.

| Button | What it does |
|---|---|
| Preset menu | Choose a preset to load it: link, Local/Internet, relay, password, port, network and quality. Shows "geändert / modified" when the settings differ from the saved preset. |
| Speichern / Save | Saves the current link and settings under a name |
| Löschen / Delete | Moves the selected preset file to the trash |
| Export … / Import … | Saves a preset as a file (e.g. for a USB stick) and adds one from a file, e.g. on a second computer |

Loading a preset gives the track the preset's link; the plugin warns if the
current link isn't saved anywhere and would be lost.

Preset files are kept in
`~/Library/Application Support/CYLVESTER/AudioTrackCast/Presets/` (macOS) or
`%APPDATA%\CYLVESTER\AudioTrackCast\Presets\` (Windows). **Treat them like
passwords:** whoever has a preset file can stream on its link, and it contains
the relay password.

Internet mode links stay the same wherever you load the preset. Local mode
links also contain the computer's network address; see
[docs/local-network.md](docs/local-network.md#when-phones-cant-connect) for keeping
it fixed.

Duplicated a track? Both copies share one link until you click **Generate new link** on
one of them. The plugin tells you when that happens.

## Good to know

- **Local mode needs one network.** Guest Wi-Fi often blocks devices from
  reaching each other, and the computer's firewall must allow your DAW
  ([docs/local-network.md](docs/local-network.md#when-phones-cant-connect)).
- **Some phones can't connect directly in Internet mode.** Strict mobile networks (carrier-grade
  NAT) and firewalls can block peer-to-peer connections; the phone page says
  so. Wi-Fi usually works. A relay owner can add a TURN server as a fallback
  ([docs/deploy-cloudflare.md](docs/deploy-cloudflare.md#optional-turn-fallback)).
- **Screen lock:** phones may pause playback when the screen locks or the
  browser goes to the background, especially on iOS. In Internet mode the page
  keeps the screen on while playing.
- The relay password is saved in your DAW project file.
- Builds are **not code-signed**. macOS asks for a one-time confirmation
  ([docs/installing.md](docs/installing.md)).

## Documentation

| Guide | |
|---|---|
| [installing.md](docs/installing.md) | Install the plugin (macOS, Windows), DAW notes |
| [local-network.md](docs/local-network.md) | Local network mode, firewall prompts, troubleshooting |
| [deploy-cloudflare.md](docs/deploy-cloudflare.md) | Deploy your own relay to Cloudflare |
| [shared-relay.md](docs/shared-relay.md) | Give other people access to your relay |
| [building.md](docs/building.md) | Build from source, dev tools |
| [releasing.md](docs/releasing.md) | Refresh `builds/`, versions, releases |
| [protocol.md](docs/protocol.md) | How plugin, relay and phones talk to each other |
| [CHANGELOG.md](CHANGELOG.md) | Changes per version |

## Repository

| Folder | What | Licence |
|---|---|---|
| `builds/` | Ready-to-use plug-ins for macOS and Windows | AGPL-3.0-or-later |
| `plugin/` | JUCE plugin (VST3, AU) with the Local mode web server, CLI test sender, snapshot tool | AGPL-3.0-or-later |
| `relay/` | Cloudflare Worker (signaling) and the listener page (also built into the plugin) | MIT |
| `docs/` | Guides and [protocol](docs/protocol.md) | MIT |
| `scripts/` | Refresh the builds in `builds/` | MIT |

See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
Contributions are welcome: [CONTRIBUTING.md](CONTRIBUTING.md). Security
issues: [SECURITY.md](SECURITY.md).

AudioTrackCast is provided free of charge and without warranty.

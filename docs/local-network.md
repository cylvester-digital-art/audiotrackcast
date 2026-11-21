# Local network mode

In **Local network** mode, phones connect straight to the computer running the
plugin. No relay, no Cloudflare account, and no internet connection are
needed. Phone and computer just have to be on the same network.

```text
DAW track ─► AudioTrackCast plugin (built-in web server) ◄── phone browser, same Wi-Fi
                    │                                             ▲
                    └──────── direct WebRTC audio (Opus, stereo) ─┘
```

## Use it

1. Insert **AudioTrackCast** on a track. New instances start in Local mode.
   Otherwise, set **Mode** to **Local network**.
2. Phones join the same Wi-Fi as the computer, scan the QR code and tap
   **Play**.

The link looks like `http://192.168.1.20:47800/l/…`: the computer's address
on the network, a port, and the track's listen id.

| Control | What it does |
|---|---|
| Network | Which of the computer's networks phones connect through. **Automatic** picks Wi-Fi or Ethernet and skips VPNs. Choose one if the computer is on several networks. |
| Port | The plugin's web server port (default 47800). If another program uses it, the next free port (up to 9 higher) is used, and the link shows it. |

All AudioTrackCast instances in one DAW share one web server; each track has
its own link.

## First use: allow network access

- **macOS** may ask whether your DAW may "find devices on local networks", and,
  with the firewall on, whether it may "accept incoming network connections".
  Allow both. You can change this later in **System Settings → Privacy &
  Security → Local Network** and **Network → Firewall**.
- **Windows** asks whether your DAW may communicate on networks. Allow it for
  **private networks**. If you missed the prompt, allow your DAW in **Windows
  Security → Firewall & network protection → Allow an app through firewall**.
  Your Wi-Fi must be set to *Private*, not *Public*.

## When phones can't connect

- **Phone on mobile data:** it must be on the same Wi-Fi as the computer.
- **Guest or venue Wi-Fi:** many of these block devices from reaching each
  other ("client isolation"). Use your own router, or share a network from the
  computer (macOS: **Internet Sharing** / a hotspot; Windows: **Mobile
  hotspot**), and connect the phones to that.
- **Wrong network chosen:** with a VPN or several adapters, pick the right one
  under **Network**.
- **The link changes:** the computer's address can change when it reconnects
  to Wi-Fi, and printed QR codes then stop working. Give the computer a fixed
  address in your router (often called *DHCP reservation*). Save the setup as
  a **preset**: when you load it and the computer's address differs from the
  one in the preset's link, the plugin tells you.

## Differences from Internet mode

| | Local network | Internet |
|---|---|---|
| Phones | Same Wi-Fi as the computer | Anywhere |
| Setup | None | A relay ([deploy-cloudflare.md](deploy-cloudflare.md) or someone else's) |
| Internet needed | No | Yes |
| Link | `http://<computer>:<port>/l/<id>` | `https://<relay>/l/<id>` |
| Keeps phone screen on | No (browsers only allow that on `https` pages) | Yes |
| Audio | WebRTC, Opus stereo, direct | WebRTC, Opus stereo, direct |

The listen id is the same in both modes; only the address in front of it
changes. Switching mode changes the QR code.

## Privacy and security

- While Local mode is on, the plugin's web server answers on all of the
  computer's networks. It serves only the listener page and the connection
  setup for your tracks. Without a track's link (which contains a 22-character
  random id) nobody can listen.
- The page and connection setup are plain `http` on the local network. The
  audio itself is encrypted (DTLS-SRTP), as in Internet mode.
- Nothing leaves your network.

## Testing without a DAW

```bash
plugin/build/AudioTrackCastCli_artefacts/Release/AudioTrackCastCli --local
```

It prints a link for each network of the computer and streams a quiet test
tone (440 Hz left, 660 Hz right). See [building.md](building.md#dev-tools).

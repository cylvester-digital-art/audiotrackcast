# Hosting your own relay

The relay is a Cloudflare Worker with a Durable Object per stream. It carries
only signaling (a few KB per phone connection), so the free Workers plan is
plenty. Audio never passes through it.

You need a free [Cloudflare account](https://dash.cloudflare.com/sign-up).

## Option A: Deploy button

1. Click **Deploy to Cloudflare** in the README and sign in to Cloudflare.
2. Connect GitHub or GitLab. Cloudflare copies the `relay/` folder into a new
   repository in your account and deploys it to your Cloudflare account. You
   can keep the suggested Worker name or choose another one.
3. When asked for `PUBLISH_PASSWORD`, enter a password. Plugins need it to
   publish; listeners never do. Use a long random one, e.g. from
   `openssl rand -hex 16`.
4. Leave the build and deploy commands as suggested.
5. When it is done, your relay address is shown, e.g.
   `https://audiotrackcast-relay.<your-subdomain>.workers.dev`.

Updates: the new repository is your own copy and does not receive updates
from this project. To update, copy the newer `relay/` folder over your
repository's files and push; every push deploys again. Your password and
other settings are kept.

## Option B: Command line

Requires [Node.js 24](https://nodejs.org).

```bash
git clone https://github.com/OWNER/audiotrackcast.git
cd audiotrackcast/relay
npm install
npx wrangler login
npm run deploy
npm run password
```

- `wrangler login` opens your browser to sign in to Cloudflare.
- `deploy` prints your relay address. To use a different name, change
  `"name"` in `relay/wrangler.jsonc` before deploying.
- `password` sets `PUBLISH_PASSWORD`. Wrangler asks for the value; it applies
  immediately.

To update later: `git pull`, then `npm run deploy`.

## Settings

Set these under **Workers & Pages → your Worker → Settings → Variables and
Secrets** (as *Secret* for passwords), or with `npx wrangler secret put NAME`.

| Name | Default | Purpose |
|---|---|---|
| `PUBLISH_PASSWORD` | none | Password plugins need to publish. Without any password, **anyone** who finds your relay can use it. |
| `PUBLISH_PASSWORD_<NAME>` | none | Extra per-person passwords; see [shared-relay.md](shared-relay.md) |
| `MAX_LISTENERS` | `50` | Listeners per stream |
| `ICE_SERVERS` | Cloudflare STUN | JSON list of STUN/TURN servers, browser `RTCIceServer` format |

## Optional: TURN fallback

Some phones (strict mobile networks, corporate Wi-Fi) cannot connect peer to
peer. A TURN server relays audio for exactly those phones; everyone else stays
direct. Note that this means audio for those phones does pass through the TURN
server.

Set `ICE_SERVERS`, for example:

```json
[
  { "urls": "stun:stun.cloudflare.com:3478" },
  { "urls": ["turn:turn.example.com:3478?transport=udp", "turns:turn.example.com:5349"],
    "username": "user", "credential": "secret" }
]
```

Options: your own [coturn](https://github.com/coturn/coturn) on a small server,
or a hosted TURN service such as Cloudflare Realtime TURN (generous free tier,
paid beyond it). Use credentials you are happy to expose to listeners' browsers.

## Local development

```bash
cd relay
cp .dev.vars.example .dev.vars   # set a local PUBLISH_PASSWORD
npm run dev
```

The relay runs at `http://localhost:8787` and is reachable from other devices
on your network at `http://<your computer's IP>:8787`. Test without a DAW
using the CLI sender ([building.md](building.md#testing-without-a-daw)).

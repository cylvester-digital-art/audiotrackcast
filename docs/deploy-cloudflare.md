# Deploy the relay to Cloudflare

The **relay** is only needed for **Internet** mode (phones anywhere). For
phones on the same Wi-Fi as the computer, use Local network mode instead; it
needs no relay ([local-network.md](local-network.md)).

The relay is a small Cloudflare Worker that introduces the plugin and the
phones to each other. It never carries audio: that goes directly from the
plugin to each phone. A relay normally stays far inside Cloudflare's **free
plan**, and one relay can serve many plugins and streams.

Each person or group runs their own relay on their own Cloudflare account.
Nothing in this project points to a shared server.

You need:

- A free [Cloudflare account](https://dash.cloudflare.com/sign-up).
- For the **Deploy button**: a GitHub or GitLab account. Nothing to install.
- For the **command line**: [Node.js 24](https://nodejs.org) and
  [git](https://git-scm.com).

No build step is needed in either case. Cloudflare bundles the Worker while
deploying.

## Option A: Deploy button (no software needed)

1. Open the project's README on GitHub and click **Deploy to Cloudflare**.
   Sign in to Cloudflare when asked.
2. Connect your GitHub or GitLab account. Cloudflare copies the `relay/`
   folder into a **new repository in your account** and deploys from it.
3. Keep the suggested Worker name `audiotrackcast-relay` or choose your own.
   It becomes part of the address and only has to be unique within your
   Cloudflare account.
4. When asked for **`PUBLISH_PASSWORD`**, enter a password. Plugins need it to
   publish streams; listeners never need it. Use a long random one, for
   example the output of `openssl rand -hex 16`.
5. Leave the build and deploy commands as suggested and click **Deploy**.
6. When it is done, Cloudflare shows your relay address, for example
   `https://audiotrackcast-relay.<your-subdomain>.workers.dev`.

If this is your first Worker, Cloudflare asks you to pick your
`<your-subdomain>.workers.dev` subdomain first.

> The Deploy button only works while this project's repository is public.
> For a private copy, use Option B.

## Option B: Command line

```bash
git clone https://github.com/tob-har/audiotrackcast.git
cd audiotrackcast/relay
npm install
npx wrangler login
npm run deploy
npm run password
```

- `npm install` downloads Wrangler, Cloudflare's deploy tool, into `relay/`.
- `wrangler login` opens your browser to allow Wrangler to use your
  Cloudflare account.
- `npm run deploy` uploads the Worker and prints your relay address. The first
  time, it may ask you to register your `workers.dev` subdomain.
- `npm run password` sets `PUBLISH_PASSWORD`. Wrangler asks for the value; it
  applies immediately, without another deploy.

To use another Worker name, change `"name"` in `relay/wrangler.jsonc` before
deploying.

## Check that it works

1. Open your relay address in a browser. It shows a page saying "Scan the QR
   code shown in the AudioTrackCast plugin to listen."
2. In the plugin, set **Mode** to **Internet** and paste
   `https://<your relay address>/#<your password>` into the **Relay** field
   (or enter the address in **Relay** and the password in **Password**).
3. The status shows **Ready** and a QR code. Scan it with a phone on mobile
   data to try a connection from outside your network.

## Give other people access

You can let other people use your relay with their own plugin, each with
their own password that you can revoke: [shared-relay.md](shared-relay.md).

## Settings

Set these in the Cloudflare dashboard under **Workers & Pages → your Worker →
Settings → Variables and Secrets** (choose *Secret* for passwords), or with
`npx wrangler secret put NAME` from the `relay/` folder.

| Name | Default | Purpose |
|---|---|---|
| `PUBLISH_PASSWORD` | none | Password plugins need to publish. Without any password, **anyone** who finds your relay can publish on it. |
| `PUBLISH_PASSWORD_<NAME>` | none | Extra per-person passwords; see [shared-relay.md](shared-relay.md) |
| `MAX_LISTENERS` | `50` | Listeners per stream |
| `ICE_SERVERS` | Cloudflare STUN | JSON list of STUN/TURN servers in the browser `RTCIceServer` format; see [TURN fallback](#optional-turn-fallback) |

To change the password, set `PUBLISH_PASSWORD` again (`npm run password` or the
dashboard) and enter the new one in your plugins.

## Updating

When a new version of AudioTrackCast changes the relay, update it. A plugin
that needs a newer relay says "This relay is older than your plugin. Ask its
owner to update it".

- **Deployed with the button:** your repository is a copy and does not receive
  updates by itself. Copy the newer `relay/` folder over your repository's
  files and push; every push deploys again.
- **Deployed from the command line:** in your clone, run `git pull`, then
  `npm install` and `npm run deploy` in `relay/`.

Passwords and other settings are kept when you update.

## Optional: your own domain

To use an address like `https://listen.example.com` instead of `workers.dev`,
the domain must be managed by Cloudflare. In the dashboard go to **Workers &
Pages → your Worker → Settings → Domains & Routes → Add → Custom domain**.
Plugins then use the new address; links and QR codes change accordingly.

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
or a hosted TURN service such as Cloudflare Realtime TURN (free tier, paid
beyond it). Use credentials you are happy to expose to listeners' browsers.

## Costs and limits

Only signaling passes through the relay: a few kilobytes when a phone joins,
nothing while audio plays. Cloudflare's free plan has daily request limits for
Workers and Durable Objects that are far above what a few streams use. You can
see your usage under **Workers & Pages → your Worker → Metrics**. For current
limits see [Workers pricing](https://developers.cloudflare.com/workers/platform/pricing/).

## Remove the relay

Delete the Worker under **Workers & Pages → your Worker → Settings → Delete**.
Plugins using it show that they cannot connect. If you used the Deploy button,
also delete the repository it created.

## Troubleshooting

| What you see | What to do |
|---|---|
| Plugin: "Wrong publish password" | Check the password; it is case sensitive. Re-set it with `npm run password` if unsure. |
| Plugin: "This relay is older than your plugin" | Update the relay (see [Updating](#updating)). |
| Plugin: "Please update the AudioTrackCast plugin" | Install the newer plugin ([installing.md](installing.md)). |
| Deploy button: build fails | Open the build log under **Workers & Pages → your Worker → Deployments**. Make sure the build command is empty and the deploy command is `npm run deploy`. |
| `wrangler login` does not open a browser | Copy the link it prints into a browser by hand. |
| Phones show "Could not connect: Your network blocks direct connections" | Their network blocks peer-to-peer connections; try another network, or add a [TURN fallback](#optional-turn-fallback). |

## Local development

```bash
cd relay
cp .dev.vars.example .dev.vars   # set a local PUBLISH_PASSWORD
npm run dev
```

The relay runs at `http://localhost:8787` and is reachable from other devices
on your network at `http://<your computer's IP>:8787`. Test without a DAW
using the CLI sender ([building.md](building.md#testing-without-a-daw)).

# Set up your own relay on Cloudflare

You only need a relay for **Internet** mode: phones anywhere, on any
network. For phones on the same Wi-Fi as the computer, use **Local network**
mode instead; it needs no relay ([local-network.md](local-network.md)).

The relay is a small program that runs on Cloudflare, free of charge. It
introduces the plugin and the phones to each other; the audio itself goes
directly from your plugin to each phone. One relay can serve all your
plugins and streams. Nothing in this project uses a shared server: you run
your own.

This guide takes about **15 minutes**. You type a few commands into the
Terminal (macOS) or Command Prompt (Windows); every command is shown below,
ready to copy. You don't need to know programming.

**Contents**

1. [Create a Cloudflare account](#1-create-a-cloudflare-account)
2. [Install Node.js](#2-install-nodejs)
3. [Get the relay files](#3-get-the-relay-files)
4. [Open a terminal in the relay folder](#4-open-a-terminal-in-the-relay-folder)
5. [Install the relay's tools](#5-install-the-relays-tools)
6. [Sign in to Cloudflare](#6-sign-in-to-cloudflare)
7. [Deploy the relay](#7-deploy-the-relay)
8. [Set your password](#8-set-your-password)
9. [Connect the plugin](#9-connect-the-plugin)

Then: [updating](#updating), [settings](#settings),
[troubleshooting](#troubleshooting). There is also a
[one-click alternative](#alternative-deploy-button-no-software) that needs no
software but a GitHub account.

---

## 1. Create a Cloudflare account

Go to [dash.cloudflare.com/sign-up](https://dash.cloudflare.com/sign-up) and
create a free account. Confirm your email address. You don't need a domain,
a paid plan or a payment method.

## 2. Install Node.js

Node.js runs Cloudflare's deploy tool (Wrangler). You need **version 22 or
newer**.

**First check whether you already have it.** Open a terminal (macOS: press
<kbd>⌘ Space</kbd>, type `Terminal`, press <kbd>Return</kbd>; Windows: press
<kbd>Win</kbd>, type `cmd`, press <kbd>Enter</kbd>) and type:

```bash
node --version
```

If it shows `v22…` or a higher number, skip to step 3. If it says *command
not found* / *not recognized*, or shows a lower number, install it:

**macOS**, one of:

- Download the **LTS** installer from [nodejs.org](https://nodejs.org) and
  run it, or
- with [Homebrew](https://brew.sh) installed:

  ```bash
  brew install node
  ```

**Windows**, one of:

- Download the **LTS** installer (`.msi`) from [nodejs.org](https://nodejs.org)
  and run it (keep all default options), or
- in Command Prompt:

  ```bash
  winget install --id OpenJS.NodeJS.LTS -e
  ```

Then **close the terminal and open a new one** (so it finds Node.js) and
check again:

```bash
node --version
```

```bash
npm --version
```

Both should print a version number. `npm` comes with Node.js.

## 3. Get the relay files

You need the project's `relay` folder. You do **not** need git. Pick one:

- **Download ZIP (simplest):** on the project's GitHub page click
  **Code → Download ZIP** and unzip it (double-click). The folder you need
  is `relay` inside it, e.g. `Downloads/audiotrackcast-main/relay`.
- **From a release:** on the project's **Releases** page, download
  `AudioTrackCast-<version>-relay.zip` and unzip it. That folder *is* the
  relay folder.
- **With git** (optional, makes updating easier): install git (macOS:
  `xcode-select --install`; Windows: `winget install --id Git.Git -e`), then:

  ```bash
  git clone https://github.com/cylvester-digital-art/audiotrackcast.git
  ```

  The relay folder is `audiotrackcast/relay`.

Tip: move the folder somewhere you'll find again, e.g. into *Documents*.
You'll use it again for updates and for giving other people access.

## 4. Open a terminal in the relay folder

All following commands must run **inside the relay folder**.

**macOS:** open Terminal, type `cd ` (with a space after it), drag the
`relay` folder from Finder into the Terminal window, then press
<kbd>Return</kbd>. It looks like this:

```bash
cd /Users/you/Documents/audiotrackcast-main/relay
```

**Windows:** open the `relay` folder in File Explorer, click into the address
bar at the top, type `cmd` and press <kbd>Enter</kbd>. A Command Prompt opens
in that folder. (Use Command Prompt, not PowerShell; see
[troubleshooting](#troubleshooting) if you prefer PowerShell.)

**Check:** this lists the folder's files; you should see `package.json` and
`wrangler.jsonc` among them.

macOS:

```bash
ls
```

Windows:

```bash
dir
```

## 5. Install the relay's tools

```bash
npm install
```

This downloads Wrangler, Cloudflare's deploy tool, into the relay folder
(about 30 seconds). Warnings are normal; it should end with something like
*added 36 packages*. Nothing is installed elsewhere on your computer.

## 6. Sign in to Cloudflare

```bash
npx wrangler login
```

Your browser opens a Cloudflare page. Sign in and click **Allow**. Back in
the terminal you see *Successfully logged in*. (If no browser opens, copy the
link the terminal shows into your browser.)

## 7. Deploy the relay

```bash
npm run deploy
```

The first time, Wrangler may ask you to choose your **workers.dev
subdomain**, the part of your relay's address that is unique to your account
(e.g. your band's name). Type one and press <kbd>Return</kbd>.

At the end it prints your relay address. **Note it down**, e.g.:

```text
https://audiotrackcast-relay.<your-subdomain>.workers.dev
```

To use another name than `audiotrackcast-relay`, change `"name"` in
`wrangler.jsonc` (any text editor) before this step.

## 8. Set your password

Plugins need a password to stream through your relay; listeners never need
one. **Without a password, anyone who finds your relay can use it.**

```bash
npm run password
```

Wrangler asks *Enter a secret value*. Type a password and press
<kbd>Return</kbd> (the input stays hidden). Use a long, random one; you can
let the computer make one:

```bash
node -e "console.log(require('crypto').randomBytes(16).toString('hex'))"
```

Copy the printed text, run `npm run password` and paste it. Keep the password
somewhere safe, e.g. in your password manager.

**Check:** open your relay address in the browser. You see a dark page with
**AUDIOTRACKCAST** and a QR code symbol. Your relay is running.

## 9. Connect the plugin

1. In the plugin, under **Verbindung / Connection**, choose **Internet**.
2. Enter your relay address in **Relay-Server / Relay server** and your
   password in **Passwort / Password**. Or paste both as one line into
   **Relay-Server / Relay server**:
   `https://audiotrackcast-relay.<your-subdomain>.workers.dev/#YourPassword`
3. The status shows **Bereit / Ready** and a QR code. Scan it with a phone on
   mobile data to try it from outside your network.

Save the setup as a **preset** in the plugin, so you never have to type it
again.

Done. To let other people use your relay with their own plugin and their own
password, see [shared-relay.md](shared-relay.md).

---

## Updating

When a new version of AudioTrackCast changes the relay, update it. A plugin
that needs a newer relay says so (*Relay-Version veraltet / Relay out of date*).

1. Get the new relay files as in [step 3](#3-get-the-relay-files) (with git:
   run `git pull` in the project folder instead).
2. Open a terminal in the new relay folder ([step 4](#4-open-a-terminal-in-the-relay-folder)).
3. Run:

   ```bash
   npm install
   ```

   ```bash
   npm run deploy
   ```

Your password and settings stay on Cloudflare; you don't set them again. If
you changed the Worker's `"name"` before, change it the same way in the new
folder.

## Alternative: Deploy button (no software)

Once the project's repository is public, its README has a **Deploy to
Cloudflare** button. It needs a GitHub or GitLab account instead of Node.js:

1. Click **Deploy to Cloudflare** in the README and sign in to Cloudflare.
2. Connect GitHub or GitLab. Cloudflare copies the relay into a new
   repository in your account and deploys it from there.
3. Keep the Worker name or choose another.
4. When asked for `PUBLISH_PASSWORD`, enter your password.
5. Leave the build and deploy commands as suggested and click **Deploy**.
   Your relay address is shown at the end.

That repository is your own copy and doesn't update itself. To update, copy
the newer `relay` folder's files over it and push; every push deploys again.

## Settings

Change these in the Cloudflare dashboard under **Workers & Pages → your
Worker → Settings → Variables and Secrets** (choose *Secret* for passwords),
or in the relay folder with `npx wrangler secret put NAME`.

| Name | Default | Purpose |
|---|---|---|
| `PUBLISH_PASSWORD` | none | Password plugins need to stream. Without any password, **anyone** who finds your relay can use it. |
| `PUBLISH_PASSWORD_<NAME>` | none | Extra per-person passwords; see [shared-relay.md](shared-relay.md) |
| `MAX_LISTENERS` | `50` | Listeners per stream |
| `ICE_SERVERS` | Cloudflare STUN | JSON list of STUN/TURN servers in the browser `RTCIceServer` format; see [TURN fallback](#optional-turn-fallback) |

To change the password, run `npm run password` again and enter the new one in
your plugins (and presets).

## Optional: your own domain

To use an address like `https://listen.example.com` instead of `workers.dev`,
the domain must be managed by Cloudflare. In the dashboard go to **Workers &
Pages → your Worker → Settings → Domains & Routes → Add → Custom domain**.
Links and QR codes then use the new address.

## Optional: TURN fallback

Some phones (strict mobile networks, corporate Wi-Fi) cannot connect peer to
peer. A TURN server relays audio for exactly those phones; everyone else stays
direct. Audio for those phones then passes through the TURN server.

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

Only connection setup passes through the relay: a few kilobytes when a phone
joins, nothing while audio plays. The page's files (fonts, logo) are served as
static files, which are free and unlimited. Cloudflare's free plan has daily
limits for Workers and Durable Objects requests that are far above what a few
concerts use. You can see your usage under **Workers & Pages → your Worker →
Metrics**; current limits: [Workers pricing](https://developers.cloudflare.com/workers/platform/pricing/).

## Remove the relay

Delete the Worker under **Workers & Pages → your Worker → Settings → Delete**.
Plugins using it can no longer connect.

## Troubleshooting

| What you see | What to do |
|---|---|
| `node: command not found` / `'node' is not recognized` | Node.js isn't installed, or the terminal was open during installation. Install it ([step 2](#2-install-nodejs)) and open a **new** terminal. |
| `npm error enoent … package.json` | The terminal isn't in the relay folder. Repeat [step 4](#4-open-a-terminal-in-the-relay-folder); `ls` / `dir` must list `package.json`. |
| Windows PowerShell: *running scripts is disabled on this system* | Use **Command Prompt** (`cmd`) instead, or type `npm.cmd` instead of `npm` and `npx.cmd` instead of `npx`. |
| `npm warn EBADENGINE` and the deploy fails | Your Node.js is older than version 22. Update it ([step 2](#2-install-nodejs)). |
| `wrangler login` doesn't open a browser | Copy the link the terminal shows into your browser. |
| *You need to register a workers.dev subdomain* | Run `npm run deploy` again and type a subdomain when asked, or set one in the dashboard under **Workers & Pages**. |
| *Authentication error* / *Not logged in* during deploy | Your sign-in expired. Run `npx wrangler login` again. |
| Plugin: *Passwort ungültig / Incorrect password* | Check the password; it is case sensitive. Set a new one with `npm run password`. |
| Plugin: *Relay-Version veraltet / Relay out of date* | Update the relay ([Updating](#updating)). |
| Plugin: *Plugin-Version veraltet / Plugin out of date* | Install the newer plugin ([installing.md](installing.md)). |
| Phones show *Keine Verbindung / No connection* | Their network blocks peer-to-peer connections; try another network, or add a [TURN fallback](#optional-turn-fallback). |

## For developers: run the relay locally

```bash
cp .dev.vars.example .dev.vars
```

Set a local `PUBLISH_PASSWORD` in `.dev.vars`, then:

```bash
npm run dev
```

The relay runs at `http://localhost:8787` and is reachable from other devices
on your network at `http://<your computer's IP>:8787`. Test without a DAW
using the CLI sender ([building.md](building.md#testing-without-a-daw)).

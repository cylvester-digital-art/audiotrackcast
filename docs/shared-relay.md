# Sharing your relay with other people

Other people can use the plugin with your relay instead of deploying their own.
Give each person **their own password**, so you can revoke one without
affecting anyone else.

Run these on your computer, with [Node.js 24](https://nodejs.org), from the
`relay/` folder of this project (or from the repository the Deploy button
created for you), after `npm install` and `npx wrangler login`. If you gave
your Worker a different name when deploying, set the same `"name"` in
`wrangler.jsonc` first; the commands use it to find your Worker.

## Add a person

```bash
npm run user:add -- anna --url https://audiotrackcast-relay.<you>.workers.dev
```

This creates a random password, stores it on your relay as the secret
`PUBLISH_PASSWORD_ANNA`, and prints a **connect code**:

```text
https://audiotrackcast-relay.<you>.workers.dev/#Xb3k…
```

Send that line to Anna privately. She pastes it into the plugin's **Relay**
field, which fills in both the address and her password.

Set `AUDIOTRACKCAST_RELAY_URL` in your shell to skip `--url` each time.

## Remove a person

```bash
npm run user:remove -- anna
```

From then on her plugin can no longer start streams on your relay (a stream
that is already running continues until it stops).

## List people

```bash
npm run user:list
```

Only names are shown; Cloudflare never reveals secret values.

## The shared password

`PUBLISH_PASSWORD` (set with `npm run password`) works alongside the personal
ones. Keep it for yourself. If you never set one and add no people, publishing
is open to anyone.

You can also manage these secrets in the Cloudflare dashboard under **Workers &
Pages → your Worker → Settings → Variables and Secrets**.

## What it costs you

Only signaling passes through your relay: a few kilobytes when a phone joins.
Audio goes directly from each person's plugin to their listeners. Usage
normally stays far inside Cloudflare's free Workers plan; you can see it in
the dashboard.

## Privacy note

When others use your relay, their and their listeners' IP addresses pass
through Cloudflare during connection setup. The relay stores nothing and keeps
no logs of its own (Cloudflare's own request logging applies). Phones and the
plugin also see each other's IP addresses, because the audio connection is
direct. If you run a relay for other people, tell them this, for example by
linking to this section.

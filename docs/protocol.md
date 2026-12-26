# AudioTrackCast protocol

## Addressing

Each plugin instance creates a random **publish key** on first use and saves it
in the DAW project:

```text
key       = base64url(32 random bytes)                    43 chars, secret
listen id = base64url(first 16 bytes of SHA-256(key))     22 chars, public
listen URL = https://<relay>/l/<listen id>                (the QR code)
```

Only the key holder can publish to a listen id, and the relay stores nothing:
it derives the listen id from the key on every publisher connection.
Implementations: `relay/src/protocol.js` (`listenIdForKey`) and
`plugin/src/core/StreamKey.cpp`; both are tested against the vector
`"audiotrackcast-test-key" → "sHAUd-vlpW0nbiqTD1AO4Q"`.

## Endpoints

| Route | Who | Purpose |
|---|---|---|
| `GET /l/<id>` | phone | listener page |
| `WS /ws/listen/<id>` | phone | signaling |
| `WS /ws/publish?v=<protocol>&key=<key>&pass=<password>` | plugin | signaling |
| `GET /api/status/<id>` | phone | `{ "live": bool, "listeners": n }` |
| `GET /assets/*`, `/listen.js`, `/` | phone | static files (styles, fonts, texts, logo); served without running the Worker |

Before Play, the page asks `/api/status` every 15 s while it is visible, and
not at all while the screen is off or the page is in the background.

Each listen id maps to one Durable Object (`SignalingRoom`) that holds the
WebSocket connections in memory only.

## Publish passwords

The relay accepts `PUBLISH_PASSWORD` and any number of
`PUBLISH_PASSWORD_<NAME>` secrets; a plugin's `pass` must match one of them
(compared timing-safely against all). With none configured, publishing is
open. Listening never needs a password.

## Connect codes

A connect code is the relay address with the password as URL fragment:
`https://relay.example.workers.dev/#<password>`. The plugin splits it into
address and password (`parseRelayInput` in `StreamKey.cpp`). The fragment is
never sent to the relay as part of a URL.

## Versioning

Plugins send `v=<protocolVersion>` when publishing (no `v` counts as 1). The
relay accepts `MIN_PLUGIN_PROTOCOL` to `PROTOCOL_VERSION` and otherwise
rejects with `plugin-outdated` or `relay-outdated`, which the plugin shows as
a message. Both welcome messages include the relay's `protocol`. The listener
page is served by the relay itself, so it always matches.

Bump the version only for incompatible changes; additive fields need no bump.

## Signaling messages (JSON over WebSocket)

Relay → plugin:

| Message | Meaning |
|---|---|
| `{type:"welcome", role:"publisher", protocol, listenId, listeners:[id…], iceServers}` | connected; offer to each listener already waiting |
| `{type:"listener-joined", id}` | a phone pressed Play; send it an offer |
| `{type:"listener-left", id}` | close that peer |
| `{type:"signal", from:id, data}` | answer or ICE candidate from a phone |
| `{type:"replaced"}` then close 4001 | another instance with the same key connected |
| `{type:"error", code, message}` then close 4003 | rejected: `auth` (wrong password), `invalid-key`, `plugin-outdated`, `relay-outdated` |

Plugin → relay: `{type:"signal", to:id, data}` with an offer or candidate.

Relay → phone:

| Message | Meaning |
|---|---|
| `{type:"welcome", role:"listener", protocol, id, live, iceServers}` | connected |
| `{type:"live"}` | publisher (re)connected; an offer follows |
| `{type:"ended"}` | publisher went off air or lost the relay |
| `{type:"signal", data}` | offer or ICE candidate from the plugin |
| `{type:"error", code:"full"}` then close 4029 | listener limit reached |

Phone → relay: `{type:"signal", data}` with the answer or a candidate.

`data` is `{description:{type,sdp}}` or `{candidate:{candidate,mid}}`.
`{"type":"ping"}` is answered with `{"type":"pong"}` without waking the
Durable Object. The plugin pings every 10 s and treats the connection as dead
after 25 s without any message.

### Losing the relay

Audio flows directly between plugin and phone, so a lost signaling connection
does not end it:

- The plugin keeps its peers and reconnects. It then sends an offer to every
  listener in `welcome`, including those still playing. An existing peer keeps
  sending until the new one is open, and stays if the offer is not answered
  within 30 s.
- The page keeps playing as long as audio packets arrive, and ignores offers
  meanwhile. If the audio stops later, it reconnects to get a fresh offer.
- If only the phone loses the relay, `listener-left` ends its connection and it
  starts over when it is back.
- Going off air closes the peers. The page then receives no more packets and
  shows the stream as paused.

Plugins and pages up to 0.2.1 start over instead (a short interruption); they
work with newer ones in any combination.

## Local mode (plugin's own web server)

In Local mode the plugin serves the listener page itself on
`http://<computer>:<port>` (default port 47800), with the page's
`<meta name="audiotrackcast-signaling">` set to `local`. Connection setup is
two HTTP requests instead of a WebSocket, without trickle ICE: on a local
network all candidates are gathered within milliseconds, and no STUN or TURN
servers are used.

| Route | Purpose |
|---|---|
| `GET /l/<id>` | listener page |
| `GET /assets/<file>`, `/listen.js`, `/` | static files, the same as on the relay (built into the plugin) |
| `GET /api/status/<id>` | `{ "live": bool, "listeners": n }` |
| `POST /api/session/<id>` | `{ "peer": peerId, "offer": {type:"offer", sdp} }`, the plugin's complete offer; `404 not-live`, `429 full` |
| `POST /api/session/<id>/<peer>/answer` | body `{type:"answer", sdp}` with the phone's candidates; `204` |
| `POST /api/session/<id>/<peer>/leave` | the phone stopped; `204` |

The page polls `/api/status` while playing to notice when the plugin stops
transmitting, and reconnects when it is live again. Implementation:
`plugin/src/core/LocalServer.cpp`.

## Media

- The plugin is always the offerer, with one send-only audio track per phone.
- Opus, 48 kHz stereo, 20 ms frames, in-band FEC, payload type 111,
  `stereo=1;sprop-stereo=1`. The phone munges its answer to also say
  `stereo=1`, otherwise browsers decode mono.
- Every packet is encoded once and sent to all connected phones.
- ICE: Cloudflare STUN by default (`stun:stun.cloudflare.com:3478`), or
  whatever `ICE_SERVERS` configures on the Worker.

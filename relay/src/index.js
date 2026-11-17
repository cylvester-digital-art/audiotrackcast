// SPDX-License-Identifier: MIT
import { DurableObject } from "cloudflare:workers";
import {
  PROTOCOL_VERSION,
  authorizePublisher,
  checkPluginProtocol,
  keyPattern,
  listenIdForKey,
  listenIdPattern,
  parseClientMessage,
  parseIceServers,
  parseMaxListeners,
  randomPeerId,
} from "./protocol.js";

// Routes
//   GET /l/<listenId>          listener page (what the QR code opens)
//   WS  /ws/listen/<listenId>  listener signaling
//   WS  /ws/publish?key=…&pass=…&v=…  plugin signaling (publish key, password, protocol version)
//   GET /api/status/<listenId> { live, listeners }
//   *                          static assets from public/
//
// Only signaling (SDP offers/answers and ICE candidates) passes through here.
// Audio flows directly from the plugin to each phone over WebRTC.

const CLOSE_REPLACED = 4001; // another plugin instance took over this link
const CLOSE_REJECTED = 4003; // wrong password or invalid key
const CLOSE_FULL = 4029; // listener limit reached

function json(value, status = 200) {
  return new Response(JSON.stringify(value), {
    status,
    headers: {
      "content-type": "application/json; charset=utf-8",
      "cache-control": "no-store",
      "access-control-allow-origin": "*",
    },
  });
}

function isWebSocket(request) {
  return request.headers.get("Upgrade")?.toLowerCase() === "websocket";
}

// Accepts the WebSocket only to tell the client why it is refused, then closes
// it. (A plain HTTP error would reach most WebSocket clients as an anonymous
// "connection failed".)
function rejectSocket(code, message) {
  const [client, server] = Object.values(new WebSocketPair());
  server.accept();
  server.send(JSON.stringify({ type: "error", code, message }));
  server.close(CLOSE_REJECTED, message);
  return new Response(null, { status: 101, webSocket: client });
}

// Forwards a request to a stream's Durable Object, telling it which role the
// connection has. The role is decided here, never taken from the client.
function toRoom(env, listenId, request, role) {
  const url = new URL(`https://room/${listenId}`);
  url.searchParams.set("role", role);
  return env.STREAMS.getByName(listenId).fetch(new Request(url, request));
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    const path = url.pathname;

    let match = path.match(/^\/l\/([A-Za-z0-9_-]{22})\/?$/);
    if (match) {
      return env.ASSETS.fetch(new Request(new URL("/listen", url), request));
    }

    match = path.match(/^\/ws\/listen\/([A-Za-z0-9_-]{22})$/);
    if (match) {
      if (!isWebSocket(request)) return json({ error: "Expected WebSocket" }, 426);
      return toRoom(env, match[1], request, "listener");
    }

    if (path === "/ws/publish") {
      if (!isWebSocket(request)) return json({ error: "Expected WebSocket" }, 426);
      const outdated = checkPluginProtocol(url.searchParams.get("v"));
      if (outdated) return rejectSocket(outdated.code, outdated.message);
      const key = url.searchParams.get("key") || "";
      if (!keyPattern.test(key)) return rejectSocket("invalid-key", "Invalid publish key");
      if (!(await authorizePublisher(env, url.searchParams.get("pass")))) {
        await new Promise((resolve) => setTimeout(resolve, 800));
        return rejectSocket("auth", "Wrong publish password");
      }
      return toRoom(env, await listenIdForKey(key), request, "publisher");
    }

    match = path.match(/^\/api\/status\/([A-Za-z0-9_-]{22})$/);
    if (match) {
      return json(await env.STREAMS.getByName(match[1]).status());
    }

    return env.ASSETS.fetch(request);
  },
};

function attachment(socket) {
  return socket.deserializeAttachment() || {};
}

export class SignalingRoom extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    // Keepalive pings are answered without waking the object.
    ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair('{"type":"ping"}', '{"type":"pong"}'));
  }

  // Live sockets of one role (excludes ones that left or were replaced but
  // have not finished closing yet).
  sockets(role) {
    return this.ctx.getWebSockets().filter((socket) => {
      const info = attachment(socket);
      return info.role === role && !info.left && !info.replaced;
    });
  }

  publisher() {
    return this.sockets("publisher")[0];
  }

  send(socket, message) {
    try {
      socket.send(JSON.stringify(message));
    } catch {
      // Socket already closing; its close handler cleans up.
    }
  }

  async fetch(request) {
    const url = new URL(request.url);
    const listenId = url.pathname.slice(1);
    const role = url.searchParams.get("role");
    if (!listenIdPattern.test(listenId) || !["publisher", "listener"].includes(role)) {
      return json({ error: "Invalid request" }, 400);
    }

    const iceServers = parseIceServers(this.env.ICE_SERVERS);
    const pair = new WebSocketPair();
    const [client, server] = Object.values(pair);

    if (role === "publisher") {
      // Only the holder of the key reaches this point, so a new publisher
      // replaces a stale one (e.g. after the plugin lost its connection).
      for (const old of this.sockets("publisher")) {
        old.serializeAttachment({ ...attachment(old), replaced: true });
        this.send(old, { type: "replaced" });
        old.close(CLOSE_REPLACED, "Replaced by another publisher");
      }
      this.ctx.acceptWebSocket(server);
      server.serializeAttachment({ role: "publisher", listenId });
      const listeners = this.sockets("listener").map((socket) => attachment(socket).id);
      this.send(server, { type: "welcome", role: "publisher", protocol: PROTOCOL_VERSION, listenId, listeners, iceServers });
      for (const listener of this.sockets("listener")) this.send(listener, { type: "live" });
      return new Response(null, { status: 101, webSocket: client });
    }

    const id = randomPeerId();
    this.ctx.acceptWebSocket(server);
    if (this.sockets("listener").length >= parseMaxListeners(this.env.MAX_LISTENERS)) {
      this.send(server, { type: "error", code: "full", message: "This stream has reached its listener limit" });
      server.close(CLOSE_FULL, "Listener limit reached");
      return new Response(null, { status: 101, webSocket: client });
    }
    server.serializeAttachment({ role: "listener", id, listenId });
    const publisher = this.publisher();
    this.send(server, { type: "welcome", role: "listener", protocol: PROTOCOL_VERSION, id, live: Boolean(publisher), iceServers });
    if (publisher) this.send(publisher, { type: "listener-joined", id });
    return new Response(null, { status: 101, webSocket: client });
  }

  async webSocketMessage(socket, raw) {
    const from = attachment(socket);
    const message = parseClientMessage(raw, from.role);
    if (!message) return this.send(socket, { type: "error", code: "invalid", message: "Invalid message" });

    if (from.role === "publisher") {
      const target = this.sockets("listener").find((candidate) => attachment(candidate).id === message.to);
      if (target) this.send(target, { type: "signal", data: message.data });
      return;
    }

    const publisher = this.publisher();
    if (publisher) this.send(publisher, { type: "signal", from: from.id, data: message.data });
  }

  async webSocketClose(socket, code, reason) {
    this.left(socket);
    try {
      socket.close(code, reason);
    } catch {
      // Already closed.
    }
  }

  async webSocketError(socket) {
    this.left(socket);
  }

  left(socket) {
    const info = attachment(socket);
    if (info.left) return;
    socket.serializeAttachment({ ...info, left: true });
    if (info.role === "listener") {
      const publisher = this.publisher();
      if (publisher) this.send(publisher, { type: "listener-left", id: info.id });
    } else if (info.role === "publisher" && !info.replaced) {
      for (const listener of this.sockets("listener")) this.send(listener, { type: "ended" });
    }
  }

  status() {
    return { live: Boolean(this.publisher()), listeners: this.sockets("listener").length };
  }
}

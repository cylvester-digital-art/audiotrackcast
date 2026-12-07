import assert from "node:assert/strict";
import { test } from "node:test";
import {
  PROTOCOL_VERSION,
  authorizePublisher,
  checkPluginProtocol,
  publishPasswords,
  DEFAULT_ICE_SERVERS,
  DEFAULT_MAX_LISTENERS,
  keyPattern,
  listenIdForKey,
  listenIdPattern,
  parseClientMessage,
  parseIceServers,
  parseMaxListeners,
  randomPeerId,
  secretsEqual,
} from "../src/protocol.js";

const KEY = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"; // 43 chars

test("listen id is a stable 22-char base64url hash of the key", async () => {
  assert.ok(keyPattern.test(KEY));
  const id = await listenIdForKey(KEY);
  assert.ok(listenIdPattern.test(id));
  assert.equal(id, await listenIdForKey(KEY));
  assert.notEqual(id, await listenIdForKey(KEY.replace(/A$/, "B")));
});

test("listen id matches the plugin's derivation (SHA-256, first 16 bytes, base64url)", async () => {
  // Same vector as plugin/src/core/StreamKey.cpp self-test.
  assert.equal(await listenIdForKey("audiotrackcast-test-key"), "sHAUd-vlpW0nbiqTD1AO4Q");
});

test("secretsEqual compares exactly", async () => {
  assert.equal(await secretsEqual("abc", "abc"), true);
  assert.equal(await secretsEqual("abc", "abd"), false);
  assert.equal(await secretsEqual("abc", ""), false);
});

test("peer ids are 12-char base64url", () => {
  assert.match(randomPeerId(), /^[A-Za-z0-9_-]{12}$/);
});

test("ICE servers default to Cloudflare STUN and accept TURN", () => {
  assert.deepEqual(parseIceServers(undefined), DEFAULT_ICE_SERVERS);
  assert.deepEqual(parseIceServers("not json"), DEFAULT_ICE_SERVERS);
  assert.deepEqual(parseIceServers('[{"urls":"http://evil"}]'), DEFAULT_ICE_SERVERS);
  const turn = [{ urls: ["turn:turn.example.com:3478"], username: "u", credential: "p" }];
  assert.deepEqual(parseIceServers(JSON.stringify(turn)), turn);
});

test("max listeners parses with a default", () => {
  assert.equal(parseMaxListeners(undefined), DEFAULT_MAX_LISTENERS);
  assert.equal(parseMaxListeners("12"), 12);
  assert.equal(parseMaxListeners("-1"), DEFAULT_MAX_LISTENERS);
});

const offer = { description: { type: "offer", sdp: "v=0" } };
const answer = { description: { type: "answer", sdp: "v=0" } };
const candidate = { candidate: { candidate: "candidate:1 1 UDP 1 1.2.3.4 5 typ host", mid: "0" } };

test("publishers send offers and candidates to a listener", () => {
  assert.ok(parseClientMessage(JSON.stringify({ type: "signal", to: "abcdefghijkl", data: offer }), "publisher"));
  assert.ok(parseClientMessage(JSON.stringify({ type: "signal", to: "abcdefghijkl", data: candidate }), "publisher"));
  assert.equal(parseClientMessage(JSON.stringify({ type: "signal", data: offer }), "publisher"), null);
  assert.equal(parseClientMessage(JSON.stringify({ type: "signal", to: "abcdefghijkl", data: answer }), "publisher"), null);
});

test("listeners send answers and candidates only", () => {
  assert.ok(parseClientMessage(JSON.stringify({ type: "signal", data: answer }), "listener"));
  assert.ok(parseClientMessage(JSON.stringify({ type: "signal", data: candidate }), "listener"));
  assert.equal(parseClientMessage(JSON.stringify({ type: "signal", data: offer }), "listener"), null);
  assert.equal(parseClientMessage("{", "listener"), null);
  assert.equal(parseClientMessage(JSON.stringify({ type: "other" }), "listener"), null);
  assert.equal(parseClientMessage("x".repeat(70 * 1024), "listener"), null);
});

test("plugin protocol version is checked", () => {
  assert.equal(checkPluginProtocol(undefined), null); // plugins from before versioning
  assert.equal(checkPluginProtocol(String(PROTOCOL_VERSION)), null);
  assert.equal(checkPluginProtocol("0").code, "plugin-outdated");
  assert.equal(checkPluginProtocol("abc").code, "plugin-outdated");
  assert.equal(checkPluginProtocol(String(PROTOCOL_VERSION + 1)).code, "relay-outdated");
});

test("publishing is open when no password is configured", async () => {
  assert.deepEqual(publishPasswords({ OTHER: "x", PUBLISH_PASSWORD: "" }), []);
  assert.equal(await authorizePublisher({}, ""), "open");
});

test("shared and per-person passwords both work and are separate", async () => {
  const env = { PUBLISH_PASSWORD: "shared", PUBLISH_PASSWORD_GUEST1: "guest1-pw", PUBLISH_PASSWORD_GUEST_2: "guest2-pw", ICE_SERVERS: "[]" };
  assert.deepEqual(publishPasswords(env).map((p) => p.name).sort(), ["default", "guest1", "guest_2"]);
  assert.equal(await authorizePublisher(env, "shared"), "default");
  assert.equal(await authorizePublisher(env, "guest1-pw"), "guest1");
  assert.equal(await authorizePublisher(env, "guest2-pw"), "guest_2");
  assert.equal(await authorizePublisher(env, "wrong"), null);
  assert.equal(await authorizePublisher(env, ""), null);
  assert.equal(await authorizePublisher(env, undefined), null);
});

test("revoking one person leaves the others working", async () => {
  const env = { PUBLISH_PASSWORD_GUEST1: "guest1-pw" };
  assert.equal(await authorizePublisher(env, "guest2-pw"), null);
  assert.equal(await authorizePublisher(env, "guest1-pw"), "guest1");
});

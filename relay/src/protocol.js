// Pure helpers shared by the Worker and the tests. No Cloudflare APIs here.
// SPDX-License-Identifier: MIT

export const MAX_MESSAGE_BYTES = 64 * 1024;

// Signaling protocol version. Plugins send theirs as ?v=; the relay accepts
// MIN_PLUGIN_PROTOCOL..PROTOCOL_VERSION and tells others to update.
// Plugins from before versioning send nothing, which counts as 1.
export const PROTOCOL_VERSION = 1;
export const MIN_PLUGIN_PROTOCOL = 1;

export function checkPluginProtocol(raw) {
  const version = raw == null || raw === "" ? 1 : Number.parseInt(raw, 10);
  if (!Number.isInteger(version) || version < MIN_PLUGIN_PROTOCOL) {
    return { code: "plugin-outdated", message: "Please update the AudioTrackCast plugin to use this relay" };
  }
  if (version > PROTOCOL_VERSION) {
    return { code: "relay-outdated", message: "This relay is older than your plugin. Ask its owner to update it" };
  }
  return null;
}

// Publish passwords: PUBLISH_PASSWORD (one shared password) and/or any number
// of per-person ones, PUBLISH_PASSWORD_<NAME> (e.g. PUBLISH_PASSWORD_GUEST1),
// each a separate Worker secret so they can be added and revoked one by one.
// Returns [{ name, password }]; empty means publishing is open.
export function publishPasswords(env) {
  const result = [];
  for (const [binding, value] of Object.entries(env || {})) {
    if (typeof value !== "string" || value === "") continue;
    if (binding === "PUBLISH_PASSWORD") result.push({ name: "default", password: value });
    else if (/^PUBLISH_PASSWORD_[A-Z0-9_]+$/.test(binding)) {
      result.push({ name: binding.slice("PUBLISH_PASSWORD_".length).toLowerCase(), password: value });
    }
  }
  return result;
}

// Checks a publish password against every configured one (always all of
// them, so timing does not reveal which matched). Returns the matching
// person's name, "open" if no passwords are configured, or null.
export async function authorizePublisher(env, pass) {
  const passwords = publishPasswords(env);
  if (passwords.length === 0) return "open";
  let match = null;
  for (const { name, password } of passwords) {
    if ((await secretsEqual(password, pass || "")) && match === null) match = name;
  }
  return match;
}

// Publish key: 32 random bytes, base64url (43 chars). Created and kept by the
// plugin instance; never shown to listeners.
export const keyPattern = /^[A-Za-z0-9_-]{43}$/;

// Listen id: first 16 bytes of SHA-256(key), base64url (22 chars). Public: it
// is what the QR code / listener URL contains.
export const listenIdPattern = /^[A-Za-z0-9_-]{22}$/;

export const DEFAULT_ICE_SERVERS = [{ urls: "stun:stun.cloudflare.com:3478" }];
export const DEFAULT_MAX_LISTENERS = 50;

export function base64url(bytes) {
  let binary = "";
  for (const byte of bytes) binary += String.fromCharCode(byte);
  return btoa(binary).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}

export async function listenIdForKey(key) {
  const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(key)));
  return base64url(digest.subarray(0, 16));
}

export async function secretsEqual(left, right) {
  const digest = async (value) =>
    new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(value)));
  const [a, b] = await Promise.all([digest(left), digest(right)]);
  return a.every((byte, index) => byte === b[index]);
}

export function randomPeerId() {
  return base64url(crypto.getRandomValues(new Uint8Array(9))); // 12 chars
}

export function parseIceServers(raw) {
  if (!raw) return DEFAULT_ICE_SERVERS;
  try {
    const list = typeof raw === "string" ? JSON.parse(raw) : raw;
    if (!Array.isArray(list) || list.length === 0) return DEFAULT_ICE_SERVERS;
    const valid = list.filter((server) => {
      const urls = Array.isArray(server?.urls) ? server.urls : [server?.urls];
      return urls.length > 0 && urls.every((url) => typeof url === "string" && /^(stun|turns?):/.test(url));
    });
    return valid.length ? valid : DEFAULT_ICE_SERVERS;
  } catch {
    return DEFAULT_ICE_SERVERS;
  }
}

export function parseMaxListeners(raw) {
  const value = Number.parseInt(raw ?? "", 10);
  return Number.isFinite(value) && value > 0 ? value : DEFAULT_MAX_LISTENERS;
}

// Signaling payload: { description: { type, sdp } } or { candidate: { candidate, mid } }.
function validSignalData(data) {
  if (typeof data !== "object" || data === null) return false;
  if (data.description) {
    const { type, sdp } = data.description;
    return ["offer", "answer"].includes(type) && typeof sdp === "string";
  }
  if (data.candidate) {
    const { candidate, mid } = data.candidate;
    return typeof candidate === "string" && (mid === undefined || typeof mid === "string");
  }
  return false;
}

// Parses a message from a client. Publishers address a listener with `to`;
// listeners always talk to the publisher, so they send no `to`.
export function parseClientMessage(raw, role) {
  if (typeof raw !== "string" || new TextEncoder().encode(raw).byteLength > MAX_MESSAGE_BYTES) return null;
  let message;
  try {
    message = JSON.parse(raw);
  } catch {
    return null;
  }
  if (message?.type !== "signal" || !validSignalData(message.data)) return null;
  if (role === "publisher") {
    if (typeof message.to !== "string" || !/^[A-Za-z0-9_-]{12}$/.test(message.to)) return null;
    if (message.data.description && message.data.description.type !== "offer") return null;
  } else if (message.data.description && message.data.description.type !== "answer") {
    return null;
  }
  return message;
}

// AudioTrackCast listener: receives one stereo Opus track over WebRTC, directly
// from the plugin. Two ways to set up the connection:
//
//   relay: served by the Cloudflare relay; signaling over a WebSocket.
//   local: served by the plugin itself on the local network; signaling over
//          two plain HTTP requests (see plugin/src/core/LocalServer.h).
"use strict";

const listenId = location.pathname.match(/^\/l\/([A-Za-z0-9_-]{22})/)?.[1];
const wsBase = `${location.protocol === "https:" ? "wss:" : "ws:"}//${location.host}`;
const signaling = document.querySelector('meta[name="audiotrackcast-signaling"]')?.content === "local" ? "local" : "relay";

const $ = (id) => document.getElementById(id);
const player = $("player");

let wanted = false; // user pressed Play and has not pressed Stop
let ws = null;
let pc = null;
// Local mode needs no STUN: phone and computer are on the same network.
let iceServers = signaling === "local" ? [] : [{ urls: "stun:stun.cloudflare.com:3478" }];
let localPeer = null; // local mode: the plugin's id for this phone's session
let liveTimer = null;
let reconnectDelay = 1000;
let reconnectTimer = null;
let statusTimer = null;
let statsTimer = null;
let wakeLock = null;
let connectTimeout = null;
let signals = Promise.resolve(); // relay messages are handled one after the other
let onAir = false;               // relay mode: the plugin is connected to the relay
let offerIgnored = false;        // relay mode: see onPeerSignal()

// Status: a dot top left; the words (keys in assets/i18n.js) are for screen
// readers only. state: "live", "wait", "error" or "" (unknown).
let shown = { state: "", key: "" };

function show(state, key = "") {
  shown = { state, key };
  $("dot").className = `dot ${state}`;
  $("status").textContent = key ? i18n.t(key) : "";
  document.body.classList.toggle("live", state === "live");
  document.body.classList.toggle("waiting", wanted && state === "wait");
}

function setPlayLabel() {
  $("play").setAttribute("aria-checked", String(wanted && !document.body.classList.contains("blocked")));
}

i18n.onChange(() => {
  show(shown.state, shown.key);
  setPlayLabel();
});

// --- Before Play: show whether the stream is live -------------------------

// Every 15 s while the page is visible, and right away when it becomes
// visible again; a phone in a pocket asks nothing.
async function pollStatus() {
  if (wanted || document.visibilityState !== "visible") return;
  try {
    const response = await fetch(`/api/status/${listenId}`, { cache: "no-store" });
    const { live } = await response.json();
    if (!wanted) live ? show("live", "live") : show("", "notLive");
  } catch {
    if (!wanted) show("error", signaling === "local" ? "unreachable" : "offline");
  }
}

// --- Playback ---------------------------------------------------------------

function unlockAudio() {
  // iOS: play through the media channel so the silent switch does not mute it.
  try { if (navigator.audioSession) navigator.audioSession.type = "playback"; } catch {}
  // A gesture-initiated play() unlocks the element for the stream that
  // arrives later.
  player.srcObject = new MediaStream();
  player.play().catch(() => {});
}

async function keepAwake() {
  try {
    if ("wakeLock" in navigator && document.visibilityState === "visible") {
      wakeLock = await navigator.wakeLock.request("screen");
    }
  } catch {}
}

function start() {
  wanted = true;
  document.body.classList.add("playing");
  document.body.classList.remove("failed");
  setPlayLabel();
  unlockAudio();
  keepAwake();
  if ("mediaSession" in navigator) {
    navigator.mediaSession.metadata = new MediaMetadata({ title: "AudioTrackCast", artist: "CYLVESTER" });
  }
  reconnectDelay = 1000;
  signaling === "local" ? connectLocal() : connect();
  statsTimer = setInterval(updateStats, 1000);
  startMeter();
}

function stop() {
  wanted = false;
  document.body.classList.remove("playing", "failed", "waiting", "blocked");
  setPlayLabel();
  clearTimeout(reconnectTimer);
  clearInterval(statsTimer);
  clearInterval(liveTimer);
  stopMeter();
  leaveLocal();
  closePeer();
  if (ws) {
    ws.onclose = null;
    ws.close();
    ws = null;
  }
  player.pause();
  player.srcObject = null;
  wakeLock?.release().catch(() => {});
  wakeLock = null;
  pollStatus();
}

// --- Signaling --------------------------------------------------------------

function send(message) {
  if (ws?.readyState === WebSocket.OPEN) ws.send(JSON.stringify(message));
}

// The audio comes directly from the plugin, so it keeps playing without the
// relay.
function connect() {
  if (!connected()) show("wait", "connecting");
  const socket = new WebSocket(`${wsBase}/ws/listen/${listenId}`);
  ws = socket;
  ws.onmessage = (event) => {
    signals = signals.then(() => (ws === socket ? onSignal(JSON.parse(event.data)) : undefined)).catch(() => {});
  };
  ws.onclose = (event) => {
    ws = null;
    if (!wanted) return;
    if (!connected()) {
      closePeer();
      if (event.code === 4029) {
        show("error", "full");
        document.body.classList.add("failed");
        return;
      }
      show("wait", "connecting");
    }
    reconnectTimer = setTimeout(connect, reconnectDelay);
    reconnectDelay = Math.min(reconnectDelay * 2, 10000);
  };
}

// Asks the plugin for a fresh offer. Does not wait for the old socket to close,
// which can take the browser ten seconds.
function reconnect() {
  clearTimeout(reconnectTimer);
  if (ws) {
    ws.onclose = null;
    ws.close();
  }
  connect();
}

async function onSignal(message) {
  switch (message.type) {
    case "welcome":
      reconnectDelay = 1000;
      if (message.iceServers?.length) iceServers = message.iceServers;
      onAir = message.live;
      if (!connected()) show("wait", onAir ? "connecting" : "notLive");
      break;
    case "live":
      onAir = true;
      if (!connected()) show("wait", "connecting");
      break;
    case "ended":
      // Off air, or the plugin only lost the relay.
      onAir = false;
      if (!(await audioArrives())) audioStopped();
      break;
    case "signal":
      await onPeerSignal(message.data);
      break;
    case "error":
      if (message.code === "full" && !connected()) show("error", "full");
      break;
  }
}

// --- Local signaling (page served by the plugin) ---------------------------

function scheduleLocal(delay) {
  clearTimeout(reconnectTimer);
  reconnectTimer = setTimeout(connectLocal, delay);
}

async function post(path, body) {
  return fetch(path, {
    method: "POST",
    cache: "no-store",
    headers: body ? { "content-type": "application/json" } : undefined,
    body: body ? JSON.stringify(body) : undefined,
  });
}

function leaveLocal() {
  if (!localPeer) return;
  const url = `/api/session/${listenId}/${localPeer}/leave`;
  localPeer = null;
  if (!navigator.sendBeacon?.(url)) post(url).catch(() => {});
}

// Resolves once the browser has gathered its candidates, so the answer can
// carry them (no trickle), or after `timeout` ms with what it has.
function gatheringComplete(peer, timeout) {
  if (peer.iceGatheringState === "complete") return Promise.resolve();
  return new Promise((resolve) => {
    const timer = setTimeout(resolve, timeout);
    peer.addEventListener("icegatheringstatechange", () => {
      if (peer.iceGatheringState === "complete") {
        clearTimeout(timer);
        resolve();
      }
    });
  });
}

async function connectLocal() {
  if (!wanted) return;
  clearTimeout(reconnectTimer);
  leaveLocal();
  if (!pc) show("wait", "connecting");

  let response;
  try {
    response = await post(`/api/session/${listenId}`);
  } catch {
    if (!wanted) return;
    show("error", "unreachable");
    scheduleLocal(3000);
    return;
  }
  if (!wanted) return;
  if (response.status === 429) {
    show("error", "full");
    document.body.classList.add("failed");
    return;
  }
  if (!response.ok) {
    // Not transmitting yet: try again shortly.
    show("wait", "notLive");
    scheduleLocal(2000);
    return;
  }

  try {
    const { peer: peerId, offer } = await response.json();
    const peer = createPeer();
    localPeer = peerId;
    await peer.setRemoteDescription(offer);
    const answer = await peer.createAnswer();
    answer.sdp = preferStereo(answer.sdp);
    await peer.setLocalDescription(answer);
    await gatheringComplete(peer, 2000);
    if (pc !== peer || !wanted) return;
    const sent = await post(`/api/session/${listenId}/${peerId}/answer`, { type: "answer", sdp: peer.localDescription.sdp });
    if (!sent.ok) throw new Error("answer refused");
  } catch {
    if (!wanted) return;
    closePeer();
    show("wait", "connecting");
    scheduleLocal(2000);
    return;
  }

  // Notice when the plugin stops transmitting, and reconnect when it is back.
  clearInterval(liveTimer);
  liveTimer = setInterval(checkLocalLive, 3000);
}

async function checkLocalLive() {
  if (!wanted || !pc) return;
  try {
    const response = await fetch(`/api/status/${listenId}`, { cache: "no-store" });
    const { live } = await response.json();
    if (!live) pauseLocal();
  } catch {
    // The plugin is gone (DAW closed, plugin removed, computer asleep).
    if (pc && pc.connectionState !== "connected") lostComputer();
  }
}

function pauseLocal() {
  localPeer = null; // the plugin already dropped this session
  closePeer();
  show("wait", "paused");
  scheduleLocal(2000);
}

function lostComputer() {
  localPeer = null;
  closePeer();
  show("error", "unreachable");
  scheduleLocal(3000);
}

// --- WebRTC -----------------------------------------------------------------

// Browsers answer Opus as mono unless the answer asks for stereo.
function preferStereo(sdp) {
  const pt = sdp.match(/a=rtpmap:(\d+) opus\/48000\/2/i)?.[1];
  if (!pt) return sdp;
  return sdp.replace(new RegExp(`a=fmtp:${pt} (.*)`), (line, params) => {
    const kept = params.split(";").filter((p) => p && !/^\s*(stereo|sprop-stereo)=/.test(p));
    return `a=fmtp:${pt} ${[...kept, "stereo=1", "sprop-stereo=1"].join(";")}`;
  });
}

function closePeer() {
  clearTimeout(connectTimeout);
  if (pc) {
    pc.ontrack = pc.onicecandidate = pc.onconnectionstatechange = null;
    pc.close();
    pc = null;
  }
}

function connected() {
  return pc?.connectionState === "connected";
}

async function packetsReceived() {
  let packets = 0;
  (await pc?.getStats())?.forEach((entry) => {
    if (entry.type === "inbound-rtp" && entry.kind === "audio") packets = entry.packetsReceived;
  });
  return packets;
}

// Browsers may take long to notice that the other side closed the connection,
// so this looks for packets, for half a second.
async function audioArrives() {
  if (!connected()) return false;
  const before = await packetsReceived();
  await new Promise((resolve) => setTimeout(resolve, 500));
  return connected() && (await packetsReceived()) > before;
}

// Relay mode: the plugin has closed the connection.
function audioStopped() {
  closePeer();
  if (!wanted) return;
  show("wait", onAir ? "connecting" : "paused");
  if (onAir) reconnect(); // otherwise an offer comes when the plugin is back
}

function createPeer() {
  closePeer();
  offerIgnored = false;
  silentSeconds = 0;
  pc = new RTCPeerConnection({ iceServers });
  pc.ontrack = (event) => {
    const stream = event.streams[0] || new MediaStream([event.track]);
    player.srcObject = stream;
    player.play().catch(() => {
      // The browser wants another tap: show the switch as off until then.
      document.body.classList.add("blocked");
      setPlayLabel();
      show("error", "tapAgain");
    });
  };
  pc.onicecandidate = (event) => {
    if (event.candidate?.candidate) {
      send({ type: "signal", data: { candidate: { candidate: event.candidate.candidate, mid: event.candidate.sdpMid ?? "0" } } });
    }
  };
  pc.onconnectionstatechange = () => {
    const state = pc?.connectionState;
    if (state === "connected") {
      clearTimeout(connectTimeout);
      document.body.classList.remove("failed");
      show("live", "live");
    } else if (state === "disconnected") {
      show("wait", "unstable");
    } else if (state === "failed") {
      failDirect();
    }
  };
  // ICE normally connects within a few seconds; give up after 15.
  connectTimeout = setTimeout(() => {
    if (pc && pc.connectionState !== "connected") failDirect();
  }, 15000);
  return pc;
}

async function failDirect() {
  if (signaling === "relay" && (!onAir || offerIgnored)) return audioStopped();
  closePeer();
  if (signaling === "local") {
    leaveLocal();
    // The plugin may simply have stopped transmitting, or be gone.
    try {
      const response = await fetch(`/api/status/${listenId}`, { cache: "no-store" });
      if (!(await response.json()).live) return pauseLocal();
    } catch {
      return lostComputer();
    }
  }
  show("error", "failed");
  document.body.classList.add("failed");
}

async function onPeerSignal(data) {
  if (data.description?.type === "offer") {
    // After a relay dropout the plugin sends everybody a new offer. Whoever
    // still hears the stream does not need it.
    if (await audioArrives()) {
      offerIgnored = true;
      return;
    }
    if (!wanted) return;
    const peer = createPeer();
    await peer.setRemoteDescription(data.description);
    const answer = await peer.createAnswer();
    answer.sdp = preferStereo(answer.sdp);
    await peer.setLocalDescription(answer);
    send({ type: "signal", data: { description: { type: "answer", sdp: peer.localDescription.sdp } } });
  } else if (data.candidate && pc && !offerIgnored) {
    try {
      await pc.addIceCandidate({ candidate: data.candidate.candidate, sdpMid: data.candidate.mid ?? "0" });
    } catch {}
  }
}

// --- Stats ------------------------------------------------------------------

let lastEmitted = 0;
let lastDelay = 0;
let lastPackets = 0;
let silentSeconds = 0; // without a single packet

async function updateStats() {
  if (!pc) return;
  const report = await pc.getStats();
  let inbound = null;
  const codecs = new Map();
  report.forEach((entry) => {
    if (entry.type === "inbound-rtp" && entry.kind === "audio") inbound = entry;
    if (entry.type === "codec") codecs.set(entry.id, entry);
  });
  if (!inbound) return;
  silentSeconds = inbound.packetsReceived === lastPackets ? silentSeconds + 1 : 0;
  lastPackets = inbound.packetsReceived;
  if (signaling === "relay" && silentSeconds >= 3 && (!onAir || offerIgnored)) return audioStopped();
  const codec = codecs.get(inbound.codecId);
  // Average jitter-buffer delay over the last interval.
  const emitted = inbound.jitterBufferEmittedCount || 0;
  const delay = inbound.jitterBufferDelay || 0;
  const bufferMs = emitted > lastEmitted ? ((delay - lastDelay) / (emitted - lastEmitted)) * 1000 : 0;
  lastEmitted = emitted;
  lastDelay = delay;
  const stats = {
    channels: codec?.channels ?? null,
    packetsReceived: inbound.packetsReceived,
    packetsLost: inbound.packetsLost,
    jitterMs: Math.round((inbound.jitter || 0) * 1000),
    bufferMs: Math.round(bufferMs),
    audioLevel: inbound.audioLevel ?? null,
  };
  // For diagnostics (browser console); nothing technical is shown on the page.
  window.audioTrackCastStats = stats;
}

// --- Level meter ------------------------------------------------------------
// Shows that audio is arriving. Reads the received level from the WebRTC
// stats, so the audio path itself is untouched (no Web Audio graph).

const meterBar = $("meter-bar");
const METER_FLOOR_DB = -60;
// The stats give a new reading only every 100 ms. The bar glides towards it
// on every frame instead of jumping: quick to rise, slow to fall.
const METER_ATTACK_S = 0.09;
const METER_RELEASE_S = 0.45;
let meterPoll = null;
let meterFrame = 0;
let meterTarget = METER_FLOOR_DB; // latest reading, dBFS
let meterShown = METER_FLOOR_DB;  // drawn value, glides towards the reading
let meterLastTime = 0;
let lastEnergy = null;

async function readLevel() {
  if (!pc || document.visibilityState !== "visible") return;
  let inbound = null;
  (await pc.getStats()).forEach((entry) => {
    if (entry.type === "inbound-rtp" && entry.kind === "audio") inbound = entry;
  });
  if (!inbound) return;
  let level = null;
  // Average level since the last reading, from the energy counters ...
  if (typeof inbound.totalAudioEnergy === "number" && typeof inbound.totalSamplesDuration === "number") {
    const energy = { e: inbound.totalAudioEnergy, d: inbound.totalSamplesDuration };
    if (lastEnergy && energy.d > lastEnergy.d) level = Math.sqrt((energy.e - lastEnergy.e) / (energy.d - lastEnergy.d));
    lastEnergy = energy;
  }
  // ... or the browser's own recent level.
  if (level === null && typeof inbound.audioLevel === "number") level = inbound.audioLevel;
  if (level === null) return;
  meterTarget = level > 0 ? Math.max(METER_FLOOR_DB, 20 * Math.log10(level)) : METER_FLOOR_DB;
}

function drawMeter(time) {
  // Frame time, capped so a stalled frame (tab switch) cannot cause a jump.
  const seconds = meterLastTime ? Math.min(0.05, (time - meterLastTime) / 1000) : 0;
  meterLastTime = time;
  const tau = meterTarget > meterShown ? METER_ATTACK_S : METER_RELEASE_S;
  meterShown += (meterTarget - meterShown) * (1 - Math.exp(-seconds / tau));
  const fraction = Math.min(1, Math.max(0, (meterShown - METER_FLOOR_DB) / -METER_FLOOR_DB));
  meterBar.style.transform = `scaleX(${fraction.toFixed(4)})`;
  meterFrame = requestAnimationFrame(drawMeter);
}

function startMeter() {
  stopMeter();
  meterPoll = setInterval(() => readLevel().catch(() => {}), 100);
  meterFrame = requestAnimationFrame(drawMeter);
}

function stopMeter() {
  clearInterval(meterPoll);
  cancelAnimationFrame(meterFrame);
  meterPoll = null;
  meterTarget = meterShown = METER_FLOOR_DB;
  meterLastTime = 0;
  lastEnergy = null;
  meterBar.style.transform = "scaleX(0)";
}

// --- Wiring -----------------------------------------------------------------

$("play").addEventListener("click", () => {
  if (document.body.classList.contains("blocked")) {
    document.body.classList.remove("blocked");
    setPlayLabel();
    player.play().then(() => show("live", "live")).catch(() => {
      document.body.classList.add("blocked");
      setPlayLabel();
    });
    return;
  }
  wanted ? stop() : start();
});
$("retry").addEventListener("click", () => {
  document.body.classList.remove("failed");
  closePeer();
  signaling === "local" ? connectLocal() : reconnect();
});
// Tell the plugin when the page goes away, so the listener count is right.
window.addEventListener("pagehide", leaveLocal);
document.addEventListener("visibilitychange", () => {
  if (document.visibilityState !== "visible") return;
  // The OS releases the wake lock when the page is hidden; take it again.
  if (wanted && (!wakeLock || wakeLock.released)) keepAwake();
  pollStatus();
});

if (!listenId) {
  show("error", "invalid");
  $("play").disabled = true;
} else {
  setPlayLabel();
  pollStatus();
  statusTimer = setInterval(pollStatus, 15000);
}

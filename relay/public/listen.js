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
const offlineHint = signaling === "local"
  ? "Connect this phone to the same Wi-Fi as the computer"
  : "Check your internet connection";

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

function show(state, text, hint = "") {
  $("dot").className = `dot ${state}`;
  $("status").textContent = text;
  $("hint").textContent = hint;
}

// --- Before Play: show whether the stream is live -------------------------

async function pollStatus() {
  if (wanted) return;
  try {
    const response = await fetch(`/api/status/${listenId}`, { cache: "no-store" });
    const { live } = await response.json();
    if (!wanted) live ? show("live", "Live", "Tap to listen") : show("wait", "Not live yet", "Tap to listen as soon as it starts");
  } catch {
    if (!wanted) show("error", "Offline", offlineHint);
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
  $("play").setAttribute("aria-label", "Stop");
  unlockAudio();
  keepAwake();
  if ("mediaSession" in navigator) {
    navigator.mediaSession.metadata = new MediaMetadata({ title: "AudioTrackCast live", artist: "AudioTrackCast" });
  }
  reconnectDelay = 1000;
  signaling === "local" ? connectLocal() : connect();
  statsTimer = setInterval(updateStats, 1000);
}

function stop() {
  wanted = false;
  document.body.classList.remove("playing", "failed");
  $("play").setAttribute("aria-label", "Play");
  clearTimeout(reconnectTimer);
  clearInterval(statsTimer);
  clearInterval(liveTimer);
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
  $("stats").textContent = "";
  pollStatus();
}

// --- Signaling --------------------------------------------------------------

function send(message) {
  if (ws?.readyState === WebSocket.OPEN) ws.send(JSON.stringify(message));
}

function connect() {
  show("wait", "Connecting…");
  ws = new WebSocket(`${wsBase}/ws/listen/${listenId}`);
  ws.onmessage = (event) => onSignal(JSON.parse(event.data));
  ws.onclose = (event) => {
    ws = null;
    closePeer();
    if (!wanted) return;
    if (event.code === 4029) {
      show("error", "Stream is full", "Too many listeners right now");
      document.body.classList.add("failed");
      return;
    }
    show("wait", "Reconnecting…");
    reconnectTimer = setTimeout(connect, reconnectDelay);
    reconnectDelay = Math.min(reconnectDelay * 2, 10000);
  };
}

async function onSignal(message) {
  switch (message.type) {
    case "welcome":
      reconnectDelay = 1000;
      if (message.iceServers?.length) iceServers = message.iceServers;
      message.live ? show("wait", "Connecting to stream…") : show("wait", "Waiting for the stream to start…");
      break;
    case "live":
      show("wait", "Connecting to stream…");
      break;
    case "ended":
      closePeer();
      show("wait", "Stream paused", "Playback resumes automatically");
      break;
    case "signal":
      await onPeerSignal(message.data);
      break;
    case "error":
      if (message.code === "full") show("error", "Stream is full", "Too many listeners right now");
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
  if (!pc) show("wait", "Connecting…");

  let response;
  try {
    response = await post(`/api/session/${listenId}`);
  } catch {
    if (!wanted) return;
    show("error", "Can't reach the computer", "Same Wi-Fi as the computer? Retrying…");
    scheduleLocal(3000);
    return;
  }
  if (!wanted) return;
  if (response.status === 429) {
    show("error", "Stream is full", "Too many listeners right now");
    document.body.classList.add("failed");
    return;
  }
  if (!response.ok) {
    // Not transmitting yet: try again shortly.
    show("wait", "Waiting for the stream to start…");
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
    show("wait", "Reconnecting…");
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
  show("wait", "Stream paused", "Playback resumes automatically");
  scheduleLocal(2000);
}

function lostComputer() {
  localPeer = null;
  closePeer();
  show("error", "Can't reach the computer", "Same Wi-Fi as the computer? Retrying…");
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

function createPeer() {
  closePeer();
  pc = new RTCPeerConnection({ iceServers });
  pc.ontrack = (event) => {
    const stream = event.streams[0] || new MediaStream([event.track]);
    player.srcObject = stream;
    player.play().catch(() => show("wait", "Tap play again", "Your browser blocked playback"));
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
      show("live", "Live");
    } else if (state === "disconnected") {
      show("wait", "Connection unstable…");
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
    show("error", "Could not connect", "Phone and computer must be on the same Wi-Fi. Guest networks often block this.");
  } else {
    show("error", "Could not connect", "Your network blocks direct connections. Try Wi-Fi or mobile data instead.");
  }
  document.body.classList.add("failed");
}

async function onPeerSignal(data) {
  if (data.description?.type === "offer") {
    const peer = createPeer();
    await peer.setRemoteDescription(data.description);
    const answer = await peer.createAnswer();
    answer.sdp = preferStereo(answer.sdp);
    await peer.setLocalDescription(answer);
    send({ type: "signal", data: { description: { type: "answer", sdp: peer.localDescription.sdp } } });
  } else if (data.candidate && pc) {
    try {
      await pc.addIceCandidate({ candidate: data.candidate.candidate, sdpMid: data.candidate.mid ?? "0" });
    } catch {}
  }
}

// --- Stats ------------------------------------------------------------------

let lastEmitted = 0;
let lastDelay = 0;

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
  window.audioTrackCastStats = stats;
  const mode = stats.channels === 2 ? "stereo" : stats.channels === 1 ? "mono" : "";
  $("stats").textContent = `${mode} · buffer ${stats.bufferMs} ms · lost ${stats.packetsLost}`;
}

// --- Wiring -----------------------------------------------------------------

$("play").addEventListener("click", () => (wanted ? stop() : start()));
$("retry").addEventListener("click", () => {
  document.body.classList.remove("failed");
  closePeer();
  if (signaling === "local") connectLocal();
  else if (ws) ws.close(); // reconnecting asks the plugin for a fresh offer
  else connect();
});
// Tell the plugin when the page goes away, so the listener count is right.
window.addEventListener("pagehide", leaveLocal);
document.addEventListener("visibilitychange", () => {
  // The OS releases the wake lock when the page is hidden; take it again.
  if (wanted && document.visibilityState === "visible" && (!wakeLock || wakeLock.released)) keepAwake();
});

if (!listenId) {
  show("error", "Invalid link", "Scan the QR code again");
  $("play").disabled = true;
} else {
  pollStatus();
  statusTimer = setInterval(pollStatus, 5000);
}

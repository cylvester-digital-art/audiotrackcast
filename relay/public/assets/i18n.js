// AudioTrackCast page texts. SPDX-License-Identifier: MIT
//
// To add a language: copy the "en" block, change the code and name, and
// translate every string. The language menu lists all entries automatically.
// Elements opt in with data-i18n (text), data-i18n-aria (aria-label) or
// data-i18n-alt (alt text). Scripts use i18n.t(key) and i18n.onChange(fn).
"use strict";

const LANGUAGES = {
  de: {
    name: "Deutsch",
    strings: {
      play: "Abspielen",
      stop: "Stopp",
      retry: "Erneut versuchen",
      language: "Sprache",
      developedBy: "entwickelt von",
      source: "Quellcode",
      credits: "Entwickelt für ORCHESTRATING SMARTPHONES. Gefördert durch das Kulturamt der Stadt Köln.",
      live: "Live",
      notLive: "Noch nicht live",
      connecting: "Verbinde …",
      paused: "Pausiert",
      unstable: "Signal schwach",
      offline: "Offline",
      unreachable: "Nicht erreichbar",
      full: "Ausgelastet",
      failed: "Keine Verbindung",
      tapAgain: "Erneut tippen",
      invalid: "Ungültiger Link",
      scan: "QR-Code scannen",
    },
  },
  en: {
    name: "English",
    strings: {
      play: "Play",
      stop: "Stop",
      retry: "Try again",
      language: "Language",
      developedBy: "developed by",
      source: "Source code",
      credits: "Made for ORCHESTRATING SMARTPHONES. Funded by the Cultural Office of Cologne.",
      live: "Live",
      notLive: "Not live yet",
      connecting: "Connecting …",
      paused: "Paused",
      unstable: "Weak signal",
      offline: "Offline",
      unreachable: "Unreachable",
      full: "Full",
      failed: "No connection",
      tapAgain: "Tap again",
      invalid: "Invalid link",
      scan: "Scan the QR code",
    },
  },
};

const DEFAULT_LANGUAGE = "de";
const STORAGE_KEY = "audiotrackcast.language";

const i18n = (() => {
  const listeners = [];
  let current = DEFAULT_LANGUAGE;

  function stored() {
    try { return localStorage.getItem(STORAGE_KEY); } catch { return null; }
  }

  function t(key) {
    return LANGUAGES[current].strings[key] ?? LANGUAGES[DEFAULT_LANGUAGE].strings[key] ?? key;
  }

  function apply(root = document) {
    document.documentElement.lang = current;
    root.querySelectorAll("[data-i18n]").forEach((el) => { el.textContent = t(el.dataset.i18n); });
    root.querySelectorAll("[data-i18n-aria]").forEach((el) => el.setAttribute("aria-label", t(el.dataset.i18nAria)));
    root.querySelectorAll("[data-i18n-alt]").forEach((el) => el.setAttribute("alt", t(el.dataset.i18nAlt)));
  }

  function set(code) {
    if (!LANGUAGES[code]) return;
    current = code;
    try { localStorage.setItem(STORAGE_KEY, code); } catch {}
    apply();
    listeners.forEach((fn) => fn(code));
  }

  // ?lang=en in the link wins, then the listener's last choice, then German.
  const requested = new URLSearchParams(location.search).get("lang");
  current = [requested, stored()].find((code) => code && LANGUAGES[code]) || DEFAULT_LANGUAGE;

  return {
    t,
    apply,
    set,
    get language() { return current; },
    languages: Object.entries(LANGUAGES).map(([code, { name }]) => ({ code, name })),
    onChange: (fn) => listeners.push(fn),
  };
})();

// Globe button and menu (top right). Bright on arrival, dimmed after 30 s.
(() => {
  const button = document.getElementById("lang");
  const menu = document.getElementById("lang-menu");
  if (!button || !menu) return;

  let dimTimer = null;
  const brighten = () => {
    button.classList.remove("dim");
    clearTimeout(dimTimer);
    dimTimer = setTimeout(() => button.classList.add("dim"), 30000);
  };

  for (const { code, name } of i18n.languages) {
    const item = document.createElement("button");
    item.type = "button";
    item.setAttribute("role", "menuitemradio");
    item.dataset.code = code;
    item.innerHTML = `<span class="code"></span><span class="name"></span>`;
    item.querySelector(".code").textContent = code.toUpperCase();
    item.querySelector(".name").textContent = name;
    item.addEventListener("click", () => {
      i18n.set(code);
      close();
    });
    menu.appendChild(item);
  }

  const mark = () => menu.querySelectorAll("button").forEach((item) => {
    item.setAttribute("aria-checked", String(item.dataset.code === i18n.language));
  });
  function open() {
    mark();
    menu.hidden = false;
    button.setAttribute("aria-expanded", "true");
    clearTimeout(dimTimer);
    button.classList.remove("dim");
  }
  function close() {
    menu.hidden = true;
    button.setAttribute("aria-expanded", "false");
    brighten();
  }

  button.addEventListener("click", (event) => {
    event.stopPropagation();
    menu.hidden ? open() : close();
  });
  document.addEventListener("click", (event) => {
    if (!menu.hidden && !menu.contains(event.target)) close();
  });
  document.addEventListener("keydown", (event) => {
    if (event.key === "Escape" && !menu.hidden) close();
  });

  i18n.apply();
  brighten();
})();

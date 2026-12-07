#!/usr/bin/env node
// Manage per-person publish passwords on your deployed relay.
// SPDX-License-Identifier: MIT
//
//   npm run user:add -- guest1 [--url https://audiotrackcast-relay.you.workers.dev]
//   npm run user:remove -- guest1
//   npm run user:list
//
// Each person gets their own Worker secret PUBLISH_PASSWORD_<NAME>, so you can
// revoke one person without affecting anybody else. `add` prints a connect
// code (relay address + password in one line) to send to that person; they
// paste it into the plugin's Relay field.
//
// The relay URL for connect codes comes from --url or AUDIOTRACKCAST_RELAY_URL.

import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import { randomBytes } from "node:crypto";

const [command, name, ...rest] = process.argv.slice(2);
const urlFlag = rest.indexOf("--url");
const relayUrl = (urlFlag >= 0 ? rest[urlFlag + 1] : process.env.AUDIOTRACKCAST_RELAY_URL || "").replace(/\/+$/, "");

function secretName(person) {
  const normalized = (person || "").trim().toUpperCase().replace(/[^A-Z0-9]+/g, "_").replace(/^_+|_+$/g, "");
  if (!normalized) {
    console.error("Give a name, e.g.: npm run user:add -- guest1");
    process.exit(2);
  }
  return `PUBLISH_PASSWORD_${normalized}`;
}

// Runs the Wrangler installed by `npm install` with this Node.js, without a
// shell, so it works the same on macOS, Linux and Windows.
const wranglerBin = fileURLToPath(new URL("../node_modules/wrangler/bin/wrangler.js", import.meta.url));

function runWrangler(args, options) {
  return spawnSync(process.execPath, [wranglerBin, ...args], options);
}

function wrangler(args, options = {}) {
  const result = runWrangler(args, { stdio: options.input ? ["pipe", "inherit", "inherit"] : "inherit", ...options });
  if (result.status !== 0) process.exit(result.status ?? 1);
  return result;
}

switch (command) {
  case "add": {
    const secret = secretName(name);
    const password = randomBytes(18).toString("base64url"); // 24 URL-safe chars
    console.log(`Setting ${secret} on your relay…`);
    wrangler(["secret", "put", secret], { input: password });
    console.log("\nSend this to the person (it contains their password):\n");
    if (relayUrl) {
      console.log(`  Connect code: ${relayUrl}/#${password}\n`);
      console.log("They paste it into the plugin's Relay field; address and password are filled in.");
    } else {
      console.log(`  Password: ${password}\n`);
      console.log("Plus your relay address. (Add --url https://… to get a one-line connect code.)");
    }
    break;
  }
  case "remove": {
    wrangler(["secret", "delete", secretName(name)]);
    console.log("Removed. That person can no longer start new streams on your relay.");
    break;
  }
  case "list": {
    const result = runWrangler(["secret", "list", "--format", "json"], { encoding: "utf8" });
    if (result.status !== 0) {
      process.stderr.write(result.stderr || "");
      process.exit(result.status ?? 1);
    }
    const names = JSON.parse(result.stdout.slice(result.stdout.indexOf("[")))
      .map((secret) => secret.name)
      .filter((secretName) => secretName.startsWith("PUBLISH_PASSWORD"));
    if (names.length === 0) console.log("No publish passwords set: anyone can publish to this relay.");
    for (const secret of names) {
      console.log(secret === "PUBLISH_PASSWORD" ? "(shared password)" : secret.slice("PUBLISH_PASSWORD_".length).toLowerCase());
    }
    break;
  }
  default:
    console.log("Usage: npm run user:add -- <name> [--url <relay url>] | user:remove -- <name> | user:list");
    process.exit(command ? 2 : 0);
}

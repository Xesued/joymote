#!/usr/bin/env node
/**
 * JoyMote — Insignia Fire TV Local HTTP/HTTPS REST API Test Tool
 * Zero-dependency Node.js (v22+) script to probe, pair, and test controlling
 * an Insignia Fire TV via the local Amazon Fire TV Lightning / Remote App API
 * (port 8009 DIAL wake + port 8080 HTTPS REST).
 *
 * Usage:
 *   node tv-test/test-insignia.mjs <TV_IP> [--probe-only] [--re-pair] [--action <name>]
 *   node tv-test/test-insignia.mjs 192.168.1.101
 *   node tv-test/test-insignia.mjs 192.168.1.101 --probe-only
 *   node tv-test/test-insignia.mjs 192.168.1.101 --re-pair
 *   node tv-test/test-insignia.mjs 192.168.1.101 --action home
 */

// Allow Fire TV's local self-signed TLS certificate on port 8080
process.env.NODE_TLS_REJECT_UNAUTHORIZED = "0";

import fs from "node:fs";
import net from "node:net";
import path from "node:path";
import readline from "node:readline";
import readlinePromises from "node:readline/promises";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const TOKEN_FILE = path.join(__dirname, ".insignia-token");
const API_KEY = "0987654321";
const USER_AGENT = "okhttp/4.10.0";
const FRIENDLY_NAME = "JoyMote01";

const APPS = {
  "1": { name: "YouTube", id: "com.amazon.firetv.youtube" },
  "2": { name: "Netflix", id: "com.netflix.ninja" },
  "3": { name: "Disney+", id: "com.disney.disneyplus" },
  "4": { name: "Prime Video", id: "com.amazon.avod" },
};

function printUsage() {
  console.log("Usage: node tv-test/test-insignia.mjs <TV_IP> [--probe-only] [--re-pair] [--action <name>]");
  console.log("Examples:");
  console.log("  node tv-test/test-insignia.mjs 192.168.1.101");
  console.log("  node tv-test/test-insignia.mjs 192.168.1.101 --probe-only");
  console.log("  node tv-test/test-insignia.mjs 192.168.1.101 --re-pair");
  console.log("  node tv-test/test-insignia.mjs 192.168.1.101 --action home");
  console.log("\nFlags:");
  console.log("  --probe-only     Wake DIAL (8009) and probe ports 8009/8080/8060/5555 without pairing");
  console.log("  --re-pair        Delete saved token and run a fresh PIN pairing");
  console.log("  --action <name>  Send a single /v1/FireTV?action=<name> command and exit");
  console.log("  -h, --help       Show this help message");
  console.log("\nTip: On your Insignia Fire TV, go to Settings -> My Fire TV -> About -> Network");
}

function parseArgs(argv) {
  const args = {
    tvIp: "",
    probeOnly: false,
    rePair: false,
    action: "",
    help: false,
  };

  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === "-h" || arg === "--help") {
      args.help = true;
    } else if (arg === "--probe-only") {
      args.probeOnly = true;
    } else if (arg === "--re-pair") {
      args.rePair = true;
    } else if (arg === "--action") {
      const next = argv[i + 1];
      if (!next || next.startsWith("-")) {
        console.error("Error: --action requires a value (e.g. --action home).");
        process.exit(1);
      }
      args.action = next;
      i++;
    } else if (arg.startsWith("--action=")) {
      args.action = arg.slice("--action=".length);
      if (!args.action) {
        console.error("Error: --action requires a value (e.g. --action home).");
        process.exit(1);
      }
    } else if (arg.startsWith("-")) {
      console.error(`Error: Unknown flag '${arg}'.`);
      printUsage();
      process.exit(1);
    } else if (!args.tvIp) {
      args.tvIp = arg;
    } else {
      console.error(`Error: Unexpected extra argument '${arg}'.`);
      printUsage();
      process.exit(1);
    }
  }

  return args;
}

function loadToken() {
  try {
    return fs.readFileSync(TOKEN_FILE, "utf8").trim();
  } catch {
    return "";
  }
}

function saveToken(token) {
  fs.writeFileSync(TOKEN_FILE, token, "utf8");
}

function clearToken() {
  try {
    fs.unlinkSync(TOKEN_FILE);
  } catch {
    // Ignore if token file doesn't exist
  }
}

function sleep(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function tcpProbe(host, port, timeoutMs = 1500) {
  return new Promise((resolve) => {
    let settled = false;
    const socket = net.createConnection({ host, port });

    const done = (open, reason) => {
      if (settled) return;
      settled = true;
      socket.destroy();
      resolve({ open, reason });
    };

    socket.setTimeout(timeoutMs);
    socket.once("connect", () => done(true, "open"));
    socket.once("timeout", () => done(false, "timeout"));
    socket.once("error", (err) => done(false, err.code || err.message || "error"));
  });
}

async function wakeFireTv(ip) {
  const url = `http://${ip}:8009/apps/FireTVRemote`;
  try {
    const res = await fetch(url, {
      method: "POST",
      signal: AbortSignal.timeout(4000),
    });
    console.log(`  DIAL wake (${url}) -> HTTP ${res.status} ${res.statusText}`);
    return { ok: true, status: res.status };
  } catch (err) {
    const msg = err?.cause?.code || err?.message || String(err);
    console.log(`  DIAL wake (${url}) failed -> ${msg}`);
    return { ok: false, error: msg };
  }
}

async function probeTv(ip, probeOnly) {
  console.log(`[1/3] Waking Fire TV Remote service at http://${ip}:8009/apps/FireTVRemote ...`);
  const wakeResult = await wakeFireTv(ip);

  if (wakeResult.ok) {
    await sleep(750);
  }

  const port8080 = await tcpProbe(ip, 8080);

  if (probeOnly || !port8080.open) {
    const [port8009, port8060, port5555] = await Promise.all([
      tcpProbe(ip, 8009),
      tcpProbe(ip, 8060),
      tcpProbe(ip, 5555),
    ]);

    console.log("\n=== Port Probe Summary ===");
    console.log(`  8009 (DIAL wake)        : ${port8009.open ? "OPEN" : `CLOSED (${port8009.reason})`}`);
    console.log(`  8080 (Fire TV REST TLS) : ${port8080.open ? "OPEN" : `CLOSED (${port8080.reason})`}`);
    console.log(`  8060 (Roku ECP)         : ${port8060.open ? "OPEN" : `CLOSED (${port8060.reason})`}`);
    console.log(`  5555 (ADB over Wi-Fi)   : ${port5555.open ? "OPEN" : `CLOSED (${port5555.reason})`}`);

    if (!port8080.open && port8060.open) {
      console.log("\n  [!] Port 8060 is open while 8080 is closed.");
      console.log("      This device appears to be an Insignia Roku TV rather than a Fire TV.");
      console.log("      Roku TVs use the unauthenticated HTTP ECP API on port 8060 instead of Fire TV REST.");
    } else if (!port8080.open) {
      console.log("\n  [!] Port 8080 (Fire TV HTTPS REST API) is closed or unreachable.");
      console.log("      Make sure the TV is ON and on the same Wi-Fi network as your Mac.");
      console.log("      Some newer Fire OS firmware builds also restrict or disable the local port 8080 remote API.");
      if (port5555.open) {
        console.log("      Note: Port 5555 (ADB over Wi-Fi) IS open, so ADB could be used as a fallback.");
      }
    } else {
      console.log("\n  [OK] Port 8080 is open — Fire TV HTTPS REST API looks reachable.");
    }
  } else {
    console.log("  Port 8080 (Fire TV REST TLS) is open.");
  }

  if (probeOnly) {
    process.exit(0);
  }
  if (!port8080.open) {
    process.exit(1);
  }
}

async function fireTvFetch(ip, urlPath, { method = "POST", token = "", body, timeoutMs = 4000 } = {}) {
  const url = `https://${ip}:8080${urlPath}`;
  const headers = {
    "X-Api-Key": API_KEY,
    "user-agent": USER_AGENT,
  };
  if (token) {
    headers["X-Client-Token"] = token;
  }

  const init = {
    method,
    headers,
    signal: AbortSignal.timeout(timeoutMs),
  };

  if (body !== undefined) {
    headers["Content-Type"] = "application/json; charset=utf-8";
    init.body = JSON.stringify(body);
  }

  const res = await fetch(url, init);
  const text = await res.text();
  let json = null;
  if (text) {
    try {
      json = JSON.parse(text);
    } catch {
      json = null;
    }
  }

  return { ok: res.ok, status: res.status, text, json };
}

function normalizeAppsList(json) {
  if (Array.isArray(json)) return json;
  if (Array.isArray(json?.apps)) return json.apps;
  if (Array.isArray(json?.data?.apps)) return json.data.apps;
  if (Array.isArray(json?.results)) return json.results;
  return [];
}

function getAppId(app) {
  return app?.appId || app?.id || app?.packageName || app?.package || "";
}

function getAppName(app) {
  return app?.name || app?.displayName || app?.label || app?.title || "(unnamed)";
}

async function fetchApps(ip, token) {
  const res = await fireTvFetch(ip, "/v1/FireTV/appsV2", {
    method: "GET",
    token,
  });
  return { ...res, apps: res.ok ? normalizeAppsList(res.json) : [] };
}

async function ensureAuthorized(ip, forceRePair) {
  console.log("\n[2/3] Checking Fire TV authorization...");

  if (forceRePair) {
    console.log("  --re-pair set: clearing saved token.");
    clearToken();
  }

  const existingToken = loadToken();
  if (existingToken) {
    console.log(`  Found saved token (${existingToken}); validating via GET /v1/FireTV/appsV2 ...`);
    try {
      const check = await fetchApps(ip, existingToken);
      if (check.ok) {
        console.log(`  Saved token is valid! (${check.apps.length} apps discovered)`);
        return { token: existingToken, apps: check.apps };
      }
      if (check.status === 401 || check.status === 403) {
        console.log(`  Saved token was rejected (HTTP ${check.status}). Starting fresh PIN pairing...`);
      } else {
        console.log(`  Token check returned HTTP ${check.status}${check.text ? `: ${check.text}` : ""}. Proceeding with saved token.`);
        return { token: existingToken, apps: [] };
      }
    } catch (err) {
      console.error(`  Could not validate saved token (${err.message}).`);
      process.exit(1);
    }
  }

  console.log("  Requesting pairing PIN via POST /v1/FireTV/pin/display ...");
  let displayRes;
  try {
    displayRes = await fireTvFetch(ip, "/v1/FireTV/pin/display", {
      method: "POST",
      body: { friendlyName: FRIENDLY_NAME },
    });
  } catch (err) {
    console.error(`  Failed to request PIN display (${err.message}).`);
    process.exit(1);
  }

  if (!displayRes.ok) {
    console.error(`  PIN display failed: HTTP ${displayRes.status}${displayRes.text ? ` — ${displayRes.text}` : ""}`);
    process.exit(1);
  }

  console.log("  Look at your TV screen — a 4-digit pairing PIN should be displayed.");
  const rl = readlinePromises.createInterface({
    input: process.stdin,
    output: process.stdout,
  });

  let pin = "";
  try {
    pin = (await rl.question("  Enter the 4-digit PIN from your TV: ")).trim();
  } finally {
    rl.close();
    // rl.close() pauses stdin; resume it so keypress events work in interactive mode
    process.stdin.resume();
  }

  if (!pin) {
    console.error("  No PIN entered. Aborting.");
    process.exit(1);
  }

  console.log("  Verifying PIN via POST /v1/FireTV/pin/verify ...");
  let verifyRes;
  try {
    verifyRes = await fireTvFetch(ip, "/v1/FireTV/pin/verify", {
      method: "POST",
      body: { pin },
    });
  } catch (err) {
    console.error(`  Failed to verify PIN (${err.message}).`);
    process.exit(1);
  }

  const token =
    verifyRes.json?.description ||
    verifyRes.json?.token ||
    verifyRes.json?.clientToken ||
    "";

  if (!verifyRes.ok || !token) {
    console.error(`  PIN verification failed: HTTP ${verifyRes.status}${verifyRes.text ? ` — ${verifyRes.text}` : ""}`);
    process.exit(1);
  }

  saveToken(token);
  console.log(`  Authorized! Saved pairing token to ${TOKEN_FILE}`);

  let apps = [];
  try {
    const appsRes = await fetchApps(ip, token);
    if (appsRes.ok) {
      apps = appsRes.apps;
      console.log(`  Discovered ${apps.length} installed apps.`);
    }
  } catch {
    // Best-effort app discovery after pairing
  }

  return { token, apps };
}

async function sendAction(ip, token, action) {
  try {
    const res = await fireTvFetch(ip, `/v1/FireTV?action=${encodeURIComponent(action)}`, {
      method: "POST",
      token,
    });
    if (res.ok) {
      console.log(`  -> action=${action} (HTTP ${res.status})`);
      return res;
    }
    console.log(`  [!] action=${action} failed: HTTP ${res.status}${res.text ? ` — ${res.text}` : ""}`);
    return res;
  } catch (err) {
    console.log(`  [!] action=${action} error: ${err.message}`);
    return { ok: false, status: 0, text: err.message, json: null };
  }
}

async function sendVolume(ip, token, primary, fallback) {
  const res = await sendAction(ip, token, primary);
  if (!res.ok && fallback && (res.status === 400 || res.status === 404)) {
    console.log(`  Retrying volume with fallback action '${fallback}'...`);
    return sendAction(ip, token, fallback);
  }
  return res;
}

async function sendMediaPlay(ip, token) {
  try {
    const res = await fireTvFetch(ip, "/v1/media?action=play", {
      method: "POST",
      token,
    });
    if (res.ok) {
      console.log(`  -> media play/pause (HTTP ${res.status})`);
    } else {
      console.log(`  [!] media play/pause failed: HTTP ${res.status}${res.text ? ` — ${res.text}` : ""}`);
    }
    return res;
  } catch (err) {
    console.log(`  [!] media play/pause error: ${err.message}`);
    return { ok: false, status: 0, text: err.message, json: null };
  }
}

async function sendMediaScan(ip, token, direction) {
  try {
    const res = await fireTvFetch(ip, "/v1/media?action=scan", {
      method: "POST",
      token,
      body: {
        direction,
        durationInSeconds: "10",
        speed: "1",
        keyAction: { keyActionType: "keyDown" },
      },
    });
    if (res.ok) {
      console.log(`  -> media scan ${direction} (HTTP ${res.status})`);
    } else {
      console.log(`  [!] media scan ${direction} failed: HTTP ${res.status}${res.text ? ` — ${res.text}` : ""}`);
    }
    return res;
  } catch (err) {
    console.log(`  [!] media scan ${direction} error: ${err.message}`);
    return { ok: false, status: 0, text: err.message, json: null };
  }
}

async function listApps(ip, token) {
  try {
    const res = await fetchApps(ip, token);
    if (!res.ok) {
      console.log(`  [!] GET /v1/FireTV/appsV2 failed: HTTP ${res.status}${res.text ? ` — ${res.text}` : ""}`);
      return null;
    }
    if (res.apps.length === 0) {
      console.log(`  Apps response (raw): ${res.text || "(empty)"}`);
      return [];
    }
    console.log(`\n  === Installed Apps (${res.apps.length}) ===`);
    for (const app of res.apps) {
      const id = getAppId(app) || "(no id)";
      const name = getAppName(app);
      console.log(`    ${id.padEnd(36)} ${name}`);
    }
    console.log("");
    return res.apps;
  } catch (err) {
    console.log(`  [!] GET /v1/FireTV/appsV2 error: ${err.message}`);
    return null;
  }
}

async function launchApp(ip, token, slot, discoveredApps) {
  const target = APPS[slot];
  if (!target) return;

  const targetNameLower = target.name.toLowerCase();
  const matched = discoveredApps.find((app) => {
    const name = getAppName(app).toLowerCase();
    return name === targetNameLower || name.includes(targetNameLower);
  });
  const appId = (matched && getAppId(matched)) || target.id;

  try {
    const res = await fireTvFetch(ip, `/v1/FireTV/app/${encodeURIComponent(appId)}`, {
      method: "POST",
      token,
    });
    if (res.ok) {
      console.log(`  -> Launched ${target.name} (${appId}) (HTTP ${res.status})`);
    } else {
      console.log(`  [!] Launch ${target.name} (${appId}) failed: HTTP ${res.status}${res.text ? ` — ${res.text}` : ""}`);
    }
  } catch (err) {
    console.log(`  [!] Launch ${target.name} (${appId}) error: ${err.message}`);
  }
}

function printControls() {
  console.log("\n[3/3] === JoyMote Insignia Fire TV Keyboard Test Controls ===");
  console.log("  Arrow Keys      : Up / Down / Left / Right (dpad_*)");
  console.log("  Enter           : Select / OK (select)");
  console.log("  Backspace / Esc : Back (back)");
  console.log("  h               : Home (home)");
  console.log("  u               : Menu (menu)");
  console.log("  Space           : Play / Pause (/v1/media?action=play)");
  console.log("  [ / ]           : Rewind / Fast-Forward (/v1/media?action=scan)");
  console.log("  + / - / m       : Volume Up / Down / Mute (experimental)");
  console.log("  p               : Sleep (sleep)");
  console.log("  w               : Wake via DIAL (:8009/apps/FireTVRemote)");
  console.log("  a               : List installed apps (/v1/FireTV/appsV2)");
  console.log("  1 / 2 / 3 / 4   : Launch YouTube / Netflix / Disney+ / Prime Video");
  console.log("  q or Ctrl+C     : Quit\n");
}

function startKeyboard(ip, token, initialApps) {
  let discoveredApps = initialApps || [];

  readline.emitKeypressEvents(process.stdin);
  if (process.stdin.isTTY) {
    process.stdin.setRawMode(true);
  }
  process.stdin.resume();

  const cleanupAndExit = () => {
    if (process.stdin.isTTY) {
      try {
        process.stdin.setRawMode(false);
      } catch {
        // Ignore teardown errors
      }
    }
    console.log("\nBye!");
    process.exit(0);
  };

  process.stdin.on("keypress", (str, key) => {
    if (!key) return;
    if ((key.ctrl && key.name === "c") || key.name === "q") {
      cleanupAndExit();
      return;
    }

    switch (key.name) {
      case "up": return void sendAction(ip, token, "dpad_up");
      case "down": return void sendAction(ip, token, "dpad_down");
      case "left": return void sendAction(ip, token, "dpad_left");
      case "right": return void sendAction(ip, token, "dpad_right");
      case "return": return void sendAction(ip, token, "select");
      case "backspace":
      case "escape": return void sendAction(ip, token, "back");
      case "space": return void sendMediaPlay(ip, token);
      case "h": return void sendAction(ip, token, "home");
      case "u": return void sendAction(ip, token, "menu");
      case "m": return void sendVolume(ip, token, "mute", "");
      case "p": return void sendAction(ip, token, "sleep");
      case "w": return void wakeFireTv(ip);
      case "a":
        return void listApps(ip, token).then((apps) => {
          if (Array.isArray(apps) && apps.length > 0) {
            discoveredApps = apps;
          }
        });
    }

    if (str === "+" || str === "=") return void sendVolume(ip, token, "vol_up", "volume_up");
    if (str === "-" || str === "_") return void sendVolume(ip, token, "vol_down", "volume_down");
    if (str === "[") return void sendMediaScan(ip, token, "rewind");
    if (str === "]") return void sendMediaScan(ip, token, "forward");
    if (APPS[str]) return void launchApp(ip, token, str, discoveredApps);
  });
}

async function main() {
  const args = parseArgs(process.argv.slice(2));

  if (args.help) {
    printUsage();
    process.exit(0);
  }

  if (!args.tvIp) {
    printUsage();
    process.exit(1);
  }

  await probeTv(args.tvIp, args.probeOnly);
  const { token, apps } = await ensureAuthorized(args.tvIp, args.rePair);

  if (args.action) {
    console.log(`\n[3/3] Sending one-shot action '${args.action}'...`);
    const res = await sendAction(args.tvIp, token, args.action);
    process.exit(res.ok ? 0 : 1);
  }

  printControls();
  startKeyboard(args.tvIp, token, apps);
}

main();

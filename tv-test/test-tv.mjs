#!/usr/bin/env node
/**
 * JoyMote — Samsung Smart TV (Tizen) Interactive Test Tool
 * Zero-dependency Node.js (v22+) script to verify WebSocket commands & app launches
 * against your Samsung TV before building the ESP32 hardware.
 *
 * Usage:
 *   node tv-test/test-tv.mjs <TV_IP>
 *   node tv-test/test-tv.mjs 192.168.1.100
 */

// Allow Samsung TV's local self-signed TLS certificate on port 8002
process.env.NODE_TLS_REJECT_UNAUTHORIZED = "0";

import fs from "node:fs";
import path from "node:path";
import readline from "node:readline";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const TOKEN_FILE = path.join(__dirname, ".tv-token");
// 9 chars -> clean Base64 with no '=' padding (avoids %3D quirks on some Tizen builds)
const REMOTE_NAME = "JoyMote01";

const APPS = {
  "1": { name: "YouTube", id: "111299001912" },
  "2": { name: "Netflix", id: "3201907018807" },
  "3": { name: "Disney+", id: "3201901017640" },
  "4": { name: "Prime Video", id: "3201910019365" },
};

const tvIp = process.argv[2];
if (!tvIp) {
  console.log("Usage: node tv-test/test-tv.mjs <TV_IP>");
  console.log("Example: node tv-test/test-tv.mjs 192.168.1.100");
  console.log("\nTip: On your Samsung TV, go to Settings -> All Settings -> Connection -> Network -> Network Status");
  process.exit(1);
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

async function checkTvInfo(ip) {
  console.log(`[1/2] Checking TV info at http://${ip}:8001/api/v2/ ...`);
  try {
    const res = await fetch(`http://${ip}:8001/api/v2/`, { signal: AbortSignal.timeout(4000) });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const info = await res.json();
    const dev = info.device || {};
    console.log(`  Found TV: ${dev.name || info.name || "Unknown"} (${dev.modelName || "Unknown model"})`);
    console.log(`  OS: ${dev.OS || "?"} | TokenAuth: ${dev.TokenAuthSupport ?? "?"} | Wi-Fi MAC: ${dev.wifiMac || "?"}`);
    return true;
  } catch (err) {
    console.error(`  Could not reach http://${ip}:8001/api/v2/ (${err.message})`);
    console.error("  Make sure the TV is ON and on the same Wi-Fi network as your Mac.");
    return false;
  }
}

function printControls() {
  console.log("\n=== JoyMote Keyboard Test Controls ===");
  console.log("  Arrow Keys      : Up / Down / Left / Right");
  console.log("  Enter           : Select / OK (KEY_ENTER)");
  console.log("  Backspace / Esc : Back (KEY_RETURN)");
  console.log("  h               : Home (KEY_HOME)");
  console.log("  Space           : Play / Pause (KEY_PLAY)");
  console.log("  + / - / m       : Volume Up / Down / Mute");
  console.log("  [ / ]           : Rewind / Fast-Forward");
  console.log("  s               : Source / Input (KEY_SOURCE)");
  console.log("  p               : Power Toggle (KEY_POWER)");
  console.log("  1 / 2 / 3 / 4   : Launch YouTube / Netflix / Disney+ / Prime Video");
  console.log("  q or Ctrl+C     : Quit\n");
}

async function main() {
  const reachable = await checkTvInfo(tvIp);
  if (!reachable) process.exit(1);

  const b64Name = Buffer.from(REMOTE_NAME).toString("base64");
  const existingToken = loadToken();
  let url = `wss://${tvIp}:8002/api/v2/channels/samsung.remote.control?name=${b64Name}`;
  if (existingToken) {
    url += `&token=${existingToken}`;
    console.log(`[2/2] Connecting with saved token (${existingToken})...`);
  } else {
    console.log("[2/2] Connecting (watch your TV screen and click 'Allow' on the popup)...");
  }
  console.log(`  URL: ${url}`);

  const ws = new WebSocket(url);
  let authorized = false;
  let authTimer = null;

  const sendKey = (keyName) => {
    if (ws.readyState !== WebSocket.OPEN) {
      console.log(`  [!] Not connected (skipped ${keyName})`);
      return;
    }
    const payload = {
      method: "ms.remote.control",
      params: {
        Cmd: "Click",
        DataOfCmd: keyName,
        Option: "false",
        TypeOfRemote: "SendRemoteKey",
      },
    };
    ws.send(JSON.stringify(payload));
    console.log(`  -> Sent key: ${keyName}`);
  };

  const launchApp = (app) => {
    if (ws.readyState !== WebSocket.OPEN) {
      console.log(`  [!] Not connected (skipped ${app.name})`);
      return;
    }
    const payload = {
      method: "ms.channel.emit",
      params: {
        event: "ed.apps.launch",
        to: "host",
        data: {
          appId: app.id,
          action_type: "DEEP_LINK",
        },
      },
    };
    ws.send(JSON.stringify(payload));
    console.log(`  -> Launching ${app.name} (${app.id})`);
  };

  ws.addEventListener("open", () => {
    console.log("  WebSocket connected! Waiting for TV authorization...");
    console.log("  (Tip: If Access Notification is Off on the TV, try pressing Arrow keys or '+' right now!)");
    startKeyboard(ws, sendKey, launchApp);
    authTimer = setTimeout(() => {
      if (!authorized) {
        console.log("\n  [!] No ms.channel.connect event after 15s.");
        console.log("      Check on your TV:");
        console.log("      1) Go to TV Home screen (some apps hide the Allow popup).");
        console.log("      2) Settings -> All Settings -> Connection -> External Device Manager");
        console.log("         -> Device Connection Manager -> Access Notification = 'First Time Only'");
        console.log("         and check Device List to make sure JoyMote isn't listed as Denied.");
        console.log("      3) Cold-restart TV: hold the Power button on your Samsung remote for 5s until the Samsung logo appears.\n");
      }
    }, 15000);
  });

  ws.addEventListener("message", (event) => {
    let data;
    try {
      data = JSON.parse(event.data);
    } catch {
      console.log("  [RX raw]", event.data);
      return;
    }

    console.log(' [RX raw message]', data)

    if (data.event === "ms.channel.connect") {
      authorized = true;
      if (authTimer) clearTimeout(authTimer);
      const token = data?.data?.token;
      if (token) {
        saveToken(token);
        console.log(`  Authorized! Saved pairing token to ${TOKEN_FILE}`);
      } else {
        console.log("  Authorized and ready!");
      }
      printControls();
    } else if (data.event === "ms.channel.unauthorized") {
      console.error("  [!] TV denied access. Delete tv-test/.tv-token and try again, then click 'Allow' on the TV.");
      process.exit(1);
    } else if (data.event === "ms.channel.timeOut") {
      console.error("  [!] Pairing popup timed out on the TV. Run again and click 'Allow'.");
      process.exit(1);
    } else {
      console.log("  [RX]", JSON.stringify(data));
    }
  });

  ws.addEventListener("error", (err) => {
    console.error("  [WS Error]", err.message || err);
  });

  ws.addEventListener("close", (ev) => {
    console.log(`\n[WS Closed] code=${ev.code} reason=${ev.reason || "none"}`);
    process.exit(0);
  });
}

function startKeyboard(ws, sendKey, launchApp) {
  readline.emitKeypressEvents(process.stdin);
  if (process.stdin.isTTY) {
    process.stdin.setRawMode(true);
  }

  process.stdin.on("keypress", (str, key) => {
    if (!key) return;
    if ((key.ctrl && key.name === "c") || key.name === "q") {
      console.log("\nBye!");
      ws.close();
      process.exit(0);
    }

    switch (key.name) {
      case "up": return sendKey("KEY_UP");
      case "down": return sendKey("KEY_DOWN");
      case "left": return sendKey("KEY_LEFT");
      case "right": return sendKey("KEY_RIGHT");
      case "return": return sendKey("KEY_ENTER");
      case "backspace":
      case "escape": return sendKey("KEY_RETURN");
      case "space": return sendKey("KEY_PLAY");
      case "h": return sendKey("KEY_HOME");
      case "m": return sendKey("KEY_MUTE");
      case "p": return sendKey("KEY_POWER");
      case "s": return sendKey("KEY_SOURCE");
    }

    if (str === "+" || str === "=") return sendKey("KEY_VOLUP");
    if (str === "-" || str === "_") return sendKey("KEY_VOLDOWN");
    if (str === "[") return sendKey("KEY_REWIND");
    if (str === "]") return sendKey("KEY_FF");
    if (APPS[str]) return launchApp(APPS[str]);
  });
}

main();

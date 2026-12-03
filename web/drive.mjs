#!/usr/bin/env node
// Headless check of the web build: runs it in a private headless Firefox
// over WebDriver BiDi, prints the page's console, and saves a PNG of the
// page every --every ms.  Never captures the real screen.
//
//   node web/drive.mjs --url http://localhost:8080/wc1.html \
//       --out /tmp/shots --seconds 60 --every 5000 \
//       [--keys "3000:Space,8000:Enter"] [--profile DIR] [--probe "SDL2.audioContext.state"]
//
// --keys sends key presses at the given milliseconds after load: Space,
// Enter, Escape, ArrowUp/Down/Left/Right, or a single character.
import { spawn } from "node:child_process";
import { mkdirSync, mkdtempSync, writeFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const args = Object.fromEntries(
  process.argv.slice(2).reduce((pairs, value, index, all) => {
    if (value.startsWith("--")) pairs.push([value.slice(2), all[index + 1]]);
    return pairs;
  }, []));
const url = args.url ?? "http://localhost:8080/wc1.html";
const outDir = args.out ?? "out-web/shots";
const seconds = Number(args.seconds ?? 60);
const every = Number(args.every ?? 5000);
const firefox = args.firefox ?? "/Applications/Firefox.app/Contents/MacOS/firefox";
const port = 9300 + Math.floor(Math.random() * 500);
const probe = args.probe;
const keys = (args.keys ?? "").split(",").filter(Boolean).map((entry) => {
  const [at, key] = entry.split(":");
  return { at: Number(at), key };
});

mkdirSync(outDir, { recursive: true });
// --profile DIR keeps the browser profile (and its IndexedDB) between runs.
const keepProfile = Boolean(args.profile);
const profile = args.profile ?? mkdtempSync(join(tmpdir(), "wc1-web-firefox-"));
mkdirSync(profile, { recursive: true });
writeFileSync(join(profile, "user.js"), [
  'user_pref("media.autoplay.default", 0);',
  'user_pref("media.autoplay.blocking_policy", 0);',
  'user_pref("browser.shell.checkDefaultBrowser", false);',
  'user_pref("datareporting.policy.dataSubmissionEnabled", false);',
  'user_pref("toolkit.telemetry.reportingpolicy.firstRun", false);',
].join("\n"));
const browser = spawn(firefox, [
  "--headless", "--no-remote", "--profile", profile,
  `--remote-debugging-port=${port}`, "--width=1280", "--height=800",
], { stdio: "ignore" });

async function openSocket() {
  for (let attempt = 0; attempt < 100; attempt++) {
    try {
      const socket = new WebSocket(`ws://127.0.0.1:${port}/session`);
      await new Promise((resolve, reject) => {
        socket.addEventListener("open", resolve);
        socket.addEventListener("error", reject);
      });
      return socket;
    } catch {
      await new Promise((resolve) => setTimeout(resolve, 200));
    }
  }
  throw new Error("Firefox did not start");
}

const socket = await openSocket();
let nextId = 1;
const pending = new Map();
socket.addEventListener("message", (event) => {
  const message = JSON.parse(event.data);
  if (message.id && pending.has(message.id)) {
    pending.get(message.id)(message);
    pending.delete(message.id);
  } else if (message.method === "log.entryAdded") {
    const entry = message.params;
    const text = entry.args
      ? entry.args.map((arg) => arg.value ?? arg.type).join(" ")
      : entry.text;
    console.log(`[${entry.level}] ${text}`);
  }
});
function send(method, params = {}) {
  const id = nextId++;
  socket.send(JSON.stringify({ id, method, params }));
  return new Promise((resolve) => pending.set(id, (message) => {
    if (message.type === "error")
      console.log(`[drive] ${method}: ${message.error} ${message.message}`);
    resolve(message);
  }));
}

await send("session.new", { capabilities: {} });
await send("session.subscribe", { events: ["log.entryAdded"] });
const tree = await send("browsingContext.getTree", {});
const context = tree.result.contexts[0].context;

const special = { Space: " ", Enter: "", Escape: "",
  ArrowUp: "", ArrowDown: "", ArrowLeft: "",
  ArrowRight: "" };
async function press(name) {
  const value = special[name] ?? name;
  await send("input.performActions", { context, actions: [{
    type: "key", id: "keyboard", actions: [
      { type: "keyDown", value }, { type: "pause", duration: 80 },
      { type: "keyUp", value }] }] });
  console.log(`[drive] pressed ${name}`);
}

await send("browsingContext.navigate", { context, url, wait: "none" });
const started = Date.now();
for (const { at, key } of keys)
  setTimeout(() => press(key), at);
let shot = 0;
while (Date.now() - started < seconds * 1000) {
  await new Promise((resolve) => setTimeout(resolve, every));
  const reply = await send("browsingContext.captureScreenshot", { context });
  if (reply.result?.data) {
    const file = join(outDir, `shot-${String(shot++).padStart(3, "0")}.png`);
    writeFileSync(file, Buffer.from(reply.result.data, "base64"));
    console.log(`[drive] ${file} at ${Math.round((Date.now() - started) / 1000)}s`);
  }
  if (probe) {
    const answer = await send("script.evaluate", { expression: probe,
      target: { context }, awaitPromise: false });
    const result = answer.result?.result ?? answer.result?.exceptionDetails;
    console.log(`[probe] ${JSON.stringify(result?.value ?? result)}`);
  }
}
await send("session.end");
socket.close();
browser.kill();
if (!keepProfile)
  rmSync(profile, { recursive: true, force: true });
process.exit(0);

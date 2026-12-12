// Record the live demo: the QNX page beside the operator's terminal, while each swap runs.
// Needs the QNX image running with the demo started (see README.md).
// Usage: node record.mjs <output folder>
// Writes frames/*.jpg, frames.json (each frame's time) and marks.json (when each step ran,
// and every output line with its time). Times are seconds from the first frame.
import { spawn } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { launch } from "./chrome.mjs";

const out = process.argv[2] ?? "../../build-video/live";
const key = new URL("../../build-qnx-image-aarch64le/id_ed25519", import.meta.url).pathname;
const ssh = ["-q", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=no", "-o",
  "UserKnownHostsFile=/dev/null", "-p", "2222", "-i", key, "root@localhost"];

// What the terminal shows, what runs on QNX, and how long to keep filming afterwards.
const steps = [
  { id: "uname", show: "uname -a", run: "uname -a", after: 9 },
  { id: "v2", show: "baton deploy controller controller-v2-lqr", after: 9 },
  { id: "v3", show: "baton deploy controller controller-v3-unstable", after: 7 },
  { id: "v4", show: "baton deploy controller controller-v4-crash --force", after: 8 },
  { id: "actuator", show: "baton deploy actuator actuator-v2 --allow-change 120", after: 7 },
];

const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));

mkdirSync(`${out}/frames`, { recursive: true });
const browser = await launch();
const page = await browser.newPage();
await page.setViewport({ width: 1920, height: 1080 });
await page.goto(new URL("stage.html", import.meta.url).href);
await page.evaluate(() => document.fonts.ready);
await sleep(4); // let the page connect and draw

const frames = [];
let first;
const cdp = await page.createCDPSession();
cdp.on("Page.screencastFrame", async ({ data, metadata, sessionId }) => {
  first ??= metadata.timestamp;
  const file = `${String(frames.length).padStart(6, "0")}.jpg`;
  writeFileSync(`${out}/frames/${file}`, Buffer.from(data, "base64"));
  frames.push({ file, t: metadata.timestamp - first });
  await cdp.send("Page.screencastFrameAck", { sessionId }).catch(() => {});
});
await cdp.send("Page.startScreencast", { format: "jpeg", quality: 92, maxWidth: 1920, maxHeight: 1080 });
while (first === undefined) await sleep(0.05);
const now = () => Date.now() / 1000 - first;

const marks = [];
await sleep(6);
for (const step of steps) {
  const mark = { id: step.id, typed: now(), lines: [] };
  await page.evaluate(() => window.termClear());
  await page.evaluate(() => window.termWrite("# "));
  for (const ch of step.show) {
    await page.evaluate((c) => window.termWrite(c), ch);
    await sleep(0.035);
  }
  await page.evaluate(() => window.termWrite("\n"));
  mark.run = now();
  const command = step.run ?? `PATH=/system/baton:$PATH ${step.show}`;
  const child = spawn("ssh", [...ssh, command]);
  const forward = (chunk) => {
    const text = chunk.toString();
    for (const line of text.split(/[\r\n]+/).filter(Boolean)) mark.lines.push({ t: now(), text: line });
    return page.evaluate((s) => window.termWrite(s), text);
  };
  child.stdout.on("data", forward);
  child.stderr.on("data", forward);
  mark.exit = await new Promise((r) => child.on("close", r));
  mark.end = now();
  await page.evaluate(() => window.termWrite("# "));
  marks.push(mark);
  console.log(`${step.id}: exit ${mark.exit}, ${(mark.end - mark.run).toFixed(1)} s`);
  await sleep(step.after);
}

await cdp.send("Page.stopScreencast");
await browser.close();
writeFileSync(`${out}/frames.json`, JSON.stringify(frames));
writeFileSync(`${out}/marks.json`, JSON.stringify(marks, null, 1));
console.log(`${frames.length} frames over ${now().toFixed(1)} s`);

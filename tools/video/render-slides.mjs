// Render each slide in slides.html to a 1920x1080 PNG.
// Usage: node render-slides.mjs <output folder>
import { mkdirSync } from "node:fs";
import { launch } from "./chrome.mjs";

const out = process.argv[2] ?? "../../build-video/slides";
const ids = ["title", "cost", "how", "measured", "found", "built", "end"];
const page_url = new URL("slides.html", import.meta.url).href;

mkdirSync(out, { recursive: true });
const browser = await launch();
const page = await browser.newPage();
// Every slide is 1920x1080 except the 3:2 thumbnail.
for (const id of [...ids, "thumb"]) {
  await page.setViewport(id === "thumb" ? { width: 1200, height: 800 } : { width: 1920, height: 1080 });
  await page.goto(`${page_url}#${id}`);
  await page.evaluate(() => document.fonts.ready);
  await page.screenshot({ path: `${out}/${id}.png` });
  console.log(`${out}/${id}.png`);
}
await browser.close();

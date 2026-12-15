// Start the installed Chrome without a window. Set CHROME to use another browser.
import puppeteer from "puppeteer-core";

const MAC_CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome";

export function launch() {
  return puppeteer.launch({
    executablePath: process.env.CHROME ?? MAC_CHROME,
    headless: true,
    args: ["--allow-file-access-from-files", "--hide-scrollbars"],
  });
}

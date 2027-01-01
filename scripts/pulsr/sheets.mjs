// Has Chrome paint the sheets the looks draw on canvases, for the player, which has no canvas.
//   node sheets.mjs <pulsrweb with its node_modules> <folder> <chrome.exe>
import { writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

const [from, out, chrome] = process.argv.slice(2).map((p) => resolve(p));
const require = createRequire(join(from, 'package.json'));
const { createServer } = await import(pathToFileURL(join(from, 'node_modules/vite/dist/node/index.js')));
const { default: puppeteer } = await import(pathToFileURL(require.resolve('puppeteer-core')));

const server = await createServer({ root: from, configFile: join(from, 'vite.config.js'), server: { port: 8139 }, logLevel: 'error' });
await server.listen();
const browser = await puppeteer.launch({ executablePath: chrome, headless: 'new', args: ['--enable-unsafe-webgpu', '--use-angle=d3d11', '--enable-gpu', '--ignore-gpu-blocklist'] });
const { defaults, encode } = await import(pathToFileURL(join(from, 'src/settings.js')));
// Each look is opened in pulsrweb itself, and the sheets it hands the graphics card are kept: those that
// are more than plain rectangles, which the player fills in by itself (makeCanvas in browser.js).
const sheets = new Map();
for (const look of ['stowage', 'spines']) {
  const page = await browser.newPage();
  await page.evaluateOnNewDocument(() => {
    window.sheets = {};
    const drawn = new WeakSet();
    const { fill } = CanvasRenderingContext2D.prototype;
    CanvasRenderingContext2D.prototype.fill = function (...given) { drawn.add(this.canvas); return fill.apply(this, given); };
    const copy = GPUQueue.prototype.copyExternalImageToTexture;
    GPUQueue.prototype.copyExternalImageToTexture = function (from, ...rest) {
      const { source } = from;
      if (drawn.has(source)) window.sheets[`sheet-${source.width}x${source.height}.png`] = source.toDataURL('image/png').split(',')[1];
      return copy.call(this, from, ...rest);
    };
  });
  await page.setViewport({ width: 1920, height: 1080 });
  await page.goto(`http://localhost:8139/#${encode(defaults(look))}`);
  await page.waitForFunction(() => window.pulsr?.stats?.paints > 60 && Object.keys(window.sheets).length > 0, { timeout: 60000 });
  await new Promise((done) => { setTimeout(done, 3000); });
  for (const [name, data] of Object.entries(await page.evaluate(() => window.sheets))) {
    if (sheets.has(name)) throw new Error(`two looks have a ${name}`);
    sheets.set(name, data);
  }
  await page.close();
}
for (const [name, data] of sheets) writeFileSync(join(out, name), Buffer.from(data, 'base64'));
console.log([...sheets.keys()].join(' '));
await browser.close();
await server.close();
process.exit(0);

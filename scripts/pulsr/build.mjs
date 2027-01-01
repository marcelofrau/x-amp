// Builds the player's copy of pulsrweb: one script with the looks named below in it.
//   node build.mjs <pulsrweb with its node_modules> <out.js>
import { createRequire } from 'node:module';
import { readFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

export const LOOKS = ['stowage', 'indigo', 'idkfa', 'spaghettify', 'spines', 'clearwater', 'motocross', 'bside', 'og', 'p100', 'vapor'];
const here = dirname(fileURLToPath(import.meta.url));
const [from, out] = process.argv.slice(2).map((p) => resolve(p));
const require = createRequire(join(from, 'package.json'));
const { build } = await import(pathToFileURL(join(from, 'node_modules/vite/dist/node/index.js')));

const { OBJECTS, defaults, inUse } = await import(pathToFileURL(join(from, 'src/settings.js')));
const ENTRIES = [...new Set(LOOKS.flatMap((name) => {
  const look = defaults(name);
  return [
    ...['shape', 'line', 'tint', 'backdrop', 'scene'].map((slot) => `./${slot}/${look[slot]}.js`), `./filter/${look.filter}.js`, `./filter/${look.filter2}.js`,
    ...OBJECTS.filter((object) => inUse(look, object) && look[object] > 0).map((object) => `./object/${object}.js`),
  ];
}))];
// What surface.js does with its rows once it knows where each stands, a row at a time.
const LAZY_ROWS = `
    while (sheets.length < faces.length) sheets.push({ levels: [], heights: [], smoothed: [], raised: [] });
    faces.forEach((f, n) => {
      const sheet = sheets[n];
      sheet.fold = f.fold ? Array.from({ length: points }, (_, i) => Math.round(clamp01(f.fold(i / (points - 1))) * (points - 1))) : null;
      while (sheet.levels.length < drawn) {
        sheet.levels.push(new Float32Array(points));
        sheet.heights.push(new Float32Array(points));
      }
      sheet.smoothed.length = sheet.raised.length = 0;
    });
    const taps = blur.length;
    const levelsOf = (sheet, r) => {
      const into = sheet.levels[r];
      if (sheet.smoothed[r]) return into;
      sheet.smoothed[r] = true;
      const row = rows[r];
      if (row.ahead) {
        const live = levelsOf(sheet, A);
        for (let i = 0; i < points; i++) {
          const t = Math.min(row.ahead / Math.min(live[i] * APRON_REACH + APRON_LEAST, Math.max(A - APRON_CALM, 1)), 1);
          into[i] = live[i] * (1 - t * t) ** 2;
        }
        return into;
      }
      const { fold } = sheet;
      const { scale } = row;
      const base = row.from * points;
      for (let i = 0; i < points; i++) raw[i] = data[base + (fold ? fold[i] : i)] * walls[i];
      for (let i = 0; i < points; i++) {
        let sum = 0;
        for (let j = 0; j < taps; j++) {
          const at = i + (j - half) * step;
          sum += raw[at < 0 ? 0 : at > points - 1 ? points - 1 : at] * blur[j];
        }
        into[i] = (sum / total) * scale;
      }
      return into;
    };
    rowsOf = (n, r) => {
      const sheet = sheets[n];
      const out = sheet.heights[r];
      if (sheet.raised[r]) return out;
      sheet.raised[r] = true;
      const here = levelsOf(sheet, r);
      const before = across ? levelsOf(sheet, Math.max(r - 1, 0)) : here;
      const after = across ? levelsOf(sheet, Math.min(r + 1, drawn - 1)) : here;
      const { rise, depth } = rows[r];
      const keep = ebbAt(depth, shown, away, E);
      for (let i = 0; i < points; i++) {
        const level = across ? (before[i] + here[i] * 2 + after[i]) / 4 : here[i];
        out[i] = level * rise * keep;
      }
      return out;
    };
  }

`;
// Puts `to` for `what` in `code`, which must have it just the once.
const swap = (code, ...pairs) => pairs.reduce((text, [what, to]) => {
  if (text.split(what).length !== 2) throw new Error(`pulsrweb has changed: ${what}`);
  return text.replace(what, () => to);
}, code);
await build({
  configFile: false, root: here, logLevel: 'warn',
  resolve: {
    alias: [
      { find: /^pulsrweb\//, replacement: `${from.replaceAll('\\', '/')}/` },
      { find: /^three\/webgpu$/, replacement: join(from, 'node_modules/three/build/three.webgpu.js') },
      { find: /^three\/tsl$/, replacement: join(from, 'node_modules/three/build/three.tsl.js') },
    ],
  },
  plugins: [{
    name: 'only-these-looks', enforce: 'pre',
    transform(code, id) {
      if (/looks\/entries\.js$/.test(id)) return code.replace(/import\.meta\.glob\(\[[^\]]*\]\)/, `import.meta.glob(${JSON.stringify(ENTRIES)})`);
      if (/idkfa-art\.js$/.test(id)) return code.replace(/fetch\(new URL\([^)]*\)\)[\s\S]*?\.then\(readArt\)/, 'Promise.resolve().then(() => globalThis.host.sprites())');
      // The tables of noise take seconds to work out: files.mjs has done it, and they are read when first drawn with.
      if (/looks\/lib\/noise\.js$/.test(id)) {
        return swap(code.replace(/export const noiseReady =[\s\S]*?;\n/, `
for (const [name, made] of [['noise3', noise3Table], ['noise2', noise2Table], ['worley', worleyTable]]) {
  let data = null;
  Object.defineProperty(made.image, 'data', { get: () => (data ??= new Uint16Array(globalThis.host.file(name + '.bin'))) });
}
export const noiseReady = Promise.resolve();
`), ['new Uint16Array(SIZE3 ** 3)', 'null'], ['new Uint16Array(SIZE2 ** 2)', 'null'], ['new Uint16Array(SIZE_WORLEY ** 2 * 2)', 'null']);
      }
      // The ground things stand on is worked out whole for every picture, most of it where nothing is: here a
      // row's heights are worked out, by the same sums, when something first asks for them.
      if (/scene\/surface\.js$/.test(id)) {
        const from = code.indexOf('    while (heights.length < faces.length) heights.push(null);');
        const to = code.indexOf('  // The world point of face `f` at `a`, `z` and `h` up, where the scene lays it.');
        if (from < 0 || to < from) throw new Error('pulsrweb has changed: surface.js');
        return swap(`${code.slice(0, from)}${LAZY_ROWS}${code.slice(to)}`,
          ['  let levels = [];\n', '  let sheets = [];\n  let rowsOf = null;\n'],
          ['    while (levels.length < count) levels.push(new Float32Array(points));\n', ''],
          ['    const h = heights[n];\n', '    const h = rowsOf(n, r);\n    const beyond = rowsOf(n, r + 1);\n'],
          ['h[r * points + i] * (1 - s) + h[r * points + i + 1] * s', 'h[i] * (1 - s) + h[i + 1] * s'],
          ['h[(r + 1) * points + i] * (1 - s) + h[(r + 1) * points + i + 1] * s', 'beyond[i] * (1 - s) + beyond[i + 1] * s'],
          ['(heights[n][r * points + i] + dentAt', '(rowsOf(n, r)[i] + dentAt'],
          ['  let heights = [];\n', '']);
      }
      if (/object\/busts\.js$/.test(id)) return swap(code.replace(/const MODEL = [^;]*;/, ''), ['fetch(MODEL)', "Promise.resolve({ ok: true, arrayBuffer: () => globalThis.host.file('david.bin') })"]);
      // A view draws only looks with no scene; staged.js gives it the page's part in the ones with one.
      if (/splitclock\/view\.js$/.test(id)) {
        return `import { createStaged, sceneEntries } from ${JSON.stringify(join(here, 'staged.js').replaceAll('\\', '/'))};\n${swap(code,
          ["  if (values.scene !== NO_SCENE) throw new Error(`a view draws only looks with no scene, not ${values.scene}`);\n", ''],
          ["['scene', NO_SCENE], ['shape'", "...sceneEntries(of), ['shape'"],
          ["sky, entryOf('scene', NO_SCENE),", "sky, entryOf('scene', values.scene),"],
          ['  let mesh = null;\n', '  let staged = null;\n  let mesh = null;\n'],
          ['backdrop = createBackdrop({ scene: group, shared, resolution, pixelRatio, renderer })', 'staged = createStaged({ renderer, scene, group, shared, values });\n    backdrop = createBackdrop({ scene: group, shared, resolution, pixelRatio, renderer, more: staged.more })'],
          ['const set = backdrop.put(backdrop.make(sky));', 'const set = backdrop.put(staged.behind(backdrop));\n    staged.settle(set);'],
          ['(tick) => ridged.ready(tick))', '(tick) => { ridged.ready(tick); staged.look(camera); })'],
          ['    mesh.frame(ridge, tick);\n', '    mesh.frame(ridge, tick);\n    staged.step(tick);\n'],
          ['    chain.draw(into);\n', '    staged.look(camera);\n    chain.draw(into, () => staged.look(camera));\n'],
        )}`;
      }
      return null;
    },
  }],
  build: {
    outDir: dirname(out), emptyOutDir: false, target: 'es2017', minify: process.env.PLAIN ? false : 'oxc', modulePreload: false,
    lib: { entry: join(here, 'player.js'), formats: ['iife'], name: 'pulsrPlayer', fileName: () => out.split(/[\\/]/).pop() },
    rolldownOptions: { output: { codeSplitting: false } },
  },
});

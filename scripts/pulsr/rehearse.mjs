// Runs every look in Node, with a graphics card that only writes down what it is asked, for the
// shaders three.js writes: the player cannot compile WGSL, and has them compiled beforehand.
//   node rehearse.mjs <pulsr.js> <folder for the .wgsl> <folder of the player's files> <look> [look ...]
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import vm from 'node:vm';

const [script, out, files, ...looks] = process.argv.slice(2);
const FRAMES = 240;
const RATE = 48000;

const shaders = new Map();
const code = readFileSync(script, 'utf8');
for (const look of looks) {
  let now = 0;
  let failed = null;
  const host = {
    now: () => now,
    log() {},
    fail(why) { failed = why; },
    make(kind, id, text) { if (kind === 'shader' && !shaders.has(text)) shaders.set(text, `${look}-${id}`); },
    data() {},
    submit() {},
    file: (name) => new Uint8Array(readFileSync(`${files}/${name}`)).buffer,
    sheet: (w, h) => new ArrayBuffer(w * h * 4),
  };
  const box = vm.createContext({ host });
  vm.runInContext(code, box);
  box.pulsr.open(look, 1920, 1080);
  const sound = new Float32Array(RATE / 60);
  let ready = false;
  for (let f = 0; f < FRAMES && !failed; f++) {
    for (let i = 0; i < sound.length; i++) sound[i] = Math.sin((f * sound.length + i) * 0.02) * (f % 30 < 6 ? 0.5 : 0.05);
    now += 1000 / 60;
    box.pulsr.hear(sound, sound, sound.length, RATE);
    ready = box.pulsr.frame(1920, 1080, 1 / 60);
    await new Promise((done) => { setImmediate(done); });
  }
  if (failed || !ready) throw new Error(`${look}: ${failed ?? 'never got ready'}`);
}
rmSync(out, { recursive: true, force: true });
mkdirSync(out, { recursive: true });
for (const [wgsl, name] of shaders) writeFileSync(`${out}/${name}.wgsl`, wgsl);
console.log(`${shaders.size} shaders from ${looks.length} looks`);

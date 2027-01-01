// What the player runs of pulsrweb: its analyser, its sound ring, and one look at a time, drawn by
// its own `createView` with its own three.js. Every number on the way from the samples to the
// picture is pulsrweb's.
import { picture, turnOver } from './browser.js';
import { LinearSRGBColorSpace, RenderPipeline, WebGPURenderer } from 'three/webgpu';
import { texture } from 'three/tsl';
import { BANDS, CHANNELS, FRAME_RATE, FilterBank } from 'pulsrweb/public/audio/filter-bank.js';
import { LevelMapper } from 'pulsrweb/public/audio/level-mapper.js';
import { FrameRing } from 'pulsrweb/src/audio/frame-ring.js';
import { noiseReady } from 'pulsrweb/src/looks/lib/noise.js';
import { fetchEntries } from 'pulsrweb/src/looks/entries.js';
import { createChains } from 'pulsrweb/src/scene/chain.js';
import { defaults } from 'pulsrweb/src/settings.js';
import { createView, viewEntries } from 'pulsrweb/src/splitclock/view.js';

const { host } = globalThis;
// The picture is taken to be this many CSS pixels high, as on an ordinary screen.
const SEEN = 1080;
const WIDTH = BANDS * CHANNELS;

const ring = new FrameRing(WIDTH);
let bank = null;
let mapper = null;
let clock = 0;
let quiet = Infinity;
let renderer = null;
let view = null;
let show = null;

async function open(name, width, height) {
  Object.assign(picture, { width, height, clientWidth: width, clientHeight: height });
  renderer = new WebGPURenderer({ canvas: picture, antialias: true });
  await renderer.init();
  renderer.setPixelRatio(1);
  renderer.setSize(width, height, false);
  const chains = createChains({ renderer, backend: 'webgpu' });
  const values = defaults(name);
  await Promise.all([fetchEntries(viewEntries(values)), noiseReady]);
  const seen = () => ({ width: (picture.width * SEEN) / picture.height, height: SEEN });
  view = createView({ renderer, chains, ring, values, pixelRatio: () => picture.height / SEEN, size: picture, seen: seen() });
  view.seen = seen;
  show = new RenderPipeline(renderer, texture(view.target.texture));
  await view.prepare();
  host.log(`${name} is ready`);
}

globalThis.pulsr = {
  open(name, width, height) {
    open(name, width, height).catch((error) => { host.fail(`${error.message} ${error.stack}`); });
  },
  // `left` and `right` are the samples played since the last call, at `rate` a second.
  hear(left, right, count, rate) {
    if (!bank || bank.rate !== rate) {
      bank = new FilterBank(BANDS, FRAME_RATE, rate);
      mapper = new LevelMapper(FRAME_RATE, BANDS);
    }
    const at = host.now() / 1000;
    for (let i = 0; i < count; i++) if (left[i] || right[i]) { quiet = 0; break; }
    const levels = new Float32Array(WIDTH);
    bank.process(left, right, count, (done, db) => {
      mapper.map(db, levels);
      ring.push(clock + done / rate, levels, 0, at - (count - done) / rate);
    });
    clock += count / rate;
  },
  frame(width, height, dt) {
    turnOver();
    if (!view) return false;
    if (width !== picture.width || height !== picture.height) {
      Object.assign(picture, { width, height, clientWidth: width, clientHeight: height });
      renderer.setSize(width, height, false);
      view.setSize(width, height, view.seen());
    }
    quiet += dt;
    view.frame(host.now() / 1000, quiet < 0.25);
    view.draw();
    renderer.setRenderTarget(null);
    show.render();
    return view.isReady();
  },
};

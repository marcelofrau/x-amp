// What a look stands in when it has a scene: the world round the ridge and the things in it. pulsrweb
// puts this together in its page (src/main.js) and draws only looks without a scene as views; this is
// that part of the page for one view (see `transform` in build.mjs, which has createView() call it).
import { RTTNode } from 'three/webgpu';
import { WIDTH as ROW_WIDTH } from 'pulsrweb/src/scene/ridge-mesh.js';
import { createRipples } from 'pulsrweb/src/scene/ripples.js';
import { createSurface } from 'pulsrweb/src/scene/surface.js';
import { createSurroundings } from 'pulsrweb/src/scene/surroundings.js';
import { createWorld } from 'pulsrweb/src/scene/world.js';
import { entryOf } from 'pulsrweb/src/looks/entries.js';
import { listedAs } from 'pulsrweb/src/looks/manifest.js';
import { OBJECTS, inUse } from 'pulsrweb/src/settings.js';

// As src/scene/stage.js has it: a picture's material is not handed its reader's vertex stage.
const READER_ONLY = ['setupNormal', 'setupPositionView', 'setupModelViewProjection', 'position', 'clipSpace'];
const rttSetup = RTTNode.prototype.setup;
RTTNode.prototype.setup = function setup(builder) {
  const result = rttSetup.call(this, builder);
  const shared = this._quadMesh?.material?.contextNode?.value;
  if (shared) for (const key of READER_ONLY) delete shared[key];
  return result;
};

const thingsOn = (of) => OBJECTS.filter((name) => inUse(of, name) && of[name] > 0);
export const sceneEntries = (of) => [['scene', of.scene], ...thingsOn(of).map((name) => ['object', name])];

export function createStaged({ renderer, scene, group, shared, values }) {
  const surroundings = createSurroundings({ renderer, scene });
  const surface = createSurface(shared.ridge);
  const ripples = createRipples();
  const world = createWorld({ surface, ripples });
  const things = [];
  let set = null;
  let faces = null;

  // What is behind the ridge: the scene, under the backdrop as its sky where it takes one.
  function behind(backdrop) {
    const entry = entryOf('scene', values.scene);
    if (entry.name === 'none') return backdrop.make(entryOf('backdrop', values.backdrop));
    const flat = entry.sky === 'screen';
    const sky = flat || entry.backdrops ? backdrop.make(entryOf('backdrop', values.backdrop), null, { pinned: !flat }) : null;
    return backdrop.make(entry, sky);
  }

  // Takes in the scene just put up, and makes the things that are in it.
  function settle(made) {
    set = made;
    if (values.scene === 'none') return;
    set.ridge?.entered?.();
    world.setRules(set.rules ?? {});
    const shape = entryOf('shape', values.shape);
    faces = shape.faces?.({ WIDTH: ROW_WIDTH * (shape.widens ? Math.max(values.span, 1) : 1) }) ?? null;
    for (const name of thingsOn(values)) {
      const thing = entryOf('object', name).build({
        ...shared, shared, surface, ripples, world,
        rules: set.rules ?? null, light: set.ridge?.light ?? null, sky: set.ridge?.sky ?? null, air: set.ridge?.air ?? null,
        apron: set.ridge?.apron ?? 0, water: set.ridge?.water ?? null, coat: set.ridge?.coat ?? null,
        reflect: surroundings.reflect, look: set.ridge?.seen ? ({ d, from }) => set.ridge.seen(d, from) : surroundings.look, reader: surroundings.reader,
      });
      group.add(thing.object);
      thing.setCount(values[name]);
      things.push({ name, thing });
    }
  }

  function step(tick) {
    if (!set?.rules || things.length === 0) return;
    if (things.some(({ name }) => !listedAs('object', name).weightless)) {
      surface.update({
        rising: values.rising, faces, smoothing: entryOf('line', values.line).surface ?? null,
        apron: set.ridge?.apron ?? 0, ebb: set.ridge?.ebb ?? 0, ground: set.rules.ground ?? null, land: set.rules.land ?? null,
        dent: ripples.at, rim: set.rules.rim ?? null,
      });
      world.step(tick.dt);
    }
    ripples.step(tick.dt);
    for (const { thing } of things) thing.frame(tick);
  }

  return { more: { surroundings, world, ripples }, behind, settle, step, look: (camera) => surroundings.frame(camera) };
}

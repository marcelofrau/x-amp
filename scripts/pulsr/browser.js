// The browser, as far as pulsrweb and three.js ask for one, for a bare JavaScript engine: timers,
// a canvas that stands for the picture, and WebGPU. What reaches the graphics card goes through
// three functions of the host's (X-Amp/Visuals/Pulsr/PulsrScript.cpp):
//
//   host.make(kind, id, text)                     makes a thing: what it is, as numbers with spaces
//                                                 between, already Direct3D 11's own (a shader: its WGSL)
//   host.data(kind, id, a, b, buffer, from, size) hands over bytes
//   host.submit(numbers)                          one command buffer, as a Float64Array
//   host.now()  host.log(text)  host.fail(text)  host.file(name)  host.sheet(width, height)
//
// Numbers of things are never used again, so a thing let go of cannot be mistaken for another.
import './engine.js';

const G = globalThis;
const host = G.host;
G.self = G;
G.window = G;
G.devicePixelRatio = 1;
G.innerWidth = 1920;
G.innerHeight = 1080;
G.performance = { now: () => host.now(), mark() {}, measure() {} };
const say = (...args) => host.log(args.map((x) => (x instanceof Error ? `${x.message} ${x.stack}` : typeof x === 'object' ? JSON.stringify(x) : String(x))).join(' '));
G.console = { log: say, info: say, warn: say, error: say, debug() {}, groupCollapsed() {}, group() {}, groupEnd() {}, trace() {} };
G.matchMedia = () => ({ matches: false, addEventListener() {}, removeEventListener() {} });
G.addEventListener = () => {};
G.removeEventListener = () => {};
G.location = { hash: '', search: '', href: '' };
G.ResizeObserver = class { observe() {} disconnect() {} };

let timers = [];
let painted = [];
let ids = 1;
G.setTimeout = (run, ms = 0, ...args) => { timers.push({ id: ids, at: host.now() + ms, run, args }); return ids++; };
G.setInterval = (run, ms = 0, ...args) => { timers.push({ id: ids, at: host.now() + ms, run, args, every: ms }); return ids++; };
G.clearTimeout = G.clearInterval = (id) => { timers = timers.filter((t) => t.id !== id); };
G.queueMicrotask = (run) => { Promise.resolve().then(run); };
G.requestAnimationFrame = (run) => { painted.push({ id: ids, run }); return ids++; };
G.cancelAnimationFrame = (id) => { painted = painted.filter((t) => t.id !== id); };
export function turnOver() {
  const now = host.now();
  const due = timers.filter((t) => t.at <= now);
  timers = timers.filter((t) => t.at > now);
  for (const t of due) {
    if (t.every !== undefined) timers.push({ ...t, at: now + t.every });
    t.run(...t.args);
  }
  const frames = painted;
  painted = [];
  for (const f of frames) f.run(now);
}

// ---- WebGPU ----

const flags = (names) => Object.fromEntries(names.map((name, i) => [name, 1 << i]));
G.GPUBufferUsage = flags(['MAP_READ', 'MAP_WRITE', 'COPY_SRC', 'COPY_DST', 'INDEX', 'VERTEX', 'UNIFORM', 'STORAGE', 'INDIRECT', 'QUERY_RESOLVE']);
G.GPUTextureUsage = flags(['COPY_SRC', 'COPY_DST', 'TEXTURE_BINDING', 'STORAGE_BINDING', 'RENDER_ATTACHMENT']);
G.GPUShaderStage = flags(['VERTEX', 'FRAGMENT', 'COMPUTE']);
G.GPUMapMode = flags(['READ', 'WRITE']);
G.GPUColorWrite = flags(['RED', 'GREEN', 'BLUE', 'ALPHA']);

let next = 1;
// WebGPU's names as the numbers DXGI and Direct3D 11 have for the same. Depth is kept as floats.
const FORMAT = {
  rgba32float: 2, rgba16float: 10, rg32float: 16, rg11b10ufloat: 26, rgba8unorm: 28, 'rgba8unorm-srgb': 29, rg16float: 34, depth24plus: 40, depth32float: 40, r32float: 41, rg8unorm: 49, r16float: 54, r8unorm: 61, bgra8unorm: 87, 'bgra8unorm-srgb': 91,
  float32: 41, float32x2: 16, float32x3: 6, float32x4: 2, uint32: 42, uint32x2: 17, uint32x4: 3, sint32: 43, unorm8x4: 28,
};
const DIMENSION = { '2d': 0, '2d-array': 1, '3d': 2, cube: 3 };
const ADDRESS = { repeat: 1, 'mirror-repeat': 2, 'clamp-to-edge': 3 };
const COMPARE = { never: 1, less: 2, equal: 3, 'less-equal': 4, greater: 5, 'not-equal': 6, 'greater-equal': 7, always: 8 };
const FACTOR = { zero: 1, one: 2, src: 3, 'one-minus-src': 4, 'src-alpha': 5, 'one-minus-src-alpha': 6, 'dst-alpha': 7, 'one-minus-dst-alpha': 8, dst: 9, 'one-minus-dst': 10, 'src-alpha-saturated': 11, constant: 14, 'one-minus-constant': 15 };
const BLEND = { add: 1, subtract: 2, 'reverse-subtract': 3, min: 4, max: 5 };
const TOPOLOGY = { 'point-list': 1, 'line-list': 2, 'line-strip': 3, 'triangle-list': 4, 'triangle-strip': 5 };
const CULL = { none: 1, front: 2, back: 3 };
// A name's number, or a complaint where the host would not know what was meant.
const numberOf = (table, name) => {
  if (!(name in table)) throw new Error(`the host has no ${name}`);
  return table[name];
};
// What a command is, as the host reads it: its number, and then so many numbers more.
const OP = { pass: 1, endPass: 2, pipeline: 3, group: 4, vertices: 5, indices: 6, draw: 7, drawIndexed: 8, viewport: 9, scissor: 10, blend: 11, stencil: 12, copyTexture: 13, copyBuffer: 14, free: 15 };
const send = (list) => host.submit(Float64Array.from(list));

class Thing {
  constructor(kind, about) {
    this.id = next++;
    if (kind) host.make(kind, this.id, about);
  }
  destroy() {
    if (this.gone) return;
    this.gone = true;
    send([OP.free, this.id]);
  }
}

class GPUBuffer extends Thing {
  constructor(about) {
    super('buffer', `${about.size} ${about.usage}`);
    this.size = about.size;
    this.usage = about.usage;
    if (about.mappedAtCreation) this.mapped = new ArrayBuffer(about.size);
  }
  getMappedRange() { return this.mapped; }
  unmap() {
    if (this.mapped) host.data('buffer', this.id, 0, 0, this.mapped, 0, this.mapped.byteLength);
    this.mapped = null;
  }
  mapAsync() { return Promise.reject(new Error('buffers are not read back')); }
}

const sizeOf = (size) => (Array.isArray(size) ? { width: size[0], height: size[1] ?? 1, depthOrArrayLayers: size[2] ?? 1 } : { height: 1, depthOrArrayLayers: 1, ...size });

class GPUTexture extends Thing {
  constructor(about, kind = 'texture') {
    const size = sizeOf(about.size);
    const made = { ...size, format: about.format, usage: about.usage, mipLevelCount: about.mipLevelCount ?? 1, sampleCount: about.sampleCount ?? 1, dimension: about.dimension ?? '2d' };
    super(kind, [made.width, made.height, made.depthOrArrayLayers, numberOf(FORMAT, made.format), made.usage, made.mipLevelCount, made.sampleCount, made.dimension === '3d' ? 1 : 0].join(' '));
    Object.assign(this, made);
  }
  createView(about = {}) {
    const layers = this.depthOrArrayLayers;
    const dimension = about.dimension ?? (this.dimension === '2d' && layers > 1 ? '2d-array' : this.dimension);
    const baseMipLevel = about.baseMipLevel ?? 0;
    const baseArrayLayer = about.baseArrayLayer ?? 0;
    const full = {
      texture: this.id, dimension, format: about.format ?? this.format, aspect: about.aspect ?? 'all', baseMipLevel, baseArrayLayer,
      mipLevelCount: about.mipLevelCount ?? this.mipLevelCount - baseMipLevel,
      arrayLayerCount: about.arrayLayerCount ?? (dimension === '2d' || dimension === '3d' ? 1 : dimension === 'cube' ? 6 : layers - baseArrayLayer),
    };
    // A view is asked for again every frame, and is the same one every time.
    const key = JSON.stringify(full);
    this.views ??= new Map();
    if (!this.views.has(key)) this.views.set(key, new Thing('view', [full.texture, numberOf(DIMENSION, dimension), numberOf(FORMAT, full.format), full.baseMipLevel, full.mipLevelCount, full.baseArrayLayer, full.arrayLayerCount].join(' ')));
    return this.views.get(key);
  }
}

const LOADS = { load: 0, clear: 1 };
const colourOf = (c) => (Array.isArray(c) ? c : c ? [c.r, c.g, c.b, c.a] : [0, 0, 0, 0]);

class Pass {
  constructor(list) { this.list = list; }
  setPipeline(p) { this.list.push(OP.pipeline, p.id); }
  setBindGroup(i, group) { if (group) this.list.push(OP.group, i, group.id); }
  setVertexBuffer(slot, buffer, offset = 0) { this.list.push(OP.vertices, slot, buffer.id, offset); }
  setIndexBuffer(buffer, format, offset = 0) { this.list.push(OP.indices, buffer.id, format === 'uint32' ? 4 : 2, offset); }
  draw(count, instances = 1, first = 0, firstInstance = 0) { this.list.push(OP.draw, count, instances, first, firstInstance); }
  drawIndexed(count, instances = 1, first = 0, base = 0, firstInstance = 0) { this.list.push(OP.drawIndexed, count, instances, first, base, firstInstance); }
  setViewport(x, y, w, h, near, far) { this.list.push(OP.viewport, x, y, w, h, near, far); }
  setScissorRect(x, y, w, h) { this.list.push(OP.scissor, x, y, w, h); }
  setBlendConstant(c) { this.list.push(OP.blend, ...colourOf(c)); }
  setStencilReference(n) { this.list.push(OP.stencil, n); }
  executeBundles(bundles) { for (const list of bundles) for (const n of list) this.list.push(n); }
  end() { this.list.push(OP.endPass); }
}

// Draws set down once and done again and again: here, a list of commands like any other.
class Bundle extends Pass {
  constructor() { super([]); }
  finish() { return this.list; }
}

const placeOf = (c) => [c.texture.id, c.mipLevel ?? 0, ...(Array.isArray(c.origin) ? [c.origin[0] ?? 0, c.origin[1] ?? 0, c.origin[2] ?? 0] : [c.origin?.x ?? 0, c.origin?.y ?? 0, c.origin?.z ?? 0])];

class Encoder {
  constructor() { this.list = []; }
  beginRenderPass({ colorAttachments, depthStencilAttachment: d }) {
    const views = [...colorAttachments].filter(Boolean);
    this.list.push(OP.pass, views.length);
    for (const c of views) this.list.push(c.view.id, c.resolveTarget?.id ?? 0, LOADS[c.loadOp], ...colourOf(c.clearValue));
    this.list.push(d?.view.id ?? 0, LOADS[d?.depthLoadOp] ?? 0, d?.depthClearValue ?? 1, LOADS[d?.stencilLoadOp] ?? 0, d?.stencilClearValue ?? 0);
    return new Pass(this.list);
  }
  beginComputePass() { throw new Error('compute is not carried over'); }
  copyTextureToTexture(from, to, size) {
    const s = sizeOf(size);
    this.list.push(OP.copyTexture, ...placeOf(from), ...placeOf(to), s.width, s.height, s.depthOrArrayLayers);
  }
  copyBufferToBuffer(from, a, to, b, size) { this.list.push(OP.copyBuffer, from.id, a, to.id, b, size); }
  resolveQuerySet() {}
  finish() { return this.list; }
}

const bytesOf = (data, from = 0, size) => {
  if (!ArrayBuffer.isView(data)) return [data, from, size ?? data.byteLength - from];
  const each = data.BYTES_PER_ELEMENT ?? 1;
  return [data.buffer, data.byteOffset + from * each, size === undefined ? data.byteLength - from * each : size * each];
};

// What three.js asks a graphics card for and would use if it were there is left out, so that the
// shaders it writes are the same on every machine.
const LIMITS = {
  maxTextureDimension1D: 8192, maxTextureDimension2D: 8192, maxTextureDimension3D: 2048, maxTextureArrayLayers: 256, maxBindGroups: 4, maxSampledTexturesPerShaderStage: 16, maxSamplersPerShaderStage: 16,
  maxStorageBuffersPerShaderStage: 8, maxStorageTexturesPerShaderStage: 4, maxUniformBuffersPerShaderStage: 12, maxUniformBufferBindingSize: 65536, maxStorageBufferBindingSize: 134217728, maxVertexBuffers: 8,
  maxVertexAttributes: 16, maxVertexBufferArrayStride: 2048, maxColorAttachments: 8, minUniformBufferOffsetAlignment: 256, maxBufferSize: 268435456, maxInterStageShaderVariables: 16,
};
const features = new Set(['core-features-and-limits', 'float32-filterable', 'depth32float-stencil8', 'rg11b10ufloat-renderable']);

const device = {
  limits: LIMITS, features, lost: new Promise(() => {}), adapterInfo: {}, addEventListener() {}, removeEventListener() {}, destroy() {},
  pushErrorScope() {},
  popErrorScope: () => Promise.resolve(null),
  createBuffer: (about) => new GPUBuffer(about),
  createTexture: (about) => new GPUTexture(about),
  createSampler: (a = {}) => new Thing('sampler', [
    ...[a.addressModeU, a.addressModeV, a.addressModeW].map((name) => numberOf(ADDRESS, name ?? 'clamp-to-edge')), ...[a.minFilter, a.magFilter, a.mipmapFilter].map((name) => (name === 'linear' ? 1 : 0)),
    a.maxAnisotropy ?? 1, a.lodMinClamp ?? 0, a.lodMaxClamp ?? 32, a.compare ? numberOf(COMPARE, a.compare) : 0,
  ].join(' ')),
  createShaderModule: ({ code }) => {
    const made = new Thing('shader', code);
    // The functions a pipeline may leave unnamed, where there is only the one.
    made.entry = (stage) => code.match(new RegExp(`@${stage}\\s+fn\\s+(\\w+)`))[1];
    made.getCompilationInfo = () => Promise.resolve({ messages: [] });
    return made;
  },
  createBindGroupLayout: ({ entries }) => ({ entries: [...entries] }),
  createPipelineLayout: ({ bindGroupLayouts }) => ({ groups: bindGroupLayouts }),
  // Each entry: where it is bound, 1 for a buffer or 0, the thing, and a buffer's stretch.
  createBindGroup: ({ entries }) => new Thing('group', [...entries].map(({ binding, resource: r }) => (
    r.buffer ? [binding, 1, r.buffer.id, r.offset ?? 0, r.size ?? r.buffer.size - (r.offset ?? 0)].join(' ') : [binding, 0, r.id, 0, 0].join(' '))).join(' ')),
  createRenderPipeline({ vertex, fragment, primitive = {}, depthStencil: d, multisample }) {
    const buffers = [...(vertex.buffers ?? [])];
    const targets = fragment ? [...fragment.targets] : [];
    const said = [
      vertex.module.id, vertex.entryPoint ?? vertex.module.entry('vertex'), fragment?.module.id ?? 0, fragment?.entryPoint ?? fragment?.module.entry('fragment') ?? 'none',
      numberOf(TOPOLOGY, primitive.topology ?? 'triangle-list'), numberOf(CULL, primitive.cullMode ?? 'none'), primitive.frontFace === 'cw' ? 0 : 1,
      d ? 1 : 0, d?.depthWriteEnabled ? 1 : 0, numberOf(COMPARE, d?.depthCompare ?? 'always'), d?.depthBias ?? 0, d?.depthBiasSlopeScale ?? 0, multisample?.alphaToCoverageEnabled ? 1 : 0,
      buffers.length,
    ];
    for (const b of buffers) {
      const attributes = [...b.attributes];
      said.push(b.arrayStride, b.stepMode === 'instance' ? 1 : 0, attributes.length);
      for (const a of attributes) said.push(a.shaderLocation, a.offset, numberOf(FORMAT, a.format));
    }
    said.push(targets.length);
    for (const { blend, writeMask = 15 } of targets) {
      said.push(writeMask, blend ? 1 : 0);
      if (blend) for (const part of [blend.color, blend.alpha]) said.push(numberOf(FACTOR, part.srcFactor ?? 'one'), numberOf(FACTOR, part.dstFactor ?? 'zero'), numberOf(BLEND, part.operation ?? 'add'));
    }
    const made = new Thing('pipeline', said.join(' '));
    made.getBindGroupLayout = () => null;
    return made;
  },
  createRenderPipelineAsync: (about) => Promise.resolve(device.createRenderPipeline(about)),
  createCommandEncoder: () => new Encoder(),
  createRenderBundleEncoder: () => new Bundle(),
  createQuerySet: () => ({ destroy() {} }),
  queue: {
    writeBuffer: (buffer, at, data, from, size) => host.data('buffer', buffer.id, at, 0, ...bytesOf(data, from, size)),
    writeTexture(to, data, layout, size) {
      const s = sizeOf(size);
      const [id, mip, x, y, z] = placeOf(to);
      const [buffer, from, long] = bytesOf(data);
      const skip = layout.offset ?? 0;
      host.data('texture', id, [mip, x, y, z, s.width, s.height, s.depthOrArrayLayers].join(), layout.bytesPerRow ?? 0, buffer, from + skip, long - skip);
    },
    copyExternalImageToTexture({ source, flipY }, to, size) {
      const s = sizeOf(size);
      const [id, mip, x, y, z] = placeOf(to);
      const pixels = source.pixels(s.width, s.height, !!flipY, !!to.premultipliedAlpha);
      host.data('texture', id, [mip, x, y, z, s.width, s.height, 1].join(), s.width * 4, pixels, 0, pixels.byteLength);
    },
    submit(buffers) { for (const list of buffers) if (list.length) send(list); },
    onSubmittedWorkDone: () => Promise.resolve(),
  },
};
Object.assign(G, { GPUBuffer, GPUTexture, GPUDevice: class {}, GPUAdapter: class {}, GPURenderBundleEncoder: Bundle });
G.navigator = {
  userAgent: 'X-Amp', language: 'en',
  gpu: { requestAdapter: () => Promise.resolve({ features, limits: LIMITS, info: {}, requestDevice: () => Promise.resolve(device) }), getPreferredCanvasFormat: () => 'bgra8unorm', wgslLanguageFeatures: new Set() },
};
G.requestIdleCallback = (run) => G.setTimeout(run, 0);

// The sprites of `idkfa`, from its file as scripts/pulsr/rehearse.mjs unpacked it: a length (4 bytes, low
// first), a list of that length as JSON, and then every sprite's pixels.
host.sprites = () => {
  const file = host.file('idkfa-art.bin');
  const long = new DataView(file).getUint32(0, true);
  const list = JSON.parse(new Uint8Array(file, 4, long).reduce((text, c) => text + String.fromCharCode(c), ''));
  const sprites = {};
  let at = 4 + long;
  for (const [name, w, h, ox, oy] of list) {
    sprites[name] = { w, h, ox, oy, data: new Uint8Array(file, at, w * h) };
    at += w * h;
  }
  return sprites;
};

// ---- the picture ----

// The canvas three.js draws to. Its texture is the host's own, and is thing number 0 there.
export const picture = {
  width: 1920, height: 1080, clientWidth: 1920, clientHeight: 1080, style: {}, addEventListener() {}, removeEventListener() {}, getRootNode: () => G.document, setAttribute() {},
  getContext() {
    return {
      canvas: picture, configure() {}, unconfigure() {},
      getCurrentTexture() {
        const { width, height } = picture;
        if (picture.texture?.width !== width || picture.texture?.height !== height) picture.texture = new GPUTexture({ size: [width, height], format: 'bgra8unorm', usage: 16 }, 'picture');
        return picture.texture;
      },
    };
  },
};
picture.ownerDocument = G.document = { createElement: (name) => G.makeCanvas(name), createElementNS: (space, name) => G.makeCanvas(name), addEventListener() {}, removeEventListener() {}, body: { appendChild() {} }, documentElement: { style: {} }, fonts: { ready: Promise.resolve(), load: () => Promise.resolve([]) } };

// A canvas for drawing on. Lettering in dots is all plain rectangles, which are filled in here, as a
// readout changes as it goes. What takes more than that (curves, type) is not worked out: those sheets are
// always the same, so a browser has painted them beforehand (scripts/pulsr/sheets.mjs) and the host has
// them by size.
const NAMED = { black: '#000000', white: '#ffffff' };
function colourIn(style) {
  const text = NAMED[style] ?? String(style);
  if (text[0] === '#') {
    const wide = text.length < 6 ? text.slice(1).replace(/./g, '$&$&') : text.slice(1);
    return [0, 2, 4].map((at) => parseInt(wide.slice(at, at + 2), 16)).concat(wide.length > 6 ? parseInt(wide.slice(6, 8), 16) : 255);
  }
  const [r, g, b, a = 1] = text.match(/[\d.]+/g).map(Number);
  return [r, g, b, Math.round(a * 255)];
}
G.makeCanvas = () => {
  let width = 1;
  let height = 1;
  // Its pixels, rows from the top, until something is asked of it that is not done here.
  let dots = null;
  let simple = true;
  const fill = (x, y, w, h, colour) => {
    dots ??= new Uint8Array(width * height * 4);
    const [x0, y0, x1, y1] = [x, y, x + w, y + h].map(Math.round);
    for (let row = Math.max(y0, 0); row < Math.min(y1, height); row++) {
      for (let col = Math.max(x0, 0); col < Math.min(x1, width); col++) dots.set(colour, (row * width + col) * 4);
    }
  };
  const does = {
    fillStyle: '#000000',
    fillRect: (x, y, w, h) => fill(x, y, w, h, colourIn(does.fillStyle)),
    clearRect: (x, y, w, h) => fill(x, y, w, h, [0, 0, 0, 0]),
    measureText: () => ({ width: 1 }),
  };
  const context = new Proxy(does, { get: (to, name) => to[name] ?? (() => { simple = false; }), set(to, name, value) { to[name] = value; return true; } });
  return {
    style: {}, getContext: () => context,
    get width() { return width; },
    set width(to) { width = to; dots = null; },
    get height() { return height; },
    set height(to) { height = to; dots = null; },
    // Its pixels from the top, or from the bottom where `flipped`.
    pixels(w, h, flipped) {
      const from = simple ? dots ?? new Uint8Array(w * h * 4) : new Uint8Array(host.sheet(w, h));
      const out = new Uint8Array(from.length);
      for (let y = 0; y < h; y++) out.set(from.subarray(y * w * 4, (y + 1) * w * 4), (flipped ? h - 1 - y : y) * w * 4);
      return out.buffer;
    },
  };
};

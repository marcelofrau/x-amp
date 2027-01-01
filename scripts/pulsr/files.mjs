// Writes the files the looks read, each as the player takes it.
//   node files.mjs <pulsrweb> <folder>
import { copyFileSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { inflateRawSync } from 'node:zlib';

const [from, out] = process.argv.slice(2).map((p) => resolve(p));
const { bakeNoise2, bakeNoise3, bakeWorley2 } = await import(pathToFileURL(join(from, 'src/looks/lib/noise-tables.js')));
for (const [name, made] of [['noise3', bakeNoise3()], ['noise2', bakeNoise2()], ['worley', bakeWorley2()]]) writeFileSync(join(out, `${name}.bin`), made);

const art = readFileSync(join(from, 'src/looks/print/idkfa-art.bin'));
const long = 4 + art.readUInt32LE(0);
writeFileSync(join(out, 'idkfa-art.bin'), Buffer.concat([art.subarray(0, long), inflateRawSync(art.subarray(long))]));
copyFileSync(join(from, 'src/looks/object/david.bin'), join(out, 'david.bin'));

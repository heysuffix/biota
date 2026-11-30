import fs from 'node:fs/promises';
import path from 'node:path';
import {pathToFileURL} from 'node:url';

const [directory, fixture, expected] = process.argv.slice(2);
if (!directory || !fixture) throw new Error('usage: node smoke.mjs BUILD CHECKPOINT');
const {default: createModule} = await import(pathToFileURL(path.join(path.resolve(directory), 'eco_land_wasm.mjs')));
const {LandscapeHost} = await import(pathToFileURL(path.join(path.resolve(directory), 'landscape-host.mjs')));
const a = new LandscapeHost(await createModule()), b = new LandscapeHost(await createModule());
const raw = await fs.readFile(fixture);
const bytes = raw.buffer.slice(raw.byteOffset, raw.byteOffset+raw.byteLength);
try {
    a.load(bytes);
    b.load(a.save());
    a.step(1); b.step(1);
    if (a.info().day !== '1' || !Buffer.from(a.save()).equals(Buffer.from(b.save()))) throw new Error('Wasm replay mismatch');
    if (expected && !Buffer.from(a.save()).equals(await fs.readFile(expected))) throw new Error('Native/Wasm trajectory mismatch');
    const bad = a.save();
    new Uint8Array(bad)[bad.byteLength-1] ^= 1;
    let rejected = false;
    try { a.load(bad); } catch (_) { rejected = true; }
    if (!rejected || !Buffer.from(a.save()).equals(Buffer.from(b.save()))) throw new Error('Wasm rollback mismatch');
    console.log('Wasm checkpoint continuation passed');
} finally { a.close(); b.close(); }

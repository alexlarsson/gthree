import { readFileSync, writeFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

const root = resolve(process.argv[2] || 'three.js');
const { DataUtils } = await import(pathToFileURL(resolve(root, 'src/extras/DataUtils.js')));
const source = readFileSync(resolve(root, 'examples/jsm/lights/RectAreaLightTexturesLib.js'), 'utf8');

for (let table = 1; table <= 2; table++) {
  const match = source.match(new RegExp(`const LTC_MAT_${table} = (\\[[^;]+\\]);`));
  const values = JSON.parse(match[1].replace(/-\s+/g, '-'));
  if (values.length !== 64 * 64 * 4) throw new Error('Unexpected LTC table dimensions');
  const bytes = Buffer.alloc(values.length * 2);
  values.forEach((value, i) => bytes.writeUInt16LE(DataUtils.toHalfFloat(value), i * 2));
  writeFileSync(new URL(`ltc_${table}.bin`, import.meta.url), bytes);
}

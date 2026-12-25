// The Node host: a Node-API addon (addon.c), given as the second argument.
import { readFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { basename, join, resolve } from 'node:path';

const [directory, addon] = process.argv.slice(2);
const x3d = createRequire(import.meta.url)(resolve(addon));
console.log(`abi ${x3d.abiMajor}.${x3d.abiMinor}`);

const world = x3d.load(readFileSync(join(directory, 'world.x3d')),
  url => readFileSync(join(directory, basename(url))));
world.tick(0);
world.tick(1);
for (const { vertices, transform } of world.items()) {
  const place = transform.slice(12, 15).map(v => v.toFixed(2)).join(' ');
  console.log(`${vertices} vertices at ${place}`);
}
world.close();

try {
  x3d.load(Buffer.from('<X3D'), () => null);
} catch (error) {
  if (error.message) console.log('broken world refused');
}

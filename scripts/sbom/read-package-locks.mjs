import fs from 'node:fs';
import path from 'node:path';

const seen = new Set();
const components = [];

for (const lockPath of process.argv.slice(2)) {
  const lock = JSON.parse(fs.readFileSync(lockPath, 'utf8'));
  for (const [packagePath, metadata] of Object.entries(lock.packages ?? {})) {
    if (!packagePath.includes('node_modules/') || !metadata?.version) continue;

    const packageName = packagePath.split('node_modules/').at(-1).replace(/\/$/, '');
    const key = `${packageName}@${metadata.version}`.toLowerCase();
    if (seen.has(key)) continue;
    seen.add(key);

    components.push({
      name: packageName,
      version: String(metadata.version),
      lockFile: path.resolve(lockPath),
      development: Boolean(metadata.dev),
      optional: Boolean(metadata.optional),
      resolved: typeof metadata.resolved === 'string' ? metadata.resolved : '',
      license: typeof metadata.license === 'string' ? metadata.license : '',
    });
  }
}

components.sort((left, right) =>
  left.name.localeCompare(right.name) || left.version.localeCompare(right.version),
);
process.stdout.write(JSON.stringify(components));

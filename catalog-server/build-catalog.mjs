import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const pluginsDir = path.join(__dirname, 'plugins');
const distDir = path.join(__dirname, 'dist');
const baseUrl = (process.env.CATALOG_BASE_URL || '').replace(/\/+$/, '');

fs.mkdirSync(distDir, { recursive: true });

function extractPyMeta(src, key) {
  const re = new RegExp(`^\\s*${key}\\s*=\\s*["']([^"'\\r\\n]+)["']`, 'm');
  const m = src.match(re);
  return m ? m[1].trim() : '';
}

const files = fs
  .readdirSync(pluginsDir)
  .filter((f) => f.endsWith('.wwgplugin') || f.endsWith('.plugin'))
  .sort();

const entries = [];

for (const file of files) {
  const fullPath = path.join(pluginsDir, file);
  const bytes = fs.readFileSync(fullPath);
  const sha256 = crypto.createHash('sha256').update(bytes).digest('hex');
  const sizeBytes = bytes.length;

  let meta;
  if (file.endsWith('.plugin')) {
    const src = bytes.toString('utf8');
    meta = {
      id: extractPyMeta(src, '__id__') || path.basename(file, '.plugin'),
      name: extractPyMeta(src, '__name__') || file,
      version: extractPyMeta(src, '__version__') || '1.0.0',
      author: extractPyMeta(src, '__author__') || 'Community',
      description: extractPyMeta(src, '__description__') || '',
      category: 'python',
      tags: ['python', 'exteragram'],
    };
  } else {
    const json = JSON.parse(bytes.toString('utf8'));
    meta = {
      id: String(json.id || '').trim().toLowerCase(),
      name: String(json.name || '').trim(),
      version: String(json.version || '1.0.0').trim(),
      author: String(json.author || 'Unknown').trim(),
      description: String(json.description || '').trim(),
      category: String(json.category || 'utility').trim(),
      tags: Array.isArray(json.tags) ? json.tags.map(String) : [],
    };
  }

  if (!meta.id || !meta.name) {
    throw new Error(`Invalid plugin metadata in ${file}`);
  }

  fs.copyFileSync(fullPath, path.join(distDir, file));
  entries.push({
    ...meta,
    minClientVersion: '1.0.0',
    downloadUrl: baseUrl ? `${baseUrl}/${file}` : file,
    sha256,
    sizeBytes,
  });
}

const manifest = {
  name: 'Willwixgram Official Catalog',
  version: 1,
  updatedAt: new Date().toISOString(),
  plugins: entries,
};

fs.writeFileSync(
  path.join(distDir, 'catalog.json'),
  JSON.stringify(manifest, null, 2) + '\n',
  'utf8'
);

console.log(`[catalog] Built catalog.json with ${entries.length} plugins in ${distDir}`);

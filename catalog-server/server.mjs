import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const distDir = path.join(__dirname, 'dist');
const port = Number(process.env.PORT || 4789);
const host = process.env.HOST || '127.0.0.1';

const MIME = {
  '.json': 'application/json; charset=utf-8',
  '.wwgplugin': 'application/json; charset=utf-8',
  '.plugin': 'text/plain; charset=utf-8',
};

const server = http.createServer((req, res) => {
  const urlPath = (req.url || '/').split('?')[0];
  let rel = urlPath === '/' || urlPath === '/api/catalog.json' ? 'catalog.json' : urlPath.replace(/^\/+/, '');
  rel = path.posix.normalize(rel);
  if (rel.startsWith('..') || rel.includes('/..')) {
    res.writeHead(400);
    res.end('Bad Request');
    return;
  }

  const filePath = path.join(distDir, rel);
  if (!filePath.startsWith(distDir) || !fs.existsSync(filePath) || !fs.statSync(filePath).isFile()) {
    res.writeHead(404);
    res.end('Not Found');
    return;
  }

  const ext = path.extname(filePath).toLowerCase();
  res.writeHead(200, {
    'Content-Type': MIME[ext] || 'application/octet-stream',
    'Cache-Control': ext === '.json' ? 'no-cache' : 'public, max-age=300',
    'Access-Control-Allow-Origin': '*',
  });
  fs.createReadStream(filePath).pipe(res);
});

server.listen(port, host, () => {
  console.log(`[willwix-catalog] Serving ${distDir} on http://${host}:${port}/catalog.json`);
});

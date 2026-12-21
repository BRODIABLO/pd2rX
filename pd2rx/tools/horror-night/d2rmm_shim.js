// Runs a D2RMM mod.js headless: reads from layered source folders (first hit wins), writes changed
// files to an output folder. Usage: node d2rmm_shim.js <mod dir> <out dir> <source dir>...
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const [modDir, outDir, ...sources] = process.argv.slice(2);
const norm = (p) => p.replace(/\\/g, '/').replace(/^\/+/, '');

function locate(file) {
  const rel = norm(file);
  for (const source of [outDir, ...sources]) {
    // "<dir>::<prefix>" skips that dir for files under <prefix> (pd2rX: the mod's own earlier output)
    const [s, skip] = source.split('::');
    if (skip && rel.toLowerCase().startsWith(norm(skip).toLowerCase())) continue;
    const full = path.join(s, rel);
    if (fs.existsSync(full)) return full;
    // case-insensitive fallback on the last segment
    const dir = path.dirname(full);
    if (fs.existsSync(dir)) {
      const hit = fs.readdirSync(dir).find((n) => n.toLowerCase() === path.basename(full).toLowerCase());
      if (hit) return path.join(dir, hit);
    }
  }
  throw new Error('not found in any source: ' + rel);
}
const readText = (file) => fs.readFileSync(locate(file), 'utf8').replace(/^\uFEFF/, '');
const eol = new Map();
function write(file, text) {
  const full = path.join(outDir, norm(file));
  fs.mkdirSync(path.dirname(full), { recursive: true });
  fs.writeFileSync(full, text);
  console.log('wrote ' + norm(file));
}
function parseJsonLoose(text, file) {
  try { return JSON.parse(text); } catch (e) {}
  // strip comments and trailing commas, outside strings
  let out = '', i = 0, inStr = false;
  while (i < text.length) {
    const c = text[i];
    if (inStr) { out += c; if (c === '\\') { out += text[i + 1]; i += 2; continue; } if (c === '"') inStr = false; i++; continue; }
    if (c === '"') { inStr = true; out += c; i++; continue; }
    if (c === '/' && text[i + 1] === '/') { while (i < text.length && text[i] !== '\n') i++; continue; }
    if (c === '/' && text[i + 1] === '*') { i = text.indexOf('*/', i + 2) + 2; continue; }
    out += c; i++;
  }
  out = out.replace(/,(\s*[}\]])/g, '$1');
  try { return JSON.parse(out); } catch (e) { throw new Error('bad JSON in ' + file + ': ' + e.message); }
}

const D2RMM = {
  getVersion: () => 1.7,
  readJson: (f) => parseJsonLoose(readText(f), f),
  writeJson: (f, data) => write(f, JSON.stringify(data, null, 2)),
  readTsv: (f) => {
    const text = readText(f);
    eol.set(norm(f).toLowerCase(), text.includes('\r\n') ? '\r\n' : '\n');
    const lines = text.split(/\r?\n/);
    while (lines.length && lines[lines.length - 1] === '') lines.pop();
    const headers = lines[0].split('\t');
    const rows = lines.slice(1).map((l) => {
      const cells = l.split('\t');
      const row = {};
      headers.forEach((h, i) => { row[h] = cells[i] ?? ''; });
      return row;
    });
    return { headers, rows };
  },
  writeTsv: (f, data) => {
    const e = eol.get(norm(f).toLowerCase()) || '\r\n';
    const lines = [data.headers.join('\t'), ...data.rows.map((r) => data.headers.map((h) => r[h] ?? '').join('\t'))];
    write(f, lines.join(e) + e);
  },
  readTxt: (f) => readText(f),
  writeTxt: (f, text) => write(f, text),
  copyFile: (src, dst) => { write(dst, fs.readFileSync(path.join(modDir, norm(src)))); },
  error: (m) => { throw new Error(String(m)); },
};

function defaults(items, into) {
  for (const it of items || []) {
    if (it.id !== undefined && it.defaultValue !== undefined) into[it.id] = it.defaultValue;
    defaults(it.children, into);
  }
  return into;
}
const info = JSON.parse(fs.readFileSync(path.join(modDir, 'mod.json'), 'utf8'));
const config = Object.assign(defaults(info.config, {}), JSON.parse(process.env.D2RMM_CONFIG || '{}'));
fs.mkdirSync(outDir, { recursive: true });
vm.runInNewContext(fs.readFileSync(path.join(modDir, 'mod.js'), 'utf8'), { D2RMM, config, console, Math, JSON, Number, String, Map, Set, Array, Object, Infinity, NaN, isFinite, parseInt, parseFloat }, { filename: 'mod.js' });
console.log('done; config: ' + JSON.stringify(config));

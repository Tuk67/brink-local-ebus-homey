'use strict';

const fs = require('node:fs');
const path = require('node:path');
const zlib = require('node:zlib');

const ROOT = path.resolve(__dirname, '..');

function crc32(buffer) {
  let crc = 0xffffffff;
  for (const byte of buffer) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit += 1) crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function chunk(type, data) {
  const name = Buffer.from(type, 'ascii');
  const out = Buffer.alloc(12 + data.length);
  out.writeUInt32BE(data.length, 0);
  name.copy(out, 4);
  data.copy(out, 8);
  out.writeUInt32BE(crc32(Buffer.concat([name, data])), 8 + data.length);
  return out;
}

function png(width, height) {
  const row = width * 4 + 1;
  const raw = Buffer.alloc(row * height);
  const cx = width / 2;
  const cy = height / 2;
  const radius = Math.min(width, height) * 0.32;
  for (let y = 0; y < height; y += 1) {
    raw[y * row] = 0;
    for (let x = 0; x < width; x += 1) {
      const offset = y * row + 1 + x * 4;
      const distance = Math.hypot(x - cx, y - cy);
      const ring = Math.abs(distance - radius) < Math.max(3, radius * 0.12);
      const arrow = Math.abs(y - cy) < height * 0.06 && Math.abs(x - cx) < width * 0.24;
      const green = ring || arrow;
      raw[offset] = green ? 49 : 242;
      raw[offset + 1] = green ? 92 : 246;
      raw[offset + 2] = green ? 72 : 243;
      raw[offset + 3] = 255;
    }
  }
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width, 0);
  header.writeUInt32BE(height, 4);
  header[8] = 8;
  header[9] = 6;
  return Buffer.concat([
    Buffer.from('89504e470d0a1a0a', 'hex'),
    chunk('IHDR', header),
    chunk('IDAT', zlib.deflateSync(raw, { level: 9 })),
    chunk('IEND', Buffer.alloc(0)),
  ]);
}

for (const [relative, width, height] of [
  ['assets/images/small.png', 250, 175],
  ['assets/images/large.png', 500, 350],
  ['assets/images/xlarge.png', 1000, 700],
  ['drivers/brink400/assets/images/small.png', 75, 75],
  ['drivers/brink400/assets/images/large.png', 500, 500],
]) {
  const target = path.join(ROOT, relative);
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.writeFileSync(target, png(width, height));
}

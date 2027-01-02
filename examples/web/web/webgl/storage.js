// webgl/storage.js — WebGL2 has no storage buffers. Each one is a range of the texels of one
// RGBA32UI texture, which a shader reads as `storage_words` from the buffer's first texel on.

const ROW_SHIFT = 11, ROW = 1 << ROW_SHIFT;   // texels in a row, as in examples/web/glsl/src/gles.rs
const FIRST_ROWS = 64;

/** Free ranges of [0, size), in order. */
export class Ranges {
  constructor(size) { this.free = [[0, size]]; }
  take(count) {
    const i = this.free.findIndex(([, n]) => n >= count);
    if (i < 0) return -1;
    const range = this.free[i], [start] = range;
    range[0] += count; range[1] -= count;
    if (!range[1]) this.free.splice(i, 1);
    return start;
  }
  give(start, count) {
    let lo = 0, hi = this.free.length;
    while (lo < hi) { const mid = (lo + hi) >> 1; if (this.free[mid][0] < start) lo = mid + 1; else hi = mid; }
    const before = this.free[lo - 1], after = this.free[lo];
    const joins = before && before[0] + before[1] === start, meets = after && start + count === after[0];
    if (joins && meets) { before[1] += count + after[1]; this.free.splice(lo, 1); }
    else if (joins) before[1] += count;
    else if (meets) { after[0] = start; after[1] += count; }
    else this.free.splice(lo, 0, [start, count]);
  }
}

/** The rectangles [x, y, width, height, first texel] that cover texels [start, start + count). */
export function rectangles(start, count) {
  const out = [], end = start + count;
  for (let at = start; at < end;) {
    const x = at % ROW, y = Math.floor(at / ROW);
    const width = Math.min(ROW - x, end - at), height = x || width < ROW ? 1 : Math.floor((end - at) / ROW);
    out.push([x, y, width, height, at - start]);
    at += width * height;
  }
  return out;
}

export class StorageTexture {
  constructor(device) {
    Object.assign(this, { device, buffers: new Set() });
    const { gl } = device;
    this.maxRows = gl.getParameter(gl.MAX_TEXTURE_SIZE);
    if (this.maxRows < ROW) throw new Error('its WebGL2 textures are too small');
    // One buffer may take half of the texture, so a second one of its size still fits.
    this.maxBytes = Math.min(1 << 28, this.maxRows * ROW * 8);
    this._allocate(FIRST_ROWS);
  }
  _allocate(rows) {
    const { device } = this, { gl } = device;
    this.rows = rows; this.ranges = new Ranges(rows * ROW);
    if (this.image) device._forgetTexture(this.image);
    this.image = { target: gl.TEXTURE_2D, handle: gl.createTexture(), framebuffers: new Set() };
    device._bindTexture(0, this.image);
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA32UI, ROW, rows);
    for (const filter of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, filter, gl.NEAREST);
  }
  /** Gives `buffer` texels, if it has none. */
  place(buffer) {
    if (buffer.range) return;
    const count = buffer.words.length / 16;
    let start = this.ranges.take(count);
    if (start < 0) { this._grow(count); start = this.ranges.take(count); }
    buffer.range = { start, count };
    this.buffers.add(buffer);
    this.write(buffer, 0, buffer.size);
  }
  // A larger texture holds every buffer again, next to each other.
  _grow(count) {
    const live = [...this.buffers], need = count + live.reduce((sum, b) => sum + b.range.count, 0);
    let rows = this.rows;
    // Without growth only the gaps close, so leave room for the next buffers.
    while (rows * ROW < need * 1.25 && rows < this.maxRows) rows = Math.min(2 * rows, this.maxRows);
    if (rows * ROW < need) throw new RangeError('the world needs more data than a WebGL2 texture holds');
    this._allocate(rows);
    for (const b of live) {
      b.range.start = this.ranges.take(b.range.count);
      this.write(b, 0, b.size);
    }
  }
  write(buffer, offset, size) {
    const { device } = this, { gl } = device, first = offset >> 4, count = Math.ceil((offset + size) / 16) - first;
    const words = new Uint32Array(buffer.words.buffer, first * 16, count * 4);
    device._bindTexture(0, this.image);
    for (const [x, y, width, height, at] of rectangles(buffer.range.start + first, count))
      gl.texSubImage2D(gl.TEXTURE_2D, 0, x, y, width, height, gl.RGBA_INTEGER, gl.UNSIGNED_INT, words, at * 4);
  }
  release(buffer) {
    this.ranges.give(buffer.range.start, buffer.range.count);
    this.buffers.delete(buffer);
    buffer.range = null;
  }
  bind(unit) {
    const { device } = this, { gl } = device;
    device._bindTexture(unit, this.image);
    if (device.samplers[unit]) gl.bindSampler(unit, device.samplers[unit] = null);
  }
}

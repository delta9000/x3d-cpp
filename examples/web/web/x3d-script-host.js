// x3d-script-host.js — run X3D Scripts on the page's JavaScript engine.
//
// An x3d_script_host (adapters/c_api) whose links are Workers: each Script
// gets its own x3d-script-worker.js Worker, and the runtime's X3DRC
// script-host lines travel through a SharedArrayBuffer per link. The runtime
// calls in and waits synchronously, so the main thread spins on the buffer
// until the Worker answers or the call budget runs out; then the Worker is
// terminated and the Script restarts, state lost, at the next timestamp.
//
// Needs a cross-origin isolated page (COOP same-origin + COEP require-corp)
// for SharedArrayBuffer, and the worker served with the CSP described in
// x3d-script-worker.js. Usage:
//   const hosts = await X3DScriptHosts.create(runtime.M);
//   const browser = runtime.createBrowser(); browser.scriptHost = hosts;
import { C, STRUCTS } from './x3d_c.js';

const H_STATE = 0, H_IN = 1, H_OUT = 2;
const STATE_BOOTING = 0, STATE_READY = 1;
const DATA = 64, CHUNK = 65536, BYTES = DATA + 2 * CHUNK;
const MAX_WAIT_MS = 60000; // a negative timeout from the runtime still ends

export class X3DScriptHosts {
  /** Start the spawner; resolves once it can start Workers. */
  static async create(M, options = {}) {
    if (!globalThis.crossOriginIsolated)
      throw new Error('X3D Scripts on the page engine need a cross-origin isolated page (COOP + COEP)');
    const base = options.baseURL || import.meta.url;
    const spawner = new Worker(new URL(options.spawnerURL || 'x3d-script-spawner.js', base));
    await new Promise((resolve, reject) => {
      spawner.onmessage = () => resolve();
      spawner.onerror = (e) => reject(new Error(`script spawner: ${e.message || 'failed to start'}`));
    });
    spawner.onmessage = null;
    return new X3DScriptHosts(M, spawner, {
      workerURL: new URL(options.workerURL || 'x3d-script-worker.js', base).href,
      callBudgetMs: options.callBudgetMs ?? 2000,
      bootMs: options.bootMs ?? 5000,
      pool: options.pool ?? 2,
    });
  }

  constructor(M, spawner, o) {
    this.M = M; this.spawner = spawner; this.o = o;
    this.links = new Map(); // id -> {sab, i32, rest}
    this.idle = [];         // pre-started Workers: {id, sab, i32}
    this.nextId = 1;
    this.stats = { started: 0, killed: 0, refused: 0 };
    const fn = (f, sig) => M.addFunction(f, sig);
    this._fns = [
      fn((user, linkOut) => this._open(linkOut), 'iii'),
      fn((user, link, data, size, ms) => this._write(Number(link), data, size, ms), 'iijiid'),
      fn((user, link, buf, cap, sizeOut, ms) => this._read(Number(link), buf, cap, sizeOut, ms), 'iijiiid'),
      fn((user, link, kill) => this._close(Number(link), kill), 'viji'),
    ];
    const s = STRUCTS.x3d_script_host;
    this.ptr = M._malloc(s.size);
    M.HEAPU8.fill(0, this.ptr, this.ptr + s.size);
    const at = Object.fromEntries(s.fields.map(f => [f.name, f.offset]));
    const u32 = (name, v) => { M.HEAPU32[(this.ptr + at[name]) >> 2] = v; };
    this._budgetAt = this.ptr + at.call_budget_ms;
    u32('struct_size', s.size);
    u32('open', this._fns[0]); u32('write', this._fns[1]); u32('read', this._fns[2]); u32('close', this._fns[3]);
    u32('user', 0);
    u32('call_budget_ms', this.o.callBudgetMs);
    this._refill();
  }

  /** The call budget for sessions created from now on. */
  setCallBudget(ms) { this.o.callBudgetMs = ms; this.M.HEAPU32[this._budgetAt >> 2] = ms; }

  /** End every Worker and release the struct. Sessions using it must be gone. */
  dispose() {
    for (const id of [...this.links.keys()]) this._close(id, 1);
    for (const w of this.idle) this.spawner.postMessage({ op: 'kill', id: w.id });
    this.idle = [];
    this.spawner.terminate();
    for (const f of this._fns) this.M.removeFunction(f);
    this.M._free(this.ptr);
    this.ptr = 0;
  }

  _spawn() {
    const sab = new SharedArrayBuffer(BYTES), i32 = new Int32Array(sab, 0, 16);
    Atomics.store(i32, H_IN, -1); Atomics.store(i32, H_OUT, -1);
    const id = this.nextId++;
    this.spawner.postMessage({ op: 'spawn', id, url: this.o.workerURL, sab });
    this.stats.started++;
    return { id, sab, i32 };
  }
  _refill() { while (this.idle.length < this.o.pool) this.idle.push(this._spawn()); }

  _open(linkOut) {
    const w = this.idle.shift() || this._spawn();
    const deadline = performance.now() + this.o.bootMs;
    let state;
    while ((state = Atomics.load(w.i32, H_STATE)) === STATE_BOOTING && performance.now() < deadline) {}
    if (state !== STATE_READY) {
      if (state !== STATE_BOOTING) {
        this.stats.refused++;
        const n = Atomics.load(w.i32, H_OUT);
        const why = n > 0 && n <= CHUNK ? new TextDecoder().decode(new Uint8Array(w.sab, DATA + CHUNK, n).slice()) : '';
        this.stats.lastRefusal = why;
        console.error(`x3d Script worker refused to start: ${why}`);
      } else {
        console.error(`x3d Script worker did not start within ${this.o.bootMs} ms`);
      }
      this.spawner.postMessage({ op: 'kill', id: w.id });
      return -1;
    }
    this.links.set(w.id, { ...w, rest: null });
    this.M.HEAPU32[linkOut >> 2] = w.id; this.M.HEAPU32[(linkOut >> 2) + 1] = 0;
    queueMicrotask(() => this._refill()); // the spawner starts them when the page yields
    return 0;
  }

  _deadline(ms) { return performance.now() + (ms < 0 ? MAX_WAIT_MS : Math.min(ms, MAX_WAIT_MS)); }

  _write(id, data, size, ms) {
    const l = this.links.get(id);
    if (!l) return C.X3D_SCRIPT_IO_CLOSED;
    const deadline = this._deadline(ms), area = new Uint8Array(l.sab, DATA, CHUNK);
    for (let off = 0; off < size;) {
      while (Atomics.load(l.i32, H_IN) !== -1)
        if (performance.now() > deadline) return off ? C.X3D_SCRIPT_IO_BROKEN : C.X3D_SCRIPT_IO_TIMEOUT;
      const n = Math.min(CHUNK, size - off);
      area.set(this.M.HEAPU8.subarray(data + off, data + off + n));
      Atomics.store(l.i32, H_IN, n);
      Atomics.notify(l.i32, H_IN);
      off += n;
    }
    return C.X3D_SCRIPT_IO_OK;
  }

  _read(id, buf, cap, sizeOut, ms) {
    const l = this.links.get(id);
    if (!l) return C.X3D_SCRIPT_IO_CLOSED;
    if (!l.rest) {
      const deadline = this._deadline(ms);
      let n;
      while ((n = Atomics.load(l.i32, H_OUT)) === -1)
        if (performance.now() > deadline) { this.M.HEAPU32[sizeOut >> 2] = 0; return C.X3D_SCRIPT_IO_TIMEOUT; }
      // The Worker wrote this length: trust nothing outside the data area.
      if (!(n > 0 && n <= CHUNK)) return C.X3D_SCRIPT_IO_BROKEN;
      l.rest = new Uint8Array(l.sab, DATA + CHUNK, n).slice();
      Atomics.store(l.i32, H_OUT, -1);
      Atomics.notify(l.i32, H_OUT);
    }
    const n = Math.min(cap, l.rest.length);
    this.M.HEAPU8.set(l.rest.subarray(0, n), buf);
    l.rest = n < l.rest.length ? l.rest.slice(n) : null;
    this.M.HEAPU32[sizeOut >> 2] = n;
    return C.X3D_SCRIPT_IO_OK;
  }

  _close(id, kill) {
    if (!this.links.has(id)) return;
    this.links.delete(id);
    if (kill) this.stats.killed++;
    this.spawner.postMessage({ op: 'kill', id }); // the Script's state goes with its Worker either way
  }
}

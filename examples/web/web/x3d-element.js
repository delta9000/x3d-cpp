// x3d-element.js — <x3d-viewer src="world.x3d"> : a canvas, the runtime, and a
// small toolbar (viewpoints, navigation mode, view all, reset), drawn with WebGPU. The element's
// `browser` property is the page-script API (x3d.js); it fires `x3d-load`
// after each world loads, `x3d-anchor` before following an Anchor and
// `x3d-loadurl` before following a Script's Browser.loadURL.
import { loadRuntime } from './x3d.js';
import { canvasFont } from './x3d-canvas-font.js';
import { startWebGPUCanvas } from './x3d-webgpu-canvas.js';

let runtimePromise, fontPromise;
const runtime = () => (runtimePromise ||= loadRuntime());
const font = () => (fontPromise ||= canvasFont('system-ui', 500));

const STYLE = `
:host { display: block; position: relative; min-height: 200px; background: #000; color-scheme: dark; }
canvas { width: 100%; height: 100%; display: block; outline: none; }
.bar { position: absolute; left: 8px; right: 8px; bottom: 8px; display: flex; gap: 6px; flex-wrap: wrap;
  align-items: center; font: 13px/1.2 system-ui, sans-serif; pointer-events: none; }
.bar > * { pointer-events: auto; }
select, button { font: inherit; color: #eee; background: rgba(20,22,28,.78); border: 1px solid rgba(255,255,255,.18);
  border-radius: 6px; padding: 6px 8px; min-height: 32px; backdrop-filter: blur(6px); }
button:hover, select:hover { border-color: rgba(255,255,255,.45); }
.msg[hidden] { display: none; }
.msg { position: absolute; inset: 0; display: grid; place-items: center; padding: 1em; text-align: center; color: #ccc; font: 14px system-ui, sans-serif; pointer-events: none; }
:host([toolbar="none"]) .bar { display: none; }
`;

export class X3DViewerElement extends HTMLElement {
  static observedAttributes = ['src'];
  constructor() {
    super();
    const root = this.attachShadow({ mode: 'open' });
    root.innerHTML = `<style>${STYLE}</style><canvas part="canvas" aria-label="3D view"></canvas>
      <div class="msg" part="message">Loading…</div>
      <div class="bar" part="toolbar">
        <select class="vp" aria-label="Viewpoint"></select>
        <select class="mode" aria-label="Navigation mode"></select>
        <button class="all" title="View all (End)">View all</button>
        <button class="reset" title="Return to viewpoint (Home)">Reset</button>
      </div>`;
    this.canvas = root.querySelector('canvas'); this.msg = root.querySelector('.msg');
    this.vpSel = root.querySelector('.vp'); this.modeSel = root.querySelector('.mode');
    root.querySelector('.all').onclick = () => this.browser?.viewAll();
    root.querySelector('.reset').onclick = () => this.browser?.resetView();
    this.vpSel.onchange = () => this.browser?.bindViewpoint(+this.vpSel.value);
    this.modeSel.onchange = () => this.browser?.setNavigationMode(this.modeSel.value || null);
    this.ready = this._init();
  }
  async _init() {
    try {
      const [rt, glyphs] = await Promise.all([runtime(), font()]);
      this.browser = rt.createBrowser();
      this.browser.glyphs = glyphs.metrics;
      // WebGPU is the only renderer: without it the element shows why in place of the world.
      try {
        this.view = await startWebGPUCanvas(this.canvas, this.browser,
          { glyphAtlas: glyphs.atlas, onFrame: () => this._sync(), onLost: why => this._noWebGPU(why) });
      } catch (e) { this._noWebGPU(e.message); }
      this.browser.addEventListener('anchor', ev => this._anchor(ev, 'x3d-anchor'));
      this.browser.addEventListener('loadurl', ev => this._anchor(ev, 'x3d-loadurl'));
      this.browser.addEventListener('error', ev => this._error(ev.detail.error));
      this.browser.addEventListener('load', () => this._populate());
      if (this.getAttribute('src')) await this.load(this.getAttribute('src'));
      return this.browser;
    } catch (e) { this._error(e); throw e; }
  }
  attributeChangedCallback(name, old, value) { if (name === 'src' && old !== null && value && this.browser) this.load(value); }
  /** Load a world by url, or from text with a base url. */
  async load(url) {
    if (!this.gpuProblem) this.msg.textContent = 'Loading…';
    this.msg.hidden = false;
    try { await this.browser.loadURL(url); this.msg.hidden = !this.gpuProblem; }
    catch (e) { this._error(e); throw e; }
  }
  async loadString(text, baseURL) {
    try { await this.browser.loadString(text, baseURL); this.msg.hidden = !this.gpuProblem; } catch (e) { this._error(e); throw e; }
  }
  _error(e) { this.msg.hidden = false; this.msg.textContent = [this.gpuProblem, `Could not load: ${e.message}`].filter(Boolean).join(' '); }
  _noWebGPU(why) { this.gpuProblem = why; this.msg.hidden = false; this.msg.textContent = why; }
  _populate() {
    const vps = this.browser.viewpoints();
    this.vpSel.replaceChildren(...vps.map(v => new Option(v.description || `${v.type} ${v.index + 1}`, v.index)));
    this.vpSel.hidden = vps.length < 2;
    this._modes = null;
    this._sync();
    this.dispatchEvent(new CustomEvent('x3d-load', { detail: { browser: this.browser } }));
  }
  _sync() {
    if (!this.browser.session) return;
    const nav = this.browser.navigation();
    const offered = nav.offered.filter(m => m !== 'NONE').join();
    if (offered !== this._modes) {
      this._modes = offered;
      this.modeSel.replaceChildren(new Option('Scene default', ''), ...nav.offered.filter(m => m !== 'NONE').map(m => new Option(m[0] + m.slice(1).toLowerCase(), m)));
      this.modeSel.hidden = nav.offered.length < 2;
    }
    if (nav.boundViewpoint >= 0 && this.vpSel.value !== String(nav.boundViewpoint)) this.vpSel.value = String(nav.boundViewpoint);
    this.modeSel.title = `Navigation: ${nav.mode}`;
  }
  // Follow a non-fragment Anchor or a Script's Browser.loadURL: X3D worlds
  // load in place, anything else opens a page.
  _anchor(ev, name) {
    const forwarded = new CustomEvent(name, { detail: ev.detail, cancelable: true });
    if (!this.dispatchEvent(forwarded)) return;
    const url = ev.detail.urls.find(u => u && !u.startsWith('#'));
    if (!url) return;
    const abs = new URL(url, ev.detail.baseURL || this.browser.baseURL || document.baseURI).href;
    if (/\.(x3d|x3dv|x3dj|json|wrl)(\?|#|$)/i.test(abs)) this.load(abs);
    else window.open(abs, ev.detail.parameters.find(p => p.startsWith('target='))?.slice(7) || '_blank', 'noopener');
  }
  disconnectedCallback() { /* the view keeps running if the element is re-attached */ }
}
customElements.define('x3d-viewer', X3DViewerElement);

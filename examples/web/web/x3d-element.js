// x3d-element.js — <x3d-viewer src="world.x3d"> : a canvas, the runtime, and a
// small toolbar (viewpoints, navigation mode, view all, reset, controls, full screen), drawn with
// WebGPU, or WebGL2 where the browser has none. The element's `browser` property is the page-script API (x3d.js); it fires `x3d-load`
// after each world loads, `x3d-anchor` before following an Anchor and
// `x3d-loadurl` before following a Script's Browser.loadURL.
import { loadRuntime } from './x3d.js';
import { canvasFont } from './x3d-canvas-font.js';
import { NavigationPickers, bindFullscreen, controlsList, fileName, linkOf, superseded } from './x3d-viewer-ui.js';
import { startWebGPUCanvas } from './x3d-webgpu-canvas.js';

let runtimePromise, fontPromise;
const runtime = () => (runtimePromise ||= loadRuntime());
const font = () => (fontPromise ||= canvasFont('system-ui', 500));

const STYLE = `
:host { display: block; position: relative; min-height: 200px; background: #000; color-scheme: dark; }
[hidden] { display: none !important; }
canvas { width: 100%; height: 100%; display: block; outline: none; }
canvas:focus-visible { outline: 2px solid #6c9cf0; outline-offset: -2px; }
.bar { position: absolute; left: 8px; right: 8px; bottom: 8px; display: flex; gap: 6px; flex-wrap: wrap;
  align-items: center; font: 13px/1.2 system-ui, sans-serif; pointer-events: none; }
.bar > * { pointer-events: auto; }
select, button { font: inherit; color: #eee; background: rgba(20,22,28,.78); border: 1px solid rgba(255,255,255,.18);
  border-radius: 6px; padding: 6px 8px; min-height: 32px; backdrop-filter: blur(6px); cursor: pointer; }
select { max-width: 12em; text-overflow: ellipsis; }
button:hover, select:hover { border-color: rgba(255,255,255,.45); }
button:focus-visible, select:focus-visible { outline: 2px solid #6c9cf0; outline-offset: 1px; }
.icon { min-width: 32px; display: inline-grid; place-items: center; }
@media (pointer: coarse) { select, button { min-height: 40px; } .icon { min-width: 40px; } }
.msg { position: absolute; inset: 0; display: grid; place-items: center; padding: 1em; pointer-events: none;
  color: #e8e9ec; font: 14px/1.45 system-ui, sans-serif; }
.msg p { margin: 0; max-width: 34em; padding: 10px 14px; border-radius: 8px; background: rgba(20,22,28,.88);
  border: 1px solid rgba(255,255,255,.16); overflow-wrap: anywhere; }
.msg.error p { border-color: #e86a5f; }
.msg.busy p::before { content: ""; display: inline-block; width: .8em; height: .8em; margin-right: .6em; vertical-align: -.05em;
  border: 2px solid rgba(255,255,255,.25); border-top-color: #e8e9ec; border-radius: 50%; animation: spin .9s linear infinite; }
@keyframes spin { to { transform: rotate(1turn); } }
@media (prefers-reduced-motion: reduce) { .msg.busy p::before { animation: none; } }
.help { position: absolute; right: 8px; max-width: calc(100% - 16px); max-height: calc(100% - 72px); overflow: auto;
  color: #e8e9ec; background: rgba(20,22,28,.92); border: 1px solid rgba(255,255,255,.18); border-radius: 8px; padding: 10px 14px;
  font: 13px/1.4 system-ui, sans-serif; }
.help dl { display: grid; grid-template-columns: auto 1fr; gap: 4px 14px; margin: 0; }
.help dt { font-weight: 600; } .help dd { margin: 0; color: #c3c8d0; }
:host([toolbar="none"]) :is(.bar, .help) { display: none; }
`;
const FULLSCREEN_ICON = `<svg width="14" height="14" viewBox="0 0 14 14" fill="none" stroke="currentColor" stroke-width="1.6"
  aria-hidden="true"><path d="M1 5V1h4M9 1h4v4M13 9v4H9M5 13H1V9"/></svg>`;

export class X3DViewerElement extends HTMLElement {
  static observedAttributes = ['src'];
  constructor() {
    super();
    const root = this.attachShadow({ mode: 'open' });
    root.innerHTML = `<style>${STYLE}</style><canvas part="canvas" aria-label="3D view"></canvas>
      <div class="msg busy" part="message" role="status"><p>Starting the viewer…</p></div>
      <div class="help" id="help" part="help" hidden></div>
      <div class="bar" part="toolbar" hidden>
        <select class="vp" aria-label="Viewpoint" title="Viewpoint"></select>
        <select class="mode" aria-label="Navigation mode"></select>
        <button class="all" title="View the whole world">View all</button>
        <button class="reset" title="Return to the viewpoint">Reset</button>
        <button class="helpButton icon" title="Controls" aria-label="Controls" aria-expanded="false" aria-controls="help">?</button>
        <button class="full icon" title="Full screen" aria-label="Full screen" aria-pressed="false">${FULLSCREEN_ICON}</button>
      </div>`;
    const $ = s => root.querySelector(s);
    this.canvas = $('canvas'); this.msg = $('.msg'); this.bar = $('.bar');
    this.vpSel = $('.vp'); this.modeSel = $('.mode');
    $('.all').onclick = () => this.browser?.session && this.browser.viewAll();
    $('.reset').onclick = () => this.browser?.session && this.browser.resetView();
    const help = $('.help'), helpButton = $('.helpButton');
    help.append(controlsList(this.getAttribute('scroll') === 'page'));
    const showHelp = on => {
      help.style.bottom = `${this.bar.offsetHeight + 16}px`;   // above the toolbar, however many rows it wraps to
      help.hidden = !on; helpButton.setAttribute('aria-expanded', String(on));
    };
    helpButton.onclick = () => showHelp(help.hidden);
    root.addEventListener('keydown', ev => { if (ev.key === 'Escape') showHelp(false); });
    this.canvas.addEventListener('pointerdown', () => {
      showHelp(false);
      if (this.browser?.session && this.msg.classList.contains('error')) this._say('');   // the world before the failed load is still running
    });
    bindFullscreen($('.full'), this);
    if (Object.hasOwn(this, 'drawing')) {   // a page set it before this class was there
      const { drawing } = this;
      delete this.drawing; this.drawing = drawing;
    }
    this.ready = this._init();
    this.ready.catch(() => {});   // the message shows it; callers awaiting `ready` still get it
  }
  async _init() {
    try {
      const [rt, glyphs] = await Promise.all([runtime(), font()]);
      const browser = rt.createBrowser();
      browser.glyphs = glyphs.metrics;
      this.pickers = new NavigationPickers(browser, this.vpSel, this.modeSel);
      // Where neither WebGPU nor WebGL2 draws, the element shows why in place of the world.
      try {
        this.view = await startWebGPUCanvas(this.canvas, browser,
          { glyphAtlas: glyphs.atlas, pageScroll: this.getAttribute('scroll') === 'page',
            onFrame: () => this.pickers.sync(), onSkip: () => this.pickers.sync(), onLost: why => this._cannotDraw(why) });
        this.view.drawing = this.drawing;
      } catch (e) { this._cannotDraw(e.message); }
      browser.addEventListener('anchor', ev => this._anchor(ev, 'x3d-anchor'));
      browser.addEventListener('loadurl', ev => this._anchor(ev, 'x3d-loadurl'));
      browser.addEventListener('error', ev => this._error(ev.detail.error));
      browser.addEventListener('load', () => {
        this.bar.hidden = !!this.gpuProblem;
        this.dispatchEvent(new CustomEvent('x3d-load', { detail: { browser } }));
      });
      this.browser = browser;
    } catch (e) { this._error(e, 'The viewer could not start'); throw e; }
    if (this.getAttribute('src')) await this.load(this.getAttribute('src'));
    else this._say('');
    return this.browser;
  }
  attributeChangedCallback(name, old, value) {
    if (name === 'src' && value && value !== old && this.browser) this.load(value).catch(() => {});   // the message shows it
  }
  /** Load a world by url. A load that a newer one replaces resolves without reporting anything. */
  load(url) { return this._load(fileName(url), () => this.browser.loadURL(url)); }
  /** Load a world from text, with a base url for what it references. */
  loadString(text, baseURL) { return this._load('', () => this.browser.loadString(text, baseURL)); }
  /** A PNG Blob of the world as it is now, at the element's size. Rejects when nothing can draw or no world is loaded. */
  async capture() {
    await this.ready.catch(() => {});   // a first world that failed does not stop pictures of the next
    if (!this.gpuProblem && !this.view) await this.ready;   // the viewer itself did not start: say why
    if (this.gpuProblem) throw new Error(this.gpuProblem);
    try { return await this.view.capture(); } catch (e) { throw this.gpuProblem ? new Error(this.gpuProblem) : e; }
  }
  /** False stops the drawing but not the world, which still runs and takes input; capture() still draws. */
  get drawing() { return this._drawing !== false; }
  set drawing(on) { this._drawing = !!on; if (this.view) this.view.drawing = !!on; }
  /** Where a world point shows on the page, as `[clientX, clientY]`; null behind the camera or without a world. */
  screenPoint(point) { return this.view && this.browser?.session ? this.view.screenPoint(point) : null; }
  async _load(name, start) {
    this._say(name ? `Loading ${name}…` : 'Loading…', 'busy');
    try { await start(); } catch (e) {
      if (superseded(e)) return;
      this._error(e);
      throw e;
    }
    // The canvas holds its first frame until the world's images have decoded.
    const { session } = this.browser;
    if (this.view?.waiting) this._say('Loading images…', 'busy');
    const done = () => { if (this.browser.session === session && this.msg.classList.contains('busy')) this._say(''); };
    if (this.view?.waiting) this.view.ready.then(done, done); else done();
  }
  // Show `text` over the view ('' hides it); a problem with the GPU outlives every other message.
  _say(text, state = '') {
    if (this.gpuProblem) { state = 'error'; text = state && text && !text.startsWith('Loading') ? `${this.gpuProblem} ${text}` : this.gpuProblem; }
    this.msg.className = `msg ${state}`;
    this.msg.firstElementChild.textContent = text;
    this.msg.hidden = !text;
  }
  _error(e, what = 'Could not load the world') { this._say(`${what}: ${e.message}`, 'error'); }
  // `gpuProblem` tells a page why there is no picture, so it can show something of its own.
  _cannotDraw(why) { this.gpuProblem = why; this.bar.hidden = true; this._say(''); }
  // Follow a non-fragment Anchor or a Script's Browser.loadURL: X3D worlds
  // load in place, anything else opens a page.
  _anchor(ev, name) {
    if (!this.dispatchEvent(new CustomEvent(name, { detail: ev.detail, cancelable: true }))) return;
    const link = linkOf(ev.detail, this.browser.baseURL);
    if (!link) return;
    if (link.world) this.load(link.url).catch(() => {});
    else window.open(link.url, link.target, 'noopener');
  }
}
customElements.define('x3d-viewer', X3DViewerElement);

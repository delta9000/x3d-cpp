// x3d-viewer-ui.js — what the viewer pages and the <x3d-viewer> element share: the viewpoint and
// navigation pickers, the list of controls, full screen, and where an Anchor or loadURL leads.
import { SupersededError } from './x3d.js';
import { resolveURL } from './webgpu/urls.js';

/** Pointer, touch and keyboard input that WebGPUCanvas handles, as [input, effect]. */
export const CONTROLS = [
  ['Drag', 'Orbit, look or move, by navigation mode'],
  ['Wheel or pinch', 'Zoom'],
  ['Right-drag or two fingers', 'Pan'],
  ['Arrows or W A S D', 'Move'],
  ['Double-click', 'Go to the object, or view all where there is none'],
  ['Home, End', 'First or last viewpoint'],
  ['Page Up, Page Down', 'Previous or next viewpoint'],
  ['Ctrl, Alt or Shift', 'In Explore: zoom, pan, or click to set the centre'],
];
/** A <dl> of CONTROLS. With `pageScroll` the plain wheel belongs to the page. */
export function controlsList(pageScroll = false) {
  const dl = document.createElement('dl');
  for (const [input, effect] of CONTROLS)
    dl.append(Object.assign(document.createElement('dt'), { textContent: pageScroll ? input.replace('Wheel', 'Ctrl and wheel') : input }),
      Object.assign(document.createElement('dd'), { textContent: effect }));
  return dl;
}

const modeLabel = m => m === 'LOOKAT' ? 'Look at' : m[0] + m.slice(1).toLowerCase();

/** Keeps a viewpoint and a navigation <select> in step with a browser. A picker with nothing to
 *  choose is hidden. Call sync() while the world runs. */
export class NavigationPickers {
  constructor(browser, viewpoints, modes) {
    Object.assign(this, { browser, viewpoints, modes, offered: null });
    viewpoints.hidden = modes.hidden = true;
    viewpoints.onchange = () => browser.session && browser.bindViewpoint(+viewpoints.value);
    modes.onchange = () => browser.session && browser.setNavigationMode(modes.value || null);
    browser.addEventListener('load', () => this._load());
    browser.addEventListener('worldunload', () => { viewpoints.hidden = modes.hidden = true; });
  }
  _load() {
    const list = this.browser.viewpoints();
    this.viewpoints.replaceChildren(...list.map(v => new Option(v.description || `${v.type} ${v.index + 1}`, v.index)));
    this.viewpoints.hidden = list.length < 2;
    this.offered = null;
    this.sync();
  }
  sync() {
    if (!this.browser.session) return;
    const nav = this.browser.navigation(), modes = nav.offered.filter(m => m !== 'NONE');
    if (modes.join() !== this.offered) {
      this.offered = modes.join();
      this.modes.replaceChildren(new Option('Scene default', ''), ...modes.map(m => new Option(modeLabel(m), m)));
      this.modes.hidden = modes.length < 2;
    }
    const bound = String(nav.boundViewpoint);
    if (nav.boundViewpoint >= 0 && this.viewpoints.value !== bound) this.viewpoints.value = bound;
    this.modes.title = `Navigation: ${nav.mode === 'NONE' ? 'none' : modeLabel(nav.mode)}`;
  }
}

/** Makes `button` toggle full screen for `element`; hides it where the browser has no full screen. */
export function bindFullscreen(button, element) {
  button.hidden = !document.fullscreenEnabled;
  button.onclick = () => (document.fullscreenElement ? document.exitFullscreen() : element.requestFullscreen()).catch(() => {});
  document.addEventListener('fullscreenchange', () => {
    const on = !!document.fullscreenElement;
    button.setAttribute('aria-pressed', String(on));
    button.title = on ? 'Leave full screen (Esc)' : 'Full screen';
  });
}

/** Where an `anchor` or `loadurl` event leads: {url, world, target}, with `world` true for an X3D
 *  file, or null when it names nothing outside the world. The url is the scene's own text, so only
 *  http and https lead anywhere: a javascript: url opened in this window would run in this page. */
export function linkOf({ urls, parameters, baseURL }, fallbackBase) {
  const name = urls.find(u => u && !u.startsWith('#'));
  if (!name) return null;
  let url;
  try { url = resolveURL(name, baseURL || fallbackBase); } catch { return null; }
  if (url.protocol !== 'https:' && url.protocol !== 'http:') return null;
  return { url: url.href, world: /\.(x3d|x3dv|x3dj|json|wrl)$/i.test(url.pathname),
    target: parameters.find(p => p.startsWith('target='))?.slice(7) || '_blank' };
}

export const plural = (n, noun) => `${n} ${noun}${n === 1 ? '' : 's'}`;

/** The file a url names, for people to read. */
export function fileName(url) {
  const name = new URL(url, document.baseURI).pathname.split('/').pop();
  try { return decodeURIComponent(name); } catch { return name; }
}

/** True for the error of a load that a newer load replaced, which no page should report. */
export const superseded = e => e instanceof SupersededError;

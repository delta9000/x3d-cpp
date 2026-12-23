// x3d-lesson.js — the exercises of a lesson, checked against the running world. A lesson is a
// JSON file: {title, scene, solution, next, exercises: [{task, hint, check, test}]}, with its
// urls relative to it. A check is one of:
//   {def, type}                    the document has a node with that DEF name, of that type (a PROTO name for an instance)
//   {def, field, equals[, tolerance]}  its field holds the value (numbers within tolerance, default 0.01)
//   {def, field, changes: true}    its field takes two different values while the world runs
//   {route: "A.out B.in"}          the document routes A.out to B.in (set_ and _changed ignored)
//   {source: "regex"}              the source text matches, comments left out
//   {all: [...]}, {any: [...]}, {not: check}
// `next`, {title, page}, names the page of the next lesson, offered when every exercise is done.
// `test` lists the input that makes the solution pass (used by the lesson tests, not the page):
//   {pointer: {origin, direction, button}} for the next tick, or {wait: seconds}.

/** The lesson at `url`, with its scene and solution text fetched. */
export async function loadLesson(url) {
  const res = await fetch(url);
  if (!res.ok) throw new Error(`${url}: HTTP ${res.status}`);
  const lesson = await res.json();
  const at = name => new URL(name, new URL(url, globalThis.document?.baseURI ?? url)).href;
  const text = async name => { const r = await fetch(at(name)); if (!r.ok) throw new Error(`${name}: HTTP ${r.status}`); return r.text(); };
  return { ...lesson, url, sceneURL: at(lesson.scene), scene: await text(lesson.scene),
    solution: lesson.solution ? await text(lesson.solution) : null, exercises: lesson.exercises || [] };
}

const bare = f => String(f).replace(/^set_/, '').replace(/_changed$/, '');

function same(a, b, tol) {
  if (Array.isArray(a) || Array.isArray(b)) {
    if (!Array.isArray(a) || !Array.isArray(b) || a.length !== b.length) return false;
    return a.every((x, i) => same(x, b[i], tol));
  }
  if (typeof a === 'number' && typeof b === 'number') return Math.abs(a - b) <= tol;
  return a === b;
}

/** The routes of a document (an X3DEditDocument) and the type of each DEF name in it. */
export function documentFacts(doc) {
  const types = new Map(), seen = new Set();
  const visit = (node, depth) => {
    if (seen.has(node) || depth > 64) return;
    seen.add(node);
    const info = doc.info(node);
    if (info.def) types.set(info.def, info.type);
    for (const f of doc.fields(node))
      if (f.nodes && f.access !== 'inputOnly' && f.access !== 'outputOnly')
        for (const child of doc.children(node, f.name)) visit(child, depth + 1);
  };
  for (const root of doc.children(0, '')) visit(root, 0);
  return { routes: doc.routes(), types };
}

/** Checks a lesson's exercises against one browser. Call `begin` after each load and
 *  `sample` each frame. An exercise that passes stays passed until `reset`. */
export class LessonChecker {
  constructor(browser, exercises) {
    this.browser = browser; this.exercises = exercises;
    this.passed = exercises.map(() => false);
    this.text = ''; this.routes = []; this.types = new Map(); this._seen = new Map();
  }
  /** A new world: its source text and its `documentFacts`. */
  begin(text, facts = {}) {
    this.text = text.replace(/<!--[\s\S]*?-->/g, ''); this.routes = facts.routes || []; this.types = facts.types || new Map();
    this._seen = new Map();
  }
  /** Mark every exercise not done. */
  reset() { this.passed = this.exercises.map(() => false); }
  _node(def) { try { return this.browser.node(def); } catch { return null; } }
  _value(def, field) {
    const n = this._node(def);
    if (!n) return undefined;
    try { return n.get(field); } catch { return undefined; }
  }
  // Fields that `changes` checks watch: record each distinct value seen.
  _watch(check, out) {
    if (!check || typeof check !== 'object') return;
    if (check.changes) out.push(`${check.def}.${check.field}`);
    for (const c of check.all || check.any || []) this._watch(c, out);
    this._watch(check.not, out);
  }
  /** Read the watched fields and re-evaluate. Returns true when a result changed. */
  sample() {
    if (!this.browser.session) return false;
    const keys = [];
    for (const ex of this.exercises) this._watch(ex.check, keys);
    for (const key of keys) {
      const dot = key.lastIndexOf('.'), v = this._value(key.slice(0, dot), key.slice(dot + 1));
      if (v === undefined) continue;
      const seen = this._seen.get(key);
      if (!seen) this._seen.set(key, { first: v, changed: false });
      else if (!seen.changed && !same(seen.first, v, 1e-6)) seen.changed = true;
    }
    let changed = false;
    this.exercises.forEach((ex, i) => {
      if (!this.passed[i] && this.evaluate(ex.check)) { this.passed[i] = true; changed = true; }
    });
    return changed;
  }
  /** Whether one check holds now. */
  evaluate(c) {
    if (!c) return false;
    if (c.all) return c.all.every(x => this.evaluate(x));
    if (c.any) return c.any.some(x => this.evaluate(x));
    if (c.not) return !this.evaluate(c.not);
    if (c.source) return new RegExp(c.source).test(this.text);
    if (c.route) {
      const [from, to] = c.route.trim().split(/\s+/), [fn, ff] = from.split('.'), [tn, tf] = to.split('.');
      return this.routes.some(r => r.fromNode === fn && bare(r.fromField) === bare(ff) && r.toNode === tn && bare(r.toField) === bare(tf));
    }
    if (c.changes) return !!this._seen.get(`${c.def}.${c.field}`)?.changed;
    if (c.field) {
      const v = this._value(c.def, c.field);
      return v !== undefined && same(v, c.equals, c.tolerance ?? 0.01);
    }
    if (c.type) return this.types.get(c.def) === c.type;
    return false;
  }
}

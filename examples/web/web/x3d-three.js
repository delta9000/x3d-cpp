// x3d-three.js — draws an X3DBrowser's render feed with three.js and feeds the
// browser's pointer, touch, wheel and keyboard input to the runtime. The
// runtime owns time, events, viewpoint binding and every navigation mode; this
// file maps the feed onto a retained three.js scene and turns DOM input into
// runtime gestures.
import * as THREE from 'three';
import { C } from './x3d_c.js';
import { MODIFIERS, NAV_KEYS } from './x3d.js';

THREE.ColorManagement.enabled = false;   // X3D colours are used as authored

// X3D §17.2.2.4 attenuation 1 / max(a0 + a1 d + a2 d², 1), zero beyond radius.
// three lights carry only (distance, decay); a negative decay packs a1 and a2.
THREE.ShaderChunk.lights_pars_begin = THREE.ShaderChunk.lights_pars_begin.replace(
  'float getDistanceAttenuation( const in float lightDistance, const in float cutoffDistance, const in float decayExponent ) {',
  `float getDistanceAttenuation( const in float lightDistance, const in float cutoffDistance, const in float decayExponent ) {
	if ( decayExponent < 0.0 ) {
		if ( cutoffDistance > 0.0 && lightDistance > cutoffDistance ) return 0.0;
		float packed = -decayExponent - 1.0;
		float a1 = floor( packed / 4096.0 ), a2 = packed - a1 * 4096.0;
		return 1.0 / max( 1.0 + a1 * 0.001 * lightDistance + a2 * 0.001 * lightDistance * lightDistance, 1.0 );
	}`);
const packAttenuation = a => -(1 + Math.min(4095, Math.round(a[1] * 1000)) * 4096 + Math.min(4095, Math.round(a[2] * 1000)));

// X3D action key codes (§21 Table 21.2).
const ACTION_KEYS = { F1: 1, F2: 2, F3: 3, F4: 4, F5: 5, F6: 6, F7: 7, F8: 8, F9: 9, F10: 10, F11: 11, F12: 12,
  Home: 13, End: 14, PageUp: 15, PageDown: 16, ArrowUp: 17, ArrowDown: 18, ArrowLeft: 19, ArrowRight: 20 };
const NAV_KEY_OF = { ArrowUp: NAV_KEYS.FORWARD, KeyW: NAV_KEYS.FORWARD, ArrowDown: NAV_KEYS.BACK, KeyS: NAV_KEYS.BACK,
  ArrowLeft: NAV_KEYS.LEFT, KeyA: NAV_KEYS.LEFT, ArrowRight: NAV_KEYS.RIGHT, KeyD: NAV_KEYS.RIGHT };

export class X3DThreeView {
  /**
   * @param {HTMLCanvasElement} canvas
   * @param {import('./x3d.js').X3DBrowser} browser
   */
  constructor(canvas, browser, options = {}) {
    this.canvas = canvas; this.browser = browser; this.options = options;
    this.renderer = new THREE.WebGLRenderer({ canvas, antialias: true, preserveDrawingBuffer: !!options.preserveDrawingBuffer });
    this.renderer.outputColorSpace = THREE.LinearSRGBColorSpace;
    this.renderer.setPixelRatio(Math.min(2, devicePixelRatio || 1));
    this.scene = new THREE.Scene();
    this.camera = new THREE.PerspectiveCamera(45, 1, 0.1, 1000);
    this.orthoCamera = new THREE.OrthographicCamera(-1, 1, 1, -1, 0.1, 1000);
    for (const c of [this.camera, this.orthoCamera]) { c.matrixAutoUpdate = false; this.scene.add(c); }
    this.active = this.camera;
    this.ambient = new THREE.AmbientLight(0xffffff, 0); this.scene.add(this.ambient);
    this.headlight = new THREE.DirectionalLight(0xffffff, Math.PI);
    this.headlight.position.set(0, 0, 0); this.headlight.target.position.set(0, 0, -1);
    this.camera.add(this.headlight, this.headlight.target);
    this.lightObjs = []; this.items = new Map(); this.geoms = new Map(); this.textures = new Map();
    this.bounds = new THREE.Sphere(new THREE.Vector3(), 1); this.boundsDirty = true;
    this.camDesc = null; this.nav = null;
    this._makeBackground();
    this._bindInput();
    new ResizeObserver(() => this.resize()).observe(canvas);
    browser.addEventListener('load', () => this._onLoad());
    browser.addEventListener('unload', () => this.clear());
    if (browser.session) this._onLoad(true);
    this._t0 = performance.now(); this._raf = requestAnimationFrame(t => this._frame(t));
  }

  // ---- frame ----
  _onLoad(adopt = false) {
    // Adopting a running session (another view drew it before) keeps its clock going.
    const t = adopt ? this.browser.time || 0 : 0;
    this.clear(); this._t0 = performance.now() - t * 1000; this._time = t;
    if (!adopt) this.browser.tick(0);
    this._apply(this.browser.delta(true), true);
    this.nav = this.browser.navigation();
  }
  _frame() {
    this._raf = requestAnimationFrame(t => this._frame(t));
    const br = this.browser;
    if (!br.session) return;
    const now = (performance.now() - this._t0) / 1000;
    if (this._wheel) { br.zoom(this._wheel); this._wheel = 0; }
    br.tick(Math.max(now, br.time));
    this._apply(br.delta(false), false);
    this.nav = br.navigation();
    this._updateClip();
    this.renderer.render(this.scene, this.active);
    this.options.onFrame?.(this);
  }
  _apply(d, full) {
    for (const id of d.removed) this._remove(id);
    for (const id of d.added) { this._remove(id); this._add(id); }
    for (const id of d.geometry) if (this.items.has(id)) { this._remove(id); this._add(id); }
    for (const id of d.skin) if (this.items.has(id)) { this._remove(id); this._add(id, true); }
    for (const id of d.transform) { const it = this.items.get(id); if (it) this._setTransform(id, it.obj); }
    for (const id of d.material) { const it = this.items.get(id); if (it) this._applyMaterial(id, it.obj); }
    if (d.added.length || d.removed.length || d.geometry.length || d.transform.length) this.boundsDirty = true;
    if (d.camera || full) this._updateCamera();
    if (d.lights || full) this._updateLights();
    if (d.background || d.fog || full) this._updateEnvironment();
  }
  clear() { for (const id of [...this.items.keys()]) this._remove(id); }

  // ---- placements ----
  _geometry(id, deformed) {
    const key = deformed ? `skin:${id}:${performance.now()}` : this.browser.itemMeshKey(id);
    let g = this.geoms.get(key);
    if (!g) {
      const m = this.browser.itemMesh(id, deformed), geo = new THREE.BufferGeometry();
      // A particle item carries an empty mesh; its state is x3d_session_item_particles.
      if (!m.positions) m.positions = new Float32Array(0);
      geo.setAttribute('position', new THREE.BufferAttribute(m.positions, 3));
      if (m.normals) geo.setAttribute('normal', new THREE.BufferAttribute(m.normals, 3));
      if (m.texcoords) geo.setAttribute('uv', new THREE.BufferAttribute(m.texcoords, 2));
      if (m.colors) geo.setAttribute('color', new THREE.BufferAttribute(m.colors, 4));
      if (m.indices) geo.setIndex(new THREE.BufferAttribute(m.indices, 1));
      if (!m.normals && m.topology === C.X3D_TRIANGLES) geo.computeVertexNormals();
      geo.computeBoundingSphere();
      g = { geo, mesh: m, refs: 0 }; this.geoms.set(key, g);
    }
    g.refs++;
    return [key, g];
  }
  _release(key) { const g = this.geoms.get(key); if (g && --g.refs <= 0) { g.geo.dispose(); this.geoms.delete(key); } }
  _add(id, deformed = false) {
    const [key, g] = this._geometry(id, deformed), hasColor = !!g.mesh.colors;
    let obj;
    if (g.mesh.topology === C.X3D_POINTS) obj = new THREE.Points(g.geo, new THREE.PointsMaterial({ size: 2, sizeAttenuation: false, vertexColors: hasColor }));
    else if (g.mesh.topology === C.X3D_LINES) obj = new THREE.LineSegments(g.geo, new THREE.LineBasicMaterial({ vertexColors: hasColor }));
    else obj = new THREE.Mesh(g.geo, new THREE.MeshPhongMaterial({ vertexColors: hasColor }));
    obj.matrixAutoUpdate = false;
    obj.userData.solid = g.mesh.solid; obj.userData.ccw = g.mesh.ccw; obj.userData.colorAlpha = g.mesh.colorAlpha;
    this._setTransform(id, obj); this._applyMaterial(id, obj);
    this.scene.add(obj); this.items.set(id, { obj, key });
  }
  _remove(id) {
    const it = this.items.get(id); if (!it) return;
    this.scene.remove(it.obj); it.obj.material.dispose(); this._release(it.key); this.items.delete(id);
  }
  _setTransform(id, obj) { obj.matrix.fromArray(this.browser.itemTransform(id, this._m16 ||= new Float32Array(16))); obj.matrixWorldNeedsUpdate = true; }
  _applyMaterial(id, obj) {
    const m = this.browser.itemMaterial(id), mat = obj.material, hasColor = !!obj.geometry.getAttribute('color');
    const unlit = m.model === C.X3D_MATERIAL_UNLIT;
    if (unlit && obj.isMesh && !mat.isMeshBasicMaterial) {
      obj.material.dispose(); obj.material = new THREE.MeshBasicMaterial({ vertexColors: hasColor });
      return this._applyMaterial(id, obj);
    }
    const material = obj.material;
    const base = m.model === C.X3D_MATERIAL_PHYSICAL ? m.baseColor : m.diffuse;
    if (obj.isPoints || obj.isLineSegments || unlit) {
      // Unlit: emissive colour, or per-vertex colour.
      material.color.setRGB(...(hasColor ? [1, 1, 1] : m.emissive));
      if (!hasColor && !unlit && m.emissive.every(v => v === 0)) material.color.setRGB(1, 1, 1);
    } else {
      material.color.setRGB(...(hasColor ? [1, 1, 1] : base));
      material.emissive.setRGB(...m.emissive);
      material.specular.setRGB(...(m.model === C.X3D_MATERIAL_PHYSICAL ? [0.04, 0.04, 0.04] : m.specular));
      material.shininess = m.model === C.X3D_MATERIAL_PHYSICAL ? Math.max(1, (1 - m.roughness) * 128) : Math.max(1, m.shininess * 128);
    }
    if (obj.isMesh) material.side = !obj.userData.solid || m.doubleSided ? THREE.DoubleSide : obj.userData.ccw ? THREE.FrontSide : THREE.BackSide;
    const tex = m.textures.find(t => t.slot === C.X3D_TEXTURE_BASE_COLOR || t.slot === C.X3D_TEXTURE_DIFFUSE);
    const map = tex ? this._texture(tex) : null;
    if (material.map !== map) { material.map = map; material.needsUpdate = true; }
    material.opacity = 1 - m.transparency;
    // MaterialDesc::blended(): AUTO also blends RGBA vertex colours and a colour texture with alpha.
    const unlitSlot = t => unlit && t.slot === C.X3D_TEXTURE_EMISSIVE;
    const texAlpha = m.textures.some(t => (t.slot === C.X3D_TEXTURE_BASE_COLOR || t.slot === C.X3D_TEXTURE_DIFFUSE || unlitSlot(t)) && this._textureAlpha(t));
    material.transparent = m.alphaMode === C.X3D_ALPHA_BLEND ||
      (m.alphaMode === C.X3D_ALPHA_AUTO && (material.opacity < 1 || (hasColor && obj.userData.colorAlpha) || texAlpha));
    material.alphaTest = m.alphaMode === C.X3D_ALPHA_MASK ? m.alphaCutoff : 0;
    material.depthWrite = !material.transparent;
  }
  // §18.2.2: an image carries alpha when it has 2 or 4 components; a page-decoded image, whose channel
  // count the browser does not report, when any pixel alpha is below 255 (known once it has loaded).
  _textureAlpha(t) {
    if (t.rgba) {
      if (t.components >= 1 && t.components <= 4) return t.components === 2 || t.components === 4;
      for (let i = 3; i < t.rgba.length; i += 4) if (t.rgba[i] !== 255) return true;
      return false;
    }
    if (!t.urls.length || t.source !== C.X3D_TEXTURE_URL) return false;
    return !!this.textures.get(new URL(t.urls[0], t.baseURL || this.browser.baseURL || document.baseURI).href)?.userData.alpha;
  }
  _imageAlpha(tex) {
    const img = tex.image; if (!img || !img.width) return;
    const c = document.createElement('canvas'); c.width = img.width; c.height = img.height;
    const g = c.getContext('2d', { willReadFrequently: true }); g.drawImage(img, 0, 0);
    const px = g.getImageData(0, 0, c.width, c.height).data;
    for (let i = 3; i < px.length; i += 4) if (px[i] !== 255) { tex.userData.alpha = true; break; }
    if (tex.userData.alpha) for (const id of this.items.keys()) this._applyMaterial(id, this.items.get(id).obj);
  }
  // ImageTexture and MovieTexture urls load in the page; PixelTexture arrives as RGBA.
  _texture(t) {
    if (t.rgba) {
      const key = `px:${t.width}x${t.height}:${t.rgba.length}:${t.rgba[0]}${t.rgba[t.rgba.length >> 1]}`;
      if (!this.textures.has(key)) {
        const dt = new THREE.DataTexture(t.rgba, t.width, t.height, THREE.RGBAFormat);
        dt.needsUpdate = true; this.textures.set(key, dt);
      }
      return this._wrap(this.textures.get(key), t);
    }
    if (!t.urls.length || t.source !== C.X3D_TEXTURE_URL) return null;
    const url = new URL(t.urls[0], t.baseURL || this.browser.baseURL || document.baseURI).href;
    if (!this.textures.has(url)) {
      const tex = new THREE.TextureLoader().load(url, () => { tex.needsUpdate = true; this._imageAlpha(tex); },
        undefined, () => this._fallbackTexture(t, tex, 1));
      tex.flipY = true; this.textures.set(url, tex);
    }
    return this._wrap(this.textures.get(url), t);
  }
  _fallbackTexture(t, tex, i) {
    if (i >= t.urls.length) return;
    const url = new URL(t.urls[i], t.baseURL || this.browser.baseURL || document.baseURI).href;
    new THREE.ImageLoader().load(url, img => { tex.image = img; tex.needsUpdate = true; this._imageAlpha(tex); }, undefined, () => this._fallbackTexture(t, tex, i + 1));
  }
  _wrap(tex, t) {
    tex.wrapS = t.repeatS ? THREE.RepeatWrapping : THREE.ClampToEdgeWrapping;
    tex.wrapT = t.repeatT ? THREE.RepeatWrapping : THREE.ClampToEdgeWrapping;
    return tex;
  }

  // ---- camera, lights, environment ----
  _updateCamera() {
    const c = this.browser.camera();
    this.camDesc = c;
    const cam = c.ortho ? this.orthoCamera : this.camera;
    if (cam !== this.active) { this.active = cam; }
    cam.matrix.fromArray(c.view).invert(); cam.updateMatrixWorld(true);
    if (cam === this.orthoCamera) this.camera.matrix.copy(cam.matrix), this.camera.updateMatrixWorld(true); // headlight follows
    this.resize();
  }
  _updateClip() {
    // X3D near/far (§23.3.1): authored distances, else NavigationInfo guidance
    // (near = avatarSize[0] / 2, far = visibilityLimit), else the scene's extent.
    const nav = this.nav; if (!nav || !this.camDesc) return;
    if (this.boundsDirty) this._computeBounds();
    let near = nav.nearDistance > 0 ? nav.nearDistance : (nav.avatarSize[0] > 0 ? nav.avatarSize[0] / 2 : 0.125);
    let far = nav.farDistance > 0 ? nav.farDistance : nav.visibilityLimit > 0 ? nav.visibilityLimit : 0;
    if (!(far > 0)) {
      const eye = new THREE.Vector3().setFromMatrixPosition(this.active.matrixWorld);
      far = Math.max(eye.distanceTo(this.bounds.center) + this.bounds.radius * 1.05, near * 100);
    }
    if (far <= near) near = far * 0.5;
    // Keep depth precision usable for huge worlds seen from close up.
    near = Math.max(near, far / 1e6);
    for (const cam of [this.camera, this.orthoCamera])
      if (cam.near !== near || cam.far !== far) { cam.near = near; cam.far = far; cam.updateProjectionMatrix(); }
  }
  _computeBounds() {
    const box = new THREE.Box3(), s = new THREE.Sphere();
    for (const { obj } of this.items.values()) {
      if (!obj.geometry.boundingSphere) continue;
      s.copy(obj.geometry.boundingSphere).applyMatrix4(obj.matrix);
      box.expandByPoint(s.center.clone().addScalar(s.radius)); box.expandByPoint(s.center.clone().subScalar(s.radius));
    }
    if (!box.isEmpty()) box.getBoundingSphere(this.bounds);
    this.boundsDirty = false;
  }
  resize() {
    const w = this.canvas.clientWidth || 1, h = this.canvas.clientHeight || 1;
    this.renderer.setSize(w, h, false);
    const aspect = w / h, c = this.camDesc;
    // X3D fieldOfView spans the smaller viewport side.
    const fov = c && c.field_of_view > 0 ? c.field_of_view : Math.PI / 4;
    this.camera.fov = THREE.MathUtils.radToDeg(2 * Math.atan(Math.tan(fov / 2) / Math.min(1, aspect)));
    this.camera.aspect = aspect; this.camera.updateProjectionMatrix();
    if (c && c.ortho) {
      let [l, b, r, t] = c.ortho_extent;
      const cx = (l + r) / 2, cy = (b + t) / 2; let hw = (r - l) / 2, hh = (t - b) / 2;
      if (aspect > hw / hh) hw = hh * aspect; else hh = hw / aspect;
      Object.assign(this.orthoCamera, { left: cx - hw, right: cx + hw, top: cy + hh, bottom: cy - hh });
      this.orthoCamera.updateProjectionMatrix();
    }
  }
  _updateLights() {
    for (const o of this.lightObjs) { this.scene.remove(o); if (o.target) this.scene.remove(o.target); o.dispose?.(); }
    this.lightObjs = [];
    const amb = new THREE.Color(0, 0, 0);
    for (const l of this.browser.lights()) {
      const col = new THREE.Color(...l.color), I = l.intensity;
      amb.add(col.clone().multiplyScalar(l.ambient_intensity));
      let L;
      if (l.type === C.X3D_LIGHT_DIRECTIONAL) {
        L = new THREE.DirectionalLight(col, I * Math.PI);
        L.position.set(-l.direction[0], -l.direction[1], -l.direction[2]); L.target.position.set(0, 0, 0);
      } else {
        const decay = packAttenuation(l.attenuation);
        L = l.type === C.X3D_LIGHT_POINT ? new THREE.PointLight(col, I * Math.PI, l.radius, decay)
          : new THREE.SpotLight(col, I * Math.PI, l.radius, l.cut_off_angle, 1 - Math.min(1, l.beam_width / Math.max(l.cut_off_angle, 1e-4)), decay);
        L.position.set(...l.location);
        if (L.target) L.target.position.set(l.location[0] + l.direction[0], l.location[1] + l.direction[1], l.location[2] + l.direction[2]);
      }
      if (L.target) this.scene.add(L.target);
      this.scene.add(L); this.lightObjs.push(L);
    }
    this.ambient.color.copy(amb); this.ambient.intensity = Math.PI * 0.2;
  }
  _makeBackground() {
    const u = this.bg = { nSky: { value: 1 }, nGround: { value: 0 },
      sky: { value: Array.from({ length: 8 }, () => new THREE.Vector3()) }, skyA: { value: new Array(8).fill(0) },
      ground: { value: Array.from({ length: 8 }, () => new THREE.Vector3()) }, groundA: { value: new Array(8).fill(0) } };
    const mat = new THREE.ShaderMaterial({ uniforms: u, side: THREE.BackSide, depthWrite: false, depthTest: false,
      // The sky is at infinity: turn it with the camera but never move it, and
      // put it just inside the far plane so no triangle is clipped there.
      vertexShader: 'varying vec3 vDir; void main(){ vDir = position; vec4 p = projectionMatrix * vec4(mat3(viewMatrix) * position, 1.0); gl_Position = vec4(p.xy, p.w * 0.99999, p.w); }',
      fragmentShader: `uniform int nSky, nGround; uniform vec3 sky[8], ground[8]; uniform float skyA[8], groundA[8]; varying vec3 vDir;
        vec3 ramp(vec3 c[8], float a[8], int n, float t){ vec3 col = c[0]; for (int i = 0; i < 7; i++) { if (i + 1 >= n) break;
          float a0 = i == 0 ? 0.0 : a[i-1], a1 = a[i]; if (t >= a0) col = t >= a1 ? c[i+1] : mix(c[i], c[i+1], (t - a0) / max(a1 - a0, 1e-5)); }
          return col; }
        void main(){ vec3 d = normalize(vDir); float fromTop = acos(clamp(d.y,-1.0,1.0)); float fromBottom = 3.14159265 - fromTop;
          vec3 col = ramp(sky, skyA, nSky, fromTop);
          if (nGround > 0) { float last = nGround > 1 ? groundA[nGround-2] : 0.0; if (fromBottom <= last || nGround == 1 && fromBottom < 1.5708) col = ramp(ground, groundA, nGround, fromBottom); }
          gl_FragColor = vec4(col, 1.0); }` });
    const mesh = new THREE.Mesh(new THREE.SphereGeometry(1, 48, 24), mat);
    mesh.frustumCulled = false; mesh.renderOrder = -1;
    this.scene.add(mesh);
  }
  _updateEnvironment() {
    const e = this.browser.environment(), u = this.bg;
    const ns = e.skyColor.length / 3, ng = e.groundColor.length / 3;
    u.nSky.value = Math.min(8, ns || 1); u.nGround.value = Math.min(8, ng);
    if (!ns) u.sky.value[0].set(0, 0, 0);
    for (let i = 0; i < Math.min(8, ns); i++) u.sky.value[i].set(e.skyColor[3 * i], e.skyColor[3 * i + 1], e.skyColor[3 * i + 2]);
    for (let i = 0; i < Math.min(8, e.skyAngle.length); i++) u.skyA.value[i] = e.skyAngle[i];
    for (let i = 0; i < Math.min(8, ng); i++) u.ground.value[i].set(e.groundColor[3 * i], e.groundColor[3 * i + 1], e.groundColor[3 * i + 2]);
    for (let i = 0; i < Math.min(8, e.groundAngle.length); i++) u.groundA.value[i] = e.groundAngle[i];
    this.headlight.visible = e.headlight;
    this.scene.fog = e.fogVisibilityRange > 0
      ? (e.fogType === C.X3D_FOG_EXPONENTIAL ? new THREE.FogExp2(new THREE.Color(...e.fogColor), 2.3 / e.fogVisibilityRange)
                                              : new THREE.Fog(new THREE.Color(...e.fogColor), 0, e.fogVisibilityRange))
      : null;
  }

  // ---- input: every gesture goes to the runtime's navigation ----
  _bindInput() {
    const cv = this.canvas, br = this.browser;
    cv.style.touchAction = 'none'; if (!cv.hasAttribute('tabindex')) cv.tabIndex = 0;
    this._pointers = new Map(); this._mods = 0; this._wheel = 0;
    const ray = new THREE.Raycaster(), ndc = new THREE.Vector2();
    const norm = ev => { const r = cv.getBoundingClientRect(); return [(ev.clientX - r.left) / r.width, (ev.clientY - r.top) / r.height]; };
    const send = (x, y, button, present = true) => {
      ndc.set(x * 2 - 1, -(y * 2 - 1)); ray.setFromCamera(ndc, this.active);
      const o = ray.ray.origin, d = ray.ray.direction;
      br.setPointer({ x, y: 1 - y, origin: [o.x, o.y, o.z], direction: [d.x, d.y, d.z], button, present, modifiers: this._mods });
    };
    const modsOf = ev => (ev.shiftKey ? MODIFIERS.SHIFT : 0) | (ev.ctrlKey || ev.metaKey ? MODIFIERS.CTRL : 0) | (ev.altKey ? MODIFIERS.ALT : 0);
    const gesture = () => {   // two pointers: centroid and spread
      const ps = [...this._pointers.values()];
      return { cx: (ps[0].x + ps[1].x) / 2, cy: (ps[0].y + ps[1].y) / 2, d: Math.hypot(ps[0].x - ps[1].x, (ps[0].y - ps[1].y) * cv.clientHeight / cv.clientWidth) };
    };
    cv.addEventListener('pointerdown', ev => {
      if (!br.session) return;
      cv.focus({ preventScroll: true }); cv.setPointerCapture(ev.pointerId);
      const [x, y] = norm(ev); this._mods = modsOf(ev);
      this._pointers.set(ev.pointerId, { x, y, button: ev.button });
      if (this._pointers.size === 2) { send(x, y, false); this._g = gesture(); return; }   // pinch/pan starts: release the drag
      if (this._pointers.size > 2) return;
      if (ev.button === 0) send(x, y, true);
    });
    cv.addEventListener('pointermove', ev => {
      if (!br.session) return;
      const [x, y] = norm(ev); this._mods = modsOf(ev);
      const p = this._pointers.get(ev.pointerId);
      if (p) {
        const dx = x - p.x, dy = y - p.y; p.x = x; p.y = y;
        if (this._pointers.size === 2) {
          const g = gesture();
          if (this._g && this._g.d > 0 && g.d > 0) br.zoom(Math.log(g.d / this._g.d) * 2);
          if (this._g) br.pan(g.cx - this._g.cx, -(g.cy - this._g.cy));
          this._g = g; return;
        }
        if (p.button === 1 || p.button === 2) { br.pan(dx, -dy); return; }   // middle/right drag pans
      }
      if (this._pointers.size < 2) send(x, y, !!p && p.button === 0);
      if (!p) this._hover();
    });
    const up = ev => {
      if (!this._pointers.has(ev.pointerId)) return;
      const p = this._pointers.get(ev.pointerId); this._pointers.delete(ev.pointerId);
      const [x, y] = norm(ev);
      if (this._pointers.size === 1) { const [q] = this._pointers.values(); this._g = null; send(q.x, q.y, false); return; }
      if (this._pointers.size === 0 && p.button === 0) send(x, y, false);
    };
    cv.addEventListener('pointerup', up); cv.addEventListener('pointercancel', up);
    cv.addEventListener('pointerleave', ev => { if (!this._pointers.size && br.session) { const [x, y] = norm(ev); send(x, y, false, false); } });
    cv.addEventListener('contextmenu', ev => ev.preventDefault());
    cv.addEventListener('wheel', ev => {
      if (!br.session) return; ev.preventDefault();
      const px = ev.deltaMode === 1 ? ev.deltaY * 16 : ev.deltaMode === 2 ? ev.deltaY * 400 : ev.deltaY;
      this._wheel -= px * (ev.ctrlKey ? 0.01 : 0.0015);   // pinch on trackpads arrives as ctrl+wheel
    }, { passive: false });
    cv.addEventListener('dblclick', () => br.session && br.viewAll());
    const key = (ev, down) => {
      if (!br.session) return;
      this._mods = modsOf(ev);
      if (ev.key === 'Shift') br.modifierKey(1, down); else if (ev.key === 'Control') br.modifierKey(2, down); else if (ev.key === 'Alt') br.modifierKey(3, down);
      const nav = NAV_KEY_OF[ev.code];
      if (nav) { br.navKey(nav, down); ev.preventDefault(); }
      if (ACTION_KEYS[ev.key]) br.actionKey(ACTION_KEYS[ev.key], down);
      else if (ev.key.length === 1) br.keyCharacter(ev.key, down);
      if (down) this._shortcut(ev);
    };
    cv.addEventListener('keydown', ev => key(ev, true));
    cv.addEventListener('keyup', ev => key(ev, false));
    cv.addEventListener('blur', () => { for (const k of Object.values(NAV_KEYS)) br.session && br.navKey(k, false); });
  }
  // Browser shortcuts (Annex G.2-style): PgUp/PgDn cycle viewpoints, Home
  // returns to the bound viewpoint, End frames everything.
  _shortcut(ev) {
    const br = this.browser;
    if (ev.key === 'PageDown' || ev.key === 'PageUp') {
      const vps = br.viewpoints(); if (!vps.length) return;
      const cur = Math.max(0, vps.findIndex(v => v.bound));
      br.bindViewpoint((cur + (ev.key === 'PageDown' ? 1 : vps.length - 1)) % vps.length);
      ev.preventDefault();
    } else if (ev.key === 'Home') { br.resetView(); ev.preventDefault(); }
    else if (ev.key === 'End') { br.viewAll(); ev.preventDefault(); }
  }
  _hover() {
    const t = this.browser.pointerTarget();
    this.canvas.style.cursor = t.sensor || t.anchor ? 'pointer' : '';
    this.canvas.title = t.anchor ? t.description : '';
  }
  dispose() { cancelAnimationFrame(this._raf); this.clear(); this.renderer.dispose(); }
}

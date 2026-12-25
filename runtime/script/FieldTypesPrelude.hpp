#pragma once
// ECMAScript field-type objects (ISO/IEC 19777-1 clause 7) shared by every
// script backend. The source is ES5.1 so it runs on Duktape and QuickJS alike.
//
// A structured SF value stays a plain object with own numeric properties
// (x/y/z, r/g/b, x/y/z/angle); that is what the backends marshal. This prelude
// adds the constructors authors call (`new SFVec3f(1, 2, 3)`) and a prototype
// per type carrying the methods and the numeric index accessors (`v[0]`). The
// backends give values they push into a script the same prototype, so an
// event value received by a handler has the methods too.
//
// MF types are JavaScript arrays: `new MFVec3f(a, b)` returns an Array. Its
// prototype answers for the elements a script never assigned (`v.length = 5`).
//
// Evaluating the source yields an object mapping type name -> prototype; a
// backend keeps it out of the script's reach and uses it when pushing values.
//
// A type is built when the script or the backend first uses it, because most
// scripts touch two or three of the forty: until then its global is an accessor
// and its prototype is not in the returned object. Reading a prototype can so
// run the prelude's code, and fail as any script call can (out of memory, out
// of time); the type is then built at the next use.
//
// An SFMatrix value is a flat row-major array whose prototype has the matrix
// functions. VrmlMatrix, X3DMatrix3 and X3DMatrix4 have the same functions with
// elements at `m[r][c]`, and can be assigned to an SFMatrix field.

#include "DynamicField.hpp"
#include "ProtoNameMaps.hpp"

#include <any>
#include <string>

namespace x3d::runtime {

/// SF type of the elements of an MF type.
inline x3d::core::X3DFieldType mfElementType(x3d::core::X3DFieldType type) {
  std::string single = codec::fieldTypeName(type);
  single[0] = 'S';
  return codec::fieldTypeFromName(single);
}

/// Value of an MF element the script never assigned, such as one a larger
/// `length` added (ISO/IEC 19777-1 §7.6.11 to §7.6.22).
template <typename Element> Element mfElementDefault(x3d::core::X3DFieldType type) {
  return std::any_cast<Element>(fieldTypeDefault(mfElementType(type)));
}

inline constexpr const char *kFieldTypesPrelude = R"JS(
(function (global, Array, Proxy) {
  'use strict';
  // Taken now, so a script that replaces them does not change a later build.
  var defineProperty = Object.defineProperty, create = Object.create;
  var describe = Object.getOwnPropertyDescriptor, isExtensible = Object.isExtensible;
  var setPrototypeOf = Object.setPrototypeOf, slice = Array.prototype.slice;
  var builders = create(null), built = create(null);

  // The constructor of type `name`.
  function type(name) {
    return built[name] || (built[name] = builders[name]());
  }
  // Offer the type as the global `name`: a plain property once it is read or
  // assigned.
  function offer(name, build) {
    builders[name] = build;
    function settle(v) {
      // Not in a global object the script froze.
      var own = describe(global, name);
      if (own && own.configurable)
        defineProperty(global, name, { value: v, enumerable: true, writable: true, configurable: true });
      return v;
    }
    defineProperty(global, name, { get: function () { return settle(type(name)); }, set: settle,
                                   enumerable: true, configurable: true });
  }
  // A missing entry reaches the trap, which fills it in.
  var protos = create(new Proxy({}, {
    get: function (target, name) {
      if (typeof name !== 'string' || !builders[name]) return undefined;
      var proto = type(name).prototype;
      defineProperty(protos, name, { value: proto });
      return proto;
    }
  }));

  function num(v, d) { v = Number(v); return v === v ? v : d; }
  function fmt(obj, keys) {
    var out = [];
    for (var i = 0; i < keys.length; ++i) out.push(String(obj[keys[i]]));
    return out.join(' ');
  }
  // The accessor of `this[key]`, one for all the types that have the key.
  var accessors = create(null);
  function accessor(key) {
    return accessors[key] || (accessors[key] = {
      get: function () { return this[key]; },
      set: function (v) { this[key] = v; },
      enumerable: false, configurable: false
    });
  }
  function define(ctor, keys, methods) {
    var proto = ctor.prototype;
    for (var i = 0; i < keys.length; ++i) defineProperty(proto, '' + i, accessor(keys[i]));
    // The script may already have frozen Object.prototype.toString.
    defineProperty(proto, 'toString', {
      value: function () { return fmt(this, keys); }, writable: true, configurable: true
    });
    for (var m in methods)
      defineProperty(proto, m,
          { value: methods[m], enumerable: false, writable: true,
            configurable: true });
    return ctor;
  }

  // ---- SFVec2/3/4 (f and d share one implementation per arity) ----
  function vecType(keys) {
    var n = keys.length;
    function Vec() {
      for (var i = 0; i < n; ++i) this[keys[i]] = num(arguments[i], 0);
    }
    function make(vals) {
      var v = new Vec();
      for (var i = 0; i < n; ++i) v[keys[i]] = vals[i];
      return v;
    }
    function map(a, f) {
      var out = [];
      for (var i = 0; i < n; ++i) out.push(f(a[keys[i]], i));
      return make(out);
    }
    var methods = {
      add: function (o) { return map(this, function (c, i) { return c + o[keys[i]]; }); },
      subtract: function (o) { return map(this, function (c, i) { return c - o[keys[i]]; }); },
      multiply: function (s) { return map(this, function (c) { return c * s; }); },
      divide: function (s) { return map(this, function (c) { return c / s; }); },
      negate: function () { return map(this, function (c) { return -c; }); },
      dot: function (o) {
        var d = 0;
        for (var i = 0; i < n; ++i) d += this[keys[i]] * o[keys[i]];
        return d;
      },
      length: function () { return Math.sqrt(this.dot(this)); },
      normalize: function () {
        var len = Math.sqrt(this.dot(this));
        return len > 0 ? this.divide(len) : make([0, 0, 0, 0].slice(0, n));
      }
    };
    if (n === 3)
      methods.cross = function (o) {
        return make([this.y * o.z - this.z * o.y,
                     this.z * o.x - this.x * o.z,
                     this.x * o.y - this.y * o.x]);
      };
    return define(Vec, keys, methods);
  }
  offer('SFVec2f', function () { return vecType(['x', 'y']); });
  offer('SFVec2d', function () { return vecType(['x', 'y']); });
  offer('SFVec3f', function () { return vecType(['x', 'y', 'z']); });
  offer('SFVec3d', function () { return vecType(['x', 'y', 'z']); });
  offer('SFVec4f', function () { return vecType(['x', 'y', 'z', 'w']); });
  offer('SFVec4d', function () { return vecType(['x', 'y', 'z', 'w']); });
  offer('SFQuaternion', function () { return vecType(['x', 'y', 'z', 'w']); });

  // ---- SFColor / SFColorRGBA ----
  function hsvToRgb(h, s, v) {
    h = ((num(h, 0) % 360) + 360) % 360;
    var c = v * s, hp = h / 60, x = c * (1 - Math.abs(hp % 2 - 1)), m = v - c;
    var rgb = hp < 1 ? [c, x, 0] : hp < 2 ? [x, c, 0] : hp < 3 ? [0, c, x]
            : hp < 4 ? [0, x, c] : hp < 5 ? [x, 0, c] : [c, 0, x];
    return [rgb[0] + m, rgb[1] + m, rgb[2] + m];
  }
  function rgbToHsv(r, g, b) {
    var max = Math.max(r, g, b), min = Math.min(r, g, b), d = max - min, h = 0;
    if (d > 0) {
      if (max === r) h = ((g - b) / d) % 6;
      else if (max === g) h = (b - r) / d + 2;
      else h = (r - g) / d + 4;
      h *= 60;
      if (h < 0) h += 360;
    }
    return [h, max > 0 ? d / max : 0, max];
  }
  var colorMethods = function () {
    return {
      setHSV: function (h, s, v) {
        var rgb = hsvToRgb(h, num(s, 0), num(v, 0));
        this.r = rgb[0]; this.g = rgb[1]; this.b = rgb[2];
      },
      getHSV: function () { return rgbToHsv(this.r, this.g, this.b); }
    };
  };
  function SFColor(r, g, b) {
    this.r = num(r, 0); this.g = num(g, 0); this.b = num(b, 0);
  }
  offer('SFColor', function () { return define(SFColor, ['r', 'g', 'b'], colorMethods()); });
  function SFColorRGBA(r, g, b, a) {
    this.r = num(r, 0); this.g = num(g, 0); this.b = num(b, 0);
    this.a = num(a, 0);
  }
  offer('SFColorRGBA', function () {
    return define(SFColorRGBA, ['r', 'g', 'b', 'a'], colorMethods());
  });

  // ---- SFRotation ----
  function isVec(v) { return v !== null && typeof v === 'object' && 'x' in v; }
  function quat(r) {
    var len = Math.sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
    if (!(len > 0)) return [0, 0, 0, 1];
    var s = Math.sin(r.angle / 2) / len;
    return [r.x * s, r.y * s, r.z * s, Math.cos(r.angle / 2)];
  }
  function fromQuat(q) {
    var len = Math.sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(len > 0)) return new SFRotation(0, 0, 1, 0);
    var x = q[0] / len, y = q[1] / len, z = q[2] / len, w = q[3] / len;
    var s = Math.sqrt(x * x + y * y + z * z);
    if (s < 1e-12) return new SFRotation(0, 0, 1, 0);
    return new SFRotation(x / s, y / s, z / s, 2 * Math.atan2(s, w));
  }
  // Hamilton product a*b: the rotation b applied first, then a.
  function qmul(a, b) {
    return [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
            a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
            a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
            a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
  }
  function SFRotation(a, b, c, d) {
    var x = 0, y = 0, z = 1, angle = 0;
    if (isVec(a) && isVec(b)) {
      // The rotation that turns direction `a` into direction `b`.
      var from = new global.SFVec3f(a.x, a.y, a.z).normalize();
      var to = new global.SFVec3f(b.x, b.y, b.z).normalize();
      var axis = from.cross(to), cos = Math.max(-1, Math.min(1, from.dot(to)));
      if (axis.length() < 1e-12) {
        // Parallel or opposite: any perpendicular axis serves.
        axis = Math.abs(from.x) < 0.9 ? from.cross(new global.SFVec3f(1, 0, 0))
                                      : from.cross(new global.SFVec3f(0, 1, 0));
      }
      axis = axis.normalize();
      x = axis.x; y = axis.y; z = axis.z; angle = Math.acos(cos);
    } else if (isVec(a)) {
      x = num(a.x, 0); y = num(a.y, 0); z = num(a.z, 1); angle = num(b, 0);
    } else if (arguments.length > 0) {
      x = num(a, 0); y = num(b, 0); z = num(c, 1); angle = num(d, 0);
    }
    this.x = x; this.y = y; this.z = z; this.angle = angle;
  }
  offer('SFRotation', function () { return define(SFRotation, ['x', 'y', 'z', 'angle'], {
    getAxis: function () { return new global.SFVec3f(this.x, this.y, this.z); },
    setAxis: function (v) { this.x = v.x; this.y = v.y; this.z = v.z; },
    inverse: function () {
      return new SFRotation(this.x, this.y, this.z, -this.angle);
    },
    // this.multiply(r): this rotation applied first, then r (the Open
    // Inventor / X_ITE convention the VRML97 binding inherits).
    multiply: function (r) { return fromQuat(qmul(quat(r), quat(this))); },
    multVec: function (v) {
      var q = quat(this), p = [v.x, v.y, v.z, 0];
      var c = [-q[0], -q[1], -q[2], q[3]];
      var out = qmul(qmul(q, p), c);
      return new global.SFVec3f(out[0], out[1], out[2]);
    },
    slerp: function (dest, t) {
      var a = quat(this), b = quat(dest);
      var cos = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
      if (cos < 0) { cos = -cos; b = [-b[0], -b[1], -b[2], -b[3]]; }
      var ka = 1 - t, kb = t;
      if (cos < 0.9995) {
        var om = Math.acos(cos), so = Math.sin(om);
        ka = Math.sin((1 - t) * om) / so; kb = Math.sin(t * om) / so;
      }
      return fromQuat([ka * a[0] + kb * b[0], ka * a[1] + kb * b[1],
                       ka * a[2] + kb * b[2], ka * a[3] + kb * b[3]]);
    }
  }); });

  // ---- SFImage ----
  function SFImage(x, y, comp, array) {
    this.x = num(x, 0); this.y = num(y, 0); this.comp = num(comp, 0);
    this.array = array instanceof Array ? array : [];
  }
  // 19777-1 names the size width and height; x and y are the ISO/IEC 14772 names.
  offer('SFImage', function () {
    defineProperty(SFImage.prototype, 'width', {
      get: function () { return this.x; }, set: function (v) { this.x = v; }, configurable: true });
    defineProperty(SFImage.prototype, 'height', {
      get: function () { return this.y; }, set: function (v) { this.y = v; }, configurable: true });
    return SFImage;
  });

)JS"  // MSVC limits one literal to 16 KB
                                                 R"JS(
  // ---- VrmlMatrix (ISO/IEC 14772-1 C.6.19), X3DMatrix3/4, SFMatrix3/4 ----
  // Row vectors: the translation is the last row, and a.multRight(b) applies a,
  // then b. In an SFMatrix `m[i]` is element i in row-major order. In the others
  // `m[r][c]` is an element, and `m[i]` read as a number is element i, so they
  // can be assigned to an SFMatrix field.
  function hidden(o, key, value) {
    defineProperty(o, key, { value: value, enumerable: false });
  }
  function given(v, d) { return v === null || v === undefined ? d : v; }
  function matrixType(name, n, flat) {
    var axes = n === 4 ? ['x', 'y', 'z'] : ['x', 'y'];
    var Vec = type('SFVec' + (n - 1) + (name[name.length - 1] === 'd' ? 'd' : 'f'));
    type('SFRotation');
    // The elements: the identity, a copy of another matrix, or one number each.
    function elements(args) {
      var from = args.length === 1 && args[0] !== null && typeof args[0] === 'object' ? args[0] : args;
      var out = [];
      for (var i = 0; i < n * n; ++i)
        out.push(args.length ? num(from[i], 0) : i % (n + 1) === 0 ? 1 : 0);
      return out;
    }
    function rowsOf(m) {
      if (m.rows) return m.rows;
      var rows = [];
      for (var r = 0; r < n; ++r) rows.push(slice.call(m, r * n, r * n + n));
      return rows;
    }
    function Matrix() {
      var all = elements(arguments), rows = [];
      if (flat) return setPrototypeOf(all, Matrix.prototype);
      for (var r = 0; r < n; ++r) {
        var row = all.slice(r * n, r * n + n);
        hidden(row, 'valueOf', (function (i) {
          return function () { return rows[0][i]; };
        })(r));
        rows.push(row);
      }
      hidden(this, 'rows', rows);
    }
    function build(f) {
      return fill(new Matrix(), f);
    }
    function fill(m, f) {
      for (var r = 0; r < n; ++r)
        for (var c = 0; c < n; ++c)
          if (flat) m[r * n + c] = f(r, c);
          else m.rows[r][c] = f(r, c);
      return m;
    }
    function product(a, b) {
      a = rowsOf(a);
      b = rowsOf(b);
      return build(function (r, c) {
        var sum = 0;
        for (var k = 0; k < n; ++k) sum += a[r][k] * b[k][c];
        return sum;
      });
    }
    // A point times the matrix `at(r, c)`, divided by the homogeneous result.
    function transform(v, at) {
      var out = [];
      for (var c = 0; c < n; ++c) {
        var sum = at(n - 1, c);
        for (var r = 0; r < n - 1; ++r) sum += v[axes[r]] * at(r, c);
        out.push(sum);
      }
      var w = out[n - 1];
      return new Vec(out[0] / w, out[1] / w, out[2] / w);
    }
    // An X3DMatrix3 rotation turns about z: the z component of the SFVec3f the
    // standard passes, or a plain angle.
    function rotation(r) {
      if (n === 4) return given(r, new SFRotation());
      r = given(r, 0);
      return new SFRotation(0, 0, 1, num(typeof r === 'object' ? r.z : r, 0));
    }
    function turn(r, v, sign) {
      return SFRotation.prototype.multVec.call(
          { x: r.x, y: r.y, z: r.z, angle: sign * r.angle }, v);
    }
    var methods = {
      setTransform: function (translation, rot, scale, scaleOrientation, center) {
        translation = given(translation, new Vec());
        center = given(center, new Vec());
        scale = given(scale, { x: 1, y: 1, z: 1 });
        rot = rotation(rot);
        var so = rotation(scaleOrientation), rows = rowsOf(this), moved = [0, 0, 0];
        for (var r = 0; r < n - 1; ++r) {
          var v = { x: 0, y: 0, z: 0 };
          v[axes[r]] = 1;
          v = turn(so, v, -1);
          for (var i = 0; i < axes.length; ++i) v[axes[i]] *= scale[axes[i]];
          v = turn(rot, turn(so, v, 1), 1);
          for (var c = 0; c < n - 1; ++c) {
            rows[r][c] = v[axes[c]];
            moved[c] += center[axes[r]] * v[axes[c]];
          }
          rows[r][n - 1] = 0;
        }
        for (var k = 0; k < n - 1; ++k)
          rows[n - 1][k] = translation[axes[k]] + center[axes[k]] - moved[k];
        rows[n - 1][n - 1] = 1;
        if (flat) fill(this, function (r, c) { return rows[r][c]; });
      },
      // Orthogonalises the rows in order, which drops shear; a reflection
      // comes out as a negative scale on the last axis.
      getTransform: function (translation, rot, scale) {
        var rows = rowsOf(this), basis = [], size = [], i, k;
        for (i = 0; i < 3; ++i) {
          var v = n === 4 || i < 2 ? [rows[i][0], rows[i][1], n === 4 ? rows[i][2] : 0]
                                   : [0, 0, 1];
          for (k = 0; k < i; ++k) {
            var b = basis[k], d = v[0] * b[0] + v[1] * b[1] + v[2] * b[2];
            v = [v[0] - d * b[0], v[1] - d * b[1], v[2] - d * b[2]];
          }
          var len = Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
          size.push(len);
          basis.push(len > 0 ? [v[0] / len, v[1] / len, v[2] / len] : [0, 0, 0]);
        }
        // An axis scaled to zero has no direction of its own: complete the frame.
        for (i = 0; i < 3; ++i) {
          if (size[i] > 0) continue;
          var p = basis[(i + 1) % 3], q = basis[(i + 2) % 3];
          var e = cross(p, q);
          if (!(dot3(e, e) > 0)) e = perpendicular(dot3(p, p) > 0 ? p : q, i);
          basis[i] = e;
        }
        var last = n - 2;
        if (dot3(cross(basis[0], basis[1]), basis[2]) < 0) {
          size[last] = -size[last];
          basis[last] = [-basis[last][0], -basis[last][1], -basis[last][2]];
        }
        if (translation)
          for (i = 0; i < n - 1; ++i) translation[axes[i]] = rows[n - 1][i];
        if (scale)
          for (i = 0; i < n - 1; ++i) scale[axes[i]] = size[i];
        if (!rot) return;
        if (n === 3) {
          rot.x = 0; rot.y = 0; rot.z = Math.atan2(basis[0][1], basis[0][0]);
          return;
        }
        var turned = fromQuat(quatOfRows(basis));
        rot.x = turned.x; rot.y = turned.y; rot.z = turned.z; rot.angle = turned.angle;
      },
      // Gauss-Jordan with partial pivoting. A singular matrix has no inverse;
      // its result holds NaN.
      inverse: function () {
        var a = [], rows = rowsOf(this), r, c, k;
        for (r = 0; r < n; ++r) {
          a.push(rows[r].slice());
          for (c = 0; c < n; ++c) a[r].push(r === c ? 1 : 0);
        }
        for (k = 0; k < n; ++k) {
          var best = k;
          for (r = k + 1; r < n; ++r)
            if (Math.abs(a[r][k]) > Math.abs(a[best][k])) best = r;
          var pivot = a[best];
          a[best] = a[k];
          a[k] = pivot;
          var by = pivot[k];
          if (by === 0) return build(function () { return NaN; });
          for (c = 0; c < 2 * n; ++c) pivot[c] /= by;
          for (r = 0; r < n; ++r) {
            var f = a[r][k];
            if (r !== k && f !== 0)
              for (c = 0; c < 2 * n; ++c) a[r][c] -= f * pivot[c];
          }
        }
        return build(function (r, c) { return a[r][n + c]; });
      },
      transpose: function () {
        var rows = rowsOf(this);
        return build(function (r, c) { return rows[c][r]; });
      },
      multLeft: function (m) { return product(m, this); },
      multRight: function (m) { return product(this, m); },
      multVecMatrix: function (v) {
        var rows = rowsOf(this);
        return transform(v, function (r, c) { return rows[r][c]; });
      },
      multMatrixVec: function (v) {
        var rows = rowsOf(this);
        return transform(v, function (r, c) { return rows[c][r]; });
      },
      toString: function () {
        return rowsOf(this).map(function (row) { return row.join(' '); }).join(' ');
      }
    };
    if (flat) Matrix.prototype = create(Array.prototype);
    for (var m in methods)
      defineProperty(Matrix.prototype, m,
          { value: methods[m], enumerable: false, writable: true, configurable: true });
    for (var i = 0; !flat && i < n * n; ++i) (function (i) {
      var c = i % n, r = (i - c) / n;
      defineProperty(Matrix.prototype, '' + i, {
        get: function () { return i < n ? this.rows[i] : this.rows[r][c]; },
        set: function (v) { this.rows[r][c] = v; },
        enumerable: false, configurable: false
      });
    })(i);
    return Matrix;
  }
  function dot3(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
  function cross(a, b) {
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0]];
  }
  // A unit vector at right angles to the unit or zero vector `v`: axis `i` or
  // the next one, without its part along `v`.
  function perpendicular(v, i) {
    for (;; i = (i + 1) % 3) {
      var e = [-v[i] * v[0], -v[i] * v[1], -v[i] * v[2]];
      e[i] += 1;
      var len = Math.sqrt(dot3(e, e));
      if (len > 0.5) return [e[0] / len, e[1] / len, e[2] / len];
    }
  }
  // Quaternion of the rotation that takes the axes to the rows of `m`.
  function quatOfRows(m) {
    var t = m[0][0] + m[1][1] + m[2][2], s;
    if (t > 0) {
      s = 2 * Math.sqrt(t + 1);
      return [(m[1][2] - m[2][1]) / s, (m[2][0] - m[0][2]) / s,
              (m[0][1] - m[1][0]) / s, s / 4];
    }
    var i = m[0][0] >= m[1][1] && m[0][0] >= m[2][2] ? 0 : m[1][1] >= m[2][2] ? 1 : 2;
    var j = (i + 1) % 3, k = (i + 2) % 3, q = [0, 0, 0, 0];
    s = 2 * Math.sqrt(1 + m[i][i] - m[j][j] - m[k][k]);
    q[i] = s / 4;
    q[j] = (m[i][j] + m[j][i]) / s;
    q[k] = (m[i][k] + m[k][i]) / s;
    q[3] = (m[j][k] - m[k][j]) / s;
    return q;
  }
  function offerMatrix(name, n, flat) {
    offer(name, function () { return matrixType(name, n, flat); });
  }
  offerMatrix('VrmlMatrix', 4);
  offerMatrix('X3DMatrix4', 4);
  offerMatrix('X3DMatrix3', 3);
  offerMatrix('SFMatrix3f', 3, true);
  offerMatrix('SFMatrix3d', 3, true);
  offerMatrix('SFMatrix4f', 4, true);
  offerMatrix('SFMatrix4d', 4, true);

  // ---- Scalar constructors ----
  // Scalar fields are JavaScript primitives. Older content still wraps them,
  // as in `new MFString(new SFString(text))`. SFBool has no constructor, because
  // a Boolean object is true in a condition whatever it holds.
  global.SFString = function (v) { return new String(v === undefined ? '' : v); };
  var numeric = ['SFDouble', 'SFFloat', 'SFInt32', 'SFTime'];
  for (var k = 0; k < numeric.length; ++k)
    global[numeric[k]] = function (v) { return new Number(num(v, 0)); };

  // ---- SFNode from VRML text (ISO/IEC 14772-1 C.6.6.2) ----
  global.SFNode = function (vrml) {
    var nodes = global.Browser.createVrmlFromString(String(vrml));
    if (nodes.length !== 1)
      throw new TypeError('SFNode: the text must hold one node, not ' + nodes.length);
    return nodes[0];
  };

  // ---- MF types: plain arrays ----
  var mf = ['MFBool', 'MFColor', 'MFColorRGBA', 'MFDouble', 'MFFloat', 'MFImage',
            'MFInt32', 'MFMatrix3d', 'MFMatrix3f', 'MFMatrix4d', 'MFMatrix4f',
            'MFNode', 'MFRotation', 'MFString', 'MFTime', 'MFVec2d', 'MFVec2f',
            'MFVec3d', 'MFVec3f', 'MFVec4d', 'MFVec4f', 'MFQuaternion'];
  // Defaults of the element types (ISO/IEC 19775-1 5.3); 0 where none is given.
  function made(Type, a, b, c, d) { return function () { return new Type(a, b, c, d); }; }
  function identity(Matrix) { return function () { return new Matrix(); }; }
  function unassigned(name, element) {
    switch (name) {
      case 'MFBool': return false;
      case 'MFNode': return null;
      case 'MFString': return '';
      case 'MFTime': return -1;
      case 'MFMatrix3d': case 'MFMatrix3f': case 'MFMatrix4d': case 'MFMatrix4f':
        return identity(type(element));
      case 'MFVec4d': case 'MFVec4f': return made(type(element), 0, 0, 0, 1);
    }
    return builders[element] ? made(type(element)) : 0;
  }
  // An array looks up an element it does not have in its prototype, so only
  // those reach the traps. A structured default is stored in the array, so
  // `v[4].x = 1` changes the element. At or past `length`, such an element
  // joins the array at its first write, so reading does not grow the array.
  function mfPrototype(value) {
    var base = create(Array.prototype);
    var make = typeof value === 'function' ? value : null;
    function past(key, array) {
      return new Proxy(make(), {
        set: function (element, name, v) {
          if (array) array[key] = element;
          array = null;
          element[name] = v;
          return true;
        }
      });
    }
    return new Proxy(base, {
      get: function (target, key, array) {
        if (typeof key !== 'string' || String(key >>> 0) !== key) return target[key];
        if ((key >>> 0) >= array.length) return make ? past(key, array) : undefined;
        if (!make) return value;
        var element = make();
        if (isExtensible(array))
          defineProperty(array, key,
              { value: element, enumerable: true, writable: true, configurable: true });
        return element;
      }
    });
  }
  function offerMF(name) {
    var element = 'S' + name.substring(1);
    offer(name, function () {
      var proto = mfPrototype(unassigned(name, element));
      function MF() { return setPrototypeOf(slice.call(arguments), proto); }
      MF.prototype = proto;
      return MF;
    });
  }
  for (var i = 0; i < mf.length; ++i) offerMF(mf[i]);

  return protos;
})(this, Array, Proxy)
)JS";

} // namespace x3d::runtime

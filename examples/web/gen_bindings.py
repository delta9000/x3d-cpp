#!/usr/bin/env python3
"""Generate the JavaScript binding for the x3d-cpp C API from x3d_c.h.

Reads the public header and writes:
  x3d_c.js         ES module: enum constants, struct layouts (wasm32) with
                   read/write helpers, and typed wrappers for every function.
  x3d_c.exports    the -sEXPORTED_FUNCTIONS list for emcc.
  layout_check.c   _Static_assert(offsetof/sizeof) for every struct field, compiled
                   into the wasm build so a layout drift fails the build.

Usage: gen_bindings.py <x3d_c.h> <outdir>
"""
import re, sys, json, pathlib

hdr = pathlib.Path(sys.argv[1]).read_text()
out = pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
src = re.sub(r'/\*.*?\*/', '', hdr, flags=re.S)
src = re.sub(r'//[^\n]*', '', src)

# ---- scalar types on wasm32: (size, align, kind) ----
SCALARS = {
    'uint8_t': (1, 1, 'u8'), 'int8_t': (1, 1, 'i8'), 'char': (1, 1, 'i8'),
    'uint16_t': (2, 2, 'u16'), 'int16_t': (2, 2, 'i16'),
    'uint32_t': (4, 4, 'u32'), 'int32_t': (4, 4, 'i32'), 'int': (4, 4, 'i32'),
    'float': (4, 4, 'f32'), 'double': (8, 8, 'f64'),
    'size_t': (4, 4, 'u32'), 'uint64_t': (8, 8, 'u64'), 'int64_t': (8, 8, 'i64'),
}
aliases = {}   # typedef uint32_t x3d_status; etc.
for m in re.finditer(r'typedef\s+(\w+)\s+(\w+)\s*;', src):
    aliases[m.group(2)] = m.group(1)
for m in re.finditer(r'typedef\s+enum\s+(\w+)\s+X3D_ENUM_BASE\((\w+)\)', src):
    aliases[m.group(1)] = m.group(2)
func_ptrs = set(m.group(1) for m in re.finditer(r'typedef\s+[\w\s\*]+\(\s*\*\s*(\w+)\s*\)\s*\(', src))
opaque = set(m.group(1) for m in re.finditer(r'typedef\s+struct\s+(\w+)\s+\1\s*;', src))

def base(t):
    while t in aliases: t = aliases[t]
    return t

# ---- enums ----
enums = {}
# Anonymous enums and typedef enum name X3D_ENUM_BASE(type) { ... } name;
for m in re.finditer(r'\benum(?:\s+\w+\s+X3D_ENUM_BASE\(\w+\))?\s*\{([^}]*)\}', src):
    for name, val in re.findall(r'(\w+)\s*=\s*([^,}]+)', m.group(1)):
        enums[name] = int(val.strip().rstrip('u'), 0)

# ---- structs ----
structs = {}
order = []
for m in re.finditer(r'typedef\s+struct\s+(\w+)\s*\{(.*?)\}\s*\1\s*;', src, re.S):
    name, body = m.group(1), m.group(2)
    fields = []
    for decl in body.split(';'):
        decl = ' '.join(decl.split())
        if not decl: continue
        decl = decl.replace('const ', '')
        mm = re.match(r'([\w]+)\s*(.*)', decl)
        ftype, rest = mm.group(1), mm.group(2)
        for part in rest.split(','):
            part = part.strip()
            ptr = part.count('*')
            part = part.replace('*', '').strip()
            arr = re.match(r'(\w+)\s*\[\s*(\d+)\s*\]', part)
            fname, count = (arr.group(1), int(arr.group(2))) if arr else (part, 1)
            fields.append({'name': fname, 'type': ftype, 'ptr': ptr, 'count': count})
    structs[name] = fields
    order.append(name)

def layout_of(t, ptr):
    if ptr or t in func_ptrs or t in opaque: return (4, 4, 'ptr')
    b = base(t)
    if b in SCALARS: return SCALARS[b]
    if b in structs: return (struct_layout(b)['size'], struct_layout(b)['align'], 'struct:' + b)
    raise SystemExit(f'unknown type {t}')

# The view index macro is the one constant hosts pass that is not an enum.
enums['X3D_VIEW_NONE'] = int(re.search(r'#define\s+X3D_VIEW_NONE\s+(\w+?)u\b', hdr).group(1), 0)

layouts = {}
def struct_layout(name):
    if name in layouts: return layouts[name]
    off, align, out_fields = 0, 1, []
    for f in structs[name]:
        size, al, kind = layout_of(f['type'], f['ptr'])
        off = (off + al - 1) // al * al
        out_fields.append({'name': f['name'], 'offset': off, 'kind': kind, 'count': f['count'], 'size': size})
        off += size * f['count']
        align = max(align, al)
    size = (off + align - 1) // align * align
    layouts[name] = {'size': size, 'align': align, 'fields': out_fields}
    return layouts[name]

for n in order: struct_layout(n)

# ---- functions ----
funcs = []
for m in re.finditer(r'X3D_C_API\s+([\w\s\*]+?)\s*\b(x3d_\w+)\s*\(([^)]*)\)\s*;', src, re.S):
    ret, name, params = ' '.join(m.group(1).split()), m.group(2), ' '.join(m.group(3).split())
    plist = []
    if params and params != 'void':
        for p in params.split(','):
            p = p.strip().replace('const ', '')
            arr = re.search(r'\[\s*\d*\s*\]', p)
            p = re.sub(r'\[\s*\d*\s*\]', '', p)
            ptr = p.count('*') + (1 if arr else 0)
            toks = p.replace('*', ' ').split()
            plist.append({'name': toks[-1], 'type': toks[0], 'ptr': ptr})
    rptr = ret.count('*')
    rtype = ret.replace('const', '').replace('*', '').strip()
    funcs.append({'name': name, 'ret': rtype, 'rptr': rptr, 'params': plist})

def sig_char(t, ptr):
    if ptr or t in func_ptrs: return 'p'
    b = base(t)
    k = SCALARS.get(b, (0, 0, '?'))[2]
    return {'f32': 'f', 'f64': 'd', 'u64': 'j', 'i64': 'j'}.get(k, 'i')

# ---- outputs ----
(out / 'x3d_c.exports').write_text(','.join('_' + f['name'] for f in funcs) + ',_malloc,_free\n')

checks = ['#include <stddef.h>', '#include "x3d/x3d_c.h"']
for n in order:
    L = layouts[n]
    checks.append(f'_Static_assert(sizeof({n}) == {L["size"]}, "{n} size");')
    for f in L['fields']:
        checks.append(f'_Static_assert(offsetof({n}, {f["name"]}) == {f["offset"]}, "{n}.{f["name"]}");')
(out / 'layout_check.c').write_text('\n'.join(checks) + '\n')

js = []
js.append('// Generated by gen_bindings.py from x3d_c.h. Do not edit.')
_abi = re.search(r"#define\s+X3D_C_API_VERSION\s+(\d+)", hdr)
js.append(f"export const ABI_VERSION = {int(_abi.group(1)) if _abi else 1};")
js.append('export const C = ' + json.dumps(enums, indent=0).replace('\n', '') + ';')
js.append('export const STRUCTS = ' + json.dumps(layouts, separators=(",", ":")) + ';')
js.append('export const FUNCTIONS = ' + json.dumps({f['name']: (sig_char(f['ret'], f['rptr']) if f['ret'] != 'void' or f['rptr'] else 'v') + ''.join(sig_char(p['type'], p['ptr']) for p in f['params']) for f in funcs}, separators=(",", ":")) + ';')
js.append(r'''
const KIND = {u8: ['HEAPU8', 0], i8: ['HEAP8', 0], u16: ['HEAPU16', 1], i16: ['HEAP16', 1],
  u32: ['HEAPU32', 2], i32: ['HEAP32', 2], ptr: ['HEAPU32', 2], f32: ['HEAPF32', 2], f64: ['HEAPF64', 3]};

/** Bind a loaded Emscripten module: raw calls, struct codecs and memory helpers. */
export function bind(M) {
  const fn = {};
  for (const name of Object.keys(FUNCTIONS)) fn[name] = M['_' + name];
  const heap = k => M[KIND[k][0]];
  function readField(ptr, f) {
    const at = (i) => ptr + f.offset + i * f.size;
    const one = (i) => {
      if (f.kind.startsWith('struct:')) return read(f.kind.slice(7), at(i));
      if (f.kind === 'u64' || f.kind === 'i64') {
        const lo = M.HEAPU32[at(i) >> 2], hi = M.HEAPU32[(at(i) >> 2) + 1];
        return f.kind === 'u64' ? BigInt(hi) << 32n | BigInt(lo) : BigInt.asIntN(64, BigInt(hi) << 32n | BigInt(lo));
      }
      return heap(f.kind)[at(i) >> KIND[f.kind][1]];
    };
    if (f.count === 1) return one(0);
    if (!f.kind.startsWith('struct:') && f.kind !== 'u64' && f.kind !== 'i64') {
      const s = at(0) >> KIND[f.kind][1];
      return Array.from(heap(f.kind).subarray(s, s + f.count));
    }
    return Array.from({length: f.count}, (_, i) => one(i));
  }
  function writeField(ptr, f, v) {
    const put = (i, x) => {
      const a = ptr + f.offset + i * f.size;
      if (f.kind.startsWith('struct:')) return write(f.kind.slice(7), a, x);
      if (f.kind === 'u64' || f.kind === 'i64') {
        const b = BigInt.asUintN(64, BigInt(x));
        M.HEAPU32[a >> 2] = Number(b & 0xffffffffn); M.HEAPU32[(a >> 2) + 1] = Number(b >> 32n); return;
      }
      heap(f.kind)[a >> KIND[f.kind][1]] = typeof x === 'boolean' ? +x : x;
    };
    if (f.count === 1) put(0, v); else for (let i = 0; i < f.count; i++) put(i, v[i] ?? 0);
  }
  /** Read struct `name` at `ptr` into a plain object (arrays copied, pointers as numbers). */
  function read(name, ptr) {
    const o = {};
    for (const f of STRUCTS[name].fields) o[f.name] = readField(ptr, f);
    return o;
  }
  /** Write the given fields of struct `name` at `ptr`; absent fields are left as they are. */
  function write(name, ptr, obj) {
    for (const f of STRUCTS[name].fields) if (obj[f.name] !== undefined) writeField(ptr, f, obj[f.name]);
  }
  /** malloc a zeroed struct, optionally filled from `obj`. Free with M._free. */
  function alloc(name, obj) {
    const size = STRUCTS[name].size, p = M._malloc(size);
    M.HEAPU8.fill(0, p, p + size);
    if (obj) write(name, p, obj);
    return p;
  }
  /** Scratch arena: allocations made inside `f` are freed when it returns. */
  function scoped(f) {
    const owned = [];
    const a = {
      struct: (name, obj) => { const p = alloc(name, obj); owned.push(p); return p; },
      bytes: n => { const p = M._malloc(Math.max(1, n)); owned.push(p); return p; },
      str: s => { const n = M.lengthBytesUTF8(s) + 1, p = M._malloc(n); M.stringToUTF8(s, p, n); owned.push(p); return p; },
      out: () => { const p = M._malloc(8); M.HEAPU32[p >> 2] = 0; M.HEAPU32[(p >> 2) + 1] = 0; owned.push(p); return p; },
    };
    try { return f(a); } finally { for (const p of owned) M._free(p); }
  }
  /** Call `f(...args, out, size)` with a zeroed `name` for the library to fill:
   *  [status, the struct], or [status, null] on failure. */
  const fill = (name, f, ...args) => scoped(a => {
    const p = a.struct(name), status = f(...args, p, STRUCTS[name].size);
    return [status, status === C.X3D_OK ? read(name, p) : null];
  });
  const u32 = p => M.HEAPU32[p >> 2];
  const str = p => p ? M.UTF8ToString(p) : '';
  const xstr = (o) => o.data ? M.UTF8ToString(o.data, o.size) : '';
  return {fn, read, write, alloc, scoped, fill, u32, str, xstr, M};
}
''')
(out / 'x3d_c.js').write_text('\n'.join(js))
print(f'{len(funcs)} functions, {len(order)} structs, {len(enums)} constants')

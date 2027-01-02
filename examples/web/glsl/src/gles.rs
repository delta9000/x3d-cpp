//! A naga module to GLSL ES 3.00 for WebGL2, which has neither storage buffers nor the
//! nested uniform blocks that Slang writes.
//!
//! | In the module | In the GLSL |
//! |---|---|
//! | storage buffer | texels of one `usampler2D`, `storage_words`, from texel `storage_base_G_B` on |
//! | uniform buffer | a block of one `uvec4` array |
//! | 2D texture, depth texture | `sampler2DArray`, layer 0 |
//! | `override NAME` | `const TYPE spec_NAME`, for the page to set before it compiles the text |
//!
//! web/webgl/device.js binds what this writes, by the names naga gives the globals.

use naga::{
    back::glsl, proc::{BoundsCheckPolicies, Layouter}, valid, AddressSpace, Arena, ArraySize, BinaryOperator as Op,
    Block, Expression as E, Function, GlobalVariable, Handle, ImageClass, ImageDimension, Literal, Module, Scalar,
    ScalarKind, ShaderStage, Span, Statement as S, Type, TypeInner, VectorSize,
};
use std::collections::{HashMap, HashSet};

/// Texels in a row of the storage texture, as a shift. web/webgl/device.js has the same.
const ROW_SHIFT: u32 = 11;

type X = Handle<E>;
type Fail = String;

/// Where a buffer's words are.
#[derive(Clone, Copy)]
enum Words {
    /// The flat block, and the texels in it.
    Uniform(Handle<GlobalVariable>),
    /// The private globals that hold the first texel and the byte length.
    Storage { base: Handle<GlobalVariable>, length: Handle<GlobalVariable> },
}

/// A pointer into a buffer: `fixed` + `moving` bytes from its start.
#[derive(Clone, Copy)]
struct Place {
    words: Words,
    ty: Handle<Type>,
    fixed: u32,
    moving: Option<X>,
    /// `moving` is a multiple of this.
    align: u32,
}

struct Shared {
    buffers: HashMap<Handle<GlobalVariable>, (Words, Handle<Type>)>,
    overrides: HashMap<Handle<naga::Override>, Handle<GlobalVariable>>,
    images: HashMap<Handle<Type>, Handle<Type>>,
    store: Handle<GlobalVariable>,
    scalars: HashMap<Scalar, Handle<Type>>,
    vectors: HashMap<(VectorSize, Scalar), Handle<Type>>,
    ivec2: Handle<Type>,
}

impl Shared {
    fn scalar(&self, s: Scalar) -> Result<Handle<Type>, Fail> { self.scalars.get(&s).copied().ok_or(format!("{s:?} in a buffer")) }
    fn vector(&self, n: VectorSize, s: Scalar) -> Result<Handle<Type>, Fail> { self.vectors.get(&(n, s)).copied().ok_or(format!("{s:?} in a buffer")) }
}

/// Whether a texture holds depth, and whether it is 2D without layers.
fn image_kind(module: &Module, ty: Handle<Type>) -> (bool, bool) {
    match module.types[ty].inner {
        TypeInner::Image { dim, arrayed, class } => (matches!(class, ImageClass::Depth { .. }), dim == ImageDimension::D2 && !arrayed),
        _ => (false, false),
    }
}

fn gcd(a: u32, b: u32) -> u32 { if b == 0 { a } else { gcd(b, a % b) } }

/// Rewrites the expressions of one function.
struct Rewrite<'a> {
    module: &'a Module,
    old_module: &'a Module,
    shared: &'a Shared,
    info: &'a valid::FunctionInfo,
    old: &'a Function,
    new: Arena<E>,
    map: HashMap<X, X>,
    places: HashMap<X, Place>,
    literals: HashMap<(bool, u32), X>,
    /// Expressions from here on still need an Emit.
    from: usize,
}

impl Rewrite<'_> {
    fn flush(&mut self, out: &mut Block) {
        let range = self.new.range_from(self.from);
        if self.new.len() > self.from { out.push(S::Emit(range), Span::UNDEFINED); }
        self.from = self.new.len();
    }
    /// An expression that no Emit may cover.
    fn constant(&mut self, e: E, out: &mut Block) -> X {
        self.flush(out);
        let h = self.new.append(e, Span::UNDEFINED);
        self.from = self.new.len();
        h
    }
    fn emit(&mut self, e: E) -> X { self.new.append(e, Span::UNDEFINED) }
    fn uint(&mut self, v: u32, out: &mut Block) -> X {
        if let Some(&h) = self.literals.get(&(false, v)) { return h; }
        let h = self.constant(E::Literal(Literal::U32(v)), out);
        self.literals.insert((false, v), h);
        h
    }
    fn int(&mut self, v: i32, out: &mut Block) -> X {
        if let Some(&h) = self.literals.get(&(true, v as u32)) { return h; }
        let h = self.constant(E::Literal(Literal::I32(v)), out);
        self.literals.insert((true, v as u32), h);
        h
    }
    fn binary(&mut self, op: Op, left: X, right: X) -> X { self.emit(E::Binary { op, left, right }) }
    fn private(&mut self, g: Handle<GlobalVariable>, out: &mut Block) -> X {
        let pointer = self.constant(E::GlobalVariable(g), out);
        self.emit(E::Load { pointer })
    }

    fn inner(&self, ty: Handle<Type>) -> &TypeInner { &self.module.types[ty].inner }

    fn signed(&self, h: X) -> bool {
        self.info[h].ty.inner_with(&self.module.types).scalar_kind() == Some(ScalarKind::Sint)
    }

    /// The place `index` elements or members into `p`.
    fn step(&mut self, mut p: Place, index: Result<u32, X>, out: &mut Block) -> Result<Place, Fail> {
        let (stride, ty) = match *self.inner(p.ty) {
            TypeInner::Struct { ref members, .. } => {
                let m = &members[index.map_err(|_| "a member by a dynamic index")? as usize];
                p.fixed += m.offset;
                p.ty = m.ty;
                return Ok(p);
            }
            TypeInner::Array { base, stride, .. } => (stride, base),
            TypeInner::Vector { scalar, .. } => (4, self.shared.scalar(scalar)?),
            TypeInner::Matrix { rows, scalar, .. } => (if rows == VectorSize::Bi { 8 } else { 16 }, self.shared.vector(rows, scalar)?),
            ref t => return Err(format!("cannot index {t:?} in a buffer")),
        };
        p.ty = ty;
        match index {
            Ok(i) => p.fixed += i * stride,
            Err(i) => {
                let stride_x = self.uint(stride, out);
                let bytes = self.binary(Op::Multiply, i, stride_x);
                p.moving = Some(match p.moving { Some(m) => self.binary(Op::Add, m, bytes), None => bytes });
                p.align = gcd(p.align, stride);
            }
        }
        Ok(p)
    }

    /// Texel `index` of a buffer.
    fn texel(&mut self, words: Words, index: X, out: &mut Block) -> X {
        match words {
            Words::Uniform(block) => {
                let base = self.constant(E::GlobalVariable(block), out);
                let pointer = self.emit(E::Access { base, index });
                self.emit(E::Load { pointer })
            }
            Words::Storage { base, .. } => {
                let base = self.private(base, out);
                let at = self.binary(Op::Add, base, index);
                let (mask, shift, level) = (self.uint((1 << ROW_SHIFT) - 1, out), self.uint(ROW_SHIFT, out), self.int(0, out));
                let image = self.constant(E::GlobalVariable(self.shared.store), out);
                let x = self.binary(Op::And, at, mask);
                let y = self.binary(Op::ShiftRight, at, shift);
                let x = self.emit(E::As { expr: x, target: Scalar::I32 });
                let y = self.emit(E::As { expr: y, target: Scalar::I32 });
                let coordinate = self.emit(E::Compose { ty: self.shared.ivec2, components: vec![x, y] });
                self.emit(E::ImageLoad { image, coordinate, array_index: None, sample: None, level: Some(level) })
            }
        }
    }

    /// The bits of one 32-bit word, reusing texels this load already fetched.
    fn word(&mut self, p: &Place, offset: u32, texels: &mut HashMap<u32, X>, out: &mut Block) -> X {
        let bytes = p.fixed + offset;
        if p.moving.is_none() || p.align.is_multiple_of(16) {
            let t = match texels.get(&(bytes >> 4)) {
                Some(&t) => t,
                None => {
                    let mut index = self.uint(bytes >> 4, out);
                    if let Some(m) = p.moving {
                        let four = self.uint(4, out);
                        let moved = self.binary(Op::ShiftRight, m, four);
                        index = if bytes >> 4 == 0 { moved } else { self.binary(Op::Add, moved, index) };
                    }
                    let t = self.texel(p.words, index, out);
                    texels.insert(bytes >> 4, t);
                    t
                }
            };
            return self.emit(E::AccessIndex { base: t, index: bytes >> 2 & 3 });
        }
        let (add, two, three) = (self.uint(bytes, out), self.uint(2, out), self.uint(3, out));
        let at = self.binary(Op::Add, p.moving.unwrap(), add);
        let word = self.binary(Op::ShiftRight, at, two);
        let index = self.binary(Op::ShiftRight, word, two);
        let t = self.texel(p.words, index, out);
        let index = self.binary(Op::And, word, three);
        self.emit(E::Access { base: t, index })
    }

    /// The value at `p`.
    fn load(&mut self, p: Place, offset: u32, ty: Handle<Type>, texels: &mut HashMap<u32, X>, out: &mut Block) -> Result<X, Fail> {
        let typed = |me: &mut Self, w: X, scalar: Scalar, ty| if scalar.kind == ScalarKind::Uint { w } else { me.emit(E::Bitcast { expr: w, ty }) };
        let module = self.module;
        Ok(match module.types[ty].inner {
            TypeInner::Scalar(s) if s.width == 4 => { let w = self.word(&p, offset, texels, out); typed(self, w, s, ty) }
            TypeInner::Vector { size, scalar } if scalar.width == 4 => {
                let parts: Vec<X> = (0..size as u32).map(|i| self.word(&p, offset + 4 * i, texels, out)).collect();
                let uints = self.shared.vector(size, Scalar::U32)?;
                let v = self.emit(E::Compose { ty: uints, components: parts });
                typed(self, v, scalar, ty)
            }
            TypeInner::Matrix { columns, rows, scalar } => {
                let (stride, column) = (if rows == VectorSize::Bi { 8 } else { 16 }, self.shared.vector(rows, scalar)?);
                let components = (0..columns as u32).map(|i| self.load(p, offset + i * stride, column, texels, out)).collect::<Result<_, _>>()?;
                self.emit(E::Compose { ty, components })
            }
            TypeInner::Array { base, size: ArraySize::Constant(n), stride } => {
                let components = (0..n.get()).map(|i| self.load(p, offset + i * stride, base, texels, out)).collect::<Result<_, _>>()?;
                self.emit(E::Compose { ty, components })
            }
            TypeInner::Struct { ref members, .. } => {
                let components = members.iter().map(|m| self.load(p, offset + m.offset, m.ty, texels, out)).collect::<Result<_, _>>()?;
                self.emit(E::Compose { ty, components })
            }
            ref t => return Err(format!("cannot load {t:?} from a buffer")),
        })
    }

    fn get(&mut self, h: X, out: &mut Block) -> Result<X, Fail> {
        if let Some(&n) = self.map.get(&h) { return Ok(n); }
        let old = self.old;
        let n = match old.expressions[h] {
            E::Override(o) => self.private(self.shared.overrides[&o], out),
            ref e if e.needs_pre_emit() => self.constant(e.clone(), out),
            ref e => return Err(format!("used before its statement: {e:?}")),
        };
        // A branch's copy is not there in the other branch.
        if !matches!(old.expressions[h], E::Override(_)) { self.map.insert(h, n); }
        Ok(n)
    }
    fn opt(&mut self, h: Option<X>, out: &mut Block) -> Result<Option<X>, Fail> { h.map(|h| self.get(h, out)).transpose() }

    fn place(&mut self, h: X) -> Option<Place> {
        if let Some(&p) = self.places.get(&h) { return Some(p); }
        let E::GlobalVariable(g) = self.old.expressions[h] else { return None };
        let &(words, ty) = self.shared.buffers.get(&g)?;
        Some(Place { words, ty, fixed: 0, moving: None, align: 16 })
    }

    fn image(&self, h: X) -> (bool, bool) {
        match self.old.expressions[h] {
            E::GlobalVariable(g) => image_kind(self.old_module, self.old_module.global_variables[g].ty),
            E::FunctionArgument(i) => image_kind(self.old_module, self.old.arguments[i as usize].ty),
            _ => (false, false),
        }
    }

    fn convert(&mut self, h: X, out: &mut Block) -> Result<(), Fail> {
        macro_rules! go { ($e:expr) => { self.get($e, out)? }; }
        macro_rules! may { ($e:expr) => { self.opt($e, out)? }; }
        let old = self.old;
        let e = match old.expressions[h] {
            E::AccessIndex { base, index } => {
                if let Some(p) = self.place(base) { let p = self.step(p, Ok(index), out)?; self.places.insert(h, p); return Ok(()); }
                E::AccessIndex { base: go!(base), index }
            }
            E::Access { base, index } => {
                if let Some(p) = self.place(base) {
                    let signed = self.signed(index);
                    let mut i = go!(index);
                    if signed { i = self.emit(E::As { expr: i, target: Scalar::U32 }); }
                    let p = self.step(p, Err(i), out)?;
                    self.places.insert(h, p);
                    return Ok(());
                }
                E::Access { base: go!(base), index: go!(index) }
            }
            E::Load { pointer } => {
                if let Some(p) = self.place(pointer) {
                    let n = self.load(p, 0, p.ty, &mut HashMap::new(), out)?;
                    self.map.insert(h, n);
                    return Ok(());
                }
                E::Load { pointer: go!(pointer) }
            }
            E::ArrayLength(pointer) => {
                let p = self.place(pointer).ok_or("the length of an array outside a buffer")?;
                let (Words::Storage { length, .. }, TypeInner::Array { stride, .. }) = (p.words, self.inner(p.ty)) else { return Err("the length of a fixed array".into()) };
                let (stride, skip) = (*stride, p.fixed);
                let (bytes, skip, stride) = (self.private(length, out), self.uint(skip, out), self.uint(stride, out));
                let rest = self.binary(Op::Subtract, bytes, skip);
                E::Binary { op: Op::Divide, left: rest, right: stride }
            }
            E::ImageLoad { image, coordinate, array_index, sample, level } => {
                let (depth, flat) = self.image(image);
                let array_index = if flat { Some(self.int(0, out)) } else { may!(array_index) };
                let load = E::ImageLoad { image: go!(image), coordinate: go!(coordinate), array_index, sample: may!(sample), level: may!(level) };
                if depth { let base = self.emit(load); E::AccessIndex { base, index: 0 } } else { load }
            }
            E::ImageSample { image, sampler, gather, coordinate, array_index, offset, level, depth_ref, clamp_to_edge } => {
                use naga::SampleLevel as L;
                let (_, flat) = self.image(image);
                let array_index = if flat { Some(self.int(0, out)) } else { may!(array_index) };
                let level = match level {
                    L::Auto => L::Auto, L::Zero => L::Zero, L::Exact(h) => L::Exact(go!(h)), L::Bias(h) => L::Bias(go!(h)),
                    L::Gradient { x, y } => L::Gradient { x: go!(x), y: go!(y) },
                };
                E::ImageSample { image: go!(image), sampler: go!(sampler), gather, coordinate: go!(coordinate), array_index,
                    offset: may!(offset), level, depth_ref: may!(depth_ref), clamp_to_edge }
            }
            E::ImageQuery { image, query } => E::ImageQuery { image: go!(image), query: match query {
                naga::ImageQuery::Size { level } => naga::ImageQuery::Size { level: may!(level) },
                q => q,
            } },
            E::Compose { ty, ref components } => E::Compose { ty, components: components.iter().map(|&c| self.get(c, out)).collect::<Result<_, _>>()? },
            E::Splat { size, value } => E::Splat { size, value: go!(value) },
            E::Swizzle { size, vector, pattern } => E::Swizzle { size, vector: go!(vector), pattern },
            E::Unary { op, expr } => E::Unary { op, expr: go!(expr) },
            E::Binary { op, left, right } => E::Binary { op, left: go!(left), right: go!(right) },
            E::Select { condition, accept, reject } => E::Select { condition: go!(condition), accept: go!(accept), reject: go!(reject) },
            // GLSL ES has one kind of derivative.
            E::Derivative { axis, expr, .. } => E::Derivative { axis, ctrl: naga::DerivativeControl::None, expr: go!(expr) },
            E::Relational { fun, argument } => E::Relational { fun, argument: go!(argument) },
            E::Math { fun, arg, arg1, arg2, arg3 } => E::Math { fun, arg: go!(arg), arg1: may!(arg1), arg2: may!(arg2), arg3: may!(arg3) },
            E::As { expr, target } => E::As { expr: go!(expr), target },
            E::Bitcast { expr, ty } => E::Bitcast { expr: go!(expr), ty },
            ref e => return Err(format!("not in GLSL ES 3.00: {e:?}")),
        };
        let n = self.emit(e);
        self.map.insert(h, n);
        Ok(())
    }

    fn block(&mut self, old: &Block) -> Result<Block, Fail> {
        let mut out = Block::new();
        self.from = self.new.len();
        for s in old.iter() {
            if let S::Emit(range) = s {
                for h in range.clone() { self.convert(h, &mut out)?; }
                self.flush(&mut out);
                continue;
            }
            macro_rules! go { ($e:expr) => { self.get($e, &mut out)? }; }
            let new = match *s {
                S::Block(ref b) => S::Block(self.scope(b)?),
                S::If { condition, ref accept, ref reject } => {
                    let condition = go!(condition);
                    self.flush(&mut out);
                    S::If { condition, accept: self.scope(accept)?, reject: self.scope(reject)? }
                }
                S::Switch { selector, ref cases } => {
                    let selector = go!(selector);
                    self.flush(&mut out);
                    S::Switch { selector, cases: cases.iter().map(|c| Ok(naga::SwitchCase { value: c.value, body: self.scope(&c.body)?, fall_through: c.fall_through })).collect::<Result<_, Fail>>()? }
                }
                S::Loop { ref body, ref continuing, break_if } => {
                    self.flush(&mut out);
                    let saved = (self.map.clone(), self.places.clone());
                    let body = self.block(body)?;
                    let mut continuing = self.block(continuing)?;
                    let break_if = match break_if { Some(h) => { let h = self.get(h, &mut continuing)?; self.flush(&mut continuing); Some(h) } None => None };
                    (self.map, self.places) = saved;
                    S::Loop { body, continuing, break_if }
                }
                S::Break => S::Break,
                S::Continue => S::Continue,
                S::Kill => S::Kill,
                S::Return { value } => S::Return { value: self.opt(value, &mut out)? },
                S::Store { pointer, value } => S::Store { pointer: go!(pointer), value: go!(value) },
                S::Call { function, ref arguments, result } => {
                    let arguments = arguments.iter().map(|&a| self.get(a, &mut out)).collect::<Result<_, _>>()?;
                    let result = result.map(|r| { let n = self.constant(E::CallResult(function), &mut out); self.map.insert(r, n); n });
                    S::Call { function, arguments, result }
                }
                ref s => return Err(format!("not in GLSL ES 3.00: {s:?}")),
            };
            self.flush(&mut out);
            out.push(new, Span::UNDEFINED);
        }
        Ok(out)
    }
    /// A nested block. What it evaluates is not in scope after it.
    fn scope(&mut self, old: &Block) -> Result<Block, Fail> {
        let saved = (self.map.clone(), self.places.clone());
        let new = self.block(old)?;
        (self.map, self.places) = saved;
        self.from = self.new.len();
        Ok(new)
    }
}

impl Rewrite<'_> {
    fn function(mut self) -> Result<Function, Fail> {
        let old = self.old;
        let mut f = Function { name: old.name.clone(), arguments: old.arguments.clone(), result: old.result.clone(),
            diagnostic_filter_leaf: old.diagnostic_filter_leaf, ..Default::default() };
        for a in &mut f.arguments { a.ty = self.shared.images.get(&a.ty).copied().unwrap_or(a.ty); }
        // A local's initial value is a constant expression: any place before the body does.
        for (_, local) in old.local_variables.iter() {
            let mut local = local.clone();
            if let Some(init) = local.init { local.init = Some(self.initial(init)?); }
            f.local_variables.append(local, Span::UNDEFINED);
        }
        f.body = self.block(&old.body)?;
        for (h, name) in &old.named_expressions { if let Some(&n) = self.map.get(h) { f.named_expressions.insert(n, name.clone()); } }
        f.expressions = self.new;
        naga::proc::ensure_block_returns(&mut f.body);
        Ok(f)
    }
    fn initial(&mut self, h: X) -> Result<X, Fail> {
        let e = match self.old.expressions[h] {
            E::Compose { ty, ref components } => E::Compose { ty, components: components.iter().map(|&c| self.initial(c)).collect::<Result<_, _>>()? },
            E::Splat { size, value } => E::Splat { size, value: self.initial(value)? },
            ref e if e.needs_pre_emit() => e.clone(),
            ref e => return Err(format!("initial value {e:?}")),
        };
        let n = self.new.append(e, Span::UNDEFINED);
        self.from = self.new.len();
        Ok(n)
    }
}

/// Add what `Rewrite` needs to the module, and turn its buffers into what WebGL2 has.
fn prepare(module: &mut Module) -> Result<Shared, Fail> {
    let mut layout = Layouter::default();
    layout.update(module.to_ctx()).map_err(|e| e.to_string())?;
    let mut ty = |inner| module.types.insert(Type { name: None, inner }, Span::UNDEFINED);
    let (mut scalars, mut vectors) = (HashMap::new(), HashMap::new());
    for s in [Scalar::U32, Scalar::I32, Scalar::F32] {
        scalars.insert(s, ty(TypeInner::Scalar(s)));
        for size in [VectorSize::Bi, VectorSize::Tri, VectorSize::Quad] { vectors.insert((size, s), ty(TypeInner::Vector { size, scalar: s })); }
    }
    let (uint, uvec4) = (scalars[&Scalar::U32], vectors[&(VectorSize::Quad, Scalar::U32)]);
    let words = ty(TypeInner::Image { dim: ImageDimension::D2, arrayed: false, class: ImageClass::Sampled { kind: ScalarKind::Uint, multi: false } });
    let global = |name: String, space, ty, init| GlobalVariable { name: Some(name), space, binding: None, ty, init, memory_decorations: Default::default() };
    let mut shared = Shared { buffers: HashMap::new(), overrides: HashMap::new(), images: HashMap::new(),
        store: module.global_variables.append(GlobalVariable { binding: Some(naga::ResourceBinding { group: 9, binding: 9 }),
            ..global("storage_words".into(), AddressSpace::Handle, words, None) }, Span::UNDEFINED),
        ivec2: vectors[&(VectorSize::Bi, Scalar::I32)], scalars, vectors };
    let types: Vec<_> = module.types.iter().map(|(h, t)| (h, t.clone())).collect();
    for (h, t) in types {
        let TypeInner::Image { dim, arrayed, class } = t.inner else { continue };
        let (depth, flat) = image_kind(module, h);
        let class = if depth { ImageClass::Sampled { kind: ScalarKind::Float, multi: false } } else { class };
        if depth || flat && h != words { shared.images.insert(h, module.types.insert(Type { name: None, inner: TypeInner::Image { dim, arrayed: arrayed || flat, class } }, Span::UNDEFINED)); }
    }
    let old: Vec<_> = module.global_variables.iter().map(|(h, g)| (h, g.clone())).collect();
    for (h, g) in old {
        if h == shared.store { continue; }
        let at = g.binding.as_ref().map(|b| format!("{}_{}", b.group, b.binding)).unwrap_or_default();
        match g.space {
            AddressSpace::Uniform => {
                let n = layout[g.ty].size.div_ceil(16);
                let flat = module.types.insert(Type { name: None, inner: TypeInner::Array { base: uvec4, size: ArraySize::Constant(n.try_into().unwrap()), stride: 16 } }, Span::UNDEFINED);
                module.global_variables[h].ty = flat;
                shared.buffers.insert(h, (Words::Uniform(h), g.ty));
            }
            AddressSpace::Storage { .. } => {
                let zero = module.global_expressions.append(E::Literal(Literal::U32(0)), Span::UNDEFINED);
                let length = module.global_variables.append(global(format!("storage_{at}_bytes"), AddressSpace::Private, uint, Some(zero)), Span::UNDEFINED);
                module.global_variables[h] = global(format!("storage_{at}_texel"), AddressSpace::Private, uint, Some(zero));
                shared.buffers.insert(h, (Words::Storage { base: h, length }, g.ty));
            }
            AddressSpace::Handle => if let Some(&ty) = shared.images.get(&g.ty) { module.global_variables[h].ty = ty; },
            _ => (),
        }
    }
    for (h, o) in std::mem::take(&mut module.overrides).iter() {
        let init = o.init.unwrap_or_else(|| module.global_expressions.append(E::ZeroValue(o.ty), Span::UNDEFINED));
        let name = format!("spec_{}_value", o.name.as_deref().unwrap_or_default());
        shared.overrides.insert(h, module.global_variables.append(global(name, AddressSpace::Private, o.ty, Some(init)), Span::UNDEFINED));
    }
    Ok(shared)
}

/// The GLSL of one entry point.
pub fn write(source: &Module, stage: ShaderStage, entry: &str) -> Result<String, Fail> {
    let check = |m: &Module| valid::Validator::new(valid::ValidationFlags::all(), valid::Capabilities::all()).validate(m).map_err(|e| e.emit_to_string(""));
    let info = check(source)?;
    let mut module = source.clone();
    module.entry_points.retain(|e| e.name == entry && e.stage == stage);
    if module.entry_points.is_empty() { return Err(format!("no entry point {entry}")); }
    let at = source.entry_points.iter().position(|e| e.name == entry && e.stage == stage).unwrap();
    // Functions of other entry points may use what GLSL ES lacks.
    let mut used = HashSet::new();
    fn calls(source: &Module, block: &Block, used: &mut HashSet<Handle<Function>>) {
        for s in block.iter() {
            match s {
                S::Call { function, .. } => if used.insert(*function) { calls(source, &source.functions[*function].body, used) },
                S::Block(b) => calls(source, b, used),
                S::If { accept, reject, .. } => { calls(source, accept, used); calls(source, reject, used) }
                S::Switch { cases, .. } => cases.iter().for_each(|c| calls(source, &c.body, used)),
                S::Loop { body, continuing, .. } => { calls(source, body, used); calls(source, continuing, used) }
                _ => (),
            }
        }
    }
    calls(source, &source.entry_points[at].function.body, &mut used);
    let shared = prepare(&mut module)?;
    let rewrite = |old, info| Rewrite { module: &module, old_module: source, shared: &shared, info, old, new: Arena::new(), map: HashMap::new(), places: HashMap::new(), literals: HashMap::new(), from: 0 }.function();
    let main = rewrite(&source.entry_points[at].function, info.get_entry_point(at))?;
    let mut functions = Arena::new();
    for (h, f) in source.functions.iter() {
        let new = if used.contains(&h) { rewrite(f, &info[h]).map_err(|e| format!("{}: {e}", f.name.as_deref().unwrap_or("")))? } else { Function::default() };
        functions.append(new, Span::UNDEFINED);
    }
    module.entry_points[0].function = main;
    module.functions = functions;
    naga::compact::compact(&mut module, naga::compact::KeepUnused::No);
    let info = check(&module)?;
    let options = glsl::Options { version: glsl::Version::Embedded { version: 300, is_webgl: true },
        writer_flags: glsl::WriterFlags::ADJUST_COORDINATE_SPACE | glsl::WriterFlags::FORCE_POINT_SIZE, ..Default::default() };
    let pipeline = glsl::PipelineOptions { shader_stage: stage, entry_point: entry.into(), multiview: None };
    let mut text = String::new();
    glsl::Writer::new(&mut text, &module, &info, &options, &pipeline, BoundsCheckPolicies::default()).and_then(|mut w| w.write()).map_err(|e| e.to_string())?;
    Ok(finish(&text))
}

/// The declarations naga cannot write: uniforms outside a block, and constants the page sets.
fn finish(text: &str) -> String {
    let stage = |line: &str| line.replace("_group_9_binding_9_vs", "storage_words").replace("_group_9_binding_9_fs", "storage_words");
    text.lines().map(|line| {
        let line = stage(line);
        let declares = |mark: &str, end: &str| line.split(' ').nth(1).is_some_and(|n| n.starts_with(mark) && n.ends_with(end)) && line.contains(" = ") && !line.starts_with(' ');
        if declares("storage_", "_texel") || declares("storage_", "_bytes") { format!("uniform {};\n", line.split(" = ").next().unwrap()) }
        else if declares("spec_", "_value") { format!("const {line}\n") }
        else { line + "\n" }
    }).collect()
}

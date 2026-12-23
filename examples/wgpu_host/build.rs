use std::{env, fs, path::PathBuf, process::Command};

fn validate(name: &str, code: &str) {
    let module = naga::front::wgsl::parse_str(code)
        .unwrap_or_else(|e| panic!("{name}: {}", e.emit_to_string(code)));
    naga::valid::Validator::new(
        naga::valid::ValidationFlags::all(),
        naga::valid::Capabilities::default(),
    )
    .validate(&module)
    .unwrap_or_else(|e| panic!("{name}: {}", e.emit_to_string(code)));
}

fn main() {
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let header = "../../adapters/c_api/include/x3d/x3d_c.h";
    for path in [
        header,
        "extract.mjs",
        "src/clip.wgsl",
        "../web/gen_bindings.py",
        "../web/gen_font8x8.py",
        "../web/gen_shaders.py",
        "../web/shaders",
        "../web/web/builtin-font.js",
        "../web/web/x3d-webgpu.js",
        "../web/web/webgpu",
        "../cpu_raster/cpuraster/font8x8.hpp",
    ] {
        println!("cargo:rerun-if-changed={path}");
    }
    println!("cargo:rerun-if-env-changed=X3D_C_LIB_DIR");
    let lib = env::var_os("X3D_C_LIB_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from("../../build-wgpu/adapters/c_api"));
    let lib = lib
        .canonicalize()
        .expect("build the x3d_c target first or set X3D_C_LIB_DIR");
    println!("cargo:rustc-link-search=native={}", lib.display());
    println!("cargo:rerun-if-env-changed=X3D_C_LIB_NAME");
    let name = env::var("X3D_C_LIB_NAME").unwrap_or_else(|_| "x3d_c".into());
    assert!(
        !name.is_empty()
            && name
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b"_-.".contains(&b))
    );
    println!("cargo:rustc-link-lib=dylib={name}");
    println!("cargo:rustc-link-arg=-Wl,-rpath,{}", lib.display());
    bindgen::Builder::default()
        .header(header)
        .rust_edition(bindgen::RustEdition::Edition2024)
        .allowlist_function("x3d_.*")
        .allowlist_var("X3D_.*")
        .derive_default(true)
        .layout_tests(false)
        .generate()
        .unwrap()
        .write_to_file(out.join("ffi.rs"))
        .unwrap();

    let site = out.join("web");
    let modules = "../web/shaders/modules.json";
    fs::create_dir_all(&site).unwrap();
    for (script, input, output) in [
        ("../web/gen_bindings.py", header, site.clone()),
        (
            "../web/gen_font8x8.py",
            "../cpu_raster/cpuraster/font8x8.hpp",
            site.join("font8x8.js"),
        ),
        (
            "../web/gen_shaders.py",
            modules,
            site.join("webgpu/shaders.js"),
        ),
    ] {
        let status = Command::new("python3")
            .args([script, input])
            .arg(output)
            .status()
            .unwrap();
        assert!(status.success(), "{script} failed");
    }
    let extract = Command::new("node")
        .arg("extract.mjs")
        .arg(&out)
        .output()
        .unwrap();
    assert!(
        extract.status.success(),
        "{}",
        String::from_utf8_lossy(&extract.stderr)
    );
    let compose = Command::new("python3")
        .args(["../web/gen_shaders.py", modules])
        .arg(&out)
        .output()
        .unwrap();
    assert!(
        compose.status.success(),
        "{}",
        String::from_utf8_lossy(&compose.stderr)
    );
    let names = String::from_utf8(compose.stdout).unwrap();
    let mut shaders = String::from("pub const SHADERS: &[(&str, &str)] = &[\n");
    let mut validated = Vec::new();
    for name in names.split_whitespace() {
        validated.push(name.to_owned());
        let path = out.join(format!("{name}.wgsl"));
        let code = fs::read_to_string(&path).unwrap();
        validate(name, &code);
        if name == "surface-instanced" {
            continue; // browser only: the host derives its own instanced module
        }
        let mut native = vulkan_source(name, &code);
        if matches!(name, "volume" | "volume-msaa") {
            native = volume_blend(&native, name == "volume-msaa");
        }
        if matches!(name, "surface" | "volume" | "volume-msaa") {
            // Mesa folds the two float multiplies into bytes * (1/255).
            // Keep the browser's split reciprocal, forming the exact high
            // term by shifting the integer byte. In particular 204/255
            // must round to 0x3f4ccccd, not the next larger float.
            native = replace_once(
                &native,
                "bytes * (1.0 / 256.0) + bytes * (1.0 / 65280.0)",
                "(vec4f(vec4u(bytes) << vec4u(8u)) + bytes * (256.0 / 255.0)) * (1.0 / 65536.0)",
            );
        }
        if name == "surface" {
            // An 8-bit target clamps the blend source. Premultiplying in the
            // shader keeps the float target's unclamped source-over, since any
            // product above one also stores as one.
            native = replace_once(
                &native,
                "fn primColor(c : vec4f) -> vec4f {",
                "override premultiply : bool = false;
fn primColor(c : vec4f) -> vec4f {
  if (premultiply && I.primitiveBlend != 0u) { return vec4f(c.rgb * c.a, c.a); }",
            );
            // Retained draws share a table across eyes and shadow passes.
            // Snapshot pipelines keep the ordinary uniform-only layout.
            let retained = replace_once(
                &native,
                "model : mat4x4f, normalModel : mat4x4f,",
                "slot : u32,",
            )
            .replace("I.model", "placements[I.slot].model")
            .replace("I.normalModel", "placements[I.slot].normalModel");
            let retained = format!(
                "{MATRICES}\n@group(1) @binding(1) var<storage, read> placements : array<Matrices>;\n{retained}"
            );
            let retained = specialize(retained);
            for (key, src) in [
                ("instances", instances(&retained)),
                ("retained", retained),
                ("scatter", format!("{MATRICES}{SCATTER}")),
            ] {
                validate(key, &src);
                validated.push(key.to_owned());
                fs::write(out.join(format!("{key}.wgsl")), src).unwrap();
                shaders.push_str(&format!("({key:?}, include_str!(\"{key}.wgsl\")),\n"));
            }
        }
        let source = if native == code {
            name.to_string()
        } else {
            let variant = format!("{name}-vulkan");
            validate(&variant, &native);
            validated.push(variant.clone());
            fs::write(out.join(format!("{variant}.wgsl")), native).unwrap();
            variant
        };
        shaders.push_str(&format!("({name:?}, include_str!(\"{source}.wgsl\")),\n"));
    }
    fs::write(out.join("shaders.rs"), shaders + "];\n").unwrap();
    println!(
        "cargo:warning=naga validated {} modules: {}",
        validated.len(),
        validated.join(" ")
    );
}

// Specialize the shared modules for the Vulkan render attachments. Preserve
// the raw WGSL beside each variant, and validate both before embedding.
fn vulkan_source(name: &str, code: &str) -> String {
    match name {
        // Naga 31's SPIR-V writer cannot pass a dynamically indexed
        // function-local pointer to a call. The callee only updates this
        // element, so use a local copy and store it back after the call.
        "volume" | "volume-msaa" => replace_once(
            code,
            "projectSample(style, &projected[id], voxel);",
            "var entry = projected[id]; projectSample(style, &entry, voxel); projected[id] = entry;",
        ),
        "surface" => surface(code),
        "skin" => skin(code),
        // RGBA32Float retains the source precision through blending. Round
        // individual samples before a second blend or the final byte resolve.
        "capture" => format!(
            "{code}
            @fragment fn quantize(@builtin(position) p : vec4f) -> @location(0) vec4f {{
                return floor(saturate(textureLoad(color, vec2i(p.xy), 0)) * 255.0 + 0.5) / 255.0;
            }}"
        ),
        "resolve" => {
            let resolve = replace_once(
                code,
                "round(textureLoad(samples, vec2i(p.xy), i) * 255.0)",
                "floor(saturate(textureLoad(samples, vec2i(p.xy), i)) * 255.0 + 0.5)",
            );
            format!("{resolve}
                @fragment fn quantize(@builtin(position) p : vec4f, @builtin(sample_index) i : u32) -> @location(0) vec4f {{
                    return floor(saturate(textureLoad(samples, vec2i(p.xy), i)) * 255.0 + 0.5) / 255.0;
                }}")
        }
        _ => code.to_owned(),
    }
}

// Refuse to silently ignore an interface change in a browser module.
fn replace_once(code: &str, from: &str, to: &str) -> String {
    assert_eq!(
        code.matches(from).count(),
        1,
        "expected one WGSL fragment: {from}"
    );
    code.replacen(from, to, 1)
}

// Live triangles can skip texture stages and discards proven unreachable
// by the pipeline key. Keep the shared at(), lighting and shadow equations:
// a light may start casting without any material or pipeline change.
fn specialize(mut src: String) -> String {
    src.push_str(
        "\noverride classicSurface : bool = false;\noverride fullCoverage : bool = false;\n",
    );
    for test in [
        "k < I.clipCount",
        "I.glyph != 0u && glyphCoverage",
        "I.alphaMode == 2u && alpha < I.alphaCutoff",
        "I.filled == 0u) { discard;",
    ] {
        src = replace_once(&src, test, &format!("!fullCoverage && {test}"));
    }
    for test in ["k < SLOTS; k++", "I.shading == 2u", "p < F.numProjectors"] {
        src = replace_once(&src, test, &format!("!classicSurface && {test}"));
    }
    src = replace_once(
        &src,
        "for (var k = 0u; k < T.stages; k++) {",
        "if (classicSurface && T.stages != 0u) {
    acc = clamp(at(0u, 0u, v.uv01.xy, false) * initial, vec4f(0.0), vec4f(1.0));
  }
  for (var k = 0u; !classicSurface && k < T.stages; k++) {",
    );
    // Optional maps, including both interpretations of slot six.
    for k in 4..10 {
        let bound = format!("T.t[{k}].bound != 0u");
        assert_eq!(src.matches(&bound).count(), if k == 6 { 2 } else { 1 });
        src = src.replace(&bound, &format!("(!classicSurface && {bound})"));
    }
    src
}

fn surface(code: &str) -> String {
    // Naga 31's SPIR-V writer declares a sample_mask output as a scalar,
    // which Vulkan rejects (VUID-SampleMask-SampleMask-04359). Shade the
    // capture pass per sample instead and keep only the instance's own
    // sample. Discard after shading: llvmpipe faults on an early partial
    // discard before derivatives (see the clip test below).
    let code = replace_once(
        code,
        "@builtin(frag_depth) depth : f32, @builtin(sample_mask) mask : u32 };",
        "@builtin(frag_depth) depth : f32 };",
    );
    let code = replace_once(
        &code,
        "fn fsCapture(t : Triangle, @builtin(front_facing) front : bool) -> Fragment {",
        "fn fsCapture(t : Triangle, @builtin(front_facing) front : bool,
                      @builtin(sample_index) sample : u32) -> Fragment {",
    );
    let code = replace_once(
        &code,
        "  return Fragment(primColor(triangleColor(v, front)), depth, 1u << t.sampleIndex);",
        "  let color = primColor(triangleColor(v, front));
           if (msaa && sample != t.sampleIndex) { discard; }
           return Fragment(color, depth);",
    );
    // For float targets the upper clamp belongs at byte storage. The
    // opaque path already clamps in primColor. A source-over operation
    // can bring a bright light contribution back into range.
    let code = replace_once(
        &code,
        "clamp(applyFog(lit, v.posEye, v.fogDepth), vec3f(0.0), vec3f(1.0))",
        "applyFog(lit, v.posEye, v.fogDepth)",
    );
    // Snap coverage only. fsCapture still uses unsnapped captureScreen
    // coordinates for perspective weights and per-sample depth.
    let mut snapped = replace_once(
        &code,
        "  let first = i - i % 3u;",
        "  let first = (i / 6u) * 3u;",
    );
    snapped = replace_once(
        &snapped,
        "  return Triangle(captureVertex(ids[i % 3u]).clip, ids, sampleIndex);",
        "  return clippedTriangle(ids, i, sampleIndex);",
    );
    snapped = replace_once(
        &snapped,
        "@location(1) @interpolate(flat) sampleIndex : u32,",
        "@location(1) @interpolate(flat) sampleIndex : u32,
         @location(2) @interpolate(flat) ends : vec3u,
         @location(3) @interpolate(flat) weights : vec3f,
         @location(4) @interpolate(flat) screen0 : vec4f,
         @location(5) @interpolate(flat) screen1 : vec4f,
         @location(6) @interpolate(flat) screen2 : vec4f,",
    );
    snapped.push_str(include_str!("src/clip.wgsl"));
    // Derive the intersection attribute loads from the shared vertex layout.
    let start = snapped.find("fn captureVertex(").unwrap();
    let end = snapped[start..].find('}').unwrap() + start + 1;
    let mut edge = snapped[start..end].replace(
        "captureVertex(i : u32)",
        "edgeVertex(i : u32, j : u32, t : f32)",
    );
    edge = replace_once(
        &edge,
        "let o = i * STRIDE;",
        "let o = i * STRIDE; let q = j * STRIDE;",
    );
    for k in 0..22 {
        let offset = if k == 0 {
            String::new()
        } else {
            format!(" + {k}u")
        };
        let a = format!("verts[o{offset}]");
        let b = format!("verts[q{offset}]");
        edge = replace_once(&edge, &a, &format!("({a} + ({b} - {a}) * t)"));
    }
    snapped.push_str(&edge);
    for (k, (axis, vertex)) in ["x", "y", "z"].into_iter().zip(["A", "B", "C"]).enumerate() {
        snapped = replace_once(
            &snapped,
            &format!("captureVertex(t.ids.{axis})"),
            &format!("edgeVertex(t.ids.{axis}, t.ends.{axis}, t.weights.{axis})"),
        );
        snapped = replace_once(
            &snapped,
            &format!("captureScreen({vertex}.clip)"),
            &format!("t.screen{k}"),
        );
    }
    // Reuse vsLine's six-plane test for the length of preceding segments
    // in a connected stipple run. Solid lines skip the walk entirely.
    let start = snapped
        .find("  let a = primVertex(indices[2u * seg])")
        .unwrap();
    let end = snapped[start..].find("  let steps =").unwrap() + start;
    let clip = snapped[start..end].replace("return culled();", "return 0.0;");
    snapped.push_str(&format!(
        "
        fn segmentLength(seg : u32) -> f32 {{
            {clip}
            return length(sb.xy - sa.xy);
        }}
        fn patternOffset(seg : u32) -> f32 {{
            var first = seg;
            while (first > 0u && indices[2u * first - 1u] == indices[2u * first]) {{
                first--;
            }}
            var distance = 0.0;
            for (var i = first; i < seg; i++) {{ distance += segmentLength(i); }}
            return distance;
        }}"
    ));
    snapped = replace_once(&snapped, "dash[2u + seg]", "patternOffset(seg)");
    // Interpolate equal neighbouring texels exactly. The mix intrinsic
    // may lower to a * (1-t) + b * t on Vulkan, moving half-byte ties.
    let begin = snapped.find("fn bilinear(").unwrap();
    let end = snapped[begin..].find('}').unwrap() + begin + 1;
    let bilinear = &snapped[begin..end];
    assert_eq!(bilinear.matches("mix(").count(), 3);
    let sampled = bilinear.replace("mix(", "lerpTexel(");
    snapped = replace_once(
        &snapped,
        bilinear,
        &format!(
            "fn lerpTexel(a : vec4f, b : vec4f, t : f32) -> vec4f {{ return a + (b - a) * t; }}
        {sampled}"
        ),
    );
    // Match the coverage grid of the main pass for shadow texels, too.
    snapped = replace_once(
        &snapped,
        "return (F.proj * (F.view * I.model)) * vec4f(p, 1.0);",
        "return shadowPosition((F.proj * (F.view * I.model)) * vec4f(p, 1.0));",
    );
    snapped = replace_once(
        &snapped,
        "o.clip = (F.proj * mv) * vec4f(p, 1.0);",
        "if (shadowPass) {
            o.clip = shadowPosition((F.proj * mv) * vec4f(p, 1.0));
        } else {
            o.clip = captureClip(p);
        }",
    );
    snapped.push_str(
        "
        fn shadowPosition(c : vec4f) -> vec4f {
            if (c.w <= 0.) { return c; }
            let grid = 8.0 * F.viewport;
            let snapped = floor((c.xy / c.w + 1.) * grid + 0.5);
            return vec4f((snapped / grid - 1.) * c.w, c.zw);
        }",
    );
    // llvmpipe faults on a partial discard before derivatives (Mesa 25.2 and
    // 26.0). Run the clip plane and glyph coverage tests after evaluating the
    // colour.
    let start = snapped.find("for (var k = 0u; k < I.clipCount;").unwrap();
    let end = snapped
        .find("if (shadowPass && I.alphaMode != 2u)")
        .unwrap();
    let test = &snapped[start..end];
    assert!(test.contains("I.glyph != 0u && glyphCoverage"));
    let signature = "fn shade(v : VOut, front : bool, sprite : bool) -> vec4f {";
    replace_once(
        &replace_once(&snapped, test, ""),
        signature,
        &format!(
            "{signature}
            let value = shadeImpl(v, front, sprite);
            {test}
            return value;
        }}
        {}",
            signature.replace("shade(", "shadeImpl("),
        ),
    )
}

// Each volume reads the stored colour at each covered sample. Evaluate the
// same source-over as the CPU framebuffer, preserving its operation order.
fn volume_blend(code: &str, msaa: bool) -> String {
    let (tex, arg, index) = if msaa {
        (
            "texture_multisampled_2d",
            ", @builtin(sample_index) i : u32",
            "i",
        )
    } else {
        ("texture_2d", "", "0")
    };
    let frame = replace_once(
        code,
        "@fragment fn fs(@builtin(position) pos : vec4f) -> @location(0) vec4f {",
        &format!(
            "@group(0) @binding(7) var previous : {tex}<f32>;
            @fragment fn fs(@builtin(position) pixel : vec4f{arg}) -> @location(0) vec4f {{
            let pos = vec4f(floor(pixel.xy) + 0.5, pixel.zw);
            let dst = textureLoad(previous, vec2i(pos.xy), {index});"
        ),
    );
    replace_once(
        &frame,
        "if (byteTarget && c.a == 1.0) { return floor(c * 255.0 + 0.5) / 255.0; }\n  return c;\n}",
        "let rgb = dst.rgb + (c.rgb - dst.rgb) * c.a;
         return vec4f(rgb, dst.a + c.a * (1.0 - dst.a));
}",
    )
}

const MATRICES: &str = "struct Matrices { model : mat4x4f, normalModel : mat4x4f }";
const SCATTER: &str = r#"
struct Update { matrices : Matrices, slot : u32, count : u32 }
@group(0) @binding(0) var<storage, read> updates : array<Update>;
@group(0) @binding(1) var<storage, read_write> table : array<Matrices>;
@compute @workgroup_size(64)
fn scatter(@builtin(global_invocation_id) id : vec3u) {
    if id.x < updates[0].count {
        table[updates[id.x].slot] = updates[id.x].matrices;
    }
}
"#;

// Retained opaque capture is single-sample. Carry the placement through
// the flat sample varying so clipping and fragment reconstruction agree.
fn instances(source: &str) -> String {
    let src = replace_once(
        source,
        "var<uniform> I : Item;",
        "var<storage, read> items : array<Item>;
@group(1) @binding(2) var<storage, read> slots : array<u32>;
var<private> placement : u32;",
    )
    .replace("I.", "items[placement].");
    let src = replace_once(
        &src,
        "let first = (i / 6u) * 3u;",
        "placement = slots[sampleIndex];
    let first = (i / 6u) * 3u;",
    );
    let src = replace_once(
        &src,
        "return clippedTriangle(ids, i, sampleIndex);",
        "return clippedTriangle(ids, i, placement);",
    );
    let src = replace_once(
        &src,
        "-> Fragment {",
        "-> Fragment {
    placement = t.sampleIndex;",
    );
    let src = src
        .replace("p + select(vec2f(0.0), offsets[t.sampleIndex], msaa)", "p")
        .replace("1u << t.sampleIndex", "1u");
    // A shadow draw passes the caster's slot directly as firstInstance.
    // It need not appear in the visible instances of any wall.
    let src = replace_once(
        &src,
        "fn vsDepth(@location(0) p : vec3f) -> @builtin(position) vec4f {",
        "fn vsDepth(@location(0) p : vec3f, @builtin(instance_index) k : u32) -> @builtin(position) vec4f {
    placement = k;",
    );
    let src = replace_once(
        &src,
        "fn fsShadow(v : VOut, @builtin(front_facing) front : bool) {",
        "fn fsShadow(v : VOut, @builtin(front_facing) front : bool) {
    placement = v.slot;",
    );
    live(&src)
}

// Live drawing uses the browser's vs and fs with hardware interpolation and
// coverage. The instance selects a placement, and the fragment stage reads
// the same placement from a flat varying.
fn live(source: &str) -> String {
    let src = replace_once(
        source,
        "@location(9) tc3 : vec3f,",
        "@location(9) tc3 : vec3f,
  @location(10) @interpolate(flat) slot : u32,",
    );
    format!(
        "{src}
@vertex fn vsLive(@location(0) p : vec3f, @location(1) n : vec3f, @location(2) c : vec4f,
                  @location(3) fd : f32, @location(4) uv01 : vec4f, @location(5) uv23 : vec4f,
                  @location(6) tc3 : vec3f, @builtin(instance_index) k : u32) -> VOut {{
    placement = select(slots[k], k, shadowPass);
    var o = triangleVertex(p, n, c, fd, uv01, uv23, tc3);
    o.slot = placement;
    return o;
}}
@fragment fn fsLive(v : VOut, @builtin(front_facing) front : bool) -> @location(0) vec4f {{
    placement = v.slot;
    return primColor(triangleColor(v, front));
}}
"
    )
}

// Vulkan drivers may fuse a multiply and an add (SPIR-V without NoContraction),
// and Mesa does. Round every product through an opaque integer OR with a
// uniform zero, so positions and normals keep the CPU skinner's rounding:
// the products and sums in Mat4::transformPoint, the scaled sums and the
// squared length's sum order.
fn skin(code: &str) -> String {
    let code = replace_once(
        code,
        "flags : u32 };",
        "flags : u32, zero : u32 };
fn exact(v : vec3f) -> vec3f { return bitcast<vec3f>(bitcast<vec3u>(v) | vec3u(params.zero)); }
fn columns(m : mat4x4f, v : vec3f) -> vec3f {
  return exact(m[0].xyz * v.x) + exact(m[1].xyz * v.y) + exact(m[2].xyz * v.z);
}",
    );
    let code = replace_once(
        &code,
        "p += (matrix(j) * vec4f(q, 1.0)).xyz * w;",
        "p += exact((columns(matrix(j), q) + matrix(j)[3].xyz) * w);",
    );
    let code = replace_once(
        &code,
        "n += (matrix(joints + j) * vec4f(n0, 0.0)).xyz * w;",
        "n += exact(columns(matrix(joints + j), n0) * w);",
    );
    replace_once(
        &code,
        "let l = length(n);",
        "let squares = exact(n * n); let l = sqrt(squares.x + squares.y + squares.z);",
    )
}

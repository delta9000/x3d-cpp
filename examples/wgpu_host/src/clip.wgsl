// Snap coverage only. Interpolation and depth use the original screen coordinates.
fn coveragePosition(c : vec4f) -> vec4f {
    let xy = captureScreen(c).xy - F.origin;
    let rounded = sign(xy) * floor(abs(xy) * 16.0 + 0.5) / 16.0;
    return vec4f((rounded / F.viewport * 2.0 - 1.0) * c.w, c.zw);
}

// Keep the column accumulation order of the CPU reference. Canonicalize
// signed zero at product boundaries so Mesa cannot fuse a multiply into
// the following add and move a vertex across a subpixel tie.
fn product(a : vec4f, b : f32) -> vec4f {
    let v = a * b;
    return select(v, vec4f(0.), v == vec4f(0.));
}
fn transformColumn(m : mat4x4f, v : vec4f) -> vec4f {
    return product(m[0], v.x) + product(m[1], v.y)
         + product(m[2], v.z) + product(m[3], v.w);
}
fn clipColumn(v : vec4f) -> vec4f {
    return transformColumn(F.proj, transformColumn(F.view, v));
}
fn captureClip(p : vec3f) -> vec4f {
    let m = mat4x4f(clipColumn(I.model[0]), clipColumn(I.model[1]),
                    clipColumn(I.model[2]), clipColumn(I.model[3]));
    return transformColumn(m, vec4f(p, 1.));
}

// A triangle clipped against reverse-Z near produces at most two triangles.
// Pass edge endpoints and parameters flat so fsCapture can reconstruct the
// same object-space inputs as a mesh clipped before shading.
struct Corner {
    a : u32,
    b : u32,
    t : f32,
    clip : vec4f,
}
fn clippedTriangle(ids : vec3u, i : u32, sampleIndex : u32) -> Triangle {
    let c = array(captureVertex(ids.x).clip, captureVertex(ids.y).clip, captureVertex(ids.z).clip);
    var polygon : array<Corner, 4>;
    var count = 0u;
    for (var k = 0u; k < 3u; k++) {
        let j = (k + 1u) % 3u;
        let da = c[k].w - c[k].z;
        let db = c[j].w - c[j].z;
        if (da >= 0.) {
            polygon[count] = Corner(ids[k], ids[k], 0., c[k]);
            count++;
        }
        if ((da >= 0.) != (db >= 0.)) {
            let t = da / (da - db);
            polygon[count] = Corner(ids[k], ids[j], t, c[k] + product(c[j] - c[k], t));
            count++;
        }
    }
    let fan = (i / 3u) % 2u;
    var out : Triangle;
    if (count < 3u + fan) {
        out.clip = vec4f(2., 2., 2., 1.);
        return out;
    }
    let corners = array(polygon[0], polygon[1u + fan], polygon[2u + fan]);
    out.clip = coveragePosition(corners[i % 3u].clip);
    out.sampleIndex = sampleIndex;
    for (var k = 0u; k < 3u; k++) {
        out.ids[k] = corners[k].a;
        out.ends[k] = corners[k].b;
        out.weights[k] = corners[k].t;
    }
    out.screen0 = captureScreen(corners[0].clip);
    out.screen1 = captureScreen(corners[1].clip);
    out.screen2 = captureScreen(corners[2].clip);
    return out;
}

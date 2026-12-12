// glsl_interp_test.cpp — the GLSL-subset interpreter: parsing, expressions,
// swizzles, control flow, builtins, user functions, discard, and host binding of
// varyings/uniforms (the author ComposedShader path executed on the CPU).
#include "RenderItem.hpp"
#include "cpuraster/GlslInterpreter.hpp"
#include "cpuraster/Rasterizer.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace x3d::cpuraster;
namespace ex = x3d::runtime::extract;
namespace g = x3d::cpuraster::glsl;

static int failures = 0;
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }

static g::vec4 run(const std::string &src, const FragmentInput &f, bool &discarded,
                   std::vector<EyeLight> lights = {}, const ex::MaterialDesc &m = {}) {
  InterpretedProgram prog;
  std::string err;
  if (!prog.compile(src, &err)) {
    std::fprintf(stderr, "compile error: %s\n", err.c_str());
    discarded = false;
    return {-9, -9, -9, -9};
  }
  FragmentShader fs = makeInterpretedShader(prog, m, lights, /*hasColors=*/false);
  g::vec4 o;
  discarded = !fs(f, o);
  return o;
}

int main() {
  FragmentInput f;
  f.posEye = {0, 0, -5};
  f.normalEye = {0, 0, 1};
  f.frontFacing = true;
  bool disc = false;

  // 1. literal vec4
  {
    g::vec4 o = run("void main(){ FragColor = vec4(0.25, 0.5, 0.75, 1.0); }", f, disc);
    CHECK(!disc && near(o.x, 0.25f) && near(o.y, 0.5f) && near(o.z, 0.75f) && near(o.w, 1));
  }

  // 1b. gl_FragColor writes reach the output; a compound swizzle assignment
  // takes a scalar; == compares whole vectors.
  {
    g::vec4 o = run("void main(){ gl_FragColor = vec4(0.5, 0.25, 0.0, 1.0); }", f, disc);
    CHECK(near(o.x, 0.5f) && near(o.y, 0.25f));
    o = run("void main(){ vec4 v = vec4(1.0); v.xy *= 3.0; FragColor = v; }", f, disc);
    CHECK(near(o.x, 3) && near(o.y, 3) && near(o.z, 1));
    o = run("void main(){ vec2 a = vec2(1.0, 2.0); vec2 b = vec2(1.0, 3.0);"
            " FragColor = vec4(a == b ? 1.0 : 0.0, a != b ? 1.0 : 0.0, 0.0, 1.0); }",
            f, disc);
    CHECK(near(o.x, 0) && near(o.y, 1));
  }

  // 2. swizzle reorder + scalar splat constructor
  {
    g::vec4 o = run("void main(){ vec4 c = vec4(1.0,2.0,3.0,4.0);"
                    " FragColor = vec4(c.zyx, c.w); }", f, disc);
    CHECK(near(o.x, 3) && near(o.y, 2) && near(o.z, 1) && near(o.w, 4));
  }

  // 3. for-loop accumulation
  {
    g::vec4 o = run("void main(){ float s = 0.0;"
                    " for (int i = 0; i < 4; i++) { s += 1.0; }"
                    " FragColor = vec4(s, 0.0, 0.0, 1.0); }", f, disc);
    CHECK(near(o.x, 4.0f));
  }

  // 4. user function + builtins (sq, clamp, max)
  {
    g::vec4 o = run("float sq(float x){ return x*x; }"
                    " void main(){ FragColor = vec4(sq(3.0),"
                    " clamp(5.0, 0.0, 1.0), max(2.0, 7.0), 1.0); }", f, disc);
    CHECK(near(o.x, 9) && near(o.y, 1) && near(o.z, 7));
  }

  // 5. discard
  {
    g::vec4 o = run("void main(){ discard; }", f, disc);
    (void)o;
    CHECK(disc);
  }

  // 6. read a host-bound varying (vNormalEye)
  {
    g::vec4 o = run("void main(){ FragColor = vec4(vNormalEye, 1.0); }", f, disc);
    CHECK(near(o.x, 0) && near(o.y, 0) && near(o.z, 1));
  }

  // A uniform expression can be reused only within the same draw. A varying
  // can be hidden in a builtin argument or a user function.
  {
    InterpretedProgram prog;
    CHECK(prog.compile("void main(){ FragColor = uDiffuse; }"));
    CHECK(prog.uniformOutput());
    for (float red : {0.25f, 0.75f}) {
      ex::MaterialDesc material;
      material.phong.diffuse = {red, 0, 0};
      auto shader = makeInterpretedShader(prog, material, {}, false);
      g::vec4 out;
      CHECK(shader(f, out) && out.x == red);
      CHECK(shader(f, out) && out.x == red);
    }
    for (const char *src : {"void main(){ FragColor = vec4(abs(vTexCoord.x)); }",
                            "float u(){ return vTexCoord.x; } void main(){ FragColor = vec4(u()); }"}) {
      CHECK(prog.compile(src));
      auto shader = makeInterpretedShader(prog, ex::MaterialDesc{}, {}, false);
      FragmentInput input;
      g::vec4 out;
      CHECK(shader(input, out) && out.x == 0);
      input.texcoord.x = 1;
      CHECK(shader(input, out) && out.x == 1);
    }
  }

  // 7. light loop over host-bound uniform arrays
  {
    EyeLight L; L.dirEye = {0, 0, -1}; L.color = {1, 1, 1};
    g::vec4 o = run("void main(){ vec3 N = normalize(vNormalEye); float s = 0.0;"
                    " for (int i = 0; i < uNumLights; ++i) {"
                    "   vec3 L = normalize(-uLightDirEye[i]);"
                    "   s += max(dot(N, L), 0.0); }"
                    " FragColor = vec4(s, s, s, 1.0); }", f, disc, {L});
    CHECK(near(o.x, 1.0f, 1e-3f));
  }

  // 8. conditional + gl_FrontFacing
  {
    FragmentInput back = f; back.frontFacing = false;
    g::vec4 o = run("void main(){ FragColor = gl_FrontFacing ?"
                    " vec4(1.0,0.0,0.0,1.0) : vec4(0.0,1.0,0.0,1.0); }", back, disc);
    CHECK(near(o.y, 1.0f) && near(o.x, 0.0f)); // back face -> green branch.
  }

  // 9. parse error is reported, not crashed
  {
    InterpretedProgram prog;
    std::string err;
    CHECK(!prog.compile("void main( { FragColor = ; }", &err));
    CHECK(!err.empty());
  }

  // 10. dFdx of the precomputed varying vPosEye is exact
  {
    FragmentInput d = f;
    d.dPosEyeDx = {2, 0, 0};
    g::vec4 o = run("void main(){ vec3 g = dFdx(vPosEye);"
                    " FragColor = vec4(g, 1.0); }", d, disc);
    CHECK(near(o.x, 2.0f));
  }

  // 11. UsdPreviewSurface fidelity uniforms seeded with spec defaults
  {
    g::vec4 o = run("void main(){ FragColor = vec4(uIor, float(uHasNormalTex),"
                    " uOcclusionStrength, float(uUseSpecularWorkflow)); }", f, disc);
    CHECK(!disc && near(o.x, 1.5f) && near(o.y, 0.0f) && near(o.z, 1.0f) &&
          near(o.w, 0.0f));
  }

  // 12. non-base texture slots are bound + sampleable by author GLSL
  {
    ex::MaterialDesc m;
    ex::TextureRef t;
    t.slot = ex::TextureRef::Slot::MetallicRoughness;
    t.source = ex::TextureRef::Source::Inline;
    t.inlinePixels = x3d::core::SFImage{1, 1, 3, {0, 128, 255}}; // R occl,G rough,B metal
    m.textures.push_back(t);
    FragmentInput tf = f;
    tf.texcoord = {0.5f, 0.5f};
    g::vec4 o = run("void main(){ FragColor = vec4(float(uHasMetallicRoughnessTex),"
                    " texture(uMetallicRoughnessTex, vTexCoord).b, 0.0, 1.0); }",
                    tf, disc, {}, m);
    CHECK(!disc && near(o.x, 1.0f) && o.y > 0.9f); // flag set; B (metallic) ~ 1.0
  }

  // 13. usd_preview_surface.frag alpha wire contract (MASK==1, BLEND==2)
  // The portable shader reads the raw enum int(alphaMode) as its uAlphaMode, so
  // the canonical mapping (Opaque=0, Mask=1, Blend=2) must land on it. Guards the
  // historical transposition where the shader discarded on == 2 (old "Mask").
  {
    std::ifstream in(std::string(X3D_IMPORT_SHADER_DIR) +
                         "/usd_preview_surface.frag",
                     std::ios::binary);
    std::ostringstream ss; ss << in.rdbuf();
    InterpretedProgram prog;
    std::string err;
    CHECK(prog.compile(ss.str(), &err));
    FragmentInput af = f;
    af.posEye = {0, 0, -5};
    af.normalEye = {0, 0, 1};
    af.frontFacing = true;
    af.texcoord = {0.5f, 0.5f};
    auto kept = [&](ex::AlphaMode mode, float cutoff, float transparency) {
      ex::MaterialDesc m;
      m.alphaMode = mode;
      m.alphaCutoff = cutoff;
      m.transparency = transparency;
      FragmentShader fs = makeInterpretedShader(prog, m, /*lights=*/{}, /*hasColors=*/false);
      g::vec4 o;
      return fs(af, o);
    };
    // alpha = 1 - transparency = 0.1, below the 0.5 cutoff.
    CHECK(!kept(ex::AlphaMode::Mask, 0.5f, 0.9f));  // MASK (==1) cuts out.
    CHECK(kept(ex::AlphaMode::Blend, 0.5f, 0.9f));  // BLEND (==2) keeps alpha.
    CHECK(kept(ex::AlphaMode::Opaque, 0.5f, 0.9f)); // OPAQUE keeps.
    CHECK(kept(ex::AlphaMode::Mask, 0.05f, 0.9f));  // above cutoff -> kept.
  }

  // 14. plain (non-uniform) globals are per-fragment-invocation
  // The interpreter is reused for every fragment of a draw; a global written by
  // main() must not leak into the next invocation. Two consecutive fragments of
  // a shader that increments/scales a global must produce identical colors.
  {
    InterpretedProgram prog;
    std::string err;
    CHECK(prog.compile("float acc; vec3 tint = vec3(0.25);"
                       " void main(){ acc += 1.0; tint *= 2.0;"
                       "   FragColor = vec4(tint * acc, 1.0); }",
                       &err));
    FragmentShader fs = makeInterpretedShader(prog, ex::MaterialDesc{}, {}, false);
    g::vec4 a, b;
    bool ok1 = fs(f, a);
    bool ok2 = fs(f, b);
    CHECK(ok1 && ok2);
    CHECK(near(a.x, 0.5f) && near(a.y, 0.5f) && near(a.z, 0.5f) && near(a.w, 1.0f));
    CHECK(a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w);
  }

  // 15. control flow: Flow propagation
  // return/break/continue/discard are a Flow value that unwinds through blocks,
  // loop nests and user-function calls. Each case asserts its exact result.

  // discard inside a called function (as a statement) kills the fragment.
  {
    g::vec4 o = run("void kill(){ discard; }"
                    " void main(){ FragColor = vec4(1.0,0.0,0.0,1.0); kill(); }",
                    f, disc);
    (void)o;
    CHECK(disc);
  }

  // discard inside a function called from within an expression also kills it.
  {
    g::vec4 o = run("float bad(){ discard; return 1.0; }"
                    " void main(){ FragColor = vec4(bad(), 0.0, 0.0, 1.0); }",
                    f, disc);
    (void)o;
    CHECK(disc);
  }

  // return exits both nested loops, so the trailing FragColor write is skipped
  // and the pre-loop colour survives.
  {
    g::vec4 o = run("void main(){ FragColor = vec4(0.0,0.0,0.0,1.0);"
                    " for (int i = 0; i < 3; i++)"
                    "   for (int j = 0; j < 3; j++)"
                    "     if (i == 1 && j == 1) return;"
                    " FragColor = vec4(1.0,0.0,0.0,1.0); }", f, disc);
    CHECK(!disc && near(o.x, 0.0f) && near(o.y, 0.0f) && near(o.z, 0.0f));
  }

  // break and continue in a nested loop: continue skips the current inner
  // iteration, break leaves the inner loop, a break in the outer loop stops all.
  {
    g::vec4 o = run("void main(){ float s = 0.0;"
                    " for (int i = 0; i < 4; i++) {"
                    "   if (i == 3) break;"
                    "   for (int j = 0; j < 4; j++) {"
                    "     if (j == 2) continue;"
                    "     if (j == 3) break;"
                    "     s += 1.0; } }"
                    " FragColor = vec4(s, 0.0, 0.0, 1.0); }", f, disc);
    CHECK(!disc && near(o.x, 6.0f));
  }

  // early return with a value selects the branch.
  {
    g::vec4 o = run("float pick(float x){ if (x > 0.0) return 1.0; return 0.0; }"
                    " void main(){ FragColor = vec4(pick(1.0), pick(-1.0), 0.0, 1.0); }",
                    f, disc);
    CHECK(!disc && near(o.x, 1.0f) && near(o.y, 0.0f));
  }

  // break inside a nested block still unwinds the enclosing loop.
  {
    g::vec4 o = run("void main(){ float s = 0.0;"
                    " for (int i = 0; i < 5; i++) {"
                    "   { if (i == 2) break; }"
                    "   s += 1.0; }"
                    " FragColor = vec4(s, 0.0, 0.0, 1.0); }", f, disc);
    CHECK(!disc && near(o.x, 2.0f));
  }

  // discard inside a nested loop kills the fragment.
  {
    g::vec4 o = run("void main(){"
                    " for (int i = 0; i < 3; i++)"
                    "   for (int j = 0; j < 3; j++)"
                    "     if (i == 1 && j == 1) discard;"
                    " FragColor = vec4(1.0,0.0,0.0,1.0); }", f, disc);
    (void)o;
    CHECK(disc);
  }

  // Untrusted shader source: out-of-range indices and swizzles are runtime
  // errors (the fragment draws the fallback), never reads or writes past the
  // value's storage.
  for (const char *body : {"vec4 v = vec4(1.0); v[99] = 2.0; FragColor = v;",
                           "vec4 v = vec4(1.0); v[-1] = 2.0; FragColor = v;",
                           "vec2 v = vec2(1.0); FragColor = vec4(v[2]);",
                           "vec2 v = vec2(1.0); v.z = 1.0; FragColor = vec4(v, 0.0, 1.0);",
                           "vec4 v = vec4(1.0); v.xy = 3.0; FragColor = v;",
                           "mat3 m = mat3(1.0); FragColor = vec4(m[7], 1.0);",
                           // Wrong argument counts for casts, derivatives and builtins.
                           "FragColor = vec4(float());",
                           "FragColor = vec4(dFdx());",
                           "FragColor = vec4(clamp(1.0));",
                           "FragColor = vec4(mix(0.0, 1.0));",
                           "FragColor = vec4(smoothstep(0.0), 1.0, 1.0, 1.0);",
                           "FragColor = texture(1.0);"}) {
    const std::size_t before = interpreterRuntimeErrors;
    g::vec4 o = run(std::string("void main(){ ") + body + " }", f, disc);
    (void)o;
    CHECK(interpreterRuntimeErrors == before + 1);
  }

  // Unbounded recursion in a user function and deep nesting stop with an error
  // instead of exhausting the native stack.
  {
    const std::size_t before = interpreterRuntimeErrors;
    run("float down(float x){ return down(x + 1.0); }"
        " void main(){ FragColor = vec4(down(0.0)); }", f, disc);
    CHECK(interpreterRuntimeErrors == before + 1);
  }
  for (const std::string &expr : {std::string(100000, '(') + "1.0" + std::string(100000, ')'),
                                  [] { std::string e = "1.0"; for (int i = 0; i < 100000; ++i) e += "+1.0"; return e; }(),
                                  std::string(100000, '-') + "1.0"}) {
    InterpretedProgram prog;
    std::string err;
    CHECK(!prog.compile("void main(){ FragColor = vec4(" + expr + "); }", &err));
    CHECK(err.find("nested too deeply") != std::string::npos);
  }
  {
    std::string blocks = "void main(){ ";
    for (int i = 0; i < 100000; ++i) blocks += "{ ";
    InterpretedProgram prog;
    std::string err;
    CHECK(!prog.compile(blocks, &err));
    CHECK(err.find("nested too deeply") != std::string::npos);
  }

  if (failures) { std::fprintf(stderr, "glsl_interp_test: %d failure(s)\n", failures); return 1; }
  std::printf("glsl_interp_test: OK\n");
  return 0;
}

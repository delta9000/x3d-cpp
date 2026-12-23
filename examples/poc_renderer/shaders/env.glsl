// X3D 4.1 EnvironmentLight (image-based lighting), shared by lit.frag and
// pbr.frag (main.cpp expands the #include line; multitexture.glsl first, for
// cubeFaceCoord). Up to kMaxEnvLights per draw: each has nine spherical-
// harmonic irradiance coefficients (irradiance / pi, ex::irradianceCoefficients)
// and optionally a specular cube (six layers, multitexture.glsl face order) on
// units 21-22. Directions go from eye space to the frame of the coefficients
// through uEyeToEnv and to that of the specular cube through uEyeToEnvSpecular
// (the environment frame, or the world axes for a generated cube:
// ex::irradianceDirection, ex::environmentDirection). A four-stage context has
// no specular cubes (too few units).
const int kMaxEnvLights = 2;
uniform int  uNumEnv;
uniform vec3 uEnvSH[kMaxEnvLights * 9];
uniform vec3 uEnvColor[kMaxEnvLights];   // color * intensity.
uniform vec3 uEnvAmbient[kMaxEnvLights]; // color * ambientIntensity.
uniform mat3 uEyeToEnv[kMaxEnvLights];
uniform mat3 uEyeToEnvSpecular[kMaxEnvLights];
uniform int  uEnvHasSpecular[kMaxEnvLights];
uniform int  uEnvSpecularLinear[kMaxEnvLights]; // 1: the cube samples linear (sRGB-decoded).
#if POC_MAX_STAGES > 4
uniform sampler2DArray uEnvSpecular0; // unit 21.
uniform sampler2DArray uEnvSpecular1; // unit 22.
#endif

// Irradiance / pi along the eye-space direction n (the real SH basis to l = 2,
// as ex::evalIrradiance), clamped at zero. Linear.
vec3 envIrradiance(int e, vec3 n) {
    vec3 d = normalize(uEyeToEnv[e] * n);
    int b = e * 9;
    vec3 c = uEnvSH[b] * 0.282095
           + uEnvSH[b + 1] * (0.488603 * d.y)
           + uEnvSH[b + 2] * (0.488603 * d.z)
           + uEnvSH[b + 3] * (0.488603 * d.x)
           + uEnvSH[b + 4] * (1.092548 * d.x * d.y)
           + uEnvSH[b + 5] * (1.092548 * d.y * d.z)
           + uEnvSH[b + 6] * (0.315392 * (3.0 * d.z * d.z - 1.0))
           + uEnvSH[b + 7] * (1.092548 * d.x * d.z)
           + uEnvSH[b + 8] * (0.546274 * (d.x * d.x - d.y * d.y));
    return max(c, vec3(0.0));
}

// linearToSRGB for light a colour still multiplies: not cut off at 1.
vec3 envEncode(vec3 E) {
    return mix(pow(E, vec3(1.0 / 2.4)) * 1.055 - 0.055, E * 12.92,
               lessThan(E, vec3(0.0031308)));
}

vec3 envSrgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

// The specular cube's texel along the eye-space direction r, linear when
// `linear` is set and display-encoded otherwise.
vec3 envSpecular(int e, vec3 r, bool linear) {
#if POC_MAX_STAGES > 4
    vec3 st = cubeFaceCoord(uEyeToEnvSpecular[e] * r);
    vec3 t = e == 0 ? texture(uEnvSpecular0, st).rgb : texture(uEnvSpecular1, st).rgb;
    if (linear && uEnvSpecularLinear[e] == 0) return envSrgbToLinear(t);
    if (!linear && uEnvSpecularLinear[e] != 0) return linearToSRGB(t);
    return t;
#else
    return vec3(0.0);
#endif
}

bool envHasSpecular(int e) {
#if POC_MAX_STAGES > 4
    return uEnvHasSpecular[e] != 0;
#else
    return false;
#endif
}

// Split-sum environment BRDF, Karis' analytic approximation ("Physically
// Based Shading on Mobile", 2014): F0 * A + B.
vec3 envBRDFApprox(vec3 F0, float roughness, float NdV) {
    vec4 r = roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a004 = min(r.x * r.x, exp2(-9.28 * NdV)) * r.x + r.y;
    vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
    return F0 * AB.x + AB.y;
}

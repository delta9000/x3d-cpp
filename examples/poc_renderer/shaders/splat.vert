#version 330 core
// splat.vert — one X3D 4.1 GaussianSplats splat as an instanced screen quad,
// from the SDK's screen-space splats (SplatProjection.hpp). The quad spans the
// splat's 3-sigma radius around its centre, at the centre's depth.
layout(location = 0) in vec2 aCorner;  // (-1,-1) .. (1,1)
layout(location = 1) in vec4 aCentre;  // x, y in pixels; NDC depth; radius in pixels
layout(location = 2) in vec4 aConic;   // inverse 2D covariance A, B, C; 1 = linear colour
layout(location = 3) in vec4 aColor;   // colour and opacity
uniform vec2 uViewport;
out vec2 vOffset;
out vec4 vConic;
out vec4 vColor;
void main() {
  vOffset = aCorner * aCentre.w;
  vec2 pixel = aCentre.xy + vOffset;
  gl_Position = vec4(pixel / uViewport * 2.0 - 1.0, aCentre.z, 1.0);
  vConic = aConic;
  vColor = aColor;
}

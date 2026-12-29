// builtin-font.js — the glyph atlas and metrics examples/cpu_raster uses (BuiltinFont.hpp), so
// Text renders with the same 8x8 letters: a 16 x 8 grid of 16-pixel cells, each glyph in the middle
// of its cell (the clear border keeps filtering inside the glyph), white ink, bottom-up rows, ASCII
// only (anything else draws '?'), 0.6 em advance.
import { FONT8X8 } from './font8x8.js';

export function builtinFont(advanceEm = 0.6) {
  const C = 16, R = 8, S = 16, G = 8, P = 4, W = C * S, H = R * S, rgba = new Uint8Array(W * H * 4);
  for (let cp = 0; cp < 128; cp++) {
    const col = cp % C, left = col * S + P, bottom = (R - 1 - Math.floor(cp / C)) * S + P;
    for (let lyr = 0; lyr < G; lyr++) {
      const bits = FONT8X8[cp * 8 + G - 1 - lyr];
      for (let lx = 0; lx < G; lx++) {
        const at = ((bottom + lyr) * W + left + lx) * 4;
        if (bits & (1 << lx)) rgba.fill(255, at, at + 4);
      }
    }
  }
  const metrics = ({ codepoint }) => {
    const cp = codepoint >= 128 ? 63 : codepoint;
    const left = (cp % C) * S + P, bottom = (R - 1 - Math.floor(cp / C)) * S + P;
    return { advance_em: advanceEm, has_atlas_uv: 1, atlas: 1,
      u0: left / W, u1: (left + G) / W, v0: bottom / H, v1: (bottom + G) / H };
  };
  return { atlas: { width: W, height: H, rgba }, metrics };
}

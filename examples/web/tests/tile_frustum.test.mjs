// The tile selector uses signed clip depth, including for an infinite camera.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { tileWorldToClip } from '../web/webgpu/math.js';

test('3D Tiles clips at the far distance only when the camera limits it', () => {
  const camera = {
    view: [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -2, 0, -3, 1],
    field_of_view: Math.PI / 2, near_plane: 0.1, far_plane: 10000,
  };
  for (const far_limited of [0, 1]) {
    const m = tileWorldToClip({ ...camera, far_limited }, 2);
    // Bound::visible for a point at eye distance d, with the eye at (2, 0, 3).
    const visible = (d, x = 2) => {
      const [cx, cy, cz, w] = [0, 1, 2, 3].map(i => m[i] * x + m[8 + i] * (3 - d) + m[12 + i]);
      return Math.abs(cx) <= w && Math.abs(cy) <= w && Math.abs(cz) <= w;
    };
    assert.equal(visible(0.05), false);
    assert.equal(visible(0.11), true);
    assert.equal(visible(1, 3.9), true);
    assert.equal(visible(1, 4.1), false);
    assert.equal(visible(5000), true);
    assert.equal(visible(50000), !far_limited);
    assert.equal(visible(1e9), !far_limited);
  }
});

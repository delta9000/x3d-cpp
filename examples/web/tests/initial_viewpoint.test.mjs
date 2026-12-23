// A world url's #Name fragment picks the initial viewpoint (ISO/IEC 19775-1 §23.3.1).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { page } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const runtime = await loadRuntime();

const SCENE = `<X3D profile='Full' version='4.0'><Scene>
<Viewpoint DEF='First' position='0 0 5'/><Viewpoint DEF='Second View' position='0 0 9'/>
<OrthoViewpoint DEF='Ortho'/><Background DEF='Sky'/><Shape><Box/></Shape></Scene></X3D>`;

async function boundAfterFirstTick(fragment) {
  const browser = runtime.createBrowser();
  try {
    await browser.loadString(SCENE, 'http://localhost/', `http://localhost/world.x3d${fragment}`);
    browser.tick(0);
    return browser.viewpoints().findIndex(v => v.bound);
  } finally {
    browser.dispose();
  }
}

test('a fragment binds the viewpoint with that DEF', async () => {
  assert.equal(await boundAfterFirstTick('#Second%20View'), 1);
  assert.equal(await boundAfterFirstTick('#Ortho'), 2);
});

test('without a match the first viewpoint stays bound', async () => {
  for (const fragment of ['', '#', '#Missing', '#Sky', '#100%'])
    assert.equal(await boundAfterFirstTick(fragment), 0, `fragment '${fragment}'`);
});

// x3d-script-spawner.js — starts and ends Script Workers for x3d-script-host.js.
// The page's main thread blocks while a Script call runs, and a Worker it
// creates itself does not start until the main thread yields; Workers created
// from this always-idle Worker start at once, and terminate() here ends a
// runaway Script while the page is still waiting on it.
'use strict';
const workers = new Map();
onmessage = (e) => {
  const { op, id, url, sab } = e.data;
  if (op === 'spawn') {
    const w = new Worker(url);
    w.postMessage(sab);
    workers.set(id, w);
  } else if (op === 'kill') {
    const w = workers.get(id);
    if (w) w.terminate();
    workers.delete(id);
  }
};
postMessage('ready');

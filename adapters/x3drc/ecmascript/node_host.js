#!/usr/bin/env node
// ECMAScript Script host process for ProxyScriptEngine (language
// "ecmascript"): the X3DRC script-host wire on stdin/stdout, each Script in
// its own vm context. A test and parity tool for running the Script binding on
// V8: a vm context is not a security boundary, so never point it at scenes
// you do not trust. The browser sandbox is examples/web/web/x3d-script-worker.js.
'use strict';
const fs = require('fs');
const vm = require('vm');
const { StringDecoder } = require('string_decoder');
const { createHost } = require('./ecmascript_host.js');

const input = Buffer.alloc(1 << 16);
let pending = '';
const utf8 = new StringDecoder('utf8');
function receive() {
  for (;;) {
    const nl = pending.indexOf('\n');
    if (nl >= 0) {
      const line = pending.slice(0, nl);
      pending = pending.slice(nl + 1);
      return line;
    }
    let n;
    try {
      n = fs.readSync(0, input, 0, input.length, null);
    } catch (e) {
      if (e.code === 'EAGAIN') continue;
      if (e.code === 'EOF') return null;
      throw e;
    }
    if (n === 0) return null;
    pending += utf8.write(input.subarray(0, n));
  }
}
function send(line) {
  const buf = Buffer.from(line + '\n', 'utf8');
  for (let off = 0; off < buf.length;) off += fs.writeSync(1, buf, off, buf.length - off);
}
function newRealm() {
  const context = vm.createContext({});
  const global = vm.runInContext('this', context);
  return {
    global,
    evaluate: (src, name) => vm.runInContext(src, context, { filename: name }),
  };
}

const host = createHost({ send, receive, newRealm });
if (host.hello({ name: 'x3d-cpp node ecmascript host' })) {
  host.serve();
} else {
  process.stderr.write('node_host: the runtime does not speak this version of the Script host wire\n');
  process.exitCode = 1;
}

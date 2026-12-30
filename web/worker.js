// SPDX-License-Identifier: GPL-3.0-only
import createMiaCode from './miacode.mjs';
const engine = createMiaCode();
onmessage = async ({data:{seq,request}}) => {
  try {
    const wasm = await engine;
    const json = JSON.stringify(request), bytes = wasm.lengthBytesUTF8(json) + 1;
    const ptr = wasm._malloc(bytes);
    if (!ptr) throw Error('Insufficient WebAssembly memory');
    let reply;
    try {
      wasm.stringToUTF8(json,ptr,bytes);
      reply = JSON.parse(wasm.UTF8ToString(wasm._mia_request(ptr)));
    } finally { wasm._free(ptr); }
    postMessage({seq,reply});
  } catch(e) { postMessage({seq,error:String(e)}); }
};

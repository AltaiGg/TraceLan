const fs = require('fs'), assert = require('assert'), vm = require('vm');
const {execFileSync} = require('child_process');
const ts = require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
function load(name) {
  const util = {
    TextEncoder: class { encodeInto(s) { return new TextEncoder().encode(s); } },
    TextDecoder: {create: (enc,opt) => ({decodeWithStream: b => new TextDecoder(enc,opt).decode(b)})}
  };
  const ctx = {exports:{},require:()=>({util})};
  const src = fs.readFileSync('entry/src/main/ets/common/'+name+'.ets','utf8');
  vm.runInNewContext(ts.transpileModule(src,{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,ctx);
  return ctx.exports;
}
const {probeRequest, ProbeResponseStream} = load('ProbeFrame');
const {boardAccessRows} = load('NetworkMath');
function exchange(body, status, mode='connected') {
  const input = probeRequest(11,255,body);
  const wire = execFileSync(process.argv[2],[mode],{input:Buffer.from(input)});
  let response;
  for (const chunk of [1,20,244,wire.length]) {
    const stream = new ProbeResponseStream(11,255);
    for (let pos=0;pos<wire.length;pos+=chunk) {
      response = stream.feed(Uint8Array.from(wire.subarray(pos,pos+chunk)),pos);
      if (pos+chunk<wire.length) assert.strictEqual(response,undefined);
    }
    assert.strictEqual(response.status,status);
    if(status) assert(!response.payload.includes('192.168.'));
  }
  return status ? null : boardAccessRows(response.payload);
}
const rows = exchange('{"n":8}',0);
assert.equal(rows.length,8);
rows.forEach((r,i)=>assert.deepStrictEqual({...r},{ip:'192.168.98.'+(10-i),mask:'255.255.252.0',gw:'192.168.99.1',uptime:110-i}));
assert.equal(exchange('{"n":1}',0).length,1);
assert.equal(exchange('{"n":8}',0,'reset').length,0);
exchange('{"n":8}',4,'offline');
for(const bad of ['{}','{"n":0}','{"n":9}','{"n":1.2}','{"n":"2"}','{"n":true}','{"n":1,"n":2}','{"n":2,"x":0}']) exchange(bad,1);
console.log('PASS: ArkTS request through C history dispatch to fragmented ArkTS response, reset and rejection');

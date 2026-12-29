const fs=require('fs'),vm=require('vm'),assert=require('assert');const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');const util={TextEncoder:class {encodeInto(s){return new TextEncoder().encode(s);}},TextDecoder:{create:(encoding,options)=>({decodeWithStream:b=>new TextDecoder(encoding,options).decode(b)})}};const scope={exports:{},require:()=>({util})};vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/ProbeFrame.ets','utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);const {probeRequest:req,probeResponse:res}=scope.exports;
assert.deepEqual(Array.from(req(6,255,'{}')),[0xa5,6,255,2,0,123,125]);assert.equal(res(Uint8Array.from([0xa5,0x86,255,0,2,0,123,125]),6,255).payload,'{}');
const chinese=req(1,7,'{"name":"网络"}');assert.equal(chinese[3],new TextEncoder().encode('{"name":"网络"}').length);
for(let n=0;n<=4096;n++){const request=req(1,2,'x'.repeat(n));assert.equal(request.length,n+5);const response=new Uint8Array(n+6);response.set([0xa5,0x81,2,7,n&255,n>>8]);response.fill(120,6);const decoded=res(response,1,2);assert.equal(decoded.payload.length,n);assert.equal(decoded.status,7);}
for(const [cmd,seq] of [[0,1],[128,1],[1,-1],[1,256],[1.5,2]])assert.throws(()=>req(cmd,seq,'{}'));
assert.throws(()=>req(1,2,'x'.repeat(4097)));assert.throws(()=>res(Uint8Array.from([0xa5,0x81,2,0,2,0,0xc0,0xaf]),1,2));assert.throws(()=>res(Uint8Array.from([0xa5,0x81,3,0,0,0]),1,2));
console.log('PASS: ArkTS wire fixtures match firmware format, UTF-8 byte length, every payload size, command/sequence association and invalid UTF-8');
const Stream=scope.exports.ProbeResponseStream;
const wire=Uint8Array.from([0xa5,0x81,9,0,2,0,123,125]);
for(let split=1;split<wire.length;split++){
 const stream=new Stream(1,9);assert.equal(stream.feed(wire.slice(0,split),0),undefined);
 assert.equal(stream.feed(wire.slice(split),4999).payload,'{}');assert.equal(stream.used,0);assert(stream.data.every(x=>x===0));
}
for(const size of [1,20,244]){const stream=new Stream(1,9);let out;for(let i=0;i<wire.length;i+=size)out=stream.feed(wire.slice(i,i+size),10);assert.equal(out.payload,'{}');}
const timeout=new Stream(1,9);timeout.feed(wire.slice(0,2),10);assert.equal(timeout.expire(5009),false);assert.equal(timeout.expire(5010),true);assert(timeout.data.every(x=>x===0));
const rollback=new Stream(1,9);rollback.feed(wire.slice(0,1),10);assert.throws(()=>rollback.feed(wire.slice(1),9));
assert.throws(()=>new Stream(1,8).feed(wire,0));assert.throws(()=>new Stream(1,9).feed(Uint8Array.from([...wire,1]),0));
assert.throws(()=>new Stream(1,9).feed(Uint8Array.from([0xa5,0x81,9,0,1,0x10]),0));
console.log('PASS: production response stream: arbitrary splits, MTU chunks, deadline, rollback, association, overflow and buffer erasure');

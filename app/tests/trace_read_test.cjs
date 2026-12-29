const fs=require('fs'),vm=require('vm'),assert=require('assert');const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');const method=source.slice(source.indexOf('  private async pollTrace()'),source.indexOf('  private async stopTrace()'));
const scope={exports:{},util:{TextDecoder:{create:()=>({decodeWithStream:b=>new TextDecoder().decode(b)})}}};vm.runInNewContext(ts.transpileModule('export class Harness {'+method+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
function make(mode){const h=new scope.exports.Harness();let reads=0;const client={readCharacteristicValue:async c=>{reads++;if(mode==='disconnect'){h.client={};h.traceMessage='new session';}return {characteristicValue:new TextEncoder().encode(JSON.stringify({task:mode==='changed'&&reads>1?2:1,state:mode==='running'?1:2,count:2,error:mode==='error'?7:0,limited:false,reached:true,hop:c.index+1,kind:c.index===0||mode==='unreached'?0:1,ms:c.index===0?-1:12,source:c.index===0?'0.0.0.0':'223.5.5.5'})).buffer};}};Object.assign(h,{client,reading:false,traceTask:-1,traceRows:[],traceActive:true,scanCommand:async b=>({index:b[1]}),endTrace(){this.traceActive=false;},startRefresh(){}});return h;}
(async()=>{let h=make('normal');await h.pollTrace();assert.equal(h.traceRows.length,2);assert.equal(h.traceRows[0].kind,0);assert.equal(h.traceRows[0].ms,-1);assert.equal(h.traceRows[1].kind,1);assert.equal(h.traceActive,false);h=make('running');await h.pollTrace();assert.equal(h.traceActive,true);
{const reached=make('normal');await reached.pollTrace();assert(reached.traceMessage.includes('已收到目标响应'));}
h=make('unreached');await h.pollTrace();assert(h.traceMessage.includes('未收到目标响应'));
for(const mode of ['changed','error']){h=make(mode);await h.pollTrace();assert.equal(h.traceRows.length,0);assert.equal(h.traceActive,false);assert.equal(h.reading,false);assert(h.traceMessage.includes('未完成'));}
h=make('disconnect');await h.pollTrace();assert.equal(h.traceRows.length,0);
assert(h.reading&&h.traceActive);assert.equal(h.traceMessage,'new session');

console.log('PASS: production trace reader preserves unknown/target hops, active state and rejects task/session mismatch or device errors');})().catch(e=>{console.error(e);process.exitCode=1;});

async function queuedTrace(state, missingPage = false) {
  const h = make('normal');
  h.traceJob = 37;
  const requests = [];
  h.unifiedTransport = {
    async request(_client, _current, command, json) {
      assert.equal(command, 0x17);
      const request = JSON.parse(json);
      requests.push(request);
      assert.equal(request.job, 37);
      if (request.op === 'ack') return {status: 0};
      const result = state > 1 && !(missingPage && request.index === 1) ?
        {task: 8, state: state === 5 ? 3 : 2, count: 2, hop: request.index + 1, kind: request.index} : null;
      return {status: 0, payload: JSON.stringify({job: 37, state, position: 2, wait: 'hotspot', result})};
    }
  };
  await h.pollTrace();
  return {h, requests};
}
(async () => {
  const waiting = await queuedTrace(1);
  assert(waiting.h.traceActive);
  assert(waiting.h.traceMessage.includes('等待热点关闭'));
  assert.deepEqual(waiting.requests.map(r => r.op), ['read']);
  for (const state of [4, 5]) {
    const completed = await queuedTrace(state);
    assert.equal(completed.h.traceRows.length, 2);
    assert(!completed.h.traceActive);
    assert.deepEqual(completed.requests.map(r => [r.op, r.index]),
      [['read', 0], ['read', 1], ['ack', undefined]]);
  }
  const incomplete = await queuedTrace(4, true);
  assert(incomplete.h.traceMessage.includes('第 2 跳结果缺失'));
  assert.equal(incomplete.h.traceRows.length,1);
  assert.equal(incomplete.h.traceRows[0].hop,1);
  assert(!incomplete.h.traceActive);
  assert.deepEqual(incomplete.requests.map(r => r.op), ['read', 'read', 'ack']);
  console.log('PASS: queued trace waits, reads all pages before ACK, preserves cancelled rows and detects missing pages');
})().catch(e => { console.error(e); process.exitCode = 1; });

const fs=require('fs'),vm=require('vm'),assert=require('assert');const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');const method=source.slice(source.indexOf('  private async pollMtu()'),source.indexOf('  private endTrace()'));
const scope={exports:{},util:{TextDecoder:{create:()=>({decodeWithStream:b=>new TextDecoder().decode(b)})}}};vm.runInNewContext(ts.transpileModule('export class Harness {'+method+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
function make(mode){const h=new scope.exports.Harness();const page={task:1,state:2,error:0,passed:1500,failed:0,capped:true,inconclusive:false,inconsistent:false,probes:2,last_size:1500,last_kind:1,last_code:0,advertised_mtu:0};if(mode==='unknown')Object.assign(page,{passed:68,capped:false,inconclusive:true,last_kind:0});if(mode==='inconsistent')Object.assign(page,{capped:false,inconsistent:true});if(mode==='running')page.state=1;if(mode==='bad_cap')page.passed=1499;
const client={readCharacteristicValue:async()=>{if(mode==='disconnect')h.client={};return {characteristicValue:new TextEncoder().encode(JSON.stringify(page)).buffer};}};Object.assign(h,{client,reading:false,mtuTask:mode==='changed'?2:-1,mtuActive:true,mtuSummary:'',scanCommand:async()=>({}),endMtu(){this.mtuActive=false;},startRefresh(){}});return h;}
(async()=>{let h=make('cap');await h.pollMtu();assert(h.mtuSummary.includes('只证明至少可通过1500'));assert(h.mtuSummary.includes('最小明确分片响应大小：未收到'));assert.equal(h.mtuActive,false);h=make('unknown');await h.pollMtu();assert(h.mtuSummary.includes('结论不充分'));assert(h.mtuSummary.includes('超时未用于缩小上限'));h=make('inconsistent');await h.pollMtu();assert(h.mtuSummary.includes('不能形成可靠结论'));h=make('running');await h.pollMtu();assert.equal(h.mtuActive,true);
for(const mode of ['changed','bad_cap']){h=make(mode);await h.pollMtu();assert.equal(h.mtuSummary,'');assert(h.mtuMessage.includes('未完成'));assert.equal(h.mtuActive,false);assert.equal(h.reading,false);}h=make('disconnect');await h.pollMtu();assert.equal(h.mtuSummary,'');assert.equal(h.mtuMessage,undefined);
let state=1; const calls=[]; h=make('running'); h.mtuJob=40;
h.unifiedTransport={request:async(_,current,cmd,body)=>{
  assert(current());assert.equal(cmd,0x17);const {op,job}=JSON.parse(body);assert.equal(job,40);calls.push(op);
  return {status:0,payload:JSON.stringify({job,state,position:1,wait:'hotspot',result:state===4?
    {task:5,state:2,probes:4,passed:1500,capped:true}:null})};
}};
await h.pollMtu();assert(h.mtuMessage.includes('等待热点关闭'));assert(h.mtuActive);
state=4;await h.pollMtu();assert(h.mtuSummary.includes('1500'));assert(!h.mtuActive);
assert.deepEqual(calls,['read','read','ack']);
h=make('running');h.mtuJob=42;const badCalls=[];
h.unifiedTransport={request:async(_,current,cmd,body)=>{
  const {op,job}=JSON.parse(body);assert.equal(job,42);badCalls.push(op);
  return {status:0,payload:JSON.stringify({job,state:4,result:{task:1,state:2,passed:1499,capped:true}})};
}};
await h.pollMtu();
assert.deepEqual(badCalls,['read','ack']);
assert(!h.mtuActive);
assert.equal(h.mtuSummary,'');
assert(h.mtuMessage.includes('探测上限与测量结果不一致'));

h=make('running');h.mtuJob=41;
let finishRead;const commands=[];
h.unifiedTransport={request:async(_,current,cmd,body)=>{
  const {op,job}=JSON.parse(body);assert.equal(job,41);commands.push(op);
  if(op==='read') await new Promise(resolve=>{finishRead=resolve;});
  return {status:0,payload:JSON.stringify({job,state:1,position:1,wait:'hotspot'})};
}};
const inFlight=h.pollMtu();
await h.stopMtu();assert(h.mtuStopPending);assert.deepEqual(commands,['read']);
finishRead();await inFlight;
assert.deepEqual(commands,['read','cancel']);assert(!h.mtuStopPending);
for (const operation of ['pollMtu','stopMtu']) {
  for (const fail of [false,true]) {
    h=make('running');
    let finish;
    let oldReads=0;
    h.scanCommand=()=>new Promise((resolve,reject)=>{finish=()=>fail?reject(Error('old operation')):resolve({});});
    h.client.readCharacteristicValue=async()=>{oldReads++;return {};};
    const previous=h[operation]();
    h.client={};h.reading=true;h.mtuMessage='new session';
    finish();
    await previous;
    assert.equal(oldReads,0);
    assert(h.reading);
    assert.equal(h.mtuMessage,'new session');
  }
}
console.log('PASS: production MTU reader: capped lower bound, inconclusive/inconsistent wording, active state and task/session isolation');})().catch(e=>{console.error(e);process.exitCode=1;});

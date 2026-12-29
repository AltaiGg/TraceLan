const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');const method=source.slice(source.indexOf('  private async controlLldp('),source.indexOf('  private identitySource('));
const scope={exports:{},util:{TextDecoder:{create:()=>({decodeWithStream:b=>new TextDecoder().decode(b)})}}};
vm.runInNewContext(ts.transpileModule('export class Harness {'+method+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
function make(mode){const h=new scope.exports.Harness();let reads=0;const client={readCharacteristicValue:async c=>{reads++;return {characteristicValue:new TextEncoder().encode(JSON.stringify({generation:mode==='change'&&reads>1?2:1,count:mode==='empty'?0:1,evicted:0,field:c.field,value:(mode==='paged'||mode==='bad_offset')&&c.field===4?(c.offset?'second':'first'):'field'+c.field,
...(c.field===4&&!c.offset&&mode==='paged'?{next:5,truncated:true,source_truncated:false}:{}),
...(c.field===4&&!c.offset&&mode==='bad_offset'?{next:4}:{}),source:'02:00:00:00:00:01',age_ms:1000,remaining_ms:5000,listening:true,...(mode==='normal'&&c.field===0?{management_ipv6:'fe80:0000:0000:0000:0000:0000:0000:0007'}:{}),...(mode==='error'?{listen_error:7}:{})})).buffer};}};Object.assign(h,{client,reading:false,lldpBusy:false,lldpRows:[],foregroundBusy:()=>false,stopRefresh(){},startRefresh(){},scanCommand:async b=>({field:b[1],offset:b[2]})});return h;}
(async()=>{
let h=make('normal');await h.readLldp();assert.equal(h.lldpRows.length,1);assert.equal(h.lldpRows[0].fields.length,5);assert.equal(h.lldpRows[0].fields[4],'field4');assert.equal(h.lldpRows[0].managementV6,'fe80:0000:0000:0000:0000:0000:0000:0007');assert.equal(h.reading,false);assert.equal(h.lldpBusy,false);
h=make('empty');await h.readLldp();assert.equal(h.lldpRows.length,0);assert(h.lldpMessage.includes('0 个邻居'));
h=make('paged');await h.readLldp();assert.equal(h.lldpRows[0].fields[4],'firstsecond');assert.equal(h.lldpRows[0].truncated,false);
for(const mode of ['change','error','bad_offset']){h=make(mode);await h.readLldp();assert.equal(h.lldpRows.length,0);assert(h.lldpMessage.includes('未完成'));assert.equal(h.reading,false);assert.equal(h.lldpBusy,false);}
console.log('PASS: production LLDP reader: five-field snapshot, empty cache, generation mismatch, session change and device error discard partial data');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
  const h=make('normal');
  let release;
  const commands=[];
  h.scanCommand=async b=>{commands.push(Array.from(b));return {field:b[1]};};
  h.client.readCharacteristicValue=async()=>new Promise(resolve=>{release=resolve;});
  const read=h.readLldp();
  await new Promise(resolve=>setImmediate(resolve));
  await h.controlLldp(false);
  assert(h.lldpMessage.includes('等待当前蓝牙读取'));
  release({});
  await read;
  assert.deepEqual(commands,[[0,0],[2]]);
  assert(h.lldpMessage.includes('等待板端恢复过滤'));
  assert.equal(h.lldpRows.length,0);
  console.log('PASS: LLDP stop during a BLE read sends cancel before fetching more fields');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 for(const change of [{source:'02:00:00:00:00:02'},{protocol:'CDP'},{count:0},{count:9},{generation:-1}]){
  const h=make('normal'),read=h.client.readCharacteristicValue;
  h.client.readCharacteristicValue=async c=>{
   const data=JSON.parse(new TextDecoder().decode((await read(c)).characteristicValue));
   if(c.field===1)Object.assign(data,change);
   return {characteristicValue:new TextEncoder().encode(JSON.stringify(data)).buffer};
  };
  await h.readLldp();assert(h.lldpMessage.includes('未完成'));assert.equal(h.lldpRows.length,0);
 }
 const cleanup=source.slice(source.indexOf('  private closeCurrentClient()'),source.indexOf('  private armConnectTimeout()'));
 const env={exports:{}};
 vm.runInNewContext(ts.transpileModule('export class Cleanup {'+cleanup+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,env);
 for(const phase of ['listen','stop','cursor','page']){
  for(const fail of [false,true]){
   const h=make('normal');let release;
   const pending=()=>new Promise((resolve,reject)=>{release=()=>fail?reject(Error('lost')):resolve({})});
   h.lldpRows=[{source:'previous'}];h.lldpReadAt='previous';
   if(phase==='page')h.client.readCharacteristicValue=pending;else h.scanCommand=pending;
   h.startRefresh=()=>{throw Error('old refresh')};
   const action=['listen','stop'].includes(phase)?h.controlLldp(phase==='listen'):h.readLldp();
   await new Promise(resolve=>setImmediate(resolve));
   env.exports.Cleanup.prototype.closeCurrentClient.call(h);
   assert(!h.reading&&!h.lldpBusy&&!h.lldpRows.length&&h.lldpReadAt==='未读取');
   Object.assign(h,{client:{},reading:true,lldpBusy:true,lldpMessage:'new',lldpRows:[{source:'new'}]});
   release();await action;
   assert(h.reading&&h.lldpBusy&&h.lldpMessage==='new'&&h.lldpRows[0].source==='new');
  }
 }
 console.log('PASS: LLDP mixed sources, protocols and counts rejected; old commands and pages isolated after disconnect');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const h=make('paged'), calls=[];
 const read=h.client.readCharacteristicValue;
 let legacy=0;
 h.neighborsSupported=true;
 h.scanCommand=()=>{legacy++;throw Error('unexpected legacy')};
 h.unifiedTransport={async request(client,current,command,body){
  assert(current());assert.equal(command,24);
  const req=JSON.parse(body);calls.push(req);
  if(req.op==='read')return {status:0,payload:new TextDecoder().decode((await read(req)).characteristicValue)};
  return {status:0,payload:JSON.stringify({listening:req.op!=='stop',listen_error:0})};
 }};
 await h.controlLldp(true);assert(h.lldpListening);
 await h.readLldp();assert.equal(h.lldpRows[0].fields[4],'firstsecond');
 assert.deepEqual(calls.at(-1),{op:'read',index:0,field:4,offset:5});
 await h.controlLldp(false);assert.equal(calls.at(-1).op,'stop');
 h.unifiedTransport.request=async()=>{throw Error('timeout')};
 await h.controlLldp(true);assert(h.lldpMessage.includes('timeout'));assert.equal(legacy,0);
 console.log('PASS: unified neighbor listener, paged reads and stop without replay through legacy characteristic');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
  for (const fail of [false,true]) {
    const h=make('normal');
    let release;
    let reads=0;
    h.accessGeneration=1;
    h.scanCommand=()=>new Promise((resolve,reject)=>{
      release=()=>fail?reject(Error('old cursor')):resolve({field:0});
    });
    h.client.readCharacteristicValue=async()=>{reads++;return {};};
    const pending=h.readLldp();
    h.accessGeneration=2;
    h.lldpMessage='new access';
    release();
    await pending;
    assert.equal(reads,0);
    assert.equal(h.lldpMessage,'new access');
    assert(!h.reading&&!h.lldpBusy);
  }
  console.log('PASS: Ethernet access changes during a legacy cursor prevent more reads and preserve the new notice');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
  for (const start of [true,false]) {
    for (const fail of [true,false]) {
      const h=make('normal');
      let release;
      h.accessGeneration=1;
      h.scanCommand=()=>new Promise((resolve,reject)=>{
        release=()=>fail?reject(Error('old control')):resolve({});
      });
      const pending=h.controlLldp(start);
      Object.assign(h,{accessGeneration:2,lldpMessage:'new access',lldpRows:[{source:'new'}]});
      release();
      await pending;
      assert.equal(h.lldpMessage,'new access');
      assert.equal(h.lldpRows[0].source,'new');
      assert(!h.reading&&!h.lldpControlIo);
    }
  }
  console.log('PASS: late LLDP start and stop acknowledgements preserve the new Ethernet access');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
  const h=make('normal');
  const commands=[];
  let release;
  h.accessGeneration=1;
  h.scanCommand=async bytes=>{
    commands.push(Array.from(bytes));
    return {field:bytes[1]};
  };
  h.client.readCharacteristicValue=async()=>new Promise(resolve=>{release=resolve;});
  const pending=h.readLldp();
  await new Promise(resolve=>setImmediate(resolve));
  await h.controlLldp(false);
  assert(h.lldpStopPending);
  h.accessGeneration=2;
  h.lldpMessage='new access';
  release({});
  await pending;
  assert.deepEqual(commands,[[0,0]]);
  assert.equal(h.lldpMessage,'new access');
  assert(!h.lldpStopPending&&!h.lldpBusy&&!h.reading);
  console.log('PASS: pending LLDP stop is dropped when Ethernet access changes during a read');
})().catch(e=>{console.error(e);process.exitCode=1;});

const fs=require('fs'),vm=require('vm'),assert=require('assert');const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');const method=source.slice(source.indexOf('  private async pollDhcp()'),source.indexOf('  private async controlLldp('));
const scope={exports:{},util:{TextDecoder:{create:()=>({decodeWithStream:b=>new TextDecoder().decode(b)})}}};vm.runInNewContext(ts.transpileModule('export class Harness {'+method+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
function make(mode){const h=new scope.exports.Harness();let reads=0;const client={readCharacteristicValue:async c=>{reads++;return {characteristicValue:new TextEncoder().encode(JSON.stringify({task:mode==='changed'&&reads>1?2:1,state:mode==='running'||(mode==='transition'&&reads===1)?1:mode==='final_mismatch'&&reads>1?3:2,count:mode==='empty'?0:mode==='invalid_count'?9:2,error:mode==='error'?7:0,limited:false,...(mode==='empty'||(mode==='missing'&&reads>1)?{}:{server:'192.168.1.'+(['duplicate','sameServer','mixedCaseDuplicate'].includes(mode)?1:c.index+1), ...(mode==='invalidMac'?{source_mac:'bad'}:mode==='mixedCaseDuplicate'?{source_mac:c.index===0?'aa:bb:cc:dd:ee:ff':'AA:BB:CC:DD:EE:FF'}:mode==='sameServer'||(c.index===0&&mode!=='duplicate')?{source_mac:'02:09:08:07:06:0'+(5+c.index)}:{})})})).buffer};}};Object.assign(h,{client,reading:false,dhcpTask:-1,dhcpRows:[],dhcpActive:true,scanCommand:async b=>({index:b[1]}),endDhcp(){this.dhcpActive=false;},startRefresh(){}});return h;}
(async()=>{let h=make('normal');await h.pollDhcp();assert.equal(h.dhcpRows.length,2);assert.equal(h.dhcpRows[0].source_mac,'02:09:08:07:06:05');assert.equal(h.dhcpRows[1].source_mac,undefined);assert.equal(h.dhcpActive,false);h=make('sameServer');await h.pollDhcp();assert.equal(h.dhcpRows.length,2);assert.equal(h.dhcpRows[0].server,h.dhcpRows[1].server);h=make('empty');await h.pollDhcp();assert.equal(h.dhcpRows.length,0);assert(h.dhcpMessage.includes('0 条 Offer'));h=make('running');await h.pollDhcp();assert.equal(h.dhcpActive,true);
for(const mode of ['changed','error','invalid_count','missing','duplicate','mixedCaseDuplicate','invalidMac','final_mismatch']){h=make(mode);await h.pollDhcp();assert.equal(h.dhcpRows.length,0);assert.equal(h.dhcpActive,false);assert.equal(h.reading,false);assert(h.dhcpMessage.includes('未完成'));}
console.log('PASS: production DHCP reader: multiple/zero Offers, collecting state, task/session mismatch, device error, malformed count and missing or duplicate Offer');})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
  const h=make('running');
  let release;
  const commands=[];
  h.scanCommand=async bytes=>{commands.push(Array.from(bytes));return {index:bytes[1]};};
  const read=h.client.readCharacteristicValue;
  h.client.readCharacteristicValue=async characteristic=>{
    await new Promise(resolve=>{release=resolve;});
    return read(characteristic);
  };
  const poll=h.pollDhcp();
  await Promise.resolve();
  await h.stopDhcp();
  assert(h.dhcpMessage.includes('等待当前蓝牙读取'));
  release();
  await poll;
  assert.deepEqual(commands,[[3,0],[2]]);
  assert.equal(h.dhcpMessage,'正在取消');
  console.log('PASS: DHCP cancel requested during an Offer read is sent before requesting the next page');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
  const h=make('transition');
  await h.pollDhcp();
  assert.equal(h.dhcpRows.length,0);
  assert(h.dhcpActive);
  assert(h.dhcpMessage.includes('重新读取最终 Offer'));
  await h.pollDhcp();
  assert.equal(h.dhcpRows.length,2);
  assert.equal(h.dhcpActive,false);
  console.log('PASS: DHCP retries when collection ends between pages and rejects inconsistent terminal pages');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const code=source.slice(source.indexOf('  private endDhcp()'),source.indexOf('  private lldpStopPending'))+
   source.slice(source.indexOf('  private closeCurrentClient()'),source.indexOf('  private armConnectTimeout()'));
 const timers=[];
 const env={exports:{},setInterval(){throw Error('late timer')},clearInterval(id){timers.push(id)}};
 vm.runInNewContext(ts.transpileModule('export class Session {'+code+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,env);
 for(const phase of ['start','cursor','read','stop']){
  for(const fail of [false,true]){
   const app=new env.exports.Session();
   let finish,reads=0;
   const pending=()=>new Promise((resolve,reject)=>{finish=()=>fail?reject(Error('lost')):resolve({})});
   Object.assign(app,{client:{readCharacteristicValue(){reads++;return pending()}},dhcpActive:phase!=='start',
    dhcpTimer:phase==='start'?-1:19,foregroundBusy:()=>false,stopRefresh(){},startRefresh(){throw Error('stale refresh')},
    scanCommand:phase==='read'?async()=>({}):pending});
   const action=phase==='start'?app.beginDhcp():phase==='stop'?app.stopDhcp():app.pollDhcp();
   await new Promise(resolve=>setImmediate(resolve));assert(app.dhcpIo&&app.reading);
   app.closeCurrentClient();
   assert(!app.dhcpIo&&!app.reading&&!app.dhcpActive&&app.dhcpTimer===-1);
   assert(app.dhcpMessage.includes('未确认'));
   Object.assign(app,{client:{},reading:true,dhcpIo:true,dhcpActive:true,dhcpTimer:20,dhcpMessage:'new',dhcpRows:[{server:'new'}]});
   finish();await action;
   assert.equal(reads,phase==='read'?1:0);assert.equal(app.dhcpMessage,'new');
   assert(app.reading&&app.dhcpIo&&app.dhcpActive&&app.dhcpTimer===20);
   assert.equal(app.dhcpRows[0].server,'new');
  }
 }
 assert.deepEqual(timers,[19,19,19,19,19,19]);
 console.log('PASS: disconnect clears DHCP locks and polling; old start, cursor, read and stop completions leave next session intact');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const methods=source.slice(source.indexOf('  private endDhcp()'),source.indexOf('  private lldpStopPending'));
 const ctx={exports:{},setInterval:()=>1,clearInterval(){}};
 vm.runInNewContext(ts.transpileModule('export class Offers {'+methods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,ctx);
 const h=new ctx.exports.Offers(),calls=[];
 let legacy=0,task=77;
 Object.assign(h,{client:{},dhcpSupported:true,stopRefresh(){},startRefresh(){},foregroundBusy:()=>false,
  scanCommand(){legacy++},unifiedTransport:{async request(client,current,cmd,body){
   assert.equal(cmd,17);assert(current());const req=JSON.parse(body);calls.push(req);
   return {status:0,payload:JSON.stringify({task,state:req.op==='read'?2:1,count:2,limited:false,error:0,server:'192.168.11.'+(1+(req.index||0))})};
  }}});
 await h.beginDhcp();await h.pollDhcp();
 assert.deepEqual(calls,[{},{op:'read',task:77,index:0},{op:'read',task:77,index:1}]);
 assert.equal(h.dhcpRows.length,2);assert(!h.dhcpActive);
 h.dhcpSwitchNote="上一轮交换机记录";
 await h.beginDhcp();assert.equal(h.dhcpSwitchNote,"");await h.stopDhcp();assert.deepEqual(calls.at(-1),{op:'cancel',task:77});
 task++;await h.pollDhcp();assert(!h.dhcpActive&&h.dhcpMessage.includes('回执无效'));
 h.unifiedTransport.request=async()=>{throw Error('timeout')};
 const previousOrigin=h.dhcpOrigin;
 h.dhcpSwitchNote="保留上次证据";
 await h.beginDhcp();assert(!h.dhcpActive&&h.dhcpMessage.includes('timeout'));assert.equal(legacy,0);
 assert.equal(h.dhcpOrigin,previousOrigin);
 assert.equal(h.dhcpSwitchNote,"保留上次证据");
 assert(h.dhcpMessage.includes('下方为上一次探测记录'));
 console.log('PASS: unified DHCP starts once, binds reads and cancellation to task, rejects changed task and avoids fallback on timeout');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 for(const mode of ['replace','more','wrongPage','terminalChange','stable','legacy']){
  const h=make('normal');h.dhcpRows=[{server:'previous'}];
  const read=h.client.readCharacteristicValue;
  h.client.readCharacteristicValue=async c=>{
   const packet=await read(c);
   const page=JSON.parse(new TextDecoder().decode(packet.characteristicValue));
   page.state=mode==='terminalChange'?2:1;
   if(mode!=='legacy'){
    page.index=mode==='wrongPage'?0:c.index;
    page.revision=mode==='replace'||mode==='terminalChange'?1+c.index:1;
   }
   if(mode==='more')page.count+=c.index;
   return {characteristicValue:new TextEncoder().encode(JSON.stringify(page)).buffer};
  };
  await h.pollDhcp();
  if(mode==='stable')assert.equal(h.dhcpRows.length,2);
  else assert.equal(h.dhcpRows[0].server,'previous');
  if(mode==='terminalChange'||mode==='wrongPage')assert(!h.dhcpActive&&h.dhcpMessage.includes('未完成'));
  else assert(h.dhcpActive);
  if(mode==='replace'||mode==='more')assert(h.dhcpMessage.includes('重新读取'));
  if(mode==='legacy')assert(h.dhcpMessage.includes('最终结果'));
 }
 console.log('PASS: Offer pages reject out-of-order or mixed snapshots and defer multi-row legacy views until completion');
})().catch(e=>{console.error(e);process.exitCode=1;});

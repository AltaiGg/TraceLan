const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const helper={exports:{}};vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/ManagementCheck.ets','utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,helper);const {managementStart,managementPage,managementLabel}=helper.exports;
assert(helper.exports.managementInference([{...fullPage(5),status:6,elapsed:-1}]).includes('暂无成功检测证据'));
assert(helper.exports.managementInference([{...fullPage(0),status:4}]).includes('网线'));
assert(helper.exports.managementInference([{...fullPage(5),status:3},fullPage(6)]).includes('不能判定设备离线'));
assert(helper.exports.managementInference([{...fullPage(3),status:4,note:'dns_tcp_required'}]).includes('不能直接判定'));
assert(helper.exports.managementFailure(3).includes('忙'));assert(helper.exports.managementFailure(2).includes('更新'));
assert.equal(JSON.stringify(managementStart(' 192.168.001.1 ','80，443')),JSON.stringify({op:'start',ip:'192.168.1.1',ports:[80,443]}));assert.equal(managementStart('192.168.1.1','').ports.length,0);
for(const ports of ['0','65536','80,80','80,','1.2','1,2,3,4,5,6,7,8,9'])assert.throws(()=>managementStart('192.168.1.1',ports));for(const ip of ['127.0.0.1','0.0.0.1','224.0.0.1','1.2.3','256.1.1.1','x'])assert.throws(()=>managementStart(ip,''));
function page(i=0,state=2){return {task:7,state,done:3,total:3,error:0,ms:3000,target:'192.168.1.1',local:'192.168.1.2',mask:'255.255.255.0',gw:'192.168.1.1',index:i,kind:i?2:1,port:i===1?80:i===2?443:0,status:i===1?2:1,code:i===1?111:0,elapsed:i?3:2000};}
for(const [field,value] of [['task',8],['state',0],['elapsed',-2],['total',10],['status',6],['index',1],['target','bad']])assert.throws(()=>managementPage(JSON.stringify({...page(),[field]:value}),7,0));
assert(managementLabel(page(1)).includes('目标拒绝连接'));assert(!managementLabel({...page(),status:3}).includes('离线'));assert(managementLabel({...page(),elapsed:0}).includes('<1 ms'));
const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');const methods=source.slice(source.indexOf('  private endManagement()'),source.indexOf('  private async openRtsp()'));
const recheck = source.slice(source.indexOf('  private async recheckDevice('), source.indexOf('  private calculateSubnet('));
const scope={exports:{},...helper.exports,setInterval:()=>1,clearInterval:()=>{}};vm.runInNewContext(ts.transpileModule('export class Harness {'+methods+recheck+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
function fullPage(i=0,state=2){return {...page(i,state),base:5,static:false,dns_server:'192.168.1.1',total:8,done:8,kind:i<5?i+3:i===5?1:2,port:i===6?80:i===7?443:0,status:1,elapsed:i<2?0:50};}
assert.equal(managementStart('', '', true).ip,'0.0.0.0');assert.equal(managementStart('192.168.1.1','80',true).full,true);assert.throws(()=>managementStart('', '80',true));
for(let i=0;i<8;i++)assert.equal(managementPage(JSON.stringify(fullPage(i)),7,i).index,i);
assert.throws(()=>managementPage(JSON.stringify({...fullPage(),static:undefined}),7,0));
assert(managementLabel({...fullPage(3),status:4,note:'dns_tcp_required'}).includes('结果不充分'));assert(!managementLabel({...fullPage(3),status:4,note:'dns_tcp_required'}).includes('解析成功'));
assert(managementLabel({...fullPage(5),status:6,elapsed:-1,note:'no_management_target'}).includes('未指定管理目标'));
function make(mode='normal'){
 const h=new scope.exports.Harness(),client={};let calls=[];
 Object.assign(h,{client,reading:false,managementActive:true,managementGeneration:0,managementReading:false,managementTask:7,managementTotal:3,managementBase:0,managementDns:'',managementStatic:false,managementFull:false,managementSubmittedIp:'192.168.1.1',managementSubmittedPorts:[80,443],managementNetwork:'192.168.1.2/255.255.255.0/192.168.1.1',managementTimer:-1,managementRows:[],managementStopRequested:false,managementFinalRefreshes:0,managementIp:'192.168.1.1',managementPorts:'80,443',foregroundBusy:()=>false,stopRefresh(){},startRefresh(){}});
 if(mode.startsWith('full'))Object.assign(h,{managementBase:5,managementDns:'192.168.1.1',managementStatic:false,managementTotal:8,managementFull:true});
 h.unifiedTransport={request:async(c,current,command,payload)=>{assert.equal(c,client);assert.equal(command,0x16);const op=JSON.parse(payload);calls.push(op);let p=page(op.index||0,mode==='running'||op.op==='start'||op.op==='stop'?1:2);if(mode.startsWith('full'))p=fullPage(op.index||0,op.op==='start'||op.op==='stop'?1:2);if(mode==='fullSkip'){if(p.index<2)Object.assign(p,{status:4,code:100});else Object.assign(p,{status:6,elapsed:-1,note:'prerequisite_missing'});}if(mode==='fullDns'&&op.index===1)p.dns_server='192.168.1.9';if(mode==='fullStatic'&&op.index===1)p.static=true;if(mode==='task')p.task=8;if(mode==='network')p.gw='192.168.1.9';if(mode==='port'&&op.index===1)p.port=22;if(mode==='disconnect')h.client={};if(mode==='partial'&&op.index===0)Object.assign(p,{state:1,status:0,elapsed:-1});return {status:mode==='error'?6:0,payload:JSON.stringify(p)};}};
 return {h,calls};
}
(async()=>{
 let {h}=make('fullSkip');await h.pollManagement();assert.equal(h.managementActive,false);assert(h.managementMessage.includes('跳过 6 项'));
({h}=make('full'));await h.pollManagement();assert.equal(h.managementRows.length,8);assert.equal(h.managementActive,false);
for(const mode of ['fullDns','fullStatic']){({h}=make(mode));await h.pollManagement();assert.equal(h.managementRows.length,0);assert(h.managementMessage.includes('未确认'));}
({h}=make('full'));h.managementActive=false;await h.beginManagement();assert(h.managementActive&&h.managementBase===5);assert(h.managementOrigin.includes('同轮体检'));
 ({h}=make());await h.pollManagement();assert.equal(h.managementRows.length,3);assert.equal(h.managementActive,false);assert(h.managementMessage.includes('检测结束'));
 ({h}=make('running'));await h.pollManagement();assert.equal(h.managementActive,true);
 for(const mode of ['task','network','port','disconnect','error']){({h}=make(mode));await h.pollManagement();assert.equal(h.managementRows.length,0);assert(h.managementMessage.includes('未确认'));assert.equal(h.managementActive,false);assert.equal(h.reading,false);}
 ({h}=make('partial'));await h.pollManagement();assert.equal(h.managementActive,true);assert.equal(h.managementRows.length,0);assert(h.managementMessage.includes('完整结果'));await h.pollManagement();await h.pollManagement();assert.equal(h.managementActive,false);assert(h.managementMessage.includes('未确认'));
 let test=make('running');h=test.h;h.reading=true;await h.stopManagement();assert(h.managementStopRequested);assert.equal(test.calls.length,0);h.reading=false;await h.pollManagement();assert.equal(test.calls[0].op,'stop');assert(h.managementActive&&!h.managementStopRequested);
 test=make();h=test.h;h.managementActive=false;await h.beginManagement();assert(h.managementActive);assert.equal(h.managementSubmittedPorts.join(','),'80,443');assert(h.managementOrigin.includes('192.168.1.2/255.255.255.0'));
 test=make();h=test.h;h.managementActive=false;h.managementIp='bad';await h.beginManagement();assert.equal(test.calls.length,0);assert(h.managementMessage.includes('未执行'));assert(!h.managementMessage.includes('断开蓝牙'));
 test=make();h=test.h;let release;let pollCurrent;h.unifiedTransport.request=(_client,current)=>{pollCurrent=current;return new Promise(r=>release=r);};const old=h.pollManagement();assert(pollCurrent());h.endManagement();assert(!pollCurrent());h.managementTask=99;h.managementActive=true;h.reading=true;h.managementMessage='NEW_SESSION';release({status:0,payload:JSON.stringify(page())});await old;assert.equal(h.managementMessage,'NEW_SESSION');assert.equal(h.managementActive,true);assert.equal(h.reading,true);
 test = make();
 h = test.h;
 h.managementActive = false;
 h.hotspotBusy = true;
 await h.beginManagement();
 assert.equal(test.calls.length, 0);
 assert(h.managementMessage.includes('等待切换完成'));
 h.hotspotBusy = false;
 await h.beginManagement();
 assert.equal(test.calls.length, 1);
 assert(h.managementActive);
 test = make();
 h = test.h;
 Object.assign(h, { bluetoothConnected: true, managementActive: false, managementFull: true, reading: true });
 const device = { ip: '192.168.1.9', port: 8443 };
 const submitted = [];
 h.unifiedTransport.request = async (_, current, command, payload) => {
   assert(current());
   assert.equal(command, 0x16);
   submitted.push(JSON.parse(payload));
   return { status: 0, payload: JSON.stringify({ ...page(0, 1), target: device.ip, done: 0, total: 2 }) };
 };
 await h.recheckDevice(device);
 assert.equal(submitted.length, 0);
 assert(h.storageMessage.includes('稍后复查'));
 h.reading = false;
 h.hotspotOn = true;
 await h.recheckDevice(device);
 assert.equal(submitted.length, 0);
 h.hotspotOn = false;
 await h.recheckDevice(device);
 assert.deepEqual(submitted, [{ op: 'start', ip: device.ip, ports: [8443] }]);
 assert.equal(h.selectedPage, 3);
 assert.equal(h.selectedTool, 11);
 assert.equal(h.managementActive, true);
 console.log('PASS: saved device recheck sends only its stored address and port and opens the management results');
 console.log('PASS: production management UI: input bounds, result/port/source/session isolation, stop sequencing, partial-final retry, startup provenance and fact wording');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async () => {
  for (const cancelled of [false, true]) {
    const {h} = make('full');
    Object.assign(h, {queuedHealthSupported: true, managementActive: false, hotspotOn: true});
    const commands = [];
    let waiting = true;
    h.unifiedTransport.request = async (_client, current, command, payload) => {
      assert(current());
      assert.equal(command, 0x17);
      const request = JSON.parse(payload);
      commands.push(request);
      if (request.op === 'submit_health') {
        assert.equal(request.full, true);
        assert.deepEqual(request.ports, [80, 443]);
        return {status: 0, payload: JSON.stringify({job: 51, state: 1})};
      }
      assert.equal(request.job, 51);
      if (request.op !== 'read') return {status: 0};
      if (waiting) return {status: 0, payload: JSON.stringify({job: 51, state: 1, wait: 'hotspot', position: 2})};
      const page = fullPage(request.index, cancelled ? 3 : 2);
      if (cancelled && request.index > 2) Object.assign(page, {status: 0, elapsed: -1, done: 3});
      if (cancelled) page.done = 3;
      return {status: 0, payload: JSON.stringify({job: 51, state: cancelled ? 5 : 4, result: page})};
    };
    await h.beginManagement();
    assert.equal(h.healthJob, 51);
    await h.pollManagement();
    assert(h.managementMessage.includes('等待热点关闭'));
    if (cancelled) await h.stopManagement();
    waiting = false;
    await h.pollManagement();
    assert.equal(h.managementRows.length, 8);
    assert.equal(h.managementActive, false);
    assert(h.managementOrigin.includes('同轮体检'));
    assert(h.managementMessage.includes(cancelled ? '已取消 · 3/8' : '检测结束 · 8/8'));
    assert.deepEqual(commands.slice(-9).map(request => request.index), [0,1,2,3,4,5,6,7,undefined]);
    assert.equal(commands.at(-1).op, 'ack');
  }
  console.log('PASS: queued health submits during hotspot, waits, cancels, verifies result provenance and acknowledges after the final page');
})().catch(error => {console.error(error); process.exitCode = 1;});

(async () => {
  for (const terminal of [2, 3]) {
    const {h} = make();
    const saved = [];
    Object.assign(h, {managementDeviceId: 17, managementTotal: 2, managementSubmittedPorts: [80],
      localStore: {async saveDeviceCheck(value) { saved.push(value); }, async devices() { return []; }}});
    h.unifiedTransport.request = async (_client, _current, _command, payload) => {
      const request = JSON.parse(payload);
      return {status: 0, payload: JSON.stringify({...page(request.index, terminal), total: 2, done: 2})};
    };
    await h.pollManagement();
    assert.equal(saved.length, terminal === 2 ? 1 : 0);
    if (saved.length) {
      assert.equal(saved[0].deviceId, 17);
      assert.equal(saved[0].port, 80);
      assert.equal(saved[0].network, '192.168.1.2/255.255.255.0/192.168.1.1');
      assert(saved[0].summary.includes('TCP 80：目标拒绝连接'));
    }
  }
  console.log('PASS: device recheck persists only a completed result with the stored ID and verified port/network');
})().catch(error => {console.error(error); process.exitCode = 1;});

(async () => {
  const h = new scope.exports.Harness();
  const pending = [];
  Object.assign(h, { deviceRequest:0, deviceLimit:25, favoritesOnly:false,
    localStore:{devices:(fav,n)=>new Promise((resolve,reject)=>pending.push({fav,n,resolve,reject}))}});
  const old = h.loadDevices(false,50), latest = h.loadDevices(true,25);
  assert.deepEqual(pending.map(x=>[x.fav,x.n]), [[false,51],[true,26]]);
  pending[1].resolve([{id:1}]); await latest;
  pending[0].resolve([{id:2}]); await old;
  assert(h.favoritesOnly && h.deviceLimit===25 && h.deviceRows[0].id===1);
  const failed = h.loadDevices(false,25);
  pending[2].reject(Error('busy')); await failed;
  assert(h.favoritesOnly && h.deviceRows[0].id===1 && h.storageMessage.includes('busy'));
  const filter = h.loadDevices(false,50);
  const refresh = h.loadDevices();
  assert.deepEqual(pending.slice(3).map(x=>[x.fav,x.n]), [[false,51],[false,51]]);
  assert(h.devicesLoading);
  pending[3].resolve([{id:3}]); await filter;
  assert(h.devicesLoading);
  pending[4].resolve([{id:4}]); await refresh;
  assert(!h.devicesLoading);
  assert(!h.favoritesOnly && h.deviceLimit===50 && h.deviceRows[0].id===4);
})().catch(error=>{console.error(error);process.exitCode=1;});

(async () => {
  const {h} = make('full');
  Object.assign(h, {queuedHealthSupported: true, managementActive: false});
  const commands = [];
  h.unifiedTransport.request = async (_client, current, command, payload) => {
    assert(current());
    assert.equal(command, 0x17);
    const request = JSON.parse(payload);
    commands.push(request.op);
    if (request.op === 'submit_health') {
      return {status: 0, payload: JSON.stringify({job: 51, state: 1})};
    }
    assert.equal(request.job, 51);
    if (request.op === 'read') {
      return {status: 0, payload: JSON.stringify({job: 51, state: 6, reason: 102})};
    }
    return {status: 0};
  };
  await h.beginManagement();
  await h.pollManagement();
  assert.match(h.managementMessage, /地址模式未确认/);
  assert.equal(h.managementActive, false);
  assert.equal(h.healthJob, 0);
  assert.deepEqual(commands, ['submit_health', 'read', 'ack']);
  console.log('PASS: queued health rejected at start reports address mode and acknowledges the job');
})().catch(error => {console.error(error);process.exitCode = 1;});

(async () => {
  const {h} = make('full');
  h.healthJob = 51;
  let release;
  let isCurrent;
  h.unifiedTransport.request = async (_client, current) => {
    isCurrent = current;
    return new Promise(resolve => { release = resolve; });
  };
  const pending = h.finishQueuedHealth(h.client, 51);
  assert.equal(isCurrent(), true);
  h.managementGeneration++;
  h.healthJob = 52;
  h.managementActive = true;
  h.managementMessage = '新任务正在执行';
  assert.equal(isCurrent(), false);
  release({status: 6});
  await pending;
  assert.equal(h.healthJob, 52);
  assert.equal(h.managementActive, true);
  assert.equal(h.managementMessage, '新任务正在执行');
  console.log('PASS: stale health acknowledgement leaves replacement task intact');
})().catch(error => {console.error(error);process.exitCode = 1;});

(async () => {
  const {h} = make('running');
  h.healthJob = 51;
  let release;
  let isCurrent;
  h.unifiedTransport.request = async (_client, current, command, payload) => {
    assert.equal(command, 0x17);
    assert.deepEqual(JSON.parse(payload), {op:'cancel', job:51});
    isCurrent = current;
    return new Promise(resolve => { release = resolve; });
  };
  const pending = h.stopManagement();
  assert(isCurrent());
  h.endManagement();
  Object.assign(h, {healthJob:52, managementActive:true, managementStopRequested:true, reading:true});
  assert(!isCurrent());
  release({status:0});
  await pending;
  assert(h.managementStopRequested && h.reading && h.managementActive);
  assert.equal(h.healthJob,52);
  console.log('PASS: stale cancellation cannot change a replacement health task');
})().catch(error => {console.error(error);process.exitCode=1;});

(async () => {
  const {h} = make('full');
  Object.assign(h, {queuedHealthSupported:true, managementActive:false});
  let reply;
  let isCurrent;
  h.unifiedTransport.request = async (_client, current) => {
    isCurrent = current;
    return new Promise(resolve => { reply = resolve; });
  };
  const pending = h.beginManagement();
  assert(isCurrent());
  h.endManagement();
  Object.assign(h, {healthJob:52, managementActive:true, reading:true, managementMessage:'新任务'});
  assert(!isCurrent());
  reply({status:0, payload:JSON.stringify({job:51, state:1})});
  await pending;
  assert.equal(h.healthJob,52);
  assert.equal(h.managementMessage,'新任务');
  assert(h.reading && h.managementActive);
  console.log('PASS: stale health submission cannot overwrite a replacement task');
})().catch(error => {console.error(error);process.exitCode=1;});

(async () => {
  const saveScope = {exports:{}};
  const saveMethod = source.slice(source.indexOf('  private async saveDevice()'), source.indexOf('  private async toggleFavorite('));
  vm.runInNewContext(ts.transpileModule('export class Editor {' + saveMethod + '}',
    {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText, saveScope);
  const editor = new saveScope.exports.Editor();
  const saves = [];
  let settle;
  Object.assign(editor, {
    editingDeviceId:23, deviceEditor:true, deviceIp:'192.168.1.5', devicePort:'443',
    deviceName:'交换机', deviceNote:'机房', ipBytes:value=>value.split('.').map(Number),
    getUIContext:()=>({getHostContext:()=>({})}), loadDevices:async()=>{},
    localStore:{open:async()=>{}, saveDevice:async row=>{
      saves.push(row);
      await new Promise((resolve,reject)=>{settle={resolve,reject};});
    }}
  });
  const first = editor.saveDevice();
  await editor.saveDevice();
  assert.equal(saves.length,1);
  assert(editor.savingDevice);
  settle.reject(new Error('endpoint conflict'));
  await first;
  assert(editor.deviceEditor && !editor.savingDevice);
  assert.equal(editor.editingDeviceId,23);
  assert.equal(editor.deviceNote,'机房');
  assert.match(editor.storageMessage,/保存设备失败/);
  editor.devicePort='8443';
  const retry=editor.saveDevice();
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(saves.length,2);
  assert.equal(saves[1].id,23);
  assert.equal(saves[1].port,8443);
  settle.resolve();
  await retry;
  assert(!editor.deviceEditor && !editor.savingDevice);
  assert.equal(editor.editingDeviceId,0);
  console.log('PASS: device editor blocks duplicate saves and preserves a failed draft for retry');
})().catch(error=>{console.error(error);process.exitCode=1;});

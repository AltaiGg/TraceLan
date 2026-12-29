const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');
const method=source.slice(source.indexOf('  private async scanCommand('),source.indexOf('  private ipBytes('));
const scope={exports:{},SERVICE_UUID:'service',ble:{GattWriteType:{WRITE:1}}};
vm.runInNewContext(ts.transpileModule('export class Harness {'+method+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
(async()=>{
const h=new scope.exports.Harness();let oldWrites=0,newWrites=0,resolveServices,resolveWrite;
const services=[{serviceUuid:'service',characteristics:[{characteristicUuid:'target'}]}];
const replacement={writeCharacteristicValue:async()=>{newWrites++;}};
h.client={getServices:()=>new Promise(r=>resolveServices=r),writeCharacteristicValue:async()=>{oldWrites++;}};
const pending=h.scanCommand([1],'target');h.client=replacement;resolveServices(services);
await assert.rejects(pending,/会话已变化/);assert.equal(oldWrites,0);assert.equal(newWrites,0);
h.client={getServices:async()=>services,writeCharacteristicValue:()=>{oldWrites++;return new Promise(r=>resolveWrite=r);}};
const sent=h.scanCommand([2],'target');await new Promise(setImmediate);h.client=replacement;resolveWrite();
await assert.rejects(sent,/执行结果未确认/);assert.equal(oldWrites,1);assert.equal(newWrites,0);
h.client={getServices:async()=>services,writeCharacteristicValue:async()=>{oldWrites++;}};
await h.scanCommand([3],'target');assert.equal(oldWrites,2);
console.log('PASS: production BLE command: no cross-session write, uncertain result after disconnect, normal write');
})().catch(e=>{console.error(e);process.exitCode=1;});

// Execute the real tool entry methods with no pairing API available.
const entryMethods=[['beginTerminal','pollTerminal'],['applyNetwork','pollConfig'],['beginSnmp','pollSnmp']].map(([a,b])=>source.slice(source.indexOf(`  private async ${a}(`),source.indexOf(`  private async ${b}(`))).join('\n');
const entryScope={exports:{},setInterval:()=>1,connection:{pairDevice:()=>{throw new Error('Pairing is forbidden for personal direct-connect mode');}}};
vm.runInNewContext(ts.transpileModule('export class Entries {'+entryMethods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,entryScope);
(async()=>{
 const h=new entryScope.exports.Entries();let calls=[];
 Object.assign(h,{client:{},foregroundBusy:()=>false,clearInterfaceWalk:()=>{},stopRefresh:()=>{},startRefresh:()=>{},reading:false,terminalPort:'22',terminalTarget:'192.168.1.1',terminalUuid:()=> 'terminal',ipBytes:s=>s.split('.').map(Number),scanCommand:async(b,u)=>{calls.push({b,u});},captureSource:()=>({}),recordSource:()=>{},snmpTarget:'192.168.1.1',snmpCommunity:'public',snmpOids:'1.3.6.1.2.1.1.1.0'});
 await h.beginTerminal();assert.equal(h.terminalActive,true);assert.equal(calls[0].u,'terminal');assert.equal(h.reading,false);
 calls=[];await h.applyNetwork(true);assert.equal(h.configActive,true);assert.deepEqual(Array.from(calls[0].b),[2]);assert.equal(h.reading,false);
 calls=[];await h.beginSnmp(false);assert.equal(h.snmpActive,true);assert.equal(h.snmpCommunity,'');assert.equal(calls.at(-1).b[0],4);assert.equal(h.reading,false);
 calls=[];h.terminalPort='0';h.terminalActive=false;await h.beginTerminal();assert.equal(calls.length,0);assert.equal(h.terminalActive,false);
 console.log('PASS: production terminal/config/SNMP entry points reach GATT without pairing; credential clearing and input rejection preserved');
})().catch(e=>{console.error(e);process.exitCode=1;});

const httpMethods=source.slice(source.indexOf('  private async beginHttp()'),source.indexOf('  private async beginNetworkTool'));
const httpScope={exports:{},util:{TextDecoder:{create:()=>({decodeWithStream:b=>Buffer.from(b).toString()})}}};
vm.runInNewContext(ts.transpileModule('export class Harness {'+httpMethods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,httpScope);
(async()=>{
  const h=new httpScope.exports.Harness(), commands=[];
  let release;
  Object.assign(h,{httpActive:true,httpTimer:-1,httpTask:-1,startRefresh(){},
    scanCommand:async b=>{commands.push(Array.from(b));return {};},
    client:{readCharacteristicValue:async()=>new Promise(resolve=>{release=resolve;})}});
  const reading=h.pollHttp();
  await Promise.resolve();
  await h.stopHttp();
  assert(h.httpMessage.includes('等待当前蓝牙读取'));
  release({characteristicValue:Buffer.from(JSON.stringify({task:1,state:1,ms:100}))});
  await reading;
  assert.deepEqual(commands,[[0],[4]]);
  assert(h.httpMessage.includes('正在取消'));
  h.client.readCharacteristicValue=async()=>({characteristicValue:Buffer.from(JSON.stringify({task:1,state:3,ms:200}))});
  await h.pollHttp();
  assert.equal(h.httpActive,false);
  assert(h.httpMessage.includes('已取消'));
  console.log('PASS: HTTP stop is deferred during a read and terminal cleanup stays local to HTTP');
})().catch(error=>{console.error(error);process.exitCode=1;});

(async()=>{
  for(const [tool,end,readOp,stopOp] of [
    ['Ssdp','private async beginMdns',3,2],['Mdns','private useMdns',5,4],['Batch','private async scan(preferred',3,2],['NetworkTool','private credentialAlias',0,2]
  ]){
    const methods=source.slice(source.indexOf('  private async poll'+tool),source.indexOf('  '+end));
    const runtime={exports:{},util:httpScope.util};
    vm.runInNewContext(ts.transpileModule('export class Harness {'+methods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,runtime);
    const h=new runtime.exports.Harness(), prefix=tool[0].toLowerCase()+tool.slice(1), commands=[];
    let release;
    Object.assign(h,{[prefix+'Active']:true,[prefix+'Task']:-1,networkToolKind:1,[prefix+'Cursor']:0,[prefix+'Part']:0,[prefix+'Rows']:[],
      scanCommand:async b=>{commands.push(b[0]);return {};},
      client:{readCharacteristicValue:async()=>new Promise(resolve=>{release=resolve;})}});
    const read=h['poll'+tool]();
    await Promise.resolve();
    await h['stop'+tool]();
    assert(h[prefix+'Message'].includes('等待当前蓝牙读取'));
    release({characteristicValue:Buffer.from(JSON.stringify({task:1,state:1,kind:1,ms:100,next:0,part:0,count:0,rows:[]}))});
    await read;
    assert.deepEqual(commands,[readOp,stopOp]);
    assert(h[prefix+'Message'].includes(tool==='NetworkTool'?'正在取消':'正在停止'));
    if(tool==='NetworkTool'){
      release=undefined;const oldRead=h.pollNetworkTool();await new Promise(setImmediate);assert(release);
      h.client={};h.reading=true;h.networkToolMessage='新连接';
      release({characteristicValue:Buffer.from(JSON.stringify({task:1,state:2,kind:1,value:'stale'}))});
      await oldRead;assert.equal(h.networkToolMessage,'新连接');assert(h.reading);
      h.reading=false;
      for (const fail of [false,true]) {
        h.reading=false;h.networkToolActive=true;
        let finishStop;
        h.scanCommand=()=>new Promise((resolve,reject)=>{
          finishStop=()=>fail?reject(Error('stale cancel')):resolve({});
        });
        const stopping=h.stopNetworkTool();
        h.client={};h.reading=true;h.networkToolIo=true;h.networkToolMessage='新任务';
        finishStop();await stopping;
        assert(h.reading&&h.networkToolIo&&h.networkToolMessage==='新任务');
      }
      h.reading=false;
      h.scanCommand=async()=>({});
      for (const [timestamp,stratum,valid] of [
        [0,1,'1970-01-01T00:00:00.000Z'],[2085978495,2,'2036-02-07T06:28:15.000Z'],
        [2085978496,2,'2036-02-07T06:28:16.000Z'],[4294967295,15,'2106-02-07T06:28:15.000Z'],
        [4294967296,1,false],[-1,2,false],[undefined,1,false],[1,0,false],[1,16,false]]) {
        h.networkToolActive=true;h.networkToolTask=-1;h.networkToolKind=3;h.networkToolTimer=-1;h.startRefresh=()=>{};
        h.client={readCharacteristicValue:async()=>({characteristicValue:Buffer.from(JSON.stringify({
          task:2,state:2,kind:3,ms:10,timestamp,stratum
        }))})};
        await h.pollNetworkTool();
        if(valid)assert(h.networkToolResult.includes(valid));
        if(!valid)assert(h.networkToolMessage.includes('响应数据无效'));
      }
      h.networkToolActive=true;h.networkToolTask=-1;h.networkToolResult='';
      h.client={readCharacteristicValue:async()=>({characteristicValue:Buffer.from(JSON.stringify({
        task:3,state:2,kind:1,ms:10,value:'WRONG_TOOL_PAYLOAD'
      }))})};
      await h.pollNetworkTool();
      assert(h.networkToolMessage.includes('回执无效'));
      assert.equal(h.networkToolResult,'');

    }
  }
  console.log('PASS: Batch Ping, SSDP, mDNS and network tools send pending cancellation after the current read');
})().catch(error=>{console.error(error);process.exitCode=1;});

const configMethods=source.slice(source.indexOf('  private async pollConfig()'),source.indexOf('  private async beginSnmp'));
const configScope={exports:{},util:httpScope.util};
vm.runInNewContext(ts.transpileModule('export class Harness {'+configMethods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,configScope);
(async()=>{
  for(const state of [1,5]){
    const app=new configScope.exports.Harness(), commands=[];
    let release;
    Object.assign(app,{configTask:-1,configActive:true,configChecking:true,configTimer:-1,
      client:{readCharacteristicValue:async()=>new Promise(resolve=>{release=resolve;})},
      scanCommand:async bytes=>{commands.push(bytes[0]);return {};}});
    const read=app.pollConfig();
    await Promise.resolve();
    await app.cancelConfig();
    assert(app.configCancelPending);
    release({characteristicValue:Buffer.from(JSON.stringify({task:1,state}))});
    await read;
    assert.deepEqual(commands,state===1?[0,3]:[0]);
    assert.equal(app.configCancelPending,false);
    assert(app.configMessage.includes(state===1?'正在取消':'正在应用'));
  }
  for (const [rollback,expected] of [[0,'更改接口前结束'],[1,'原配置已恢复'],[2,'恢复失败，错误码 9'],[undefined,'确认当前地址']]) {
    const app=new configScope.exports.Harness();
    Object.assign(app,{configTask:-1,configActive:true,configTimer:-1,startRefresh(){},scanCommand:async()=>({}),
      client:{readCharacteristicValue:async()=>({characteristicValue:Buffer.from(JSON.stringify({task:1,state:6,error:3,rollback,rollback_error:9}))})}});
    await app.pollConfig();
    assert(app.configMessage.includes(expected));
  }
  console.log('PASS: static configuration cancels after a read only while still in precheck');
})().catch(error=>{console.error(error);process.exitCode=1;});

const terminalMethods=source.slice(source.indexOf('  private async pollTerminal()'),source.indexOf('  private async beginHttp'));
const terminalScope={exports:{},util:{
  TextDecoder:httpScope.util.TextDecoder,TextEncoder:class {encodeInto(text){return new TextEncoder().encode(text);}}
}};
vm.runInNewContext(ts.transpileModule('export class Harness {'+terminalMethods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,terminalScope);
(async()=>{
  const h=new terminalScope.exports.Harness(), commands=[];
  let release;
  Object.assign(h,{terminalActive:true,terminalSession:-1,terminalCursor:0,terminalRaw:'',
    terminalUuid:()=> 'terminal',scanCommand:async b=>{commands.push(b[0]);return {};},
    client:{readCharacteristicValue:async()=>new Promise(resolve=>{release=resolve;})}});
  const read=h.pollTerminal();
  await new Promise(setImmediate);
  await h.closeTerminal();
  assert(h.terminalClosePending);
  release({characteristicValue:Buffer.from(JSON.stringify({state:2,session:1,hex:'',next:0,end:0}))});
  await read;
  assert.deepEqual(commands,[0,3]);
  assert.equal(h.terminalClosePending,false);
  assert.equal(h.terminalMessage,'正在断开');
  console.log('PASS: terminal disconnect requested during echo read is sent afterward');
})().catch(error=>{console.error(error);process.exitCode=1;});

(async()=>{
  const h=new terminalScope.exports.Harness();
  const output=Buffer.from('交换机\r\n','utf8');
  const replies=[output.subarray(0,2),output.subarray(2)];
  Object.assign(h,{terminalActive:true,terminalSession:-1,terminalCursor:0,terminalRaw:'',
    terminalUuid:()=> 'terminal',scanCommand:async()=>({}),
    client:{readCharacteristicValue:async()=>({characteristicValue:Buffer.from(JSON.stringify({
      state:2,session:1,hex:replies.shift().toString('hex'),next:0,end:0
    }))})}});
  await h.pollTerminal();
  await h.pollTerminal();
  assert.equal(h.terminalOutput,'交换机\n');
  console.log('PASS: terminal reconstructs UTF-8 characters split across BLE response pages');
})().catch(error=>{console.error(error);process.exitCode=1;});

(async()=>{
 const methods=source.slice(source.indexOf('  private confirmNetwork('),source.indexOf('  private async beginSnmp('))+
 source.slice(source.indexOf('  private closeCurrentClient()'),source.indexOf('  private armConnectTimeout()'));
 const ctx={exports:{},clearInterval(){},setInterval(){throw Error('stale timer')}};
 vm.runInNewContext(ts.transpileModule('export class Config {'+methods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,ctx);
 for(const op of ['applyNetwork','pollConfig','cancelConfig','confirmNetwork']){
  for(const failed of [false,true]){
   const h=new ctx.exports.Config();
   let finish,dialog,calls=0;
   Object.assign(h,{client:{},configActive:op==='pollConfig'||op==='cancelConfig',configChecking:true,
    getUIContext:()=>({showAlertDialog(d){dialog=d;}}),foregroundBusy:()=>false,stopRefresh(){},
    startRefresh(){throw Error('stale refresh')},scanCommand(){calls++;return new Promise((resolve,reject)=>{finish=()=>failed?reject(Error('lost')):resolve({});});}});
   const pending=h[op](true);
   h.closeCurrentClient();
   assert(!h.reading);
   h.client={};h.configMessage='new';h.reading=true;
   if(dialog){h.reading=false;dialog.secondaryButton.action();assert.equal(calls,0);continue;}
   assert.equal(calls,1);finish();await pending;
   assert.equal(h.configMessage,'new');assert(h.reading);assert(!h.configActive);
  }
 }
 console.log('PASS: network confirmation, write, poll and cancel stay bound to original BLE connection');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const code=source.slice(source.indexOf('  private resetHotspotStatus()'),source.indexOf('  private async beginPing()'));
 const env={exports:{}};
 vm.runInNewContext(ts.transpileModule('export class Controls {'+code+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,env);
 for(const reset of [true,false]){
  let dialog, sent=[];
  const h=new env.exports.Controls();
  Object.assign(h,{client:{},systemControl:true,getUIContext:()=>({showAlertDialog(d){dialog=d;}}),
   sendSystemAction:r=>sent.push(r)});
  h.confirmSystemAction(reset);h.client={};dialog.secondaryButton.action();
  assert.deepEqual(sent,[]);
  h.confirmSystemAction(reset);dialog.secondaryButton.action();assert.deepEqual(sent,[reset]);
 }
 for(const op of ['sendSystemAction','saveHotspotSettings','setHotspot']){
  for(const failed of [false,true]){
   const h=new env.exports.Controls();let finish;
   Object.assign(h,{client:{},systemControl:true,hotspotConfigurable:true,hotspotNameInput:'test',
    hotspotPasswordInput:'test0000',unifiedHotspotControl:true,foregroundBusy:()=>false,
    stopRefresh(){},clearJobEvents(){},startRefresh(){throw Error('unexpected refresh')},
    unifiedTransport:{request:()=>new Promise((resolve,reject)=>{finish=()=>failed?reject(Error('lost')):resolve({status:0});})}});
   const pending=h[op](true);assert(h.reading);
   h.resetHotspotStatus();assert(!h.reading);assert.equal(h.systemMessage,'');
   Object.assign(h,{client:{},reading:true,controlIo:true,systemMessage:'new',hotspotMessage:'new',hotspotConfigMessage:'new'});
   finish();await pending;
   assert(h.reading&&h.controlIo);
   for(const key of ['systemMessage','hotspotMessage','hotspotConfigMessage'])assert.equal(h[key],'new');
  }
 }
 console.log('PASS: stale reboot/reset dialogs rejected, late control responses preserve replacement connection');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const code=source.slice(source.indexOf('  private async applyNetwork('),source.indexOf('  private async beginSnmp('));
 const env={exports:{},setInterval:()=>1,clearInterval(){}};
 vm.runInNewContext(ts.transpileModule('export class Config {'+code+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,env);
 const h=new env.exports.Config(),calls=[];
 const receipt=new env.exports.Config();
 receipt.startRefresh=()=>{};
 receipt.configTimer=-1;
 const earlyInvalidState={task:1,state:6,error:0x103,rollback:0,static:true};
 receipt.configDhcp=false;
 receipt.showConfigResult(earlyInvalidState);
 assert(receipt.configMessage.includes('操作在更改接口前结束'));
 assert(receipt.configMessage.includes('请检查网线'));
 receipt.configDhcp=true;
 receipt.showConfigResult(earlyInvalidState);
 assert(!receipt.configMessage.includes('请检查网线'));
 receipt.client={};
 receipt.unifiedTransport={request:async()=>({status:5,payload:'{"error":"task_start_failed"}'})};
 await assert.rejects(receipt.requestConfig('{"mode":"dhcp"}'), /配置任务未启动，原配置已保留/);


 let legacy=0;
 Object.assign(h,{client:{},setIpSupported:true,foregroundBusy:()=>false,stopRefresh(){},startRefresh(){},
  scanCommand(){legacy++},unifiedTransport:{async request(client,current,cmd,body){
    assert(current());assert.equal(cmd,3);calls.push(JSON.parse(body));
    return {status:0,payload:JSON.stringify({task:23,state:calls.length===1?1:2,static:false})};
  }}});
 await h.applyNetwork(true);await h.pollConfig();
 assert.deepEqual(calls,[{mode:'dhcp'},{mode:'read',task:23}]);assert(h.followDhcp&&!h.configActive);
 h.unifiedTransport.request=async()=>{throw Error('timeout')};
 await h.applyNetwork(true);assert(!h.configActive&&h.configMessage.includes('timeout'));assert.equal(legacy,0);
 console.log('PASS: unified DHCP follows task and never retries timed-out writes over legacy GATT');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const methods=source.slice(source.indexOf('  private async applyNetwork('),source.indexOf('  private async beginSnmp('));
 let timers=0;
 const ctx={exports:{},setInterval(){timers++;return 1},clearInterval(){}};
 vm.runInNewContext(ts.transpileModule('export class Config {'+methods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,ctx);
 const app=new ctx.exports.Config(),calls=[];
 let reply;
 Object.assign(app,{client:{},setIpSupported:true,foregroundBusy:()=>false,stopRefresh(){},startRefresh(){},
  configTimer:-1,staticIp:'192.168.11.230',staticMask:'255.255.255.0',staticGateway:'192.168.11.1',staticDns:'',
  ipBytes:s=>s.split('.').map(Number),unifiedTransport:{async request(c,current,cmd,body){
   calls.push(JSON.parse(body));return {status:0,payload:JSON.stringify({task:17,static:false,...reply})};
  }}});
 for(const [data,dhcp,expected] of [
  [{state:2},true,'已恢复 DHCP'],[{state:2,static:true},false,'静态配置已保存'],
  [{state:4,conflict:'02:03:04:05:06:07'},false,'02:03:04:05:06:07'],
  [{state:6,error:20481,rollback:1},false,'原配置已恢复'],
  [{state:6,error:3,rollback:2,interface_error:0,storage_error:9},true,'当前网口已恢复。无法确认保存的配置'],
  [{state:6,error:3,rollback:2,interface_error:8,storage_error:0},true,'网口恢复失败，错误码 8'],
  [{state:6,error:3,rollback:2,interface_error:8,storage_error:9},true,'重启后地址可能变化'],
  [{state:4},false,'回执异常'],[{state:2},false,'回执异常']]){
   reply=data;await app.applyNetwork(dhcp);
   assert(app.configMessage.includes(expected),app.configMessage);assert(!app.configActive);assert.equal(timers,0);
 }
 assert.deepEqual(calls[1],{mode:'static',ip:'192.168.11.230',mask:'255.255.255.0',gw:'192.168.11.1',dns:'0.0.0.0'});
 reply={state:1};await app.applyNetwork(false);assert(app.configChecking);
 reply={state:5};await app.cancelConfig();assert(!app.configChecking&&app.configMessage.includes('正在应用'));
 assert.deepEqual(calls.at(-1),{mode:'cancel',task:17});
 reply={state:2,static:true};await app.pollConfig();assert(!app.configActive);
 reply={state:1};await app.applyNetwork(false);
 reply={state:3};await app.cancelConfig();assert(!app.configActive&&app.configMessage.includes('已取消'));
 console.log('PASS: immediate configuration results, invalid receipts, conflict MAC, rollback, cancellation and commit race');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const methods=source.slice(source.indexOf('  private confirmNetwork('),source.indexOf('  private async beginSnmp('));
 const math={exports:{},require};
 vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/NetworkMath.ets','utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,math);
 const env={exports:{},subnetInfo:math.exports.subnetInfo};
 vm.runInNewContext(ts.transpileModule('export class Config {'+methods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,env);
 const h=new env.exports.Config(),calls=[];let dialog;
 Object.assign(h,{client:{},accessGeneration:1,guardIp:true,ethernetGeneration:0,setIpSupported:true,
  getUIContext:()=>({showAlertDialog:d=>{dialog=d}}),foregroundBusy:()=>false,stopRefresh(){},startRefresh(){},
  staticIp:'192.168.11.230',staticMask:'255.255.255.0',ipBytes:s=>s.split('.').map(Number),
  unifiedTransport:{async request(client,current,cmd,body){calls.push(JSON.parse(body));return {status:1,payload:'{"error":"link_changed"}'};}}});
 h.confirmNetwork(false);h.accessGeneration++;dialog.secondaryButton.action();
 assert(!calls.length&&h.configMessage.includes('接入已变化'));
 await h.applyNetwork(false);assert.equal(calls[0].link_generation,0);assert(h.configMessage.includes('未写入'));
 await h.applyNetwork(true);assert.deepEqual(calls[1],{mode:'dhcp'});
 for(const [ip,gw,dns,error] of [
   ['192.168.1.230','192.168.11.1','192.168.11.1','同网段'],
   ['192.168.1.0','','','网络地址'],['192.168.1.255','','','广播地址'],
   ['192.168.1.2','192.168.1.2','','相同'],['192.168.1.2','192.168.1.255','','广播地址'],
   ['192.168.1.2','','127.0.0.1','DNS'],['224.1.2.3','','','单播']]){
   Object.assign(h,{staticIp:ip,staticGateway:gw,staticDns:dns});dialog=undefined;
   h.confirmNetwork(false);assert(!dialog && h.configMessage.includes(error),h.configMessage);
 }
 Object.assign(h,{staticIp:'192.168.98.42',staticMask:'255.255.252.0',staticGateway:'192.168.99.1',staticDns:'1.1.1.1'});
 h.confirmNetwork(false);assert(dialog);h.staticGateway='192.168.99.2';dialog.secondaryButton.action();
 assert(h.configMessage.includes('参数已变化') && calls.length===2);
 h.ipBytes=()=>{throw Error('static form must be ignored')};dialog=undefined;
 h.confirmNetwork(true);assert(dialog);dialog.secondaryButton.action();
 assert.deepEqual(calls[2],{mode:'dhcp'});
 console.log('PASS: invalid static gateway and stale edits rejected, /22 accepted, DHCP bypasses static validation');
 console.log('PASS: static confirmation and payload bind to current access; DHCP restore remains independent');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const h=new httpScope.exports.Harness();
 const commands=[];
 let release;
 Object.assign(h,{client:{},httpPath:'/original',httpPort:'80',httpTarget:'192.168.1.1',reading:false,
   foregroundBusy:()=>false,stopRefresh(){},captureSource:()=>({}),
   ipBytes:()=>[192,168,1,1],httpMessage:'新连接',
   scanCommand:async bytes=>{
     commands.push(bytes);
     if(commands.length===1) await new Promise(resolve=>{release=resolve;});
     else h.client={};
   }});
 const pending=h.beginHttp();
 h.httpPath='/edited';
 release();await pending;
 assert.deepEqual(Array.from(commands[1]),[2,...Buffer.from('original')]);
 assert.equal(commands.length,2);
 assert.equal(h.httpMessage,'新连接');
 assert(h.reading);
 console.log('PASS: HTTP startup freezes path and stops writing when BLE client changes');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 for(const tls of [true,false]){
  const h=new httpScope.exports.Harness();
  Object.assign(h,{httpActive:true,httpActiveTls:tls,httpTls:!tls,httpTimer:-1,httpTask:-1,
    startRefresh(){},scanCommand:async()=>({}),
    client:{readCharacteristicValue:async()=>({characteristicValue:Buffer.from(
      JSON.stringify({task:1,state:4,ms:200,error:9,status:200,title:'Hikvision',server:'TP-LINK'}))})}});
  await h.pollHttp();
  assert.equal(h.httpResult.includes('证书不受信任'),tls);
  assert(h.httpResult.includes('Hikvision'));
  assert.equal(h.httpIdentityText,'');
  h.httpActive=true;
  h.client.readCharacteristicValue=async()=>({characteristicValue:Buffer.from(
    JSON.stringify({task:1,state:2,ms:200,status:200,title:'Hikvision',details_limited:true}))});
  await h.pollHttp();
  assert(h.httpIdentityText.includes('Hikvision'));
  assert(h.httpResult.includes('部分响应明细已省略'));
  const endpoint={target:'192.168.1.2',port:443,tls};
  for (const mismatch of [{target:'192.168.1.3'},{port:80},{tls:!tls}]) {
    Object.assign(h,{httpActive:true,httpTask:-1,httpActiveTarget:endpoint.target,httpActivePort:endpoint.port,
      httpIdentityText:'',httpResult:''});
    h.client.readCharacteristicValue=async()=>({characteristicValue:Buffer.from(JSON.stringify({
      task:2,state:2,ms:200,status:200,title:'OLD_CAMERA',...endpoint,...mismatch
    }))});
    await h.pollHttp();
    assert(h.httpMessage.includes('目标不一致'));
    assert.equal(h.httpIdentityText,'');
    assert.equal(h.httpResult,'');
  }
  for (const invalid of [{task:-1},{state:0},{ms:-1},{title:{}},{server:42}]) {
    Object.assign(h,{httpActive:true,httpTask:-1,httpIdentityText:'',httpResult:''});
    h.client.readCharacteristicValue=async()=>({characteristicValue:Buffer.from(JSON.stringify({
      task:2,state:2,ms:200,status:200,title:'OLD_CAMERA',...endpoint,...invalid
    }))});
    await h.pollHttp();
    assert(h.httpMessage.includes('回执数据无效'));
    assert.equal(h.httpIdentityText,'');
    assert.equal(h.httpResult,'');
  }
  Object.assign(h,{httpActive:true,httpTask:-1,httpTarget:'192.168.1.99',httpPort:'80'});
  h.client.readCharacteristicValue=async()=>({characteristicValue:Buffer.from(JSON.stringify({
    task:3,state:2,ms:10,status:200,title:'Hikvision',...endpoint
  }))});
  await h.pollHttp();
  assert(h.httpIdentityText.includes('Hikvision'));
  assert(h.httpMessage.includes('探测完成'));
 }
 console.log('PASS: HTTP matches the submitted endpoint, preserves legacy replies and gates brand evidence');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 for(const method of ['pollHttp','stopHttp']){
  const h=new httpScope.exports.Harness();
  let release;
  let reads=0;
  Object.assign(h,{httpActive:true,reading:false,
    client:{readCharacteristicValue:async()=>{reads++;throw Error('old read');}},
    scanCommand:()=>new Promise(resolve=>{release=resolve;})});
  const pending=h[method]();
  Object.assign(h,{client:{},reading:true,httpMessage:'新连接'});
  release({});await pending;
  assert(h.reading);
  assert.equal(h.httpMessage,'新连接');
  assert.equal(reads,0);
 }
 console.log('PASS: stale HTTP poll and stop preserve replacement connection state');
})().catch(e=>{console.error(e);process.exitCode=1;});

(async()=>{
 const method=source.slice(source.indexOf('  private async beginNetworkTool('),source.indexOf('  private async pollNetworkTool('));
 const bridge={exports:{}};
 vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/BridgeMib.ets','utf8'),
   {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,bridge);
 const ctx={exports:{},setInterval:()=>1,parseUnicastMac:bridge.exports.parseUnicastMac};
 vm.runInNewContext(ts.transpileModule('export class Harness {'+method+'}',
   {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,ctx);
 const requests=[];
 const h=Object.assign(new ctx.exports.Harness(),{client:{},foregroundBusy:()=>false,stopRefresh(){},startRefresh(){},
   captureSource:()=>({}),recordSource(){},scanCommand:async bytes=>requests.push(Array.from(bytes))});
 for(const mac of ['02:11:22:33:44:55','0211.2233.4455','021122334455']){
   h.wolMac=mac;
   await h.beginNetworkTool(2);
 }
 assert.deepEqual(requests,Array(3).fill([1,2,2,17,34,51,68,85]));
 h.wolMac='ffff.ffff.ffff';await h.beginNetworkTool(2);
 assert.equal(requests.length,3);
 assert.match(h.networkToolMessage,/单播 MAC/);
 console.log('PASS: Wake-on-LAN accepts standard MAC formats and rejects multicast');
})().catch(e=>{console.error(e);process.exitCode=1;});

{
  const cleanup = source.slice(source.indexOf('  private closeCurrentClient()'),
    source.indexOf('  private armConnectTimeout()'));
  const polling = source.slice(source.indexOf('  private endNetworkToolPolling()'),
    source.indexOf('  private async stopNetworkTool()'));
  const cleared = [];
  const runtime = {exports:{}, clearInterval: timer => cleared.push(timer)};
  vm.runInNewContext(ts.transpileModule('export class Harness {' + cleanup + polling + '}',
    {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText, runtime);
  const h = Object.assign(new runtime.exports.Harness(), {
    client:{}, reading:true, networkToolIo:true, networkToolActive:true,
    networkToolStopPending:true, networkToolTimer:12, networkToolResult:'last completed sample'
  });
  h.closeCurrentClient();
  assert.deepEqual(cleared,[12]);
  assert.equal(h.networkToolTimer,-1);
  assert(!h.reading&&!h.networkToolIo&&!h.networkToolActive&&!h.networkToolStopPending);
  assert(h.networkToolMessage.includes('任务结果未确认'));
  assert.equal(h.networkToolResult,'last completed sample');
  console.log('PASS: closing BLE clears network-tool polling and pending cancellation');
}

(async()=>{
  for (const stopAt of [1,2]) {
    for (const fail of [false,true]) {
      const h=new entryScope.exports.Entries();
      let release;
      const ops=[];
      Object.assign(h,{client:{},foregroundBusy:()=>false,stopRefresh(){},startRefresh(){},
        captureSource:()=>({}),ipBytes:()=>[192,168,1,1],snmpTarget:'192.168.1.1',
        snmpCommunity:'x'.repeat(64),snmpOids:'1.3.6.1.2.1.1.1.0',scanCommand(bytes){
          ops.push(bytes[0]);
          if (bytes[0]!==stopAt) return Promise.resolve();
          return new Promise((resolve,reject)=>{
            release=()=>fail?reject(Error('old SNMP write')):resolve();
          });
        }});
      const configuring=h.beginSnmp(false);
      await new Promise(setImmediate);
      assert(release);
      h.client={};h.reading=true;h.snmpCommunity='new';h.snmpMessage='新连接';
      release();
      await configuring;
      assert.deepEqual(ops,stopAt===1?[1]:[1,2]);
      assert.equal(h.snmpCommunity,'new');
      assert.equal(h.snmpMessage,'新连接');
      assert(h.reading);
    }
  }
  console.log('PASS: SNMP stops credential fragments and cleanup writes when the original connection closes');
})().catch(error=>{console.error(error);process.exitCode=1;});

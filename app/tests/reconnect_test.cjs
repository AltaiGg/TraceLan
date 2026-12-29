const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');
const methods=source.slice(source.indexOf('  private connect(id: string)'),source.indexOf('  private stopRefresh()'));
const code=ts.transpileModule('export class Harness { '+methods+' }',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText;
let id=0;const timers=new Map();const scope={exports:{},ble:{},setTimeout:f=>{timers.set(++id,f);return id;},clearTimeout:i=>timers.delete(i)};
vm.runInNewContext(code,scope);
function make(){timers.clear();const h=new scope.exports.Harness();Object.assign(h,{reconnectAllowed:true,deviceId:'probe',reconnectTimer:-1,reconnectAttempts:0,phase:'',calls:0,connect(){this.calls++;}});return h;}
function step(){const [key,fn]=timers.entries().next().value;timers.delete(key);fn();}
let h=make();h.scheduleReconnect();h.scheduleReconnect();assert.equal(timers.size,1);
while(timers.size)step();assert.equal(h.calls,3);assert.equal(h.reconnectAttempts,3);
h=make();h.scheduleReconnect();h.cancelReconnect();assert.equal(timers.size,0);
h=make();h.scheduleReconnect();h.reconnectAllowed=false;step();assert.equal(h.calls,0);assert.equal(timers.size,0);
h=make();h.connect=function(){this.calls++;this.cancelReconnect();this.reconnectAttempts=0;};h.scheduleReconnect();step();assert.equal(h.calls,1);assert.equal(timers.size,0);
h=make();h.deviceId='';h.scheduleReconnect();assert.equal(timers.size,0);
h=make();
delete h.connect;
let attempts=0, cleaned=0;
scope.ble.createGattClientDevice=()=>({on(){},connect(){attempts++;},disconnect(){throw new Error('disconnected');},close(){cleaned++;}});
h.connect('probe');
assert.equal(attempts,1);
step();
assert.equal(cleaned,1);
assert.equal(h.client,undefined);
step();
assert.equal(attempts,2);
h.cancelReconnect();
h=make();
delete h.connect;
scope.ble.createGattClientDevice=()=>({on(){},connect(){throw new Error('failed');},disconnect(){},close(){cleaned++;}});
h.connect('probe');
assert.equal(h.client,undefined);
assert.equal(cleaned,2);
assert.equal(timers.size,1);
console.log('PASS: actual reconnect methods: single timer, three-attempt bound, cancellation, exit, immediate success clears timeout, missing target');

const scanMethods = source.slice(source.indexOf('  private stopScan()'), source.indexOf('  private connect(')) +
  source.slice(source.indexOf('  private async scan(preferred'), source.indexOf('  private endManagement()'));
let starts = 0, stops = 0, removals = 0, failStart = false;
let permission = async () => ({authResults:[0]});
Object.assign(scope, {
  abilityAccessCtrl: {GrantStatus:{PERMISSION_GRANTED:0},createAtManager: () => ({requestPermissionsFromUser: (_, __, callback) => permission().then(result => callback(undefined,result), callback)})},
  ble: {
    ScanDuty:{SCAN_MODE_LOW_LATENCY:0}, on(){}, off(){removals++;},
    startBLEScan(){starts++; if(failStart)throw new Error('start failed');},
    stopBLEScan(){stops++;},
  }
});
vm.runInNewContext(ts.transpileModule('export class ScanHarness {' + scanMethods + '}',
  {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
(async () => {
  timers.clear();
  const scan = new scope.exports.ScanHarness();
  Object.assign(scan,{scanTimeout:-1,scanGeneration:0,scanning:false,getUIContext:()=>({getHostContext:()=>({})})});
  for (const method of scanMethods.matchAll(/this\.([A-Za-z]+)\(/g)) {
    if (!(method[1] in scan)) scan[method[1]] = () => {};
  }
  await scan.scan();
  assert.equal(scan.scanning,true);
  step();
  assert.equal(scan.scanning,false);
  assert(scan.phase.includes('附近未找到探针'));
  await scan.scan('remembered');
  step();
  assert(scan.phase.includes('上次连接'));
  failStart = true;
  await scan.scan();
  assert.equal(scan.scanning,false);
  assert(scan.phase.includes('扫描失败'));
  assert.equal(timers.size,0);
  assert.equal(removals,3);
  assert.equal(stops,3);
  permission = async () => ({authResults:[-1]});
  await scan.scan();
  assert(scan.phase.includes('蓝牙权限未授权'));
  assert.equal(scan.scanning,false);
  assert.equal(scan.reconnectAllowed,false);
  assert.equal(starts,3);
  assert.equal(timers.size,0);
  let grant;
  permission = () => new Promise(resolve => { grant = resolve; });
  const pending = scan.scan();
  scan.stopScan();
  grant({authResults:[0]});
  await pending;
  assert.equal(starts,3);
  console.log('PASS: scan deadlines, startup cleanup and cancellation while permission is pending');
})().catch(error => { console.error(error); process.exitCode = 1; });

const refreshMethods = source.slice(source.indexOf('  private stopRefresh()'), source.indexOf('  private updateDefaultScanRanges('));
let now = 14000, refresh;
const refreshScope = {exports:{},Date:{now:()=>now},setInterval:fn=>{refresh=fn;return 1;},clearInterval(){}};
vm.runInNewContext(ts.transpileModule('export class RefreshHarness {'+refreshMethods+'}',
  {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,refreshScope);
const overview = new refreshScope.exports.RefreshHarness();
const connection = {};
let readAttempts = 0, disconnects = 0;
Object.assign(overview,{
  client:connection,statusReadClient:connection,statusReadStarted:0,lastRead:0,refreshTimer:-1,
  readStatus(){readAttempts++;},handleDisconnect(){disconnects++;}
});
overview.startRefresh();
refresh();
assert.equal(disconnects,0);
assert.equal(readAttempts,1);
now = 15000;
refresh();
assert.equal(disconnects,1);
assert.equal(readAttempts,1);
assert(overview.notice.includes('读取探针状态超时'));
overview.statusReadClient = {};
refresh();
assert.equal(disconnects,1);
assert.equal(readAttempts,2);
overview.statusReadClient = connection;
overview.statusReadStarted = now;
overview.lastRead = now;
now--;
refresh();
assert.equal(disconnects,2);
assert(overview.notice.includes('手机时间已变化'));
overview.statusReadClient = {};
refresh();
assert.equal(readAttempts,3);
assert.equal(overview.gatewayTest,'数据已失效');
console.log('PASS: overview timeout reconnects only the client with a stalled read');

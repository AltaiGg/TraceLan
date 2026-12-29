const fs = require('fs'); const vm = require('vm'); const assert = require('assert');
const ts = require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source = fs.readFileSync('entry/src/main/ets/common/NetworkMath.ets', 'utf8');
const js = ts.transpileModule(source, { compilerOptions: { module: ts.ModuleKind.CommonJS, target: ts.ScriptTarget.ES2020 } }).outputText;
const scope = { exports: {}, require }; vm.runInNewContext(js, scope); const { subnetInfo, compareSnapshots } = scope.exports;
assert.equal(subnetInfo('192.168.98.42', '255.255.252.0').network, '192.168.96.0');
assert.equal(subnetInfo('192.168.98.42', '255.255.252.0').last, '192.168.99.254');
assert.equal(subnetInfo('192.168.98.42', '255.255.252.0').hosts, 1022);
assert.equal(subnetInfo('10.0.0.0', '255.255.255.254').hosts, 2);
assert.equal(subnetInfo('10.0.0.1', '255.255.255.255').hosts, 1);
assert.equal(subnetInfo('10.0.0.1', '0.0.0.0').hosts, 4294967294);
assert.throws(() => subnetInfo('300.1.1.1', '255.255.255.0'));
assert.throws(() => subnetInfo('1.1.1.1', '255.0.255.0'));
const defaultScanRange = scope.exports.defaultScanRange;
assert.equal(defaultScanRange('192.168.98.42', '255.255.252.0').join(','), '192.168.96.1,192.168.99.254');
assert.equal(defaultScanRange('192.168.98.42', '255.255.255.192').join(','), '192.168.98.1,192.168.98.62');
assert.equal(defaultScanRange('10.0.7.5', '255.255.0.0').join(','), '10.0.4.1,10.0.8.0');
const validateScanRange = scope.exports.validateScanRange;
assert.doesNotThrow(() => validateScanRange('192.168.96.1', '192.168.99.254', '192.168.98.42', '255.255.252.0'));
assert.throws(() => validateScanRange('192.168.98.1', '192.168.98.254', '192.168.2.10', '255.255.255.0'), /当前网段/);
assert.throws(() => validateScanRange('192.168.96.0', '192.168.99.254', '192.168.98.42', '255.255.252.0'), /可用地址/);
assert.throws(() => validateScanRange('10.0.0.1', '10.0.4.1', '10.0.0.2', '255.255.0.0'), /1024/);
assert.throws(() => validateScanRange('10.0.0.2', '10.0.0.1', '10.0.0.2', '255.255.0.0'), /起始 IP/);
assert.throws(() => validateScanRange('127.0.0.2', '127.0.0.3', '127.0.0.1', '255.255.255.0'), /单播/);
assert.throws(() => validateScanRange('224.0.0.2', '224.0.0.3', '224.0.0.1', '255.255.255.0'), /单播/);
assert.throws(() => validateScanRange('192.168.1.2', '192.168.1.3', '0.0.0.0', '0.0.0.0'), /尚未获取地址/);
const before = { id: 1, created: 1, ip: '192.168.98.42', mask: '255.255.252.0', gateway: '192.168.99.1', dns: '1.1.1.1', note: '', hosts: JSON.stringify([{ip:'192.168.98.1',mac:'AA:AA:AA:AA:AA:AA'},{ip:'192.168.98.2',mac:'BB:BB:BB:BB:BB:BB'}]), scanStart:'192.168.98.1', scanEnd:'192.168.98.254', scanComplete:true };
const after = {...before, id:2, dns:'8.8.8.8', hosts:JSON.stringify([{ip:'192.168.98.1',mac:'CC:CC:CC:CC:CC:CC'},{ip:'192.168.98.3',mac:'DD:DD:DD:DD:DD:DD'}])};
const diff = compareSnapshots(before,after);
const legacy = {...before, ip:' 192.168.098.042 ', mask:'255.255.252.000',
  gateway:'192.168.099.001', dns:'001.001.001.001'};
assert.equal(compareSnapshots(legacy, before), '所比较的网络参数和设备记录一致');
assert.deepEqual(Array.from(scope.exports.snapshotHosts(legacy)), Array.from(scope.exports.snapshotHosts(before)));
assert(compareSnapshots(before, {...before, dns:'000.0.0.000'}).includes('DNS：1.1.1.1 → 未获取'));

const lost = compareSnapshots(before, {...before,gateway:'0.0.0.0',dns:'0.0.0.0'});
assert(lost.includes('网关：192.168.99.1 → 未获取'));
assert(lost.includes('DNS：1.1.1.1 → 未获取'));
assert(!compareSnapshots({...before,dns:'0.0.0.0'},{...before,dns:'未获取'}).includes('DNS：'));
assert(compareSnapshots(before,{...before,dns:''}).includes('DNS：1.1.1.1 → 未提供'));

for(const text of ['DNS：','MAC 变化','本次新发现','本次未再发现','不等于离线'])assert(diff.includes(text));
assert(compareSnapshots(before,{...after,scanComplete:false}).includes('缺少完整扫描'));
assert(compareSnapshots(before,{...after,scanEnd:'192.168.98.100'}).includes('地址范围不同'));
assert(compareSnapshots(before,{...after,ip:'192.168.100.42'}).includes('网段不同'));
assert(compareSnapshots({...before,scanStart:''},{...after,scanStart:''}).includes('缺少完整扫描'));
for (const bad of ['bad json', '{}', '[null]',
  '[{"mac":"AA:AA:AA:AA:AA:AA"}]',
  '[{"ip":"192.168.98.3","mac":"bad"}]',
  '[{"ip":"192.168.98.3","mac":"AA:AA:AA:AA:AA:AA"},{"ip":"192.168.98.3","mac":"BB:BB:BB:BB:BB:BB"}]']) {
  const result = compareSnapshots(before, { ...after, hosts: bad });
  assert(result.includes('DNS：'));
  assert(result.includes('设备记录无法读取'));
  assert(!result.includes('本次未再发现'));
}
assert(compareSnapshots(before, { ...after, mask: 'bad mask' }).includes('设备记录无法读取'));
console.log('PASS: /22,/31,/32,/0 subnet math, invalid inputs, snapshot differences, incomplete/range safeguards');

const indexSource = fs.readFileSync('entry/src/main/ets/pages/Index.ets', 'utf8');
const calculatorMethod = indexSource.slice(indexSource.indexOf('  private useProbeSubnet('), indexSource.indexOf('  aboutToAppear('));
const calculatorScope = { exports: {}, subnetInfo, ipv4Text: scope.exports.ipv4Text };
vm.runInNewContext(ts.transpileModule('export class Calculator {' + calculatorMethod + '}',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, calculatorScope);
const calculator = Object.assign(new calculatorScope.exports.Calculator(), {calculatorIp:' 10.0.0.1 ', calculatorMask:' 255.255.255.254 '});
calculator.calculateSubnet();
assert(calculator.calculatorResult.includes('广播地址：无'));
assert(calculator.calculatorResult.includes('主机范围：10.0.0.0 – 10.0.0.1'));
calculator.calculatorMask = '255.255.255.255';
calculator.calculateSubnet();
assert(calculator.calculatorResult.includes('广播地址：无'));
assert(calculator.calculatorResult.includes('主机范围：10.0.0.1\n可用地址：1'));
calculator.calculatorMask = '255.255.255.0';
calculator.calculateSubnet();
assert(calculator.calculatorResult.includes('广播地址：10.0.0.255'));
for (let prefix = 0; prefix <= 32; prefix++) {
  calculator.calculatorMask = '/' + prefix;
  calculator.calculateSubnet();
  const fromPrefix = calculator.calculatorResult;
  const mask = Array.from({length:4}, (_, index) => {
    const bits = Math.min(8, Math.max(0, prefix - 8 * index));
    return 256 - 2 ** (8 - bits);
  }).join('.');
  calculator.calculatorMask = mask;
  calculator.calculateSubnet();
  assert.equal(fromPrefix, calculator.calculatorResult);
}
for (const value of ['/33', '/-1', '/01', '/2.5', '/']) {
  calculator.calculatorMask = value;
  calculator.calculateSubnet();
  assert(calculator.calculatorResult.includes('前缀长度'));
}

calculator.calculatorIp = ' 192.168.98.42/22 ';
calculator.calculatorMask = '255.255.255.0';
calculator.calculateSubnet();
assert(calculator.calculatorResult.includes('网段：192.168.96.0/22'));
assert.equal(calculator.calculatorIp, '192.168.98.42');
assert.equal(calculator.calculatorMask, '/22');
for (const ip of ['192.168.98.42/33', '192.168.98.42/22/1', '/22']) {
  calculator.calculatorIp = ip;
  calculator.calculateSubnet();
  assert(calculator.calculatorResult.includes('Error'));
  assert.equal(calculator.calculatorIp, ip);
  assert.equal(calculator.calculatorMask, '/22');
}

Object.assign(calculator,{calculatorIp:'',calculatorMask:'255.255.255.0',ip:'192.168.98.42',
  subnetMask:'255.255.252.0',bluetoothConnected:true,link:'已获取地址',lastRead:Date.now()});
calculator.calculateSubnet();
assert(calculator.calculatorResult.includes('网段：192.168.96.0/22'));
assert.equal(calculator.calculatorMask, '255.255.252.0');
calculator.lastRead=Date.now()-16000;
calculator.calculatorIp='10.0.0.1';
calculator.useProbeSubnet();
assert(calculator.calculatorResult.includes('刷新总览'));
assert.equal(calculator.calculatorIp,'10.0.0.1');
calculator.lastRead=Date.now();
calculator.leaseReadPending=true;
calculator.useProbeSubnet();
assert(calculator.calculatorResult.includes('刷新总览'));
assert.equal(calculator.calculatorIp,'10.0.0.1');
calculator.leaseReadPending=false;
calculator.useProbeSubnet();
assert.equal(calculator.calculatorIp,'192.168.98.42');


const rangeMethod = indexSource.slice(indexSource.indexOf('  private updateDefaultScanRanges('),
  indexSource.indexOf('  private async readStatus('));
const rangeScope = { exports: {}, defaultScanRange };
vm.runInNewContext(ts.transpileModule('export class Harness {' + rangeMethod + '}',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, rangeScope);
const rangeApp = new rangeScope.exports.Harness();
Object.assign(rangeApp, { automaticScanRange: ['', ''], scanStart: '', scanEnd: '', batchStart: '', batchEnd: '' });
rangeApp.updateDefaultScanRanges('192.168.98.42', '255.255.252.0');
assert.equal(rangeApp.scanStart, '192.168.96.1');
rangeApp.batchEnd = '192.168.98.100';
rangeApp.updateDefaultScanRanges('192.168.2.10', '255.255.255.0');
assert.equal(rangeApp.scanEnd, '192.168.2.254');
assert.equal(rangeApp.batchEnd, '192.168.98.100');
assert.equal(defaultScanRange('10.0.0.1', '255.255.255.254').join(','), ',');
const arpMethod = indexSource.slice(indexSource.indexOf('  private async pollArp('), indexSource.indexOf('  private endArpPolling('));
const arpScope = { exports: {} };
vm.runInNewContext(ts.transpileModule('export class Harness {' + arpMethod + '}',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, arpScope);
(async () => {
  const app = new arpScope.exports.Harness();
  const pages = [
    { task: 7, state: 2, done: 254, total: 254, count: 2, next: 1, ms: 2000, rows: [{ ip: '192.168.1.1' }] },
    { task: 7, state: 2, done: 254, total: 254, count: 2, next: 2, ms: 2000, rows: [{ ip: '192.168.1.2' }] }
  ];
  Object.assign(app, {
    client: { readCharacteristicValue: async () => ({ characteristicValue: Buffer.from(JSON.stringify(pages.shift())) }) },
    scanCommand: async () => ({}), scanActive: true, scanTask: -1, scanCursor: 0, scanRows: [],
    scanSourceNetwork: 'network', networkIdentity: 'network',
    endArpPolling() { this.scanActive = false; }, startRefresh() {}
  });
  await app.pollArp();
  assert.equal(app.scanComplete, false);
  assert.equal(app.scanActive, true);
  assert(app.scanMessage.startsWith('正在读取扫描结果'));
  await app.pollArp();
  assert.equal(app.scanComplete, true);
  assert(app.scanMessage.startsWith('扫描完成'));
  assert.equal(app.scanActive, false);
  Object.assign(app, { scanActive: true, scanTask: -1, scanCursor: 0, scanRows: [], scanComplete: false });
  app.client.readCharacteristicValue = async () => ({
    characteristicValue: Buffer.from(JSON.stringify({
      task: 8, state: 2, done: 254, total: 254, count: 2, next: 1, ms: 2000,
      rows: [{ ip: '192.168.1.1' }]
    }))
  });
  await app.pollArp();
  app.client.readCharacteristicValue = async () => { throw new Error('read timeout'); };
  await app.pollArp();
  assert.equal(app.scanActive, false);
  assert.equal(app.scanComplete, false);
  assert.equal(app.scanRows.length, 1);
  assert(app.scanMessage.includes('读取扫描失败'));
  console.log('PASS: an ARP snapshot is complete only after all result pages arrive; read failure preserves partial rows');

})().catch(error => { console.error(error); process.exitCode = 1; });


const updateMethod = indexSource.slice(indexSource.indexOf('  private updateHistoryRows('),
  indexSource.indexOf('  private async saveSnapshot('));
const saveMethod = indexSource.slice(indexSource.indexOf('  private updateHistoryRows('),
  indexSource.indexOf('  private compareHistory('));
const saveScope = { exports: {}, subnetInfo };
vm.runInNewContext(ts.transpileModule('export class Harness {' + saveMethod + '}',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, saveScope);

(async () => {
  const app = new saveScope.exports.Harness();
  let openDatabase;
  let saved;
  Object.assign(app, {
    client: {}, link: '已获取地址', ip: '192.168.1.2', subnetMask: '255.255.255.0',
    gateway: '192.168.1.1', dnsAddress: '192.168.1.1', lastRead: Date.now(), networkIdentity: 'old',
    accessGeneration:1, scanGenerationAtStart:1, scanSourceNetwork: 'old', scanSourceStart: '192.168.1.1', scanSourceEnd: '192.168.1.254',
    scanRows: [{ ip: '192.168.1.1' }], scanComplete: true, snapshotNote: '旧接入口',
    getUIContext: () => ({ getHostContext: () => ({}) }),
    localStore: {
      open: () => new Promise(resolve => { openDatabase = resolve; }),
      saveSnapshot: async snapshot => { saved = snapshot; saved.id=1; return 1; },
      snapshots: async () => [saved]
    }
  });
  const pending = app.saveSnapshot();
  Object.assign(app, { client: {}, ip: '192.168.2.2', gateway: '192.168.2.1', networkIdentity: 'new', scanRows: [] });
  openDatabase();
  await pending;
  assert.equal(saved.ip, '192.168.1.2');
  assert.equal(saved.gateway, '192.168.1.1');
  assert.equal(saved.scanComplete, true);
  assert.deepEqual(JSON.parse(saved.hosts), [{ ip: '192.168.1.1' }]);
  Object.assign(app, {scanSourceNetwork: '', networkIdentity: '', scanRows: [{ip:'192.168.1.1'}]});
  const withoutSource = app.saveSnapshot();
  openDatabase();
  await withoutSource;
  assert.equal(saved.scanComplete, false);
  assert.deepEqual(JSON.parse(saved.hosts), []);
  Object.assign(app,{networkIdentity:'same',scanSourceNetwork:'same',accessGeneration:2,connectionRecorded:false});
  const staleScan=app.saveSnapshot();
  openDatabase();await staleScan;
  assert.equal(saved.scanComplete,false);assert.deepEqual(JSON.parse(saved.hosts),[]);
  const automatic=app.saveSnapshot(true);
  app.accessGeneration++;
  openDatabase();await automatic;
  assert.equal(app.connectionRecorded,false);
  console.log('PASS: same-address reconnect excludes earlier hosts and delayed saves cannot suppress fresh history');
  console.log('PASS: snapshot retains its submission-time network and hosts while the database opens');
})().catch(error => { console.error(error); process.exitCode = 1; });

const arpStart = indexSource.slice(indexSource.indexOf('  private async beginArp('), indexSource.indexOf('  private async pollArp('));
const batchStart = indexSource.slice(indexSource.indexOf('  private async beginBatch('), indexSource.indexOf('  private async pollBatch('));
const submitScope = { exports: {}, validateScanRange, setInterval: () => 1 };
vm.runInNewContext(ts.transpileModule('export class Harness {' + arpStart + batchStart + '}',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, submitScope);

(async () => {
  const app = new submitScope.exports.Harness();
  const writes = [];
  Object.assign(app, {
    ip: '192.168.2.42', subnetMask: '255.255.255.0',
    scanStart: '192.168.1.1', scanEnd: '192.168.1.254',
    batchStart: '192.168.1.1', batchEnd: '192.168.1.254',
    foregroundBusy: () => false, captureSource: () => ({}), recordSource() {},
    stopRefresh() {}, startRefresh() {}, ipBytes: value => value.split('.').map(Number),
    scanCommand: async (bytes, characteristic) => { writes.push({ bytes, characteristic }); }
  });
  await app.beginArp();
  await app.beginBatch();
  assert.equal(writes.length, 0);
  assert(app.scanMessage.includes('当前网段'));
  assert(app.batchMessage.includes('当前网段'));
  app.scanStart = app.batchStart = '192.168.2.1';
  app.scanEnd = app.batchEnd = '192.168.2.254';
  await app.beginArp();
  await app.beginBatch();
  assert.deepEqual(JSON.parse(JSON.stringify(writes.map(write => write.bytes))), [
    [4, 192, 168, 2, 1, 192, 168, 2, 254],
    [1, 192, 168, 2, 1, 192, 168, 2, 254]
  ]);
  assert.equal(writes[1].characteristic, '10000000-7645-5350-3332-2d50524f4253');
  console.log('PASS: ARP and batch Ping block stale ranges before BLE writes and submit corrected ranges');
})().catch(error => { console.error(error); process.exitCode = 1; });

const { previousCompleteScan } = scope.exports;
const history = [
  {...after, created: 500, id: 20},
  {...before, created: 400, id: 19, scanComplete: false},
  {...before, created: 300, id: 18, scanEnd: '192.168.98.200'},
  {...before, created: 200, id: 17, hosts:'[{"ip":"192.168.99.5","mac":"AA:AA:AA:AA:AA:AA"}]'},
  {...before, created: 100, id: 16, scanStart: '192.168.098.001'},
];
assert.equal(previousCompleteScan(history, 0).id, 16);
assert.equal(previousCompleteScan(history.slice(0, -1), 0), undefined);
assert.equal(previousCompleteScan(history, 1), undefined);
assert(compareSnapshots(history[4], history[0]).includes('本次新发现'));
assert(compareSnapshots(history[3], history[0]).includes('设备记录无法读取'));
assert(!compareSnapshots(history[3], history[0]).includes('本次未再发现'));

const compareMethod = indexSource.slice(indexSource.indexOf('  private compareHistory('),
  indexSource.indexOf('  private async saveDevice('));
const compareScope = { exports: {}, compareSnapshots, previousCompleteScan };
vm.runInNewContext(ts.transpileModule('export class Harness {' + updateMethod + compareMethod + '}',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, compareScope);
const comparison = new compareScope.exports.Harness();
comparison.historyRows = history;
comparison.compareHistory(20);
assert(comparison.snapshotDiff.includes('缺少完整扫描'));
comparison.compareHistory(20, true);
assert(comparison.snapshotDiff.includes('基准'));
assert(comparison.snapshotDiff.includes('本次新发现'));
assert.equal(comparison.comparisonRecord, 20);
const previousDiff = comparison.snapshotDiff;
comparison.updateHistoryRows(history.slice());
assert.equal(comparison.snapshotDiff, previousDiff);
comparison.updateHistoryRows(history.slice(0, -1));
assert.equal(comparison.comparisonRecord, -1);
assert.equal(comparison.snapshotDiff, '');
comparison.updateHistoryRows(history);
comparison.compareHistory(20, true);
comparison.updateHistoryRows(history.slice(1));
assert.equal(comparison.snapshotDiff, '');
comparison.updateHistoryRows(history);

comparison.compareHistory(16, true);
assert(comparison.snapshotDiff.includes('没有同网段、同范围的较早完整扫描'));
console.log('PASS: snapshot comparison selects the previous valid complete scan, skips automatic or corrupt rows, and rejects out-of-range hosts');

(async()=>{
  const app=new saveScope.exports.Harness();
  let inserts=0;
  Object.assign(app,{historyBusy:true,connectionRecorded:false,client:{},link:'已获取地址',
    ip:'192.168.1.2',subnetMask:'255.255.255.0',gateway:'192.168.1.1',lastRead:Date.now(),
    getUIContext:()=>({getHostContext:()=>({})}),
    localStore:{open:async()=>{},saveSnapshot:async()=>{return ++inserts;},snapshots:async()=>{throw new Error('read failed');}}});
  await app.saveSnapshot(true);
  assert.equal(inserts,0);assert.equal(app.connectionRecorded,false);
  app.historyBusy=false;
  app.leaseReadPending=true;
  await app.saveSnapshot(false);
  assert.equal(inserts,0);
  assert(app.storageMessage.includes('正在读取 DHCP 租约'));
  app.leaseReadPending=false;
  app.lastRead=Date.now()+60000;
  await app.saveSnapshot(false);
  assert.equal(inserts,0);
  assert(app.storageMessage.includes('读取有效网络信息'));
  app.lastRead=Date.now();
  await app.saveSnapshot(true);
  assert.equal(inserts,1);assert.equal(app.connectionRecorded,true);
  assert(app.storageMessage.includes('列表刷新失败，保留状态待确认'));
  app.connectionRecorded = false;
  app.dnsAddress = '192.168.1.1';
  app.localStore.saveSnapshot = async () => { throw new Error('write failed'); };
  await app.saveSnapshot(true);
  assert.equal(app.connectionRecorded, false);
  assert(app.storageMessage.includes('保存失败'));

  app.localStore.saveSnapshot = async snapshot => {
    assert.equal(app.connectionRecorded, false);
    assert.equal(snapshot.dns, '192.168.1.1');
    app.dnsAddress = '192.168.1.3'; return 2;
  };
  await app.saveSnapshot(true);
  assert.equal(app.connectionRecorded, false);
  app.localStore.saveSnapshot = async snapshot => { assert.equal(snapshot.dns, '192.168.1.3'); return 3; };
  await app.saveSnapshot(true);
  assert.equal(app.connectionRecorded, true);
  assert.equal(app.recordedDns, '192.168.1.3');
  console.log('PASS: automatic history can retry after a busy store and avoids duplicates after a list read failure');
})().catch(error=>{console.error(error);process.exitCode=1;});

(async()=>{
 const app=new saveScope.exports.Harness(),records=[];
 app.pollArp=arpScope.exports.Harness.prototype.pollArp;
 const page={task:8,state:2,done:254,total:254,count:1,next:1,ms:42000,rows:[{ip:'192.168.1.10'}]};
 Object.assign(app,{client:{readCharacteristicValue:async()=>({characteristicValue:Buffer.from(JSON.stringify(page))})},
  accessGeneration:5,scanGenerationAtStart:5,networkIdentity:'lan',scanSourceNetwork:'lan',
  scanSourceStart:'192.168.1.1',scanSourceEnd:'192.168.1.254',scanActive:true,scanTask:-1,scanCursor:0,
  scanRows:[],pendingScans:[],scanCommand:async()=>({}),endArpPolling(){this.scanActive=false},startRefresh(){},
  ip:'192.168.1.2',subnetMask:'255.255.255.0',gateway:'192.168.1.1',link:'已获取地址',lastRead:Date.now(),
  getUIContext:()=>({getHostContext:()=>({})}),localStore:{open:async()=>{},saveSnapshot:async s=>{s.id=records.length+1;return records.push(s)},snapshots:async()=>records}});
 await app.pollArp();assert.equal(app.pendingScans.length,1);
 app.scanRows=[];app.scanSourceStart='new';app.leaseReadPending=true;
 await app.saveSnapshot(true);assert.equal(records.length,0);
 app.leaseReadPending=false;await app.saveSnapshot(true);
 assert.equal(records.length,1);assert.equal(records[0].scanStart,'192.168.1.1');
 assert.equal(records[0].accessRecord,true);assert.equal(records[0].scanComplete,true);assert.deepEqual(JSON.parse(records[0].hosts),page.rows);
 assert.equal(app.pendingScans.length,0);assert(app.scanMessage.includes('已保存至历史'));
 app.pendingScans.push({generation:4});await app.saveSnapshot(true);assert.equal(records.length,1);
 app.localStore.saveSnapshot=async()=>999;
 app.scanMessage='扫描完成 · 接入确认后自动保存';
 app.pendingScans.push({generation:5,created:1,hosts:'[]',start:'a',end:'b'});
 await app.saveSnapshot(true);
 assert(app.storageMessage.includes('最近 200 条'));assert(app.scanMessage.includes('未保留'));
 assert.equal(app.pendingScans.length,0);
 app.localStore.saveSnapshot=async()=>-1;
 await app.saveSnapshot();assert(app.storageMessage.includes('未返回有效记录编号'));
 console.log('PASS: immediate eviction and invalid row IDs never report successful retention');
 console.log('PASS: completed scan frozen until lease confirmation, saved locally once, stale generation dropped');
})().catch(e=>{console.error(e);process.exitCode=1;});

{
 const h=new compareScope.exports.Harness();
 const rows=history.map((r,i)=>({...r,note:i===0?'机房 Rack-A':'other'}));
 Object.assign(h,{historyQuery:' rack-A ',completeHistoryOnly:true,historyLimit:80,expandedHistory:19});
 h.updateHistoryRows(rows);
 assert.deepEqual(Array.from(h.visibleHistory,r=>r.id),[20]);
 assert.equal(h.historyLimit,80);assert.equal(h.expandedHistory,-1);
 h.compareHistory(20);assert.equal(h.comparisonBaseline,19);
 h.compareHistory(20,true);assert.equal(h.comparisonBaseline,16);
 h.historyQuery='机房';h.filterHistory();assert.equal(h.historyLimit,20);
 assert.equal(h.visibleHistory.length,1);
 h.historyQuery='no matching notes';h.filterHistory();assert.equal(h.visibleHistory.length,0);
 h.historyQuery='';h.filterHistory();assert.equal(h.visibleHistory.length,4);
 h.completeHistoryOnly=false;h.filterHistory();assert.equal(h.visibleHistory.length,5);
 assert.equal(h.historyRows.length,5);
 h.accessHistoryOnly=true;
 h.updateHistoryRows([{...rows[0],accessRecord:true},{...rows[1],note:'自动接入记录'}, {...rows[2],accessRecord:false,note:'自动接入记录'}]);
 assert.deepEqual(Array.from(h.visibleHistory,r=>r.id),[20]);
 console.log('PASS: history search and complete-only filter preserve original chronology and both comparison baselines');
}
{
 const detailScope={exports:{},snapshotHosts:scope.exports.snapshotHosts};
 vm.runInNewContext(ts.transpileModule('export class Details {'+updateMethod+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,detailScope);
 const h=new detailScope.exports.Details();
 h.toggleHistory(before);assert.equal(h.savedHosts.length,2);
 for(const term of ['aa-aa','aaaa','aa:aa','192.168.98.1']){
  h.savedHostQuery=term;const rows=h.matchingSavedHosts();
  assert.equal(rows.length,1);assert.equal(rows[0].ip,'192.168.98.1');
 }
 const dottedMac = h.savedHosts[0].mac.replace(/:/g, '').match(/.{4}/g).join('.');
 h.savedHostQuery = dottedMac.toLowerCase();
 assert.deepEqual(Array.from(h.matchingSavedHosts(), row => row.ip), ['192.168.98.1']);
 h.savedHostLimit=40;
 h.toggleHistory({...before,id:2,scanComplete:false});
 assert.equal(h.savedHostLimit,10);assert.equal(h.savedHostQuery,'');assert(h.savedHostNotice.includes('部分结果'));
 h.toggleHistory({...before,id:3,hosts:'[]'});assert(h.savedHostNotice.includes('0 条'));
 h.toggleHistory({...before,id:4,hosts:'broken'});assert(h.savedHostNotice.includes('无法读取'));assert.equal(h.savedHosts.length,0);
 h.toggleHistory({...before,id:5,scanComplete:false,scanStart:'',scanEnd:''});assert(h.savedHostNotice.includes('没有扫描范围'));
 h.toggleHistory(before);h.toggleHistory(before);assert.equal(h.savedHosts.length,0);
 console.log('PASS: saved device detail, IP/MAC lookup, reset, partial, empty, invalid and legacy snapshots');
}

(async () => {
 const {boardAccessRows}=scope.exports;
 const sample={ip:'192.168.98.42',mask:'255.255.252.0',gw:'192.168.99.1',uptime:18};
 const pack=rows=>JSON.stringify({rows});
 for(const rows of [null,Array(9).fill(sample),[null],[{...sample,mask:'255.0.255.0'}],
   [{...sample,gw:'bad'}],[{...sample,ip:'0.0.0.0'}],[{...sample,uptime:1.2}],
   [sample,{...sample,uptime:19}]]) assert.throws(()=>boardAccessRows(pack(rows)));
 assert.equal(boardAccessRows(pack(Array(8).fill(sample))).length,8);
 const ctx={exports:{},boardAccessRows};
 const method=indexSource.slice(indexSource.indexOf('  private async readBoardHistory('),indexSource.indexOf('  private updateHistoryRows('));
 vm.runInNewContext(ts.transpileModule('export class Board {'+method+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,ctx);
 const local=[{id:1}];
 const h=Object.assign(new ctx.exports.Board(),{client:{},foregroundBusy:()=>false,historyRows:local});
 await h.readBoardHistory();assert(h.boardMessage.includes('总览'));
 h.boardTransportReady=true;
 let response={status:0,payload:pack([sample])};
 h.unifiedTransport={request:async(client,current,cmd,body)=>{
   assert(current() && client===h.client && cmd===11 && JSON.parse(body).n===8);return response;
 }};
 await h.readBoardHistory();assert.equal(h.boardRows[0].ip,sample.ip);
 for(response of [{status:2},{status:1,payload:'{"error":"expected_empty_object"}'}]){
   await h.readBoardHistory();assert(h.boardMessage.includes('不支持'));assert.equal(h.boardRows.length,0);
 }
 response={status:0,payload:pack([])};await h.readBoardHistory();assert(h.boardMessage.includes('尚无'));
 response={status:0,payload:'bad'};await h.readBoardHistory();assert(h.boardMessage.includes('失败'));assert(!h.reading);
 let resolve;response=new Promise(r=>resolve=r);
 const pending=h.readBoardHistory();h.client={};h.boardMessage='new';
 resolve({status:0,payload:pack([sample])});await pending;
 assert(h.reading && h.boardMessage==='new' && !h.boardRows.length && h.historyRows===local);
 console.log('PASS: 0x0B session records, legacy replies, malformed data and stale connection');
})().catch(e=>{console.error(e);process.exitCode=1;});

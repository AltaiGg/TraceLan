const fs = require('fs'), vm = require('vm'), assert = require('assert');
const ts = require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source = fs.readFileSync('entry/src/main/ets/pages/Index.ets', 'utf8');
const method = source.slice(source.indexOf('  private resetHotspotStatus('), source.indexOf('  private endPingPolling()'));
const events = source.slice(source.indexOf('  private clearJobEvents('), source.indexOf('  private async readStatus('));
const scope = {exports:{}, SERVICE_UUID:'service', setInterval:()=>1, Uint8Array, DataView};
vm.runInNewContext(ts.transpileModule('export class Harness {' + events + method + '}', {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText, scope);
(async () => {
  const h = new scope.exports.Harness();
  const calls = [];
  let state = 1;
  Object.assign(h, {client:{}, pingJob:7, endPingPolling(){this.pingJob=0;}, startRefresh(){}, pingDelay:n=>String(n)});
  h.unifiedTransport = {request: async (_, current, cmd, payload) => {
    assert(current());
    assert.equal(cmd, 0x17);
    const request = JSON.parse(payload);
    assert.equal(request.job, 7);
    calls.push(request.op);
    if (request.op === 'ack') assert(h.pingStats.includes('收到 2'));
    return {status:0, payload:JSON.stringify({job:7, state, position:2, wait:'hotspot', result:state>=2?{sent:3,received:2,loss:33,min:1,avg:2,max:3}:null})};
  }};
  await h.pollQueuedPing();
  assert.deepEqual(calls, ['read']);
  assert.equal(h.pingMessage, '等待执行 · 队列第 2 位 · 等待热点关闭');
  state = 2;
  await h.pollQueuedPing();
  assert(h.pingStats.includes('收到 2'));
  assert.deepEqual(calls, ['read','read']);
  state = 4;
  await h.pollQueuedPing();
  assert.deepEqual(calls, ['read','read','read','ack']);
  assert.equal(h.pingJob, 0);
  const legacy = new scope.exports.Harness();
  let writes = 0;
  Object.assign(legacy, {client:{getServices:async()=>[]}, pingCount:'3', pingTarget:'192.168.1.1',
    foregroundBusy:()=>false, captureSource:()=>({}), recordSource(){}, stopRefresh(){}, startRefresh(){},
    ipBytes:()=>[192,168,1,1], scanCommand:async()=>{writes++;},
    unifiedTransport:{request:async()=>{throw Error('unexpected unified request');}}});
  legacy.link = '未获取地址';
  await legacy.beginPing();
  assert.equal(writes, 0);
  assert(legacy.pingMessage.includes('尚未获取地址'));
  legacy.link = '已获取地址';
  await legacy.beginPing();
  assert.equal(writes,1);
  assert(legacy.pingActive);
  legacy.hotspotOn=true; await legacy.beginPing();
  assert.equal(writes,1); assert(legacy.pingMessage.includes('先关闭热点'));
  const hotspot = new scope.exports.Harness();
  const writesToHotspot = [];
  let refreshStarts = 0;
  Object.assign(hotspot, {
    client: {},
    foregroundBusy: () => true,
    stopRefresh() {},
    startRefresh() { refreshStarts++; },
    async scanCommand(bytes, characteristic) {
      assert(this.reading);
      assert.equal(characteristic, '05000000-7645-5350-3332-2d50524f4253');
      writesToHotspot.push(...bytes);
    }
  });
  await hotspot.setHotspot(true);
  assert.deepEqual(writesToHotspot, []);
  hotspot.reading = true;
  await hotspot.setHotspot(false);
  assert.deepEqual(writesToHotspot, []);
  assert(hotspot.hotspotMessage.includes('请稍后再试'));
  hotspot.reading = false;
  await hotspot.setHotspot(false);
  assert.deepEqual(writesToHotspot, [0]);
  assert(hotspot.hotspotBusy);
  assert(!hotspot.reading);
  assert.equal(refreshStarts, 1);
  await hotspot.setHotspot(false);
  assert.deepEqual(writesToHotspot, [0]);
  hotspot.resetHotspotStatus();
  let finishWrite;
  hotspot.scanCommand = () => new Promise(resolve => { finishWrite = resolve; });
  const closing = hotspot.setHotspot(false);
  hotspot.client = undefined;
  hotspot.hotspotSsid = 'Probe-Test';
  hotspot.hotspotIp = '192.168.5.1';
  hotspot.resetHotspotStatus();
  finishWrite();
  await closing;
  assert(!hotspot.hotspotBusy && !hotspot.reading);
  assert.equal(hotspot.hotspotMessage, '连接后读取热点状态');
  assert.equal(hotspot.hotspotSsid, '');
  assert.equal(hotspot.hotspotIp, '');
  assert.equal(refreshStarts, 1);
  hotspot.client = {};
  hotspot.unifiedHotspotControl = true;
  hotspot.unifiedTransport = { request: async (_, current, command, payload) => {
    assert(current());
    assert.equal(command, 0x09);
    assert.deepEqual(JSON.parse(payload), { on: false });
    return { status: 3 };
  }};
  hotspot.scanCommand = async () => { throw Error('unexpected legacy write'); };
  await hotspot.setHotspot(false);
  assert(hotspot.hotspotMessage.includes('探针忙'));
  assert(!hotspot.hotspotBusy);
  let legacyWrites = 0;
  hotspot.scanCommand = async () => { legacyWrites++; };
  hotspot.unifiedTransport.request = async () => { throw new Error('BLE response timeout'); };
  await hotspot.setHotspot(false);
  assert.equal(legacyWrites, 0);
  assert(hotspot.hotspotMessage.includes('结果未确认'));
  assert(hotspot.hotspotMessage.includes('BLE response timeout'));
  assert(!hotspot.hotspotBusy && !hotspot.reading);

  console.log('PASS: queued Ping permits hotspot closure, reports BLE contention, and suppresses duplicate toggles');
  console.log('PASS: queued Ping retains waiting jobs and acknowledges only after copying final results');
})().catch(error => { console.error(error); process.exitCode=1; });
const cancelMethods = source.slice(source.indexOf('  private async pollPing()'), source.indexOf('  private terminalUuid()'));
const cancelScope={exports:{}};
vm.runInNewContext(ts.transpileModule('export class Harness {'+cancelMethods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,cancelScope);
(async()=>{
  const h=new cancelScope.exports.Harness();
  const calls=[];
  let release;
  Object.assign(h,{pingActive:true,pingJob:7,client:{},reading:false,unifiedTransport:{request:async(_,current,cmd,body)=>{
    const req=JSON.parse(body); calls.push(req.op);
    if(req.op==='read') await new Promise(resolve=>release=resolve);
    assert(current()); return {status:0,payload:JSON.stringify({job:7,state:2})};
  }}});
  const poll=h.pollPing();
  await h.stopPing();
  assert(h.pingStopPending);
  assert.deepEqual(calls,['read']);
  release(); await poll;
  assert.deepEqual(calls,['read','cancel']);
  assert(!h.pingStopPending && !h.reading && h.pingActive);
  console.log('PASS: stop pressed during queued Ping read sends cancel after the read');
})().catch(error=>{console.error(error);process.exitCode=1;});


(async () => {
  const app = new scope.exports.Harness();
  const eventUuid = '22000000-7645-5350-3332-2d50524f4253';
  let handler;
  let polls = 0;
  const client = {
    on(event, callback) { handler = callback; },
    off(event, callback) { assert.equal(callback, handler); },
    async setCharacteristicChangeNotification(characteristic, enabled) {
      assert.equal(characteristic.characteristicUuid, eventUuid); assert(enabled);
    }
  };
  Object.assign(app, {client, pingJob: 7, pingActive: true, pollPing() { polls++; }});
  await app.subscribeJobEvents(client, {characteristicUuid: eventUuid});
  function send(id, uuid = eventUuid) {
    const frame = Uint8Array.from([0xa5, 0xe0, 12, 0, 10, 0, id, 0, 0, 0, 1, 4, 0, 0, 0, 0]);
    handler({characteristicUuid: uuid, characteristicValue: frame.buffer});
  }
  send(8); send(7, 'different'); assert.equal(polls, 0);
  send(7); assert.equal(polls, 1);
  app.reading = true; send(7); assert.equal(polls, 1);
  app.reading = false; app.client = {}; send(7); assert.equal(polls, 1);
  app.clearJobEvents(); assert.equal(app.eventClient, undefined);
  app.client = client;
  send(7); assert.equal(polls, 1);
  let failOld;
  client.setCharacteristicChangeNotification = () => new Promise((_,reject) => { failOld = reject; });
  const oldSubscription = app.subscribeJobEvents(client, {characteristicUuid:eventUuid});
  const oldHandler = handler;
  client.off = () => { send(7); throw Error('late callback'); };
  app.clearJobEvents();
  assert.equal(polls,1);
  client.setCharacteristicChangeNotification = async () => {};
  await app.subscribeJobEvents(client, {characteristicUuid:eventUuid});
  const replacement = handler;
  failOld(Error('old subscription failed')); await oldSubscription;
  assert.strictEqual(app.eventHandler,replacement);
  handler = oldHandler; send(7); assert.equal(polls,1);
  handler = replacement;
  await app.subscribeJobEvents({}, {characteristicUuid:eventUuid});
  assert.strictEqual(app.eventHandler,replacement);
  app.pingJob=0; send(0); assert.equal(polls,1);
  app.pingJob=7; send(7); assert.equal(polls,2);
  console.log('PASS: stale subscription rejection, late callback, failed removal and zero job ID isolated');
  console.log('PASS: queued job events refresh only the matching job and BLE session');
})().catch(error => { console.error(error); process.exitCode = 1; });

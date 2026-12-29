const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const ts = require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');

const source = fs.readFileSync('entry/src/main/ets/pages/Index.ets', 'utf8');
const methods = source.slice(source.indexOf('  private async pollArp()'), source.indexOf('  private async beginPort()'));
const scope = { exports: {} };
const code = ts.transpileModule('export class Harness { ' + methods + ' }',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText;
vm.runInNewContext(code, scope);

function fixture(finalState, malformed = false) {
  const harness = new scope.exports.Harness();
  const commands = [];
  const client = {};
  Object.assign(harness, {
    client, scanActive: true, scanTimer: -1, scanTask: -1, scanCursor: 0, arpJob: 47,
    scanSourceNetwork: 'lan', networkIdentity: 'lan', scanRows: [], startRefresh() {},
    unifiedTransport: {
      async request(connection, current, command, json) {
        assert.equal(connection, client);
        assert(current());
        assert.equal(command, 0x17);
        const request = JSON.parse(json);
        assert.equal(request.job, 47);
        commands.push(request);
        if (request.op !== 'read') return { status: 0 };
        if (!request.index && commands.length === 1 && finalState !== 5) {
          return {status: 0, payload: JSON.stringify({job: 47, state: 1, position: 2, wait: 'hotspot'})};
        }
        const count = 4;
        const size = request.index === 0 ? 3 : 1;
        const rows = Array.from({length: size}, () => ({ip: '192.168.1.5', mac: '04:00:00:00:00:01'}));
        const result = {task: 3, state: finalState === 5 ? 3 : 2, done: 10, total: 10,
          count, next: malformed ? 4 : request.index + size, ms: 2000, rows};
        return {status: 0, payload: JSON.stringify({job: 47, state: finalState, result})};
      }
    }
  });
  return {harness, commands};
}

(async () => {
  const {harness, commands} = fixture(4);
  await harness.pollArp();
  assert(harness.scanMessage.includes('等待热点关闭'));
  await harness.pollArp();
  assert.equal(harness.scanRows.length, 3);
  assert(harness.scanActive);
  assert.equal(harness.scanComplete, false);
  await harness.pollArp();
  assert.equal(harness.scanRows.length, 4);
  assert.equal(harness.scanComplete, true);
  assert.equal(harness.arpJob, 0);
  assert.deepEqual(commands.map(r => [r.op, r.index]), [['read', 0], ['read', 0], ['read', 3], ['ack', undefined]]);

  const cancelled = fixture(5);
  cancelled.harness.reading = true;
  await cancelled.harness.stopArp();
  assert(cancelled.harness.arpStopPending);
  cancelled.harness.reading = false;
  await cancelled.harness.pollArp();
  await cancelled.harness.pollArp();
  await cancelled.harness.pollArp();
  assert.equal(cancelled.harness.scanRows.length, 4);
  assert.equal(cancelled.harness.scanComplete, false);
  assert(cancelled.harness.scanMessage.includes('已取消'));
  assert.deepEqual(cancelled.commands.map(r => r.op), ['cancel', 'read', 'read', 'ack']);

  const invalid = fixture(4, true);
  await invalid.harness.pollArp();
  await invalid.harness.pollArp();
  assert(invalid.harness.scanMessage.includes('分页无效'));
  assert.equal(invalid.harness.scanRows.length, 0);
  assert(!invalid.commands.some(r => r.op === 'ack'));
  const changed = fixture(6);
  const h = changed.harness;
  Object.assign(h,{scanRows:[{ip:'192.168.1.5'}],scanCursor:1,scanTask:3,scanComplete:true,pendingScans:[]});
  h.unifiedTransport.request = async (client,current,command,json) => {
    changed.commands.push(JSON.parse(json));
    return {status:0,payload:JSON.stringify({job:47,state:6,result:{
      task:3,state:4,network_changed:true,count:0,next:0,rows:[]}})};
  };
  await h.pollArp();
  assert.equal(h.scanRows.length,0);
  assert.equal(h.scanComplete,false);
  assert.equal(h.pendingScans.length,0);
  assert(h.scanMessage.includes('以太网接入已变化'));
  assert.deepEqual(changed.commands.map(r=>r.op),['read','ack']);
  console.log('PASS: ARP queue waits, drains paginated results before ACK, preserves cancelled rows and rejects invalid cursors');
})().catch(error => { console.error(error); process.exitCode = 1; });

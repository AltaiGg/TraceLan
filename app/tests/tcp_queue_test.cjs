const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const ts = require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source = fs.readFileSync('entry/src/main/ets/pages/Index.ets', 'utf8');
const methods = source.slice(source.indexOf('  private async pollPort()'), source.indexOf('  private portLabel'));
const scope = {exports: {}};
vm.runInNewContext(ts.transpileModule('export class Harness {' + methods + '}',
  {compilerOptions: {module: ts.ModuleKind.CommonJS}}).outputText, scope);

async function check(finalState) {
  const harness = new scope.exports.Harness();
  const calls = [];
  const client = {};
  Object.assign(harness, {
    client, portActive: true, tcpJob: 64, portTimer: -1, portTask: -1, portCursor: 0, portRows: [],
    startRefresh() {},
    unifiedTransport: {
      async request(session, current, command, json) {
        assert.equal(session, client);
        assert(current());
        assert.equal(command, 0x17);
        const request = JSON.parse(json);
        assert.equal(request.job, 64);
        calls.push(request);
        if (request.op !== 'read') return {status: 0};
        const index = request.index;
        const rows = Array.from({length: index === 0 ? 5 : 1}, (_, i) =>
          ({port: 80 + index + i, status: 1, error: 0, elapsed: 1}));
        const result = {task: 11, state: finalState === 5 ? 3 : 2, rows, done: 6,
          total: finalState === 5 ? 7 : 6, next: index + rows.length, ms: 500};
        return {status: 0, payload: JSON.stringify({job: 64, state: finalState, result})};
      }
    }
  });
  if (finalState === 5) {
    harness.reading = true;
    await harness.stopPort();
    assert(harness.tcpStopPending);
    harness.reading = false;
    await harness.pollPort();
  }
  await harness.pollPort();
  assert.equal(harness.portRows.length, 5);
  assert(harness.portActive);
  await harness.pollPort();
  assert.equal(harness.portRows.map(row => row.port).join(','), '80,81,82,83,84,85');
  assert.equal(harness.portActive, false);
  assert.equal(harness.tcpJob, 0);
  assert(harness.portMessage.includes(finalState === 5 ? '已取消 · 6/7' : '扫描完成 · 6/6'));
  assert.deepEqual(calls.filter(r => r.op === 'read').map(r => r.index), [0, 5]);
  assert.equal(calls.at(-1).op, 'ack');
  if (finalState === 5) assert.equal(calls[0].op, 'cancel');
}

(async () => {
  await check(4);
  await check(5);
  const h = new scope.exports.Harness();
  const calls = [];
  Object.assign(h,{client:{},portActive:true,portTimer:-1,tcpJob:64,portTask:11,portCursor:5,portRows:[{port:80}],
    startRefresh(){},unifiedTransport:{async request(client,current,command,json){
      calls.push(JSON.parse(json).op);
      return {status:0,payload:JSON.stringify({job:64,state:6,result:{
        task:11,state:4,network_changed:true,done:0,next:0,rows:[]}})};
    }}});
  await h.pollPort();
  assert.equal(h.portRows.length,0);
  assert.equal(h.portCursor,0);
  assert(h.portMessage.includes('以太网接入已变化'));
  assert.deepEqual(calls,['read','ack']);
  console.log('PASS: TCP terminal pages are drained before ACK and cancellation preserves row order and partial counts');
})().catch(error => {console.error(error); process.exitCode = 1;});

const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');const scope={exports:{}};
vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/BridgeMib.ets','utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
const {bridgeMacQuery:q,bridgeIndexQuery:i,bridgeValueLabel:l}=scope.exports;
assert.equal(q('02:00:10:AB:FF:01'),'1.3.6.1.2.1.17.4.3.1.2.2.0.16.171.255.1,1.3.6.1.2.1.17.4.3.1.3.2.0.16.171.255.1');
for(const format of ['02-00-10-ab-ff-01',' 0200.10ab.ff01 ','020010ABFF01']) {
 assert.equal(q(format),q('02:00:10:AB:FF:01'));
}
assert.throws(()=>q('ffff.ffff.ffff'));
assert.throws(()=>q('020.010ab.ff01'));
for(const bad of ['00:00:00:00:00:00','01:00:00:00:00:01','FF:FF:FF:FF:FF:FF','bad'])assert.throws(()=>q(bad));
for(const bad of ['0','01','65536','-1','1.5'])assert.throws(()=>i(bad));assert(i('65535').endsWith('.65535'));
const port='1.3.6.1.2.1.17.4.3.1.2.2.0.16.171.255.1',status=port.replace('.1.2.2.0.16','.1.3.2.0.16');
assert(l(port,2,'0').includes('未学习'));assert(l(port,2,'4').includes('不等于面板'));assert(l(status,2,'2').includes('无效'));assert(l(status,2,'3').includes('已学习'));assert(l(status,2,'4').includes('自身'));
assert.equal(l(port,4,'4'),'');assert.equal(l(port+'.1',2,'4'),'');assert.equal(l(port.replace('.255.','.256.'),2,'4'),'');assert(l(i('4'),2,'12').includes('ifIndex 12'));assert(l(i('4'),2,'0').includes('未提供'));
console.log('PASS: BRIDGE-MIB MAC decimal suffix, local unicast, invalid/broadcast/group, port bounds, learned/invalid/self states and ifIndex namespace');
const fill = scope.exports.bridgePortForMapping;
assert.equal(fill(port, 2, '4', false), '4');
for (const value of ['0', '65536', '4.5', '-4']) assert.equal(fill(port, 2, value, false), '');
for (const oid of [status, i('4'), port + '.1', port.replace('.255.', '.256.')]) {
  assert.equal(fill(oid, 2, '4', false), '');
}
assert.equal(fill(port, 4, '4', false), '');
assert.equal(fill(port, 2, '4', true), '');
console.log('PASS: only complete, valid FDB bridge ports can populate the mapping input');
const fillInterface = scope.exports.bridgeInterfaceForQuery;
assert.equal(fillInterface(i('4'), 2, '12', false), '12');
assert.equal(fillInterface(i('4'), 2, '2147483647', false), '2147483647');
for (const value of ['0', '012', '2147483648', '4.5', '-4']) assert.equal(fillInterface(i('4'), 2, value, false), '');
assert.equal(fillInterface(port, 2, '12', false), '');
assert.equal(fillInterface(i('4'), 2, '12', true), '');
assert.equal(fillInterface(i('4'), 4, '12', false), '');
assert.equal(fillInterface(i('4').replace(/4$/, '65536'), 2, '12', false), '');
console.log('PASS: only a valid bridge mapping can populate the interface index');
const interfaceScope = { exports: {} };
vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/SnmpInterfaces.ets', 'utf8'),
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, interfaceScope);
for (const index of ['1', '65536', '2147483647']) {
  const mapped = fillInterface(i('4'), 2, index, false);
  assert.equal(mapped, index);
  assert(interfaceScope.exports.interfaceQuery(mapped, true).split(',').every(oid => oid.endsWith('.' + index)));
}
console.log('PASS: bridge mappings feed the actual interface query across the signed 32-bit index range');

const indexSource = fs.readFileSync('entry/src/main/ets/pages/Index.ets', 'utf8');
const reuseMethods = indexSource.slice(indexSource.indexOf('  private updateSnmpTarget('),
  indexSource.indexOf('  private async queryBridge('));
const reuseScope = { exports: {}, bridgeMacQuery:q, bridgeIndexQuery:i };
vm.runInNewContext(ts.transpileModule('export class Harness {' + reuseMethods + '}',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, reuseScope);
const app = new reuseScope.exports.Harness();
Object.assign(app, {
  bluetoothConnected: true, link:'已获取地址', lastRead:Date.now(), accessGeneration:2, snmpTarget: '192.168.98.2', ip: '192.168.98.42',
  subnetMask: '255.255.252.0', gateway: '192.168.99.1', bridgePort: '4', interfaceIndex: '12',
  resultSources: [{ tool: 'SNMP', target: '192.168.98.2', network: '192.168.98.42/255.255.252.0 gw=192.168.99.1', accessGeneration:2 }],
  foregroundBusy: () => false, clearInterfaceWalk() { this.walkCleared = true; }
});
assert(app.canReuseSnmpResult());
app.wolMac='02:00:00:00:00:02';
const targetPortOid=q(app.wolMac).split(',')[0];
assert(app.canReuseSnmpResult(targetPortOid));
assert(!app.canReuseSnmpResult(q('02:00:00:00:00:01').split(',')[0]));
assert(app.canReuseSnmpResult(i('4')));
assert(!app.canReuseSnmpResult(i('5')));

app.accessGeneration++;
assert(!app.canReuseSnmpResult());
app.accessGeneration--;
app.leaseReadPending = true;
assert(!app.canReuseSnmpResult());
app.leaseReadPending = false;
app.lastRead = Date.now() - 16000;
assert(!app.canReuseSnmpResult());
app.lastRead = Date.now();
assert(app.canReuseSnmpResult());

app.gateway = '192.168.99.2';
assert(!app.canReuseSnmpResult());
app.gateway = '192.168.99.1';
app.bluetoothConnected = false;
assert(!app.canReuseSnmpResult());
app.bluetoothConnected = true;
app.updateSnmpTarget('192.168.98.2');
assert.equal(app.bridgePort, '4');
app.updateSnmpTarget('192.168.98.3');
assert(!app.canReuseSnmpResult());
assert.equal(app.bridgePort, '');
assert.equal(app.interfaceIndex, '');
assert(app.walkCleared);
Object.assign(app,{wolMac:'02:00:00:00:00:AB',bridgePort:'4',interfaceIndex:'12'});
app.updateBridgeMac(' 02:00:00:00:00:ab ');
assert.equal(app.bridgePort,'4');
assert.equal(app.interfaceIndex,'12');
app.updateBridgePort('5');
assert.equal(app.interfaceIndex,'');
app.interfaceIndex='13';
app.updateBridgeMac('02:00:00:00:00:CD');
assert.equal(app.bridgePort,'');
assert.equal(app.interfaceIndex,'');
console.log('PASS: App confirms network and SNMP target before reusing a result');

const inventoryDatum = (oid, value, truncated = false) => ({ oid, value, truncated, type: 2 });
const inventory = scope.exports.bridgeInventory([
  inventoryDatum(port, '4'),
  inventoryDatum(status, '3'),
  inventoryDatum(i('4'), '12'),
  inventoryDatum(port.replace(/1$/, '2'), '4', true)
]);
assert.equal(inventory.length, 1);
assert.equal(inventory[0].mac, '02:00:10:AB:FF:01');
assert.equal(inventory[0].port, '4');
assert.equal(inventory[0].index, '12');
assert(inventory[0].status.includes('已学习'));
assert.equal(scope.exports.bridgeInventory([inventoryDatum(port, '4')])[0].index, '');
console.log('PASS: bridge inventory joins FDB port and status with ifIndex and preserves missing data');
const { vlanBridgeRoot, vlanBridgeInventory } = scope.exports;
const suffix = '2.0.16.171.255.1';
const vlan = (id, fdb) => ({ oid: vlanBridgeRoot(0) + '.0.' + id, value: fdb, type: 66, truncated: false });
const qRows = [
  vlan(10, '77'), vlan(20, '77'), vlan(30, '88'),
  inventoryDatum(vlanBridgeRoot(1) + '.77.' + suffix, '4'),
  inventoryDatum(vlanBridgeRoot(2) + '.77.' + suffix, '3'),
  inventoryDatum(vlanBridgeRoot(1) + '.88.' + suffix, '9'),
  inventoryDatum(i('4'), '12')
];
const qInventory = vlanBridgeInventory(qRows);
assert.equal(qInventory.length, 2);
assert.equal(qInventory[0].vlan, '10, 20');
assert.equal(qInventory[0].fdb, '77');
assert.equal(qInventory[0].bridge.index, '12');
assert.equal(qInventory[1].vlan, '30');
assert.equal(qInventory[1].bridge.index, '');
assert.equal(vlanBridgeInventory(qRows.concat(vlan(10, '88')))[0].vlan, '20');
console.log('PASS: Q-BRIDGE joins shared FDBs without conflating the same MAC across tables');

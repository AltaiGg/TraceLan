const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const scope={exports:{}};vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/HealthDisplay.ets','utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
const {healthElapsed,healthResponded,trafficCounter}=scope.exports;
for(const value of [undefined,-1,NaN,Infinity,1.5,1200001])assert.equal(healthElapsed(value),'');
assert.equal(healthElapsed(0),'耗时 <1 ms');assert.equal(healthElapsed(850),'耗时 850 ms');
assert(healthResponded('有响应'));assert(healthResponded('有响应 · 丢包 0% · 平均 1 ms'));
for(const text of ['未响应（可能禁 Ping）','待检测','数据已失效','无响应'])assert.equal(healthResponded(text),false);
assert.equal(trafficCounter('18446744073709551615'),'18446744073709551615');
for (const invalid of [undefined, '18446744073709551616', '1.5', '01', '-1', 5]) assert.equal(trafficCounter(invalid),'未提供');
console.log('PASS: production health display: missing/stale/invalid durations, sub-ms timing and response with RTT/loss annotation');

const source = fs.readFileSync('entry/src/main/ets/pages/Index.ets', 'utf8');
const method = source.slice(source.indexOf('  private async readStatus()'), source.indexOf('  private async scanCommand('));
const statusUuid = 'status';
const hotspotUuid = '05000000-7645-5350-3332-2d50524f4253';
const extraUuid = '0a000000-7645-5350-3332-2d50524f4253';
const statusScope = { exports: {}, SERVICE_UUID: 'service', CHARACTERISTIC_UUID: statusUuid, healthElapsed, trafficCounter,
  util: { TextDecoder: { create: () => ({ decodeWithStream: bytes => Buffer.from(bytes).toString('utf8') }) } } };
const cleanupMethod = source.slice(source.indexOf('  private closeCurrentClient()'), source.indexOf('  private armConnectTimeout()'));
vm.runInNewContext(ts.transpileModule('export class Harness {' + method + cleanupMethod + '}',
  { compilerOptions: { module: ts.ModuleKind.CommonJS } }).outputText, statusScope);

async function checkNotice(info, expected, unsupportedHotspot = false, unsupportedExtra = false, clientsKnown = undefined) {
  let legacyHotspotReads = 0;
  const hotspotState = { on: true, busy: false, clients: 1, clients_known: clientsKnown, error: 0, ssid: 'Probe-Test', ip: '192.168.5.1' };
  const probe = new statusScope.exports.Harness();
  probe.clearInterfaceWalk = () => {};
  probe.networkIdentity = '192.168.98.42/255.255.252.0/192.168.99.1';
  probe.bridgePort = '4';
  probe.interfaceIndex = '12';
  probe.client = {
    getServices: async () => [{
      serviceUuid: 'service',
      characteristics: [statusUuid, hotspotUuid, ...(info ? ['20000000-7645-5350-3332-2d50524f4253', '21000000-7645-5350-3332-2d50524f4253'] : []), ...(unsupportedExtra ? [extraUuid] : [])]
        .map(characteristicUuid => ({ characteristicUuid }))
    }],
    readCharacteristicValue: async ({ characteristicUuid }) => ({
      characteristicValue: Buffer.from(JSON.stringify(characteristicUuid === hotspotUuid
        ? (legacyHotspotReads++, hotspotState)
        : characteristicUuid === extraUuid ? info : { ip: '0.0.0.0', mask: '0.0.0.0', gw: '0.0.0.0', link: false }))
    })
  };
  probe.unifiedTransport = { request: async (_, current, cmd) => {
    assert(current());
    if (cmd === 0x0a) return { status: unsupportedHotspot ? 2 : 0, payload: JSON.stringify(hotspotState) };
    assert.equal(cmd, 2);
    return { status: unsupportedExtra ? 2 : 0, payload: JSON.stringify(info) };
  } };
  await probe.readStatus();
  assert.equal(probe.notice, expected);
  assert.equal(probe.hotspotSsid, 'Probe-Test');
  assert(probe.hotspotMessage.includes(clientsKnown === false ? '客户端数量未知' : '1 台已连接'));
  assert.equal(probe.hotspotIp, '192.168.5.1');
  assert.equal(legacyHotspotReads, info && !unsupportedHotspot ? 0 : 1);
  assert.equal(probe.reading, false);
  assert.equal(probe.networkIdentity, '0.0.0.0/0.0.0.0/0.0.0.0');
  assert.equal(probe.bridgePort, '');
  assert.equal(probe.interfaceIndex, '');
  probe.bridgePort = '9';
  probe.interfaceIndex = '17';
  await probe.readStatus();
  assert.equal(probe.bridgePort, '9');
  assert.equal(probe.interfaceIndex, '17');
}

(async () => {
  await checkNotice(undefined, '以太网未获取地址，请检查网线和 DHCP');
  await checkNotice({ up: false }, '以太网链路未连接，请检查网线', false, false, false);
  await checkNotice({ up: true, static: false }, '以太网已连接，尚未获得 DHCP 租约，探针会继续尝试');
  await checkNotice({ up: true, static: true }, '以太网已连接，等待静态地址生效', true, true);
  const probe = new statusScope.exports.Harness();
  let releaseDiscovery, releaseNewDiscovery;
  probe.client = { getServices: () => new Promise(resolve => { releaseDiscovery = resolve; }) };
  const oldRead = probe.readStatus();
  assert.equal(probe.reading, true);
  probe.closeCurrentClient();
  assert.equal(probe.reading, false);
  let newReads = 0;
  probe.client = {
    getServices: () => new Promise(resolve => { releaseNewDiscovery = resolve; }),
    readCharacteristicValue: async () => { newReads++; }
  };
  probe.phase = '已重连';
  const newRead = probe.readStatus();
  releaseDiscovery([{ serviceUuid: 'service', characteristics: [{ characteristicUuid: statusUuid }] }]);
  await oldRead;
  assert.equal(newReads, 0);
  assert.equal(probe.phase, '已重连');
  assert.equal(probe.reading, true);
  releaseNewDiscovery([]);
  await newRead;
  assert.equal(probe.reading, false);
  console.log('PASS: overview address notice distinguishes link down, pending DHCP, pending static, and unavailable details');
})().catch(error => { console.error(error); process.exitCode = 1; });

(async () => {
  const probe = new statusScope.exports.Harness();
  const status = {ip:'192.168.98.42', mask:'255.255.252.0', gw:'192.168.99.1', link:true, ping:1, dns:1, wan:1, age:2, gl:0, ge:1};
  const lease = {...status, static:false, up:true, dhcp_server:'192.168.99.1', lease_seconds:86400, lease_pending:true, rx_packets:'18446744073709551615', dns:'192.168.99.1'};
  let snapshots = 0;
  let firmwareDetectedChange = false;
  Object.assign(probe, {
    followDhcp:true, staticIp:'', clearInterfaceWalk() {}, updateDefaultScanRanges() {}, saveSnapshot() { snapshots++; this.connectionRecorded = true; this.recordedDns = this.dnsAddress; },
    client: {
      async getServices() { return [{serviceUuid:'service', characteristics:[statusUuid,
        '20000000-7645-5350-3332-2d50524f4253','21000000-7645-5350-3332-2d50524f4253'
      ].map(characteristicUuid => ({characteristicUuid}))}]; },
      async readCharacteristicValue() { return {characteristicValue: Buffer.from(JSON.stringify(status))}; }
    },
    unifiedTransport: {async request(_client, _current, command) {
      if (command !== 2) return {status:2};
      return firmwareDetectedChange ? {status:5,payload:'{"error":"network_changed"}'} :
        {status:0, payload:JSON.stringify(lease)};
    }}
  });
  const gateway = status.gw;
  status.gw = lease.gw = '0.0.0.0';
  probe.pingTarget = '192.168.98.11';
  await probe.readStatus();
  assert.equal(probe.managementIp, undefined);
  assert.equal(probe.pingTarget, '192.168.98.11');
  status.gw = lease.gw = gateway;
  await probe.readStatus();
  assert.equal(snapshots, 0);
  assert.equal(probe.managementIp,gateway);
  assert.equal(probe.pingTarget,'192.168.98.11');
  assert(probe.netDetails.includes('租期：读取中'));
  assert(probe.netDetails.includes('DHCP 服务器：未获取'));
  assert.equal(probe.dnsAddress,'未确认');
  assert.equal(probe.staticIp,'');
  assert.equal(probe.leaseReadPending,true);
  assert(probe.configMessage.includes('正在读取租约'));
  assert(!probe.configMessage.includes(status.ip));
  assert.equal(probe.addressSummary,'DHCP · 正在确认租约');
  lease.lease_pending = false;
  lease.static = null;
  await probe.readStatus();
  assert(probe.addressSummary.includes('未确认') && probe.notice.includes('暂停保存快照'));
  assert(probe.leaseReadPending && snapshots===0 && !probe.netDetails.includes('86400 秒'));
  lease.static = false;
  await probe.readStatus();
  const completedDhcpMessage='已恢复 DHCP 并获取地址，当前地址见总览。';
  assert.equal(probe.configMessage,completedDhcpMessage);
  assert.equal(probe.followDhcp,false);
  assert.equal(probe.addressSummary,'DHCP · 192.168.98.42');
  assert.equal(snapshots, 1);
  assert(probe.netDetails.includes('86400 秒'));
  assert.equal(probe.dnsAddress,'192.168.99.1');
  assert.equal(probe.staticDns,'192.168.99.1');
  assert.equal(probe.leaseReadPending,false);
  assert(probe.trafficDetails.includes('接收帧：18446744073709551615 · 发送帧：未提供'));
  assert(!probe.trafficDetails.includes('undefined'));
  assert(probe.gatewayTest.includes('丢包 0%'));

  status.age = 31;
  await probe.readStatus();
  assert.equal(probe.gatewayTest, '待检测');
  assert.equal(probe.gatewayElapsed, '');
  assert(probe.notice.includes('已过期'));

  lease.ip = '192.168.98.43';
  probe.connectionRecorded = false;
  await probe.readStatus();
  assert.equal(probe.lastRead, 0);
  assert.equal(probe.dnsAddress, '未获取');
  assert(!probe.netDetails.includes('86400'));
  assert(probe.notice.includes('状态已变化'));
  assert.equal(snapshots, 1);

  lease.ip = status.ip;
  firmwareDetectedChange = true;
  await probe.readStatus();
  assert(probe.notice.includes('状态已变化'));
  assert.equal(probe.link,'正在确认地址');
  assert.equal(snapshots,1);
  firmwareDetectedChange = false;
  const priorAddress = {ip:status.ip, mask:status.mask, gw:status.gw};
  const noAddress = {ip:'0.0.0.0', mask:'0.0.0.0', gw:'0.0.0.0'};
  Object.assign(status, noAddress, {link:false});
  Object.assign(lease, noAddress, {up:false, dns:'0.0.0.0', dhcp_server:'0.0.0.0', lease_seconds:0});
  await probe.readStatus();
  assert.equal(probe.configMessage,completedDhcpMessage);
  probe.followDhcp=true;
  await probe.readStatus();
  assert(probe.configMessage.includes('接入网线'));
  assert.equal(probe.addressSummary,'DHCP · 网线未连接');
  lease.up = true;
  await probe.readStatus();
  assert(probe.configMessage.includes('等待地址'));
  assert.equal(probe.addressSummary,'DHCP · 等待地址');
  delete lease.static;
  await probe.readStatus();
  assert(probe.addressSummary.includes('模式未知') && probe.configMessage.includes('无法确认'));
  lease.static=false;
  lease.up = false;
  await probe.readStatus();
  assert.equal(probe.ip, '0.0.0.0');
  assert.equal(probe.subnetMask, '0.0.0.0');
  assert.equal(probe.gateway, '0.0.0.0');
  assert.equal(probe.dnsAddress, '未获取');
  assert.equal(probe.gatewayTest, '待检测');
  assert(!probe.netDetails.includes('86400'));
  assert(!probe.netDetails.includes('DHCP 服务器：192.168.99.1'));
  assert(probe.notice.includes('链路未连接'));
  assert.equal(snapshots, 1);
  Object.assign(status, priorAddress, {link:true});
  Object.assign(lease, priorAddress, {up:true, dhcp_server:'192.168.99.1', lease_seconds:86400});
  lease.dns = '192.168.99.1';
  await probe.readStatus();
  assert.equal(snapshots, 2);
  lease.neighbors = true;
  probe.neighborRequest = async () => { throw Error('neighbor status unavailable'); };
  await probe.readStatus();
  assert(probe.lastRead > 0 && probe.phase.includes('已连接'));
  assert.equal(probe.dnsAddress, '192.168.99.1');
  assert(probe.lldpMessage.includes('邻居监听状态读取失败'));
  probe.neighborRequest = async () => ({ listening:true });
  await probe.readStatus();
  assert(probe.lldpListening);
  assert.equal(probe.lldpMessage, '监听状态已更新');

  lease.neighbors = false;
  const legacyUuid = '11000000-7645-5350-3332-2d50524f4253';
  const getServices = probe.client.getServices;
  const readCharacteristicValue = probe.client.readCharacteristicValue;
  let legacyUnavailable = true;
  probe.client.getServices = async () => {
    const services = await getServices();
    services[0].characteristics.push({characteristicUuid:legacyUuid});
    return services;
  };
  probe.client.readCharacteristicValue = async characteristic => {
    if (characteristic.characteristicUuid !== legacyUuid) return readCharacteristicValue(characteristic);
    if (legacyUnavailable) throw Error('legacy neighbor status unavailable');
    return {characteristicValue:Buffer.from(JSON.stringify({listening:false}))};
  };
  await probe.readStatus();
  assert(probe.lastRead > 0 && probe.phase.includes('已连接'));
  assert.equal(probe.dnsAddress, '192.168.99.1');
  assert(probe.lldpMessage.includes('邻居监听状态读取失败'));
  legacyUnavailable = false;
  await probe.readStatus();
  assert(!probe.lldpListening);
  assert.equal(probe.lldpMessage, '监听状态已更新');
  probe.client.getServices = getServices;
  probe.client.readCharacteristicValue = readCharacteristicValue;
  console.log('PASS: modern and legacy neighbor status failures preserve overview and recover on the next read');


  lease.dns = '1.1.1.1';
  await probe.readStatus();
  assert.equal(snapshots, 3);
  await probe.readStatus();
  assert.equal(snapshots, 3);
  lease.dns = '0.0.0.0';
  await probe.readStatus();
  assert.equal(snapshots, 4);
  assert.equal(probe.recordedDns, '未获取');
  await probe.readStatus();
  assert.equal(snapshots, 4);

  Object.assign(probe,{accessGeneration:9,ethernetGeneration:-1,scanRows:[{ip:'old'}],
    lldpRows:[{source:'old'}],bridgePort:'13',interfaceIndex:'27',dhcpGeneration:9});
  lease.link_generation=0;
  await probe.readStatus();
  assert.equal(probe.accessGeneration,9);assert.equal(snapshots,4);
  lease.link_generation=1;
  await probe.readStatus();
  assert.equal(probe.accessGeneration,10);assert.equal(probe.dhcpGeneration,9);
  assert.equal(probe.scanRows.length,0);assert.equal(probe.lldpRows.length,0);
  assert.equal(probe.bridgePort,'');assert.equal(probe.interfaceIndex,'');
  assert.equal(probe.link,'正在确认地址');assert.equal(snapshots,4);
  await probe.readStatus();await probe.readStatus();
  assert.equal(snapshots,5);assert.equal(probe.accessGeneration,10);
  assert.equal(probe.link,'已获取地址');
  console.log('PASS: same-address Ethernet replug invalidates old evidence and records the confirmed access once');
  console.log('PASS: overview rejects mixed lease samples and suppresses expired results and disconnected lease values');
})().catch(error => {console.error(error); process.exitCode = 1;});

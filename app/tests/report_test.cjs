const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');
const bridgeQuery=source.slice(source.indexOf('  private async queryBridge('),source.indexOf('  private async queryInterface('));
const method=bridgeQuery+source.slice(source.indexOf('  private updateBridgeMac('),source.indexOf('  private canReuseSnmpResult('))+source.slice(source.indexOf('  private identitySource('),source.indexOf('  private captureSource('))+source.slice(source.indexOf('  private interfaceReportLines()'),source.indexOf('  private async exportReport()'));
const helperScope={exports:{}};vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/ManagementCheck.ets','utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,helperScope);
const bridgeScope={exports:{}};
vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/BridgeMib.ets','utf8'),
  {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,bridgeScope);
const {bridgeWalkRoot,vlanBridgeRoot}=bridgeScope.exports;
const scope={exports:{},bridgeMacQuery:bridgeScope.exports.bridgeMacQuery,bridgeIndexQuery:bridgeScope.exports.bridgeIndexQuery,parseUnicastMac:bridgeScope.exports.parseUnicastMac,bridgeWalkRoot,vlanBridgeRoot,managementLabel:helperScope.exports.managementLabel,managementInference:helperScope.exports.managementInference,macIdentity:()=> 'OUI_TEST'};vm.runInNewContext(ts.transpileModule('export class Harness {'+method+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
const h=new scope.exports.Harness();Object.assign(h,{deviceIp:'',bridgeRows:[],vlanBridgeRows:[],interfaceRows:[{index:12,inputErrors:'9 包'}],interfaceWalkScope:'SOURCE_AND_TARGET',interfaceWalkTimes:new Map([['COLUMN','READ_TIME · 达到上限']]),managementRows:[{kind:2,port:443,status:2,code:111,elapsed:3}],managementOrigin:'MANAGEMENT_ORIGIN',managementMessage:'MANAGEMENT_STATE',mtuOrigin:'MTU_ORIGIN',mtuSummary:'MTU_BOUND',traceRows:[],traceOrigin:'TRACE_ORIGIN',dhcpRows:[{server:'DHCP_SERVER',offered:'DHCP_OFFER'}],dhcpOrigin:'DHCP_ORIGIN',lldpRows:[{source:'02:00:00:00:00:01',fields:['switch','port1'],managementV6:'fe80:0000:0000:0000:0000:0000:0000:0007',remaining:5000}],lldpReadAt:'LLDP_READ_TIME',resultSources:[{tool:'Ping',target:'192.168.99.1',network:'192.168.98.42/22',started:'2026-12-11T10:00:00Z'}],scanRows:[],portRows:[],batchRows:[],snmpRows:[],ssdpRows:[],mdnsRows:[],historyRows:[{note:'现场中文备注'}],lastRead:0,scanComplete:false,rtspInput:'SECRET_RTSP',sshPassword:'SECRET_PASSWORD',snmpCommunity:'SECRET_COMMUNITY',terminalInput:'SECRET_INPUT',terminalOutput:'SECRET_OUTPUT',httpPath:'/SECRET_PATH',httpResult:'SECRET_BODY'});
h.reportText=()=>h.reportHeader()+h.historyRows.map(row=>JSON.stringify(row)+'\n').join('')+h.reportFooter();
let report=h.reportText();for(const secret of ['SECRET_RTSP','SECRET_PASSWORD','SECRET_COMMUNITY','SECRET_INPUT','SECRET_OUTPUT','SECRET_PATH','SECRET_BODY'])assert(!report.includes(secret));
for(const expected of ['SNMP 接口汇总','SOURCE_AND_TARGET','COLUMN','READ_TIME · 达到上限','9 包','MANAGEMENT_ORIGIN','MANAGEMENT_STATE','TCP 443：目标拒绝连接','MTU_ORIGIN','MTU_BOUND','DHCP_SERVER','DHCP_OFFER','DHCP_ORIGIN','LLDP_READ_TIME','来源网络：未确认','port1','fe80:0000:0000:0000:0000:0000:0000:0007','导出不代表邻居仍在线','现场中文备注','192.168.99.1','2026-12-11T10:00:00Z','完整扫描：false','网络数据年龄：未知','不同时间或网络'])assert(report.includes(expected));
assert(report.endsWith('\n'));
Object.assign(h,{bluetoothConnected:true, accessGeneration:2, mtuGeneration:2});
assert(h.reportText().includes('MTU 探测\n本次接入 · MTU_ORIGIN'));
h.accessGeneration=3;
assert(h.reportText().includes('MTU 探测\n此前接入 · MTU_ORIGIN'));
h.traceGeneration=2;
assert(h.reportText().includes('Traceroute\n此前接入 · TRACE_ORIGIN'));


Object.assign(h,{deviceIp:'192.168.99.1', ip:'192.168.99.2', subnetMask:'255.255.255.0', gateway:'192.168.99.1',
  link:'已获取地址', bluetoothConnected:true, networkIdentity:'connected', lastRead:Date.now(), accessGeneration:3,
  httpIdentityText:'海康威视 SECRET_HTTP_TITLE', ipBytes:ip=>ip.split('.').map(Number)});
h.resultSources.push({tool:'HTTP',target:h.deviceIp,network:'192.168.99.2/255.255.255.0 gw=192.168.99.1',accessGeneration:3});
assert(h.reportText().includes('192.168.99.1 · 品牌候选：HIKVISION（HTTP）'));
assert(!h.reportText().includes('SECRET_HTTP_TITLE'));
h.networkIdentity='';
assert(!h.reportText().includes('当前档案品牌线索'));
h.networkIdentity='connected';
h.leaseReadPending=true;
assert(!h.reportText().includes('当前档案品牌线索'));
assert(h.reportText().includes('地址状态：正在确认，以下为暂存值'));
h.leaseReadPending=false;
assert(h.reportText().includes('当前档案品牌线索'));
assert(h.reportText().includes('地址状态：已确认'));


h.accessGeneration++;
assert(!h.reportText().includes('当前档案品牌线索'));
h.resultSources.pop();
h.deviceIp='';
h.lastRead=Date.now()+60000;
assert(h.reportText().includes('地址状态：无当前读数'));
assert(h.reportText().includes('网络数据年龄：未知'));
h.lastRead=0;
h.scanComplete=true;h.scanRows=[{ip:'192.168.98.1',mac:'02:11:22:33:44:55'}];report=h.reportText();assert(report.includes('完整扫描：true'));assert(report.includes('02:11:22:33:44:55'));assert(report.includes('OUI_TEST'));
console.log('PASS: production report excludes credential/terminal/HTTP fields, preserves Chinese notes, provenance, missing age and completeness');

h.dhcpRows = [
  {server:'192.168.99.1', source_mac:'02:09:08:07:06:05', gateway:'192.168.99.1', offered:'192.168.98.43'},
  {server:'192.168.99.1', source_mac:'02:09:08:07:06:06', gateway:'192.168.98.1', offered:'192.168.98.44'},
];
const offerLines = h.reportText().split('\n').filter(line => line.startsWith('{"server":'));
assert.deepEqual(offerLines.map(line => JSON.parse(line)), h.dhcpRows);
assert(h.reportText().includes('观察到 1 个不同的 DHCP 服务器标识'));
assert(h.reportText().includes('已观察到 2 个不同的首选网关'));

const query = {ip:'192.168.1.9',time:'READ_TIME',statusOid:'1.3.6.1.4.1.11863.6.27.1.1.1.0',counterOid:'1.3.6.1.4.1.99.1.0'};
const row = (oid,type,value,truncated=false) => ({oid,type,value,truncated,hex:false});
h.snoopingResult=h.formatSnooping(query,[row(query.statusOid,2,'1'),row(query.counterOid,70,'18446744073709551615')]);
assert(h.reportText().includes('状态：启用'));
assert(h.reportText().includes('丢弃计数：18446744073709551615'));
assert(h.formatSnooping(query,[row(query.counterOid,2,'0'),row(query.statusOid,2,'0',true)]).includes('状态：未读取'));
assert(h.formatSnooping(query,[row(query.counterOid,2,'0')]).includes('丢弃计数：未读取'));
h.snoopingResult='';
h.dhcpSwitchNote='  接入交换机 VLAN 30，端口 7，丢弃计数 1 → 2  ';
let snoopingReport=h.reportText();
assert(snoopingReport.includes('交换机侧核对（现场填写）'));
assert(snoopingReport.includes('接入交换机 VLAN 30，端口 7，丢弃计数 1 → 2'));
const savedDhcpOrigin=h.dhcpOrigin;
h.dhcpOrigin='';
assert(!h.reportText().includes('丢弃计数 1 → 2'));
h.dhcpOrigin=savedDhcpOrigin;
h.dhcpSwitchNote='';
console.log('PASS: report preserves the observed MAC and offered gateway for each DHCP response sharing a server identifier');

h.networkToolMessage = 'NTP 查询 · 完成 · 0.1 秒';
h.networkToolResult = 'NTP 响应时间（UTC）：2026-12-14T06:25:43.000Z\n层级：2 · 已校验响应来源和请求标识。';
h.resultSources.push({tool:'网络工具',target:'NTP 192.168.99.1',network:'192.168.98.42/22',accessGeneration:3,started:'2026-12-14T06:25:42Z'});
Object.assign(h,{bluetoothConnected:true,accessGeneration:3});
assert(h.networkToolSourceLabel().startsWith('本次接入 · NTP'));
h.accessGeneration=4;
assert(h.reportText().includes('PTR / NetBIOS / WOL / NTP\n此前接入 · NTP'));

report = h.reportText();
for (const expected of [h.networkToolMessage, h.networkToolResult, 'NTP 192.168.99.1', '2026-12-14T06:25:42Z']) {
  assert(report.includes(expected), expected);
}
h.networkToolMessage = 'NTP 查询 · 响应数据无效';
h.networkToolResult = '未得到有效的服务器时间或层级。';
report = h.reportText();
assert(report.includes(h.networkToolMessage));
assert(report.includes(h.networkToolResult));
assert(!report.includes('2026-12-14T06:25:43.000Z'));
console.log('PASS: report preserves NTP UTC time, stratum and provenance, and omits the previous time after an invalid response');

h.accessGeneration = 4;
h.resultSources[0].accessGeneration = 3;
h.resultSources[1].accessGeneration = 4;
h.resultSources.push({tool:'旧记录',target:'—',network:'—',started:'—'});
const provenance = h.reportText().split('\n').filter(line => line.startsWith('{"tool":')).map(line => JSON.parse(line));
assert.deepEqual(provenance.map(row => row.access), ['此前接入','本次接入','接入归属未知']);
assert.equal(provenance[0].started, '2026-12-11T10:00:00Z');
assert(!Object.hasOwn(provenance[0], 'accessGeneration'));
console.log('PASS: report labels previous, current and unknown access without exposing internal counters');

const bridge = {mac:'00:11:22:33:44:55',port:'24',index:'',status:'已学习'};
h.interfaceRows=[];
h.bridgeRows=[bridge];
h.interfaceWalkTimes=new Map([[bridgeWalkRoot(0),'BRIDGE_TIME'],[bridgeWalkRoot(1),'STATUS_TIME · 达到上限']]);
report=h.reportText();
for(const value of ['BRIDGE-MIB 桥端口与 MAC 表','SOURCE_AND_TARGET','BRIDGE_TIME','STATUS_TIME · 达到上限',
  '已读列 2/3 · 1 条映射','00:11:22:33:44:55 · 桥端口 24 · ifIndex 未读取 · 状态 已学习']) assert(report.includes(value));
assert(!report.includes('SNMP 接口汇总'));
h.bridgeRows=[];
h.vlanBridgeRows=[{key:'15-'+bridge.mac,vlan:'10, 20',fdb:'15',bridge:{...bridge,index:'501'}}];
h.interfaceWalkTimes=new Map([[vlanBridgeRoot(0),'VLAN_TIME'],[vlanBridgeRoot(1),'FDB_TIME'],[bridgeWalkRoot(2),'IFINDEX_TIME']]);
report=h.reportText();
for(const value of ['Q-BRIDGE-MIB 跨 VLAN MAC 表','已读列 3/4 · 1 条映射','00:11:22:33:44:55 · FDB 15 · VLAN 10, 20 · 桥端口 24 · ifIndex 501',
  'VLAN_TIME','FDB_TIME','IFINDEX_TIME','桥端口可能是上联口','DHCP snooping 配置需在交换机核对']) assert(report.includes(value));
assert(!report.includes('BRIDGE-MIB 桥端口与 MAC 表'));
console.log('PASS: exported bridge and VLAN mappings preserve source, column timestamps, limits and missing ifIndex; DHCP scope retained');

const exportMethod = source.slice(source.indexOf('  private async exportReport()'), source.indexOf('  private async saveSnapshot('));
let chunks = [], closed = 0, mode = 'normal';
const exportScope = {exports:{}, util:{TextEncoder}, picker:{DocumentViewPicker:class {
  async save(opts){assert(opts.newFileNames[0].startsWith('TraceLan-'));return mode==='cancel'?[]:['file'];}
}}, fileIo:{
  OpenMode:{READ_WRITE:1,TRUNC:2},
  openSync(path,flags){assert.equal(path,'file');assert.equal(flags,3);return {fd:4};},
  closeSync(file){assert.equal(file.fd,4);closed++;},
  async write(fd,buffer){
    await Promise.resolve();assert.equal(fd,4);assert(buffer.byteLength<=16384);
    if(mode==='zero' || (mode==='partialFailure' && chunks.length > 0))return 0;
    const bytes=Buffer.from(buffer).subarray(0,4099);chunks.push(bytes);return bytes.length;
  }
}};
// Harmony's encoder returns the complete byte array.
exportScope.util.TextEncoder=class {encodeInto(value){return new TextEncoder().encode(value);}};
vm.runInNewContext(ts.transpileModule('export class Harness {'+exportMethod+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,exportScope);
(async()=>{
  const app=new exportScope.exports.Harness();
  const report='网迹侦探\n'.repeat(8000);
  Object.assign(app,{reportHeader:()=>report,reportFooter:()=>"",historyRows:[],getUIContext:()=>({getHostContext:()=>({})})});
  await app.exportReport();assert.equal(Buffer.concat(chunks).toString(),report);assert.equal(closed,1);
  assert.equal(app.exportMessage,'报告已保存');
  mode='cancel';await app.exportReport();assert.equal(closed,1);assert.equal(app.exportMessage,'已取消导出');
  mode='zero';await app.exportReport();assert.equal(closed,2);assert(app.exportMessage.includes('文件写入未完成'));
  chunks = []; mode = 'partialFailure';
  await app.exportReport();
  assert.equal(Buffer.concat(chunks).length, 4099);
  assert.equal(closed, 3);
  assert(app.exportMessage.includes('目标文件可能不完整'));
  assert.equal(app.exportBusy,false);
  mode='normal'; chunks=[];
  const storeScope={exports:{},require:()=>({})};
  vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/ProbeStore.ets','utf8'),
    {compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,storeScope);
  const store=new storeScope.exports.ProbeStore();
  let released=0;
  store.open=async()=>{};
  store.store={querySql:async(sql,args)=>{
    assert.deepEqual(Array.from(args),[0,-1]);
    let index=0;
    return {goToNextRow:()=>++index<=502,
      getLong:k=>k===0?index:k===2?443:k===5?index%2:123,
      getString:k=>({1:'192.168.98.4',3:'房间'+index,4:'备注\n下一行',7:'LAN',8:'复查完成'})[k],
      close:()=>released++};
  }};
  Object.assign(app,{localStore:store,deviceRows:[],favoritesOnly:true});
  await app.exportText(true);
  const lines=Buffer.concat(chunks).toString().trim().split('\n');
  assert(chunks.length < 100, 'expected bounded batch writes');
  assert.equal(lines.length,504);assert.equal(JSON.parse(lines[502]).name,'房间502');
  assert.equal(JSON.parse(lines[502]).note,'备注\n下一行');
  assert.equal(JSON.parse(lines[502]).favorite,false);
  assert.equal(JSON.parse(lines[1]).favorite,true);
  assert(app.exportMessage.includes('502') && closed===4 && released===1);
  chunks=[];mode='partialFailure';await app.exportText(true);
  assert(app.exportMessage.includes('可能不完整') && released===2 && closed===5 && !app.exportBusy);
  chunks=[]; mode='normal';
  let release;
  const write=exportScope.fileIo.write;
  exportScope.fileIo.write=async (fd,bytes)=>{
    if(chunks.length===1) await new Promise(resolve=>release=resolve);
    return write(fd,bytes);
  };
  const pending=app.exportText(true);
  await new Promise(resolve=>setImmediate(resolve));
  assert(app.exportBusy && closed===5 && released===2 && chunks.length===1);
  await app.exportReport();
  assert.equal(chunks.length,1);
  release();await pending;
  assert.equal(closed,6);assert.equal(released,3);assert(!app.exportBusy);
  assert.equal(Buffer.concat(chunks).toString().trim().split('\n').length,504);
  chunks=[];release=undefined;
  const hosts=JSON.stringify(Array(1024).fill({ip:'192.168.98.42',mac:'02:11:22:33:44:55'}));
  app.historyRows=Array.from({length:200},(_,id)=>({id,hosts,note:'机房'+id,password:'OMIT_SECRET'}));
  app.reportHeader=()=> '报告头\n';
  app.reportFooter=()=> '报告尾\n';
  const sizes=[];
  const encode=exportScope.util.TextEncoder;
  exportScope.util.TextEncoder=class extends encode {
    encodeInto(value){ sizes.push(value.length);return super.encodeInto(value); }
  };
  const saving=app.exportReport();
  await new Promise(resolve=>setImmediate(resolve));
  assert.equal(sizes.length,2);
  app.historyRows[199].note='变更后的备注';
  app.historyRows=[];
  release();await saving;
  assert.equal(sizes.length,202);
  assert(Math.max(...sizes)<100000);
  const exported=Buffer.concat(chunks).toString().trim().split('\n');
  assert.equal(exported.length,202);
  assert.equal(exported[0],'报告头');assert.equal(exported[201],'报告尾');
  for(let i=0;i<200;i++)assert.deepStrictEqual(JSON.parse(exported[i+1]),{id:i,hosts,note:'机房'+i});
  assert.equal(closed,7);assert(!app.exportBusy);
  console.log('PASS: 200 snapshots of 1024 hosts streamed individually, fixed at export start, extra fields excluded');
  console.log('PASS: delayed device batch keeps file and cursor alive and blocks concurrent export');
  console.log('PASS: all 502 device records exported independently of visible filters, file and cursor closed on failure');
  console.log('PASS: export preserves UTF-8 over bounded partial writes, cancels cleanly, and closes on write failure');
})().catch(error=>{console.error(error);process.exitCode=1;});

Object.assign(h,{bluetoothConnected:true,accessGeneration:8,scanGenerationAtStart:7,dhcpGeneration:8,
 dhcpRows:[{gateway:'192.168.11.1',server:'192.168.11.2',source_mac:'02:00:00:00:00:01'},
 {gateway:'192.168.11.1',server:'192.168.11.3'},{gateway:'0.0.0.0'},{}]});
assert(h.offerSummary().includes('本次接入 · 已观察到 1 个'));
assert(h.offerSummary().includes('2 条 Offer 未提供网关'));
assert(h.offerSummary().includes('观察到 2 个不同的 DHCP 服务器标识'));
assert(!h.offerSummary().includes('网关不一致'));
h.dhcpRows.push({gateway:'192.168.11.254',server:'192.168.11.4',source_mac:'02:00:00:00:00:02'});
report=h.reportText();
assert(report.includes('ARP 扫描\n此前接入'));
assert(report.includes('网关不一致'));
assert(report.includes('192.168.11.254 ← 192.168.11.4 / 02:00:00:00:00:02'));
assert(!report.includes('对应多个提议网关'));
h.dhcpRows.push({gateway:'192.168.11.254',server:'192.168.11.7',source_mac:'02:00:00:00:00:01'});
assert(h.reportText().includes('同一帧来源 02:00:00:00:00:01 对应多个提议网关：192.168.11.1、192.168.11.254'));
h.dhcpRows.pop();
let bridgeScrolls=0;
Object.assign(h,{snmpTarget:'192.168.11.10',wolMac:'',bridgePort:'4',interfaceIndex:'12',foregroundBusy:()=>false,
  pageScrollers:[null,null,null,{scrollTo:()=>bridgeScrolls++}]});
h.useOfferSourceForBridge({source_mac:'02:00:00:00:00:ab'});
assert.equal(h.wolMac,'02:00:00:00:00:AB');
assert.equal(h.snmpTarget,'192.168.11.10');
assert.equal(h.selectedTool,4);
assert.equal(h.bridgePort,'');
assert.equal(h.interfaceIndex,'');
assert.equal(bridgeScrolls,1);
h.useOfferSourceForBridge({source_mac:'FF:FF:FF:FF:FF:FF'});
assert.equal(bridgeScrolls,1);
assert(h.dhcpMessage.includes('没有可用于定位'));
h.accessGeneration++;
h.useOfferSourceForBridge({source_mac:'02:00:00:00:00:CD'});
assert.equal(h.wolMac,'02:00:00:00:00:AB');
h.accessGeneration--;
const retainedRows=h.dhcpRows;
const firstGateway={gateway:'192.168.11.1',server:'192.168.11.2'};
const secondGateway={gateway:'192.168.11.254',server:'192.168.11.4'};
h.dhcpRows=[{...firstGateway,source_mac:'02:00:00:00:00:ab'},{...secondGateway,source_mac:'02:00:00:00:00:AB'}];
assert(h.offerSummary().includes('同一帧来源 02:00:00:00:00:AB'));
for (const invalidSource of ['', '00:00:00:00:00:00', 'FF:FF:FF:FF:FF:FF']) {
  h.dhcpRows=[{...firstGateway,source_mac:invalidSource},{...secondGateway,source_mac:invalidSource}];
  assert(!h.offerSummary().includes('同一帧来源'));
  assert(h.offerSummary().includes('已观察到 2 个不同的首选网关'));
}
h.dhcpRows=retainedRows;


Object.assign(h,{gateway:'192.168.11.1',link:'已获取地址',lastRead:Date.now(),leaseReadPending:false});
assert(h.offerSummary().includes('探针当前网关：192.168.11.1；不同的提议网关：192.168.11.254'));
h.leaseReadPending=true;
assert(!h.offerSummary().includes('探针当前网关'));
h.leaseReadPending=false;
const confirmedGateway = h.gateway;
const confirmedReadAt = h.lastRead;
for (const timestamp of [0, Date.now()-16000, Date.now()+60000]) {
  h.lastRead=timestamp;
  assert(!h.offerSummary().includes('探针当前网关'));
  assert(h.offerSummary().includes('192.168.11.254'));
}
h.lastRead=confirmedReadAt;
for (const unknownGateway of ['', '0.0.0.0']) {
  h.gateway=unknownGateway;
  assert(!h.offerSummary().includes('探针当前网关'));
}
h.gateway=confirmedGateway;

h.accessGeneration++;
assert(h.offerSummary().includes('此前接入'));
assert(!h.offerSummary().includes('探针当前网关'));
const previousOffers = h.dhcpRows;
h.dhcpRows = [];
assert(h.reportText().includes('此前接入 · 暂无 Offer 明细'));
const previousOfferOrigin = h.dhcpOrigin;
h.dhcpOrigin = '';
assert(h.reportText().includes('尚无采样记录'));
h.dhcpOrigin = previousOfferOrigin;
h.dhcpRows = previousOffers;

console.log('PASS: reports separate prior ARP access, group gateways by Offer and distinguish missing gateways from disagreement');

Object.assign(h,{interfaceGeneration:9,dhcpGeneration:9,interfaceWalkScope:'192.168.11.230/24 gw=192.168.11.1/192.168.11.10',
 interfaceWalkTimes:new Map([[bridgeWalkRoot(0),'TIME-A'],[vlanBridgeRoot(1),'TIME-B']])});
const learned={mac:'02:00:00:00:00:01',port:'13',index:'27',status:'已学习并用于转发'};
h.bridgeRows=[learned,{...learned,port:'14',status:'无效或已老化'},{...learned,port:'15',status:''}];
h.vlanBridgeRows=[{bridge:{...learned,port:'17'},fdb:'2',vlan:'20, 21'}];
let summary=h.offerSummary();
for(const part of ['桥端口 13','ifIndex 27','桥端口 17','VLAN 20, 21','TIME-A','TIME-B','192.168.11.10','中继'])assert(summary.includes(part));
for(const port of ['14','15'])assert(!summary.includes('桥端口 '+port));
assert(h.reportText().includes('02:00:00:00:00:01 → 桥端口 13'));
for(const field of ['dhcpGeneration','interfaceGeneration','accessGeneration']){
 h[field]++;assert(!h.offerSummary().includes('桥端口 13'));h[field]--;
}
h.bluetoothConnected=false;assert(!h.offerSummary().includes('桥端口 13'));
console.log('PASS: Offer source to learned ports including shared VLAN records, stale and disconnected access excluded');
h.bluetoothConnected=true;
h.interfaceWalkTimes.clear();
assert(h.offerSummary().includes('尚未读取 MAC 表'));
h.interfaceWalkTimes.set(bridgeWalkRoot(0),'TIME-A');
h.vlanBridgeRows=[];
assert(h.offerSummary().includes('02:00:00:00:00:02 · 已读部分未匹配'));
assert(h.offerSummary().includes('桥端口 13'));
h.interfaceWalkTimes.set(bridgeWalkRoot(1),'TIME-B · 达到上限，结果不完整');
assert(h.offerSummary().includes('读取不完整'));
h.interfaceWalkTimes.set(bridgeWalkRoot(1),'TIME-C');
assert(h.offerSummary().includes('已读 MAC 表中未匹配'));
h.bridgeRows=[{...learned,port:'0'},{...learned,status:'无效或已老化'}];
assert(h.offerSummary().includes('已找到记录，未确认有效'));
assert(!h.offerSummary().includes('→ 桥端口'));
h.dhcpRows=[{source_mac:'FF:FF:FF:FF:FF:FF'},{}];
assert(h.offerSummary().includes('缺少可用的帧来源'));
console.log('PASS: missing, partial, truncated, unmatched and unusable switch records distinguished per Offer source');

(async () => {
  const requests=[];
  const app=Object.assign(new scope.exports.Harness(),{
    snmpTarget:'192.168.11.10', wolMac:'', bridgePort:'4', interfaceIndex:'12',
    bluetoothConnected:true, accessGeneration:3, dhcpGeneration:3,
    foregroundBusy:()=>false, pageScrollers:[null,null,null,{scrollTo(){}}],
    async beginSnmp(walk) { requests.push({target:this.snmpTarget,oids:this.snmpOids,walk}); }
  });
  app.useOfferSourceForBridge({source_mac:'02:00:00:00:00:AB'});
  assert.deepEqual(requests,[]);
  await app.queryBridge(false);
  assert.deepEqual(requests,[{
    target:'192.168.11.10',
    oids:'1.3.6.1.2.1.17.4.3.1.2.2.0.0.0.0.171,1.3.6.1.2.1.17.4.3.1.3.2.0.0.0.0.171',
    walk:false
  }]);
  app.updateBridgePort('7');
  await app.queryBridge(true);
  assert.deepEqual(requests.at(-1),{target:'192.168.11.10',oids:'1.3.6.1.2.1.17.1.4.1.2.7',walk:false});
  console.log('PASS: Offer handoff stages a MAC; explicit bridge actions use the selected switch and correct OIDs');
})().catch(error=>{console.error(error);process.exitCode=1;});

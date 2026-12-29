const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source=fs.readFileSync('entry/src/main/ets/common/MacIdentity.ets','utf8');const scope={exports:{}};
vm.runInNewContext(ts.transpileModule(source,{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);
const f=scope.exports.macIdentity,table=new Map([['001122','Test Organization'],['021122','Must Not Match']]);
assert(f('00:11:22:aa:bb:cc',table).includes('Test Organization'));
assert(f('02:11:22:AA:BB:CC',table).includes('本地管理'));assert(!f('02:11:22:AA:BB:CC',table).includes('Must Not Match'));
assert.equal(f('FF:FF:FF:FF:FF:FF',table),'广播地址');assert.equal(f('01:00:5E:00:00:01',table),'组播地址');
assert.equal(f('00:00:00:00:00:00',table),'未指定地址');
for(const bad of ['00:11:22','001122334455','00:11:22:33:44:GG'])assert.equal(f(bad,table),'MAC 格式无效');
assert(f('00:11:23:00:00:01',table).includes('未匹配'));assert(f('00:11:22:00:00:01',table).includes('不代表设备型号'));
console.log('PASS: production MAC identity: normalized prefix match, locally administered exclusion, multicast/broadcast/zero, invalid/unknown and no model claim');

const parse = scope.exports.parseMacPrefixes;
const overlapping = parse('001122\tParent\n001122A\tMedium\n001122ABC\tSmall\nBAD\tIgnored\n001122AB\tIgnored');
assert.equal(overlapping.size, 3);
assert(f('00:11:22:AB:C0:00', overlapping).includes('Small'));
assert(f('00:11:22:AB:D0:00', overlapping).includes('Medium'));
assert(f('00:11:22:B0:00:00', overlapping).includes('Parent'));

const data=fs.readFileSync('entry/src/main/resources/rawfile/oui.tsv','utf8');
const bundled=parse(data);
const lines=data.trimEnd().split('\n');
assert.equal(bundled.size,lines.length);
const metadata=JSON.parse(fs.readFileSync('entry/src/main/resources/rawfile/oui-source.json','utf8'));
assert.equal(bundled.size,metadata.entries);assert(bundled.size>30000);
const counts = {6:0,7:0,9:0};
for(const [key] of bundled) {
  counts[key.length]++;
  const first=parseInt(key.slice(0,2),16);
  if((first&3)!==0||key==='000000') continue;
  const address=key.padEnd(12,'1');
  const mac=address.match(/../g).join(':');
  const vendor=bundled.get(address.slice(0,9)) ?? bundled.get(address.slice(0,7)) ?? bundled.get(address.slice(0,6));
  assert(f(mac,bundled).includes(vendor));
}
assert.equal(counts[6],metadata.registries['MA-L'].entries);
assert.equal(counts[7],metadata.registries['MA-M'].entries);
assert.equal(counts[9],metadata.registries['MA-S'].entries);
assert(counts[7]>3000&&counts[9]>3000);
console.log('PASS: package metadata and every MA-L/MA-M/MA-S prefix round-trip; longest-prefix priority and malformed rows verified');

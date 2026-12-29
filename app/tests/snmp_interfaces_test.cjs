const fs = require('fs'), vm = require('vm'), assert = require('assert');
const ts = require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
const source = fs.readFileSync('entry/src/main/ets/common/SnmpInterfaces.ets', 'utf8');
const scope = {exports:{}};
vm.runInNewContext(ts.transpileModule(source,{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText, scope);
const { interfaceQuery, interfaceStatuses } = scope.exports;
assert.equal(interfaceQuery('2147483647').split(',').length, 8);
for (const input of ['0','-1','1.0','01','2147483648','x','']) assert.throws(()=>interfaceQuery(input));
const base='1.3.6.1.2.1.2.2.1.', ext='1.3.6.1.2.1.31.1.1.1.';
const row=(oid,value,type=2,truncated=false)=>({oid,value,type,truncated});
const values=[row(base+'7.12','1'),row(base+'8.12','7'),row(base+'2.12','上联口',4),row(base+'5.12','4294967295',66),row(ext+'15.12','10000',66),row(base+'10.12','4294967295',65),row(base+'8.2','4'),row(base+'7.2','99'),row(base+'16.12','4294967296',65),row(base+'2.12.1','fake',4),row(base+'8.3','1',4),row(base+'8.4','1',2,true)];
let result=interfaceStatuses(values);
assert.equal(result.length,4); assert.equal(result[0].index,2);
assert.equal(result[0].oper,'未知'); assert.equal(result[0].admin,'未知枚举 99');
assert.equal(result[1].oper,'未读取'); assert.equal(result[2].oper,'未读取');
const port=result[3]; assert.equal(port.index,12); assert.equal(port.admin,'启用');
assert.equal(port.oper,'下层接口关闭'); assert.equal(port.description,'上联口');
assert.equal(port.speed,'10000 Mbit/s（ifHighSpeed）'); assert.equal(port.sent,'未读取');
assert.equal(port.received,'4294967295 字节（Counter32）');
assert.equal(interfaceStatuses(values.reverse())[3].speed,port.speed);
assert.equal(interfaceStatuses([row(base+'5.1','4294967295',66)])[0].speed,'超出 ifSpeed 范围，需读取 ifHighSpeed');
assert.equal(interfaceStatuses([row(base+'8.2147483648','1')]).length,0);
console.log('PASS: IF-MIB query/index bounds, sparse interfaces, enum semantics, missing/truncated/wrong types, Counter32 bounds, high-speed precedence');

const errorQuery=interfaceQuery('12',true).split(',');
assert.equal(errorQuery.length,8);
assert(errorQuery.includes(base+'14.12') && errorQuery.includes(base+'20.12'));
const errors=interfaceStatuses([row(base+'14.12','0',65),row(base+'20.12','4294967295',65),row(base+'14.3','4294967296',65),row(base+'20.3','123',2)]);
assert.equal(errors[1].inputErrors,'0 包（Counter32）');
assert.equal(errors[1].outputErrors,'4294967295 包（Counter32）');
assert.equal(errors[0].inputErrors,'未读取');
assert.equal(errors[0].outputErrors,'未读取');

const { interfaceWalkRoot } = scope.exports;
assert.equal(interfaceWalkRoot(0), base+'8');
assert.equal(interfaceWalkRoot(3), base+'14');
assert.equal(interfaceWalkRoot(4), base+'20');
assert.equal(interfaceStatuses([row(interfaceWalkRoot(0)+'.9','1'),row(interfaceWalkRoot(0)+'.2','2')]).map(x=>x.index).join(','),'2,9');
for (const index of [-1, 5, 1.5, NaN]) assert.throws(()=>interfaceWalkRoot(index));
const page=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');
const methods=page.slice(page.indexOf('  private clearInterfaceWalk()'),page.indexOf('  private snmpValueText('));
const mergeScope={exports:{}, interfaceStatuses};
vm.runInNewContext(ts.transpileModule('export class Harness {'+methods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,mergeScope);
const h=new mergeScope.exports.Harness();
Object.assign(h,{interfaceWalkHistory:new Map(),interfaceWalkTimes:new Map(),snmpValueText:item=>item.value});
h.activeWalkRoot=base+'8'; h.snmpRows=[row(base+'8.12','1')]; h.mergeInterfaceWalk();
h.activeWalkRoot=base+'14'; h.snmpRows=[row(base+'14.12','9',65),row(base+'20.12','5',65)]; h.mergeInterfaceWalk();
assert.equal(h.interfaceRows[0].oper,'运行');
assert.equal(h.interfaceRows[0].inputErrors,'9 包（Counter32）');
assert.equal(h.interfaceRows[0].outputErrors,'未读取');
h.snmpRows=[]; h.mergeInterfaceWalk(); assert.equal(h.interfaceRows[0].inputErrors,'未读取');
h.clearInterfaceWalk(); assert.equal(h.interfaceRows.length,0); assert.equal(h.interfaceWalkHistory.size,0);
const batchMethods = page.slice(page.indexOf('  private endInterfaceBatch()'),page.indexOf('  private clearInterfaceWalk()'));
const batchScope={exports:{}, interfaceWalkRoot};
vm.runInNewContext(ts.transpileModule('export class Harness {'+batchMethods+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,batchScope);
(async()=>{
  const batch=new batchScope.exports.Harness();
  const roots=[];
  Object.assign(batch,{interfaceBatchSecret:[],client:{},snmpTarget:'192.168.1.1',snmpCommunity:'test',
    foregroundBusy:()=>false,clearInterfaceWalk(){},startRefresh(){},beginSnmp:async (walk,root,mode)=>{
      assert(walk && mode);roots.push(root);batch.snmpActive=true;
    }});
  await batch.beginInterfaceBatch();
  assert.equal(batch.snmpCommunity,'');
  for(let i=1;i<5;i++) await batch.advanceInterfaceBatch();
  assert.equal(new Set(roots).size,5);
  const retained=batch.interfaceBatchSecret;
  batch.client={};
  await batch.advanceInterfaceBatch();
  assert(retained.every(byte=>byte===0));
  assert.equal(roots.length,5);
  console.log('PASS: interface batch reads five distinct columns and clears credential on session change');
})().catch(error=>{console.error(error);process.exitCode=1;});
const stopMethod=page.slice(page.indexOf('  private async stopSnmp()'), page.indexOf('  private async beginSsdp()'));
const stopScope={exports:{}};
vm.runInNewContext(ts.transpileModule('export class Harness {'+stopMethod+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,stopScope);
(async()=>{
  const h=new stopScope.exports.Harness();let writes=0;
  Object.assign(h,{snmpActive:true,client:{},reading:true,batch:true,endInterfaceBatch(){this.batch=false;},scanCommand:async bytes=>{assert.equal(bytes[0],5);writes++;}});
  await h.stopSnmp();
  assert(h.snmpStopPending && !h.batch && writes===0);
  h.reading=false;
  await h.stopSnmp();
  assert(!h.snmpStopPending && writes===1 && !h.reading);
  for (const fail of [false,true]) {
    let finish;
    h.reading=false;
    h.scanCommand=()=>new Promise((resolve,reject)=>{
      finish=()=>fail?reject(Error('old cancel')):resolve({});
    });
    const pending=h.stopSnmp();
    h.client={};h.reading=true;h.snmpIo=true;h.snmpMessage='新连接';
    finish();
    await pending;
    assert(h.reading&&h.snmpIo);
    assert.equal(h.snmpMessage,'新连接');
  }

})().catch(error=>{console.error(error);process.exitCode=1;});
assert(interfaceQuery('12',false,true).split(',').includes(ext+'6.12'));
assert(interfaceQuery('12',false,true).split(',').includes(ext+'10.12'));
const counters=[row(ext+'6.12','18446744073709551615',70),row(base+'10.12','123',65),
  row(ext+'10.12','18446744073709551616',70),row(base+'16.12','456',65)];
for(const records of [counters,[...counters].reverse()]){
  const [result]=interfaceStatuses(records);
  assert.equal(result.received,'18446744073709551615 字节（Counter64）');
  assert.equal(result.sent,'456 字节（Counter32）');
}

const file = fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8');
const poll = file.slice(file.indexOf('  private async pollSnmp()'),file.indexOf('  private updateSnmpTarget('));
const pollScope = {exports:{}, util:{TextDecoder:{create:()=>({decodeWithStream:b=>Buffer.from(b).toString()})}}};
vm.runInNewContext(ts.transpileModule('export class Harness {'+poll+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,pollScope);
(async()=>{
  for(const [patch,error] of [
    [{},''],[{oid:ext+'1.13'},'分片与当前结果不一致'],[{type:2},'分片与当前结果不一致'],
    [{hex:false},'分片与当前结果不一致'],[{truncated:true},'分片与当前结果不一致'],
    [{value:'z1'},'分片无效'],[{value:'c'},'分片无效']
  ]){
    const h = new pollScope.exports.Harness();
    const basePage = {task:10,state:1,count:1,ms:50,oid:ext+'1.12',type:4,hex:true,truncated:false};
    const pages = [{...basePage,part:1,next:0,value:'ab'.repeat(40)},
      {...basePage,state:2,part:0,next:1,value:'cd',...patch}];
    Object.assign(h,{snmpActive:true,snmpTask:-1,snmpCursor:0,snmpPart:0,snmpRows:[],
      activeWalkRoot:ext+'1',scanCommand:async()=>({}),
      client:{readCharacteristicValue:async()=>({characteristicValue:Buffer.from(JSON.stringify(pages.shift()))})},
      mergeInterfaceWalk(){},endInterfaceBatch(){},endSnmpPolling(){this.snmpActive=false;},startRefresh(){}});
    await h.pollSnmp();
    assert.equal(h.snmpRows.length,0);
    await h.pollSnmp();
    assert.equal(h.snmpRows.length,error?0:1);
    if(error)assert(h.snmpMessage.includes(error));
    else assert.equal(h.snmpRows[0].value,'ab'.repeat(40)+'cd');
  }
  const h = new pollScope.exports.Harness();
  Object.assign(h,{snmpActive:true,snmpActiveTarget:'192.168.1.1',snmpTask:-1,snmpCursor:0,snmpPart:0,snmpRows:[],
    scanCommand:async()=>({}),client:{readCharacteristicValue:async()=>({characteristicValue:Buffer.from(
      JSON.stringify({target:'192.168.1.2',task:3,state:2,count:0}))})},
    endInterfaceBatch(){},endSnmpPolling(){this.snmpActive=false;},startRefresh(){}});
  await h.pollSnmp();
  assert(h.snmpMessage.includes('目标不一致'));
  assert.equal(h.snmpRows.length,0);
  Object.assign(h,{snmpActive:true,snmpTask:3,snmpCursor:1,snmpPart:1,snmpRows:[{oid:'1.3'}],
    interfaceRows:[{index:1}],clearInterfaceWalk(){this.interfaceRows=[];},
    client:{readCharacteristicValue:async()=>({characteristicValue:Buffer.from(
      JSON.stringify({target:'192.168.1.1',task:3,state:4,count:0,network_changed:true}))})}});
  await h.pollSnmp();
  assert(h.snmpMessage.includes('以太网接入已变化'));
  assert.equal(h.interfaceRows.length,0);
  assert.equal(h.snmpRows.length,0);
  assert.equal(h.snmpActive,false);
  console.log('PASS: SNMP reader joins matching chunks and rejects mixed OID fragments');
})().catch(error=>{console.error(error);process.exitCode=1;});

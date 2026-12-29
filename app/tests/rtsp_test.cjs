const fs=require('fs'),vm=require('vm'),assert=require('assert');const ts=require('/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');const scope={exports:{}};vm.runInNewContext(ts.transpileModule(fs.readFileSync('entry/src/main/ets/common/RtspAddress.ets','utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,scope);const f=scope.exports.rtspAddress;
for(const good of ['rtsp://192.168.99.10:554/stream',' RTSP://camera.local/live?channel=1 ','rtsp://camera.local./live%20one'])assert.equal(f(good),good.trim().replace(/^RTSP:/i,'rtsp:'));
for(const bad of ['http://camera/live','rtsp://user:pass@camera/live','rtsp://user%40camera/live','rtsp://256.1.1.1/live','rtsp://cam:0/live','rtsp://cam:65536/live','rtsp://cam\n/live','rtsp://[::1]/live','rtsp://-bad/live','rtsp://camera/live#fragment','rtsp://camera/live%2','rtsp://camera/live\\name','rtsp://012.1.1.1/live','rtsp://camera/live%0d','rtsp://camera/live?x=%00','rtsp://camera/'+ 'x'.repeat(2048)])assert.throws(()=>f(bad));
const preset=scope.exports.rtspPreset;
assert.equal(preset('192.168.11.20',true,false),'rtsp://192.168.11.20:554/Streaming/Channels/101');
assert.equal(preset(' camera.local:8554 ',true,true),'rtsp://camera.local:8554/Streaming/Channels/102');
assert.equal(preset('camera.local',false,false),'rtsp://camera.local:554/stream1');
assert.equal(preset('camera.local',false,true),'rtsp://camera.local:554/stream2');
for(const bad of ['','camera.local/live','user:secret@camera','camera.local:0']) assert.throws(()=>preset(bad,true,true));
assert.equal(preset('camera.local',true,true,'12'),'rtsp://camera.local:554/Streaming/Channels/1202');
assert.throws(()=>preset('camera.local',true,false,'0'));
assert.equal(preset('camera.local',false,false,''),'rtsp://camera.local:554/stream1');
assert.equal(preset('camera.local',false,true,'2'),'rtsp://camera.local:554/stream2&channel=2');
assert.throws(()=>preset('camera.local',false,true,'3'));
const source=fs.readFileSync('entry/src/main/ets/pages/Index.ets','utf8'),method=source.slice(source.indexOf('  private fillRtspPreset('),source.indexOf('  private endMtu()'));
const archiveMethod=source.slice(source.indexOf('  private useDeviceForRtsp('),source.indexOf('  private async recheckDevice('));
const harness={exports:{},rtspAddress:f,rtspPreset:preset};vm.runInNewContext(ts.transpileModule('export class Harness {'+method+archiveMethod+'}',{compilerOptions:{module:ts.ModuleKind.CommonJS}}).outputText,harness);
(async()=>{const h=new harness.exports.Harness();
const clipboard=[];
harness.pasteboard={
  MIMETYPE_TEXT_PLAIN:'text/plain',ShareOption:{LOCALDEVICE:1},
  createData:(type,address)=>({type,address,getProperty:()=>({}),setProperty(property){this.property=property;}}),
  getSystemPasteboard:()=>({setData:async data=>{clipboard.push(data);}})
};
h.rtspInput=' RTSP://camera.local/live ';
await h.copyRtsp();
assert.equal(clipboard[0].address,'rtsp://camera.local/live');
assert.equal(clipboard[0].property.shareOption,1);
assert.equal(h.rtspInput,' RTSP://camera.local/live ');
h.rtspInput='rtsp://user:SECRET@camera.local/live';
await h.copyRtsp();
assert.equal(clipboard.length,1);
assert(!h.rtspMessage.includes('SECRET'));
const getSystemPasteboard=harness.pasteboard.getSystemPasteboard;
harness.pasteboard.getSystemPasteboard=()=>({setData:async()=>{throw Error('INTERNAL_CLIPBOARD_ERROR');}});
h.rtspInput='rtsp://camera.local/manual-fallback';
await h.copyRtsp();
assert.equal(h.rtspInput,'rtsp://camera.local/manual-fallback');
assert(h.rtspMessage.includes('手动复制'));
assert(!h.rtspMessage.includes('INTERNAL_CLIPBOARD_ERROR'));
assert(!h.rtspOpening);
harness.pasteboard.getSystemPasteboard=getSystemPasteboard;


h.rtspInput='rtsp://camera.local/custom';
h.rtspHikvisionChannel='1';
h.rtspTpChannel='';
h.rtspHost='camera.local/path';
h.fillRtspPreset(true,false);
assert.equal(h.rtspInput,'rtsp://camera.local/custom');
assert(h.rtspMessage.includes('请输入摄像头'));
h.rtspHost='camera.local:8554';
h.fillRtspPreset(false,true);
assert.equal(h.rtspInput,'rtsp://camera.local:8554/stream2');
h.rtspHikvisionChannel='12';
h.rtspTpChannel='2';
h.fillRtspPreset(true,false);
assert.equal(h.rtspInput,'rtsp://camera.local:8554/Streaming/Channels/1201');
h.fillRtspPreset(false,true);
assert.equal(h.rtspInput,'rtsp://camera.local:8554/stream2&channel=2');
h.rtspTpChannel='3';
h.fillRtspPreset(false,false);
assert.equal(h.rtspInput,'rtsp://camera.local:8554/stream2&channel=2');
assert.match(h.rtspMessage,/双目镜头/);
h.fillRtspPreset(true,true);
assert.equal(h.rtspInput,'rtsp://camera.local:8554/Streaming/Channels/1202');

assert.equal(h.rtspMessage,'');
h.rtspTpChannel='';

h.rtspHikvisionChannel='12';
h.rtspTpChannel='2';
h.useDeviceForRtsp({ip:'192.168.11.99',port:80});
assert.equal(h.rtspHost,'192.168.11.99');
assert.equal(h.rtspHikvisionChannel,'1');
assert.equal(h.rtspTpChannel,'');
assert.equal(h.rtspInput,'');
assert.equal(h.selectedTool,10);
h.fillRtspPreset(false,false);
assert.equal(h.rtspInput,'rtsp://192.168.11.99:554/stream1');
h.rtspHost='192.168.11.99:8554';
h.rtspInput='rtsp://192.168.11.99:8554/custom';
h.rtspTpChannel='2';
h.useDeviceForRtsp({ip:'192.168.11.99',port:443});
assert.equal(h.rtspHost,'192.168.11.99:8554');
assert.equal(h.rtspInput,'rtsp://192.168.11.99:8554/custom');
assert.equal(h.rtspTpChannel,'2');
h.rtspHost='192.168.11.99';
h.rtspInput='rtsp://192.168.11.98:554/stream1';
h.useDeviceForRtsp({ip:'192.168.11.99',port:443});
assert.equal(h.rtspInput,'');
assert.equal(h.rtspTpChannel,'');


let request;h.rtspInput='RTSP://camera.local/live';h.getUIContext=()=>({getHostContext:()=>({startAbility:async want=>{request=want;}})});await h.openRtsp();assert.equal(request.uri,'rtsp://camera.local/live');assert.equal(request.action,'ohos.want.action.viewData');assert.equal(h.rtspInput,'RTSP://camera.local/live');assert(h.rtspMessage.includes('是否播放成功'));
await h.copyRtsp();assert.equal(clipboard.at(-1).address,'rtsp://camera.local/live');
h.rtspInput='rtsp://user:SECRET@camera.local/live';request=undefined;await h.openRtsp();assert.equal(request,undefined);assert(h.rtspMessage.includes('请勿'));assert(!h.rtspMessage.includes('SECRET'));
h.rtspInput='rtsp://camera.local/SECRET_PATH';h.getUIContext=()=>({getHostContext:()=>({startAbility:async()=>{throw Error('SECRET_PATH');}})});await h.openRtsp();assert(h.rtspMessage.includes('未能打开'));assert(!h.rtspMessage.includes('SECRET_PATH'));assert.equal(h.rtspInput,'rtsp://camera.local/SECRET_PATH');assert.equal(h.rtspOpening,false);
let complete;
let opens = 0;
h.getUIContext = () => ({getHostContext: () => ({startAbility: () => {
  opens++;
  return new Promise(resolve => { complete = resolve; });
}})});
h.rtspInput = 'rtsp://camera.local/one';
const opening = h.openRtsp();
await h.openRtsp();
assert.equal(opens, 1);
const beforeCopy=clipboard.length;
await h.copyRtsp();
assert.equal(clipboard.length,beforeCopy);

h.rtspInput = 'rtsp://camera.local/two';
complete();
await opening;
assert.equal(h.rtspInput, 'rtsp://camera.local/two');
let finishCopy;
harness.pasteboard.getSystemPasteboard=()=>({setData:data=>new Promise(resolve=>{
  finishCopy=()=>{clipboard.push(data);resolve();};
})});
const copying=h.copyRtsp();
await h.openRtsp();
assert.equal(opens,1);
h.rtspInput='rtsp://camera.local/three';
finishCopy();
await copying;
assert.equal(clipboard.at(-1).address,'rtsp://camera.local/two');
assert.equal(h.rtspInput,'rtsp://camera.local/three');

assert.equal(h.rtspOpening, false);
console.log('PASS: production RTSP URL bounds/userinfo validation, external intent, no-handler retains input without exposing it, duplicate launches blocked, newer edits retained');})().catch(e=>{console.error(e);process.exitCode=1;});

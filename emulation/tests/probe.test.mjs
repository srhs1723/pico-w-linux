// SPDX-License-Identifier: GPL-2.0-only
// Tests the output assertion state machine with synthetic input only; this
// does NOT assert a native kernel or BusyBox has ever run.
import test from 'node:test';
import assert from 'node:assert/strict';
import {makeBusyBoxProbe} from '../busybox-probe.mjs';

const responses=[
  ['one:hello world','two:hello world','BRANCH_OK'],
  ['42','TEST_OK'],['FALSE_OK','TRUE_OK'],
  ['Linux pico 4.4.302-pico-w-native-exp armv6ml'],
  ['bin dev proc tmp xip'],['/'],['BB_FILE_A','BB_FILE_B'],
  ['MemTotal: 196 kB','MemFree: 16 kB','MemAvailable: 12 kB'],
  ['adc0 0','adc1 1','adc2 2','temperature_raw 3'],['REMOVED'],
  ['BusyBox v1.36.1 (fixture only)'],['BB_CHILD_OK'],
  ['PID 1 cannot exit; shell stays running','PID1_EXIT_SURVIVED'],
  ['PID 1 cannot be replaced; run the command normally','PID1_EXEC_SURVIVED']
];
function harness() {
  let time=0,exec=0,ready=true;const events=[],writes=[];
  const probe=makeBusyBoxProbe({send:s=>writes.push(s),after:(d,f)=>events.push([time+d,f]),
    now:()=>time,report:()=>{},sampleRam:()=>({freePages:11,managedPages:49}),
    sampleExec:()=>exec,canStart:()=>ready});
  const emit=s=>{for(const c of Buffer.from(s))probe.onOutput(Uint8Array.of(c));};
  const advance=()=>{const [at,f]=events.shift();time=at;f();};
  const banner=()=>emit('BusyBox v1.36.1 (fixture only) hush - the humble shell\r\n/ # ');
  const result=(i,L=responses[i],rc=0)=>{
    emit(writes.at(-1)+'\r\n'); // echoed command must not satisfy a case
    emit('__BBQA_BEGIN_'+i+'__\r\n'+L.join('\r\n')+'\r\n__BBQA_END_'+i+'_'+rc+'__\r\n/ # ');
    if(events.length)advance();
  };
  return {probe,writes,emit,advance,banner,result,addExec:()=>exec++,setReady:x=>ready=x,
    expire:()=>{time+=4500001;probe.tick();}};
}
test('14 complete responses and real exec-count assertion are required',()=>{
  const h=harness();h.banner();h.advance();
  for(let i=0;i<responses.length;i++){
    if(i===10||i===11)h.addExec();
    h.result(i);
  }
  assert.equal(h.probe.expected,14);assert.equal(h.probe.finished,true);
  assert.equal(h.probe.success,true);assert.equal(h.probe.results().length,14);
});
test('no test starts from a prompt without genuine banner and native-entry gate',()=>{
  const h=harness();h.setReady(false);h.emit('/ # \r\n');
  assert.equal(h.writes.length,0);h.banner();assert.equal(h.writes.length,0);
  h.setReady(true);h.emit('\r\n/ # ');h.advance();assert.equal(h.writes.length,1);
});
test('command echo alone cannot pass; timeout fails closed',()=>{
  const h=harness();h.banner();h.advance();h.emit(h.writes[0]+'\r\n');
  h.expire();assert.equal(h.probe.success,false);assert.equal(h.probe.finished,true);
});
test('wrong status or missing expected response fails closed',()=>{
  const h=harness();h.banner();h.advance();h.result(0, responses[0], 7);
  assert.equal(h.probe.success,false);assert.equal(h.probe.finished,true);
  const j=harness();j.banner();j.advance();j.result(0,['one:hello world']);
  assert.equal(j.probe.success,false);assert.equal(j.probe.finished,true);
});
test('a claimed nested shell without observed exec does not pass',()=>{
  const h=harness();h.banner();h.advance();for(let i=0;i<11;i++){if(i===10)h.addExec();h.result(i);}
  h.result(11);assert.equal(h.probe.success,false);assert.equal(h.probe.finished,true);
});

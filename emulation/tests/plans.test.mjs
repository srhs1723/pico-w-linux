// SPDX-License-Identifier: GPL-2.0-only
import test from 'node:test';
import assert from 'node:assert/strict';
import {makeCommandPlan,V7_SUITES,V7_APPLETS} from '../command-plans.mjs';
import {makeBusyBoxProbe} from '../busybox-probe.mjs';

const lengths = {core:14,full:16,shell:10,files:9,compact:11,applets:3,repeat:13,deep:6};
test('all eight independently booted V7 suites retain 82 checks; invalid plans fail closed',()=>{
  for (const suite of V7_SUITES) assert.equal(makeCommandPlan(suite).length,lengths[suite]);
  assert.equal(V7_SUITES.reduce((n,s)=>n+makeCommandPlan(s).length,0),82);
  assert.equal(makeCommandPlan('full').slice(0,12).map(t=>t.name).join(','),makeCommandPlan('core').slice(0,12).map(t=>t.name).join(','));
  assert.equal(makeCommandPlan('repeat').filter(t=>t.exec).length,10);
  assert.throws(()=>makeCommandPlan('toString'),/unknown test suite/);
  assert.throws(()=>makeCommandPlan('core','missing'),/no such test/);
});
test('V7 exact native applet identity rejects omissions, duplicates and supersets',()=>{
  const c = makeCommandPlan('applets')[0];
  assert.equal(V7_APPLETS.length,38);
  assert.ok(c.check([...V7_APPLETS].reverse()));
  assert.ok(!c.check(V7_APPLETS.slice(1)));
  assert.ok(!c.check([...V7_APPLETS,'sed']));
  assert.ok(!c.check([...V7_APPLETS.slice(1),V7_APPLETS[1]]));
});
function one(suite,only) {
  let ready=true,now=0,sys={sys_execve:0,sys_pipe:0,sys_pipe2:0};
  const alarms=[],sent=[];
  const p=makeBusyBoxProbe({suite,only,send:text=>sent.push(text),after:(d,f)=>alarms.push([now+d,f]),now:()=>now,
    report:()=>{},sampleRam:()=>({freePages:11,managedPages:49}),sampleSyscalls:()=>({...sys}),canStart:()=>ready});
  const emit=text=>p.onOutput(Buffer.from(text));
  const advance=()=>{const [at,f]=alarms.shift();now=at;f();};
  const banner=()=>emit('BusyBox v1.36.1 (synthetic) hush - the humble shell\n/ # ');
  const respond=lines=>emit('\n__BBQA_BEGIN_0__\n'+lines.join('\n')+'\n__BBQA_END_0_0__\n/ # ');
  return {p,banner,advance,respond,sent,sys,setReady:v=>ready=v};
}
test('pipeline marker text alone cannot pass without actual pipe syscall',()=>{
  const a=one('full','Native pipe');a.banner();a.advance();a.respond(['BB_PIPE_OK']);
  assert.equal(a.p.results()[0].ok,false);
  const b=one('full','Native pipe');b.banner();b.advance();b.sys.sys_pipe++;b.respond(['BB_PIPE_OK']);
  assert.equal(b.p.results()[0].ok,true);
  const c=one('full','Command substitution');c.banner();c.advance();c.respond(['BB_SUBST_OK']);
  assert.equal(c.p.results()[0].ok,false);
});
test('exact applet text still requires a native exec event',()=>{
  const h=one('applets','Actual BusyBox applet list');h.banner();h.advance();h.respond(V7_APPLETS);
  assert.equal(h.p.results()[0].ok,false);
  const j=one('applets','Actual BusyBox applet list');j.banner();j.advance();j.sys.sys_execve++;j.respond(V7_APPLETS);
  assert.equal(j.p.results()[0].ok,true);
});
test('waits for native entry gate even when banner and prompt arrive first',()=>{
  const h=one('core','Working directory');h.setReady(false);h.banner();
  assert.equal(h.sent.length,0);h.setReady(true);h.p.tick();h.advance();assert.equal(h.sent.length,1);
});

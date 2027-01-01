// SPDX-License-Identifier: GPL-2.0-only
// Genuine Hush command tests over USB CDC; no synthesized guest output.
import {makeCommandPlan} from './command-plans.mjs';

const beginMarker = n => '__BBQA_BEGIN_'+n+'__';
const endMarker = n => new RegExp('^__BBQA_END_'+n+'_(\\d+)__$');
const prompt = /(?:^|\n)[^\r\n]{0,60}(?:#|\$) $/;
const banner = /^BusyBox v1\.36\.1\b.*hush - the humble shell/;
const commandTimeoutUs = 4500000;

export function makeBusyBoxProbe({send,after,now,report,sampleRam,sampleExec,
  sampleSyscalls = () => ({sys_execve:sampleExec()}),canStart = () => true,suite = 'core',only = ''}) {
  const plan = makeCommandPlan(suite,only);
  let state = 'waiting', index = 0, transcript = [], raw = '', open = false, deadline = 0;
  let sawBanner = false, before = {};
  const results = [];
  function run() {
    if (index === plan.length) { state = 'complete'; return; }
    const c = plan[index];
    transcript = []; open = false; state = 'running'; deadline = now()+commandTimeoutUs;
    before = {...sampleSyscalls()};
    const command = 'echo '+beginMarker(index)+'; '+c.cmd+'; BBQA_STATUS=$?; echo __BBQA_END_'+index+'_$'+'{BBQA_STATUS}__';
    if (command.length >= 240) throw Error('host command exceeds tiny-shell line budget');
    report('TEST '+(index+1)+'/'+plan.length+' '+c.name);
    send(command);
  }
  function arm() {
    if (state !== 'waiting' || !sawBanner || !canStart() || !prompt.test(raw)) return;
    state = 'next'; after(80000,run);
  }
  function tick() {
    if (state === 'waiting') arm();
    if (state === 'running' && now() >= deadline) {
      results.push({name:plan[index].name,ok:false,reason:'timeout',ram:sampleRam()});
      report('FAIL '+plan[index].name+' (timeout)'); state = 'complete';
    }
  }
  function finish(status) {
    const c = plan[index], delta = Object.fromEntries(Object.entries(sampleSyscalls()).map(([key,value]) => [key,value-(before[key]||0)]));
    const execDelta = delta.sys_execve || 0;
    const pipeDelta = (delta.sys_pipe||0)+(delta.sys_pipe2||0);
    const ok = (c.statuses||[0]).includes(status) && c.check(transcript) && (!c.exec||execDelta>0) && (!c.pipe||pipeDelta>0);
    const r = {name:c.name,ok,status,execDelta,pipeDelta,ram:sampleRam()};
    if (c.memory) r.meminfo = transcript.filter(text => /^Mem(Total|Free|Available):/.test(text));
    if (c.applets) r.applets = transcript.slice();
    if (!ok) r.output = transcript.slice(0,128);
    results.push(r); report((ok?'PASS ':'FAIL ')+c.name+' (rc='+status+')');
    if (!ok) { state = 'complete'; return; }
    index++; state = 'next'; after(100000,run);
  }
  function onOutput(data) {
    raw += Buffer.from(data).toString();
    while (raw.includes('\n')) {
      const at = raw.indexOf('\n'), text = raw.slice(0,at).replace(/\r/g,'');
      raw = raw.slice(at+1);
      if (banner.test(text)) sawBanner = true;
      if (state !== 'running') continue;
      // Only complete unprefixed output lines delimit tests; echo can't pass.
      if (text === beginMarker(index)) { open = true; transcript = []; continue; }
      if (!open) continue;
      const end = endMarker(index).exec(text.trim());
      if (end) { finish(Number(end[1])); continue; }
      if (transcript.length < 512) transcript.push(text);
    }
    arm();
    if (raw.length > 8192) raw = raw.slice(-8192);
  }
  return {onOutput,tick,results:() => results.slice(),
    get sawBanner(){return sawBanner;},
    get finished(){return state==='complete';},
    get success(){return state==='complete' && results.length===plan.length && results.every(r=>r.ok);},
    get expected(){return plan.length;},
    get requiredExecs(){return plan.filter(c=>c.exec).length;},
    get requiredPipes(){return plan.filter(c=>c.pipe).length;},
    get current(){return plan[index]?.name??null;}
  };
}

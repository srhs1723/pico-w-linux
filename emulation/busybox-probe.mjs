// SPDX-License-Identifier: GPL-2.0-only
// Genuine Hush command tests over USB CDC; no synthesized guest output.
const beginMarker=n=>'__BBQA_BEGIN_'+n+'__';
const endMarker=n=>new RegExp('^__BBQA_END_'+n+'_(\\d+)__$');
const line=(s,L)=>L.includes(s), rx=(r,L)=>L.some(t=>r.test(t));

const meminfo=L=>{
  const value=key=>{
    const m=L.find(t=>t.startsWith(key+':'))?.match(/:\s+(\d+) kB$/);
    return m ? Number(m[1]) : NaN;
  };
  const total=value('MemTotal'), free=value('MemFree'), available=value('MemAvailable');
  return total>0&&total<=256&&free>=0&&free<=total&&available>=0&&available<=total;
};
const adc=L=>['adc0','adc1','adc2','temperature_raw'].every(key=>
  L.some(t=>{const m=t.match(new RegExp('^'+key+' (\\d+)$'));return m&&Number(m[1])<=4095;}));

export function makeBusyBoxProbe({send,after,now,report,sampleRam,sampleExec,canStart=()=>true,suite='core'}) {
  if(!['core','full'].includes(suite))throw Error('unknown test suite');
  const plan=[
    {name:'Hush expansion, loop, branching',cmd:'X="hello world"; for N in one two; do echo "$N:$X"; done; if :; then echo BRANCH_OK; fi',
      check:L=>['one:hello world','two:hello world','BRANCH_OK'].every(t=>line(t,L))},
    {name:'Hush integer arithmetic, printf, test',cmd:'N=$((6*7)); printf "%s\\n" "$N"; if [ "$N" = 42 ]; then echo TEST_OK; fi',
      check:L=>['42','TEST_OK'].every(t=>line(t,L))},
    {name:'Hush builtin true/false',cmd:'if false; then echo BAD; else echo FALSE_OK; fi; if true; then echo TRUE_OK; fi',
      check:L=>['FALSE_OK','TRUE_OK'].every(t=>line(t,L))&&!line('BAD',L)},
    {name:'Genuine Linux uname',cmd:'uname -a',check:L=>rx(/^Linux .*4\.4\.302.*armv6ml?\b/,L)},
    {name:'Directory listing',cmd:'ls /',check:L=>['bin','proc','tmp','xip'].every(t=>L.join(' ').split(/\s+/).includes(t))},
    {name:'Working directory',cmd:'pwd',check:L=>line('/',L)},
    {name:'Redirection and append',cmd:'echo BB_FILE_A > /tmp/bbq; echo BB_FILE_B >> /tmp/bbq; cat /tmp/bbq',
      check:L=>L.some((t,i)=>t==='BB_FILE_A'&&L[i+1]==='BB_FILE_B')},
    {name:'Linux procfs memory',cmd:'cat /proc/meminfo',check:meminfo},
    {name:'Modeled ADC',cmd:'cat /proc/pico_adc',check:adc},
    {name:'Remove temporary file',cmd:'rm /tmp/bbq; if [ ! -e /tmp/bbq ]; then echo REMOVED; fi',check:L=>line('REMOVED',L)},
    {name:'BusyBox identity',cmd:'/bin/busybox --help',check:L=>rx(/^BusyBox v1\.36\.1\b/,L),exec:true},
    {name:'Native child Hush',cmd:'/bin/sh -c "echo BB_CHILD_OK"',check:L=>line('BB_CHILD_OK',L),exec:true}
  ];
  if(suite==='full')plan.push(
    {name:'Native pipe',cmd:'echo BB_PIPE_OK | cat',check:L=>line('BB_PIPE_OK',L)},
    {name:'Command substitution',cmd:'R=$(echo BB_SUBST_OK); echo "$R"',check:L=>line('BB_SUBST_OK',L)});
  plan.push(
    {name:'PID1 exit guard',cmd:'exit; echo PID1_EXIT_SURVIVED',
      check:L=>rx(/PID 1 cannot exit/,L)&&line('PID1_EXIT_SURVIVED',L)},
    {name:'PID1 exec guard',cmd:'exec /bin/sh; echo PID1_EXEC_SURVIVED',
      check:L=>rx(/PID 1 cannot be replaced/,L)&&line('PID1_EXEC_SURVIVED',L)});
  let state='waiting', index=0, transcript=[], raw='', open=false, deadline=0, beforeExec=0;
  let sawBanner=false;
  const results=[];
  function run(){
    if(index===plan.length){state='complete';return;}
    const c=plan[index];transcript=[];open=false;state='running';deadline=now()+4500000;
    beforeExec=sampleExec();
    const command='echo '+beginMarker(index)+'; '+c.cmd+'; BBQA_STATUS=$?; echo __BBQA_END_'+index+'_$'+'{BBQA_STATUS}__';
    if(command.length>=240)throw Error('host command exceeds tiny-shell line budget');
    report('TEST '+(index+1)+'/'+plan.length+' '+c.name);
    send(command);
  }
  function arm(){
    if(state!=='waiting'||!sawBanner||!canStart())return;
    state='next';after(80000,run);
  }
  function tick(){
    if(state==='running'&&now()>=deadline){
      results.push({name:plan[index].name,ok:false,reason:'timeout',ram:sampleRam()});
      report('FAIL '+plan[index].name+' (timeout)');state='complete';
    }
  }
  function onOutput(data){
    raw+=Buffer.from(data).toString();
    while(raw.includes('\n')){
      const at=raw.indexOf('\n'), text=raw.slice(0,at).replace(/\r/g,'');
      raw=raw.slice(at+1);
      if(/^BusyBox v1\.36\.1\b.*hush - the humble shell/.test(text))sawBanner=true;
      if(state!=='running')continue;
      // A whole marker line, not the input echoed by the terminal.
      if(text===beginMarker(index)){open=true;transcript=[];continue;}
      if(!open)continue;
      const end=endMarker(index).exec(text.trim());
      if(end){
        const c=plan[index], status=Number(end[1]), execDelta=sampleExec()-beforeExec;
        const goodStatus=status===0||(c.name==='BusyBox identity'&&status===1);
        const ok=goodStatus&&c.check(transcript)&&(!c.exec||execDelta>0);
        const r={name:c.name,ok,status,execDelta,ram:sampleRam()};
        if(c.name==='Linux procfs memory')r.meminfo=transcript.filter(t=>/^Mem(Total|Free|Available):/.test(t));
        results.push(r);report((ok?'PASS ':'FAIL ')+c.name+' (rc='+status+')');
        if(!ok){state='complete';continue;}
        index++;state='next';after(100000,run);continue;
      }
      if(transcript.length<512)transcript.push(text);
    }
    if(state==='waiting'&&/(?:^|\n)[^\r\n]{0,60}(?:#|\$) $/.test(raw))arm();
    if(raw.length>8192)raw=raw.slice(-8192);
  }
  return {onOutput,tick,results:()=>results.slice(),
    get sawBanner(){return sawBanner;},
    get finished(){return state==='complete';},
    get success(){return state==='complete'&&results.length===plan.length&&results.every(r=>r.ok);},
    get expected(){return plan.length;},get current(){return plan[index]?.name??null;}};
}

// SPDX-License-Identifier: GPL-2.0-only
// Model the user's actual native ARMv6-M firmware; no guest code patching.
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';
import { pathToFileURL } from 'node:url';
import { RP2040 } from 'rp2040js';
import { makeBusyBoxProbe } from './busybox-probe.mjs';
import { SUITES } from './command-plans.mjs';
import { loadFirmware, sha256, FLASH, FLASH_LIMIT, SRAM, RAM_LIMIT } from './firmware.mjs';

// rp2040js 1.4.1 does not export its clock class at the package's top level.
// Resolve the pinned package's documented distribution layout, not a host path.
const require=createRequire(import.meta.url);
const dist=path.dirname(require.resolve('rp2040js'));
const {SimulationClock}=await import(pathToFileURL(path.resolve(dist,'../esm/clock/simulation-clock.js')).href);
const args=process.argv.slice(2);
let suite='core',simSeconds=20,wallSeconds=90,verbose=false,only='';
const inputs=[];
while(args.length){
  const arg=args.shift();
  if(arg==='--suite')suite=args.shift();
  else if(arg==='--sim-seconds')simSeconds=Number(args.shift());
  else if(arg==='--wall-seconds')wallSeconds=Number(args.shift());
  else if(arg==='--verbose')verbose=true;
  else if(arg==='--only')only=args.shift();
  else if(arg==='--help'){
    console.log('node run-rp2040.mjs [--suite '+SUITES.join('|')+'] [--only test-name] [--verbose] [--sim-seconds 20] [--wall-seconds 90] firmware.{bin,uf2} vmlinux');
    process.exit(0);
  }else if(arg.startsWith('-'))throw Error('unknown argument '+arg);
  else inputs.push(arg);
}
if(inputs.length!==2||!SUITES.includes(suite)||typeof only!=='string'||!Number.isFinite(simSeconds)||simSeconds<1||simSeconds>60||
   !Number.isFinite(wallSeconds)||wallSeconds<1||wallSeconds>600)
  throw Error('usage: node run-rp2040.mjs [--suite '+SUITES.join('|')+'] firmware.{bin,uf2} vmlinux');
const original=fs.readFileSync(inputs[0]), elf=fs.readFileSync(inputs[1]);
const uf2=path.extname(inputs[0]).toLowerCase()==='.uf2';
const fw=loadFirmware(original,elf,{uf2}), {exact:image,syms:sym,payload}=fw;
const fmt=n=>'0x'+(n>>>0).toString(16).padStart(8,'0');
const report=message=>console.log(message);
const clock=new SimulationClock(48e6);
const pico=new RP2040(clock),{core,usbCtrl:usb}=pico;
if(pico.sram.length!==264*1024)throw Error('incorrect stock RP2040 physical SRAM size');
pico.flash=pico.flash.subarray(0,FLASH_LIMIT-FLASH);
pico.flash16=new Uint16Array(pico.flash.buffer,pico.flash.byteOffset,pico.flash.length/2);
pico.flashView=new DataView(pico.flash.buffer,pico.flash.byteOffset,pico.flash.length);
if(pico.flash.length!==2*1024*1024)throw Error('incorrect stock Pico W flash size');
pico.flash.set(image);
for(const method of ['writeUint8','writeUint16','writeUint32']){
  const native=pico[method].bind(pico);
  pico[method]=(addr,value)=>{
    if((addr>>>0)>=FLASH&&(addr>>>0)<0x14000000)throw Error('write to read-only native XIP at '+fmt(addr));
    native(addr,value);
  };
}
const flashDigestBefore=sha256(pico.flash);
const warnings=new Set();
pico.logger={
  warn(component,message){
    if(message.startsWith('Warning: Instruction at'))throw Error(component+': '+message);
    const key=component+message;
    if(verbose&&!warnings.has(key)&&warnings.size<40)report('[MMIO '+component+'] '+message);
    if(warnings.size<40)warnings.add(key);
  },
  error(component,message){throw Error(component+': '+message+' at '+fmt(core.PC));},
  info(){},debug(){}
};
// Hardware reset-done bits follow release in this functional MMIO model.
// This is a model adapter, not any change to the guest's flash, RAM or code.
const resets=pico.peripherals[0x4000c],readReset=resets.readUint32.bind(resets);
resets.readUint32=offset=>offset===8?(~resets.reset)&0x1ffffff:readReset(offset);

let uartTail='',cdcTail='',panic=false,fault='',firstUserPC=null,firstUserUS=0;
let phase='unpowered',outCap=-1,captured=[],pendingTx=[],outStatusEarly=false;
const pageCount=()=>pico.readUint32(sym.vm_stat);
const managedPages=()=>pico.readUint32(sym.totalram_pages);
const sampleRam=()=>({freePages:pageCount(),managedPages:managedPages()});
const names=['sys_execve','sys_vfork','sys_pipe','sys_pipe2','sys_wait4'];
const syscall=new Map(names.filter(k=>sym[k]).map(k=>[sym[k]&~1,k]));
const sysHits=Object.fromEntries(names.map(k=>[k,0]));
const observed=new Set();
const stages=new Map(['start_kernel','load_flat_binary','run_init_process','panic','out_of_memory','xip_init','xip_mmap'].filter(k=>sym[k]).map(k=>[sym[k]&~1,k]));
function lines(prefix){
  let pending='';
  return data=>{
    if(!verbose)return;
    for(const byte of data){
      if(byte===10){report(prefix+pending.replace(/\r/g,''));pending='';}
      else if(pending.length<8192)pending+=String.fromCharCode(byte);
    }
  };
}
const uartOutput=lines('[UART] '),cdcOutput=lines('[CDC] ');
pico.uart[0].onByte=value=>{
  uartOutput([value]);uartTail=(uartTail+String.fromCharCode(value)).slice(-512);
  if(/Kernel panic|Out of memory:/i.test(uartTail))panic=true;
};
const after=(micros,fn)=>clock.createAlarm(fn).schedule(micros*1000);
function deliver(){
  if(outCap<1||!pendingTx.length)return;
  const packet=Uint8Array.from(pendingTx.splice(0,outCap));outCap=-1;
  usb.endpointReadDone(2,packet);
}
const bb=makeBusyBoxProbe({
  send:line=>{pendingTx.push(...Buffer.from(line+'\r'));if(pendingTx.length>4096)throw Error('USB test queue overflow');deliver();},
  after,now:()=>clock.micros,report,sampleRam,sampleExec:()=>sysHits.sys_execve,sampleSyscalls:()=>({...sysHits}),
  canStart:()=>firstUserPC===payload.entry,suite,only
});
// Perform real USB host control and CDC bulk transactions on the simulated
// controller; no bytes are injected into userspace memory or shell functions.
const setup=(bm,request,value,index,count)=>usb.sendSetupPacket(
  Uint8Array.of(bm,request,value&255,value>>8,index&255,index>>8,count&255,count>>8));
usb.onUSBEnabled=()=>{phase='reset';after(0,()=>usb.resetDevice());};
usb.onResetReceived=()=>{phase='device-desc';after(250,()=>setup(0x80,6,0x100,0,18));};
usb.onEndpointRead=(ep,count)=>{
  if(ep===0&&count===0){
    if(/-desc$/.test(phase))outStatusEarly=true;
    usb.endpointReadDone(0,new Uint8Array(0));
    if(phase==='device-status'){
      phase='set-addr';after(120,()=>setup(0,5,1,0,0));
    }else if(phase==='config-status'){
      const desc=Buffer.from(captured);
      if(desc.length!==75||desc[1]!==2)throw Error('unexpected USB configuration descriptor');
      phase='set-config';after(120,()=>setup(0,9,1,0,0));
    }
  }
  if(ep===2){outCap=count;deliver();}
};
usb.onEndpointWrite=(ep,buffer)=>{
  if(ep===0){
    if(phase==='device-desc'&&buffer.length===18&&buffer[1]===1){
      phase='device-status';
      if(outStatusEarly){outStatusEarly=false;phase='set-addr';after(120,()=>setup(0,5,1,0,0));}
    }else if(phase==='set-addr'&&buffer.length===0){
      phase='config-desc';captured=[];after(120,()=>setup(0x80,6,0x200,0,75));
    }else if(phase==='config-desc'){
      captured.push(...buffer);
      if(captured.length>=75){
        if(captured.length!==75||captured[1]!==2)throw Error('bad USB configuration descriptor');
        phase='config-status';
        if(outStatusEarly){outStatusEarly=false;phase='set-config';after(120,()=>setup(0,9,1,0,0));}
      }
    }else if(phase==='set-config'&&buffer.length===0){
      phase='set-dtr';after(120,()=>setup(0x21,0x22,3,0,0));
    }else if(phase==='set-dtr'&&buffer.length===0){
      phase='ready';report('USB CDC configured; DTR acknowledged');
    }
  }else if(ep===2){
    cdcOutput(buffer);cdcTail=(cdcTail+Buffer.from(buffer).toString()).slice(-4096);
    if(/Kernel panic|Out of memory:/i.test(cdcTail))panic=true;
    bb.onOutput(buffer);
  }
};
core.SPmain=fw.stack;
core.PC=fw.reset&~1;
core.VTOR=FLASH+0x100;
pico.onBreak=code=>{throw Error('CPU breakpoint '+code+' at '+fmt(core.PC));};

const xipPages=new Set(),finishedStacks=[];
let activeStack=null,minFree=Infinity,lastTick=0,entries=0;
function observeUser(pc){
  if(core.IPSR===0&&core.nPRIV){
    if(pc<payload.textLo||pc>=payload.textHi){
      throw Error('unprivileged fetch outside exact BusyBox XIP text at '+fmt(pc));
    }
    const r10=core.registers[10],sp=core.SPprocess;
    if(firstUserPC===null){
      if(pc!==payload.entry||r10<SRAM||r10>=RAM_LIMIT||sp<SRAM||sp>=RAM_LIMIT)
        throw Error('unexpected first native userspace entry or data/stack location');
      firstUserPC=pc;firstUserUS=clock.micros;
      report('Genuine unprivileged BusyBox XIP entry '+fmt(pc));
    }
    xipPages.add(pc>>>12);
    if(pc===payload.entry){
      const floor=r10+payload.initialized+payload.bss;
      if(r10<SRAM||floor>sp||sp>=RAM_LIMIT)throw Error('invalid XIP data/stack bounds');
      activeStack={r10,entry:sp,floor,low:sp};finishedStacks.push(activeStack);entries++;
    }else if(!activeStack||activeStack.r10!==r10){
      activeStack=finishedStacks.findLast(st=>st.r10===r10)||null;
    }
    if(activeStack)activeStack.low=Math.min(activeStack.low,sp);
  }else if(activeStack&&core.SPprocess>=activeStack.r10&&core.SPprocess<=activeStack.entry){
    // Exception frame retained on PSP while the kernel executes on MSP.
    activeStack.low=Math.min(activeStack.low,core.SPprocess);
  }
}
report('Input '+(uf2?'UF2':'raw')+' SHA256 '+sha256(original));
report('Exact raw SHA256 '+sha256(image)+'; ELF SHA256 '+sha256(elf));
report('Flash 2048 KiB, SRAM 264 KiB, exact bFLT '+payload.sha);
if(suite==='full')report('Testing real two-stage pipe and command substitution; V6 may run out of memory.');
if(suite==='pipes')report('Memory-pressure diagnostic: the three-stage pipe is not a supported V7 acceptance case.');
const begin=Date.now();
try{
  while(clock.nanos<simSeconds*1e9&&Date.now()-begin<wallSeconds*1000&&!bb.finished&&!panic){
    const pc=core.PC&~1,stage=stages.get(pc);
    if(stage){
      observed.add(stage);
      if(stage==='panic'||stage==='out_of_memory'){panic=true;fault=stage;break;}
    }
    observeUser(pc);
    const hit=syscall.get(pc);
    if(hit){sysHits[hit]++;if(firstUserPC!==null)minFree=Math.min(minFree,pageCount());}
    if(clock.micros-lastTick>10000){lastTick=clock.micros;bb.tick();}
    if(core.waiting){
      const alarm=clock.nanosToNextAlarm;
      clock.tick(alarm>0?alarm:1000);
      if(core.waiting&&core.checkForInterrupts())core.waiting=false;
    }else{
      const cycles=core.executeInstruction();clock.tick(cycles*(1e9/pico.clkSys));
    }
  }
}catch(e){fault=e.message;}
const flashUnchanged=flashDigestBefore===sha256(pico.flash);
const stackMargin=finishedStacks.length?Math.min(...finishedStacks.map(st=>st.low-st.floor)):null;
const result={
  suite,only:only||null,pass:bb.success&&!panic&&!fault&&phase==='ready'&&observed.has('start_kernel')&&
    observed.has('load_flat_binary')&&firstUserPC===payload.entry&&entries>=1+bb.requiredExecs&&
    sysHits.sys_execve>=bb.requiredExecs&&sysHits.sys_vfork>=bb.requiredExecs&&flashUnchanged&&stackMargin!==null&&stackMargin>0&&
    managedPages()>0&&managedPages()<=64&&pageCount()<=managedPages()&&
    sysHits.sys_pipe+sysHits.sys_pipe2>=bb.requiredPipes,
  rawSha256:sha256(image),elfSha256:sha256(elf),payloadSha256:payload.sha,
  maxFlashKiB:2048,physicalSramKiB:264,managedKiB:managedPages()*4,freeKiB:pageCount()*4,
  firstXipPC:firstUserPC===null?null:fmt(firstUserPC),firstXipUS:Math.round(firstUserUS),
  xipCodePages:xipPages.size,observedXipEntries:entries,minObservedFreeKiB:Number.isFinite(minFree)?minFree*4:null,
  stackMarginBytes:stackMargin,flashUnchanged,panic,fault,usb:phase,syscalls:sysHits,
  elapsedWallMs:Date.now()-begin,elapsedSimUs:Math.round(clock.micros),
  stopReason:fault||(!bb.finished?(panic?'kernel-output':clock.nanos>=simSeconds*1e9?'simulated-time-limit':'wall-time-limit'):bb.success?'complete':'assertion-or-command-timeout'),
  expectedTests:bb.expected,blockedTest:bb.success?null:bb.current,tests:bb.results()
};
report('RESULT '+JSON.stringify(result));
process.exitCode=result.pass?0:panic?2:1;

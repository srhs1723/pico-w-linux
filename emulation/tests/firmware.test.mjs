// SPDX-License-Identifier: GPL-2.0-only
// Synthetic binary format checks only. Native boot evidence comes from the
// separate real-firmware emulator command, not these tiny generated fixtures.
import test from 'node:test';
import assert from 'node:assert/strict';
import { decodeUF2, loadFirmware, parseKernelELF, FLASH } from '../firmware.mjs';

function pack(raw) {
  const count=Math.ceil(raw.length/256),out=Buffer.alloc(count*512);
  for(let block=0;block<count;block++){
    const b=out.subarray(block*512,(block+1)*512);
    const words=[0x0a324655,0x9e5d5157,0x2000,FLASH+block*256,256,block,count,0xe48bff56];
    words.forEach((v,i)=>b.writeUInt32LE(v,i*4));
    raw.copy(b,32,block*256,Math.min(raw.length,block*256+256));
    b.writeUInt32LE(0x0ab16f30,508);
  }
  return out;
}
function fixture({badRelocation=false,badFDT=false}={}) {
  const raw=Buffer.alloc(0x4000),elf=Buffer.alloc(0x4000);
  raw.writeUInt32LE(0x20042000,0x100);raw.writeUInt32LE(0x10000101,0x104);
  raw.writeUInt32BE(0xd00dfeed,0x200);raw.writeUInt32BE(80,0x204);
  raw.write(badFDT?'rdinit=/init\0':'rdinit=/bin/sh\0',0x228);
  const b=raw.subarray(0x2000,0x2000+88);
  b.write('bFLT',0);[4,65,72,84,92,3072,84,1,2].forEach((v,i)=>b.writeUInt32BE(v,4+4*i));
  b.writeUInt32LE(1,72);b.writeUInt32LE(0xffffffff,76);b.writeUInt32LE(20,80);
  b.writeUInt32BE(badRelocation?8:16,84);
  Buffer.from([0x7f,69,76,70,1,1,1]).copy(elf);
  const u16=(o,v)=>elf.writeUInt16LE(v,o),u32=(o,v)=>elf.writeUInt32LE(v,o);
  u16(16,2);u16(18,40);u32(20,1);u32(24,0x10001001);
  u32(28,52);u32(32,0x3900);u16(40,52);u16(42,32);u16(44,1);u16(46,40);u16(48,3);
  [1,0x100,0x10001000,0x10001000,0x3000,0x3000,5,0x1000].forEach((v,i)=>u32(52+i*4,v));
  raw.copy(elf,0x100,0x1000);
  const defs={start_kernel:0x10001001,load_flat_binary:0x10001011,sys_execve:0x10001021,
    sys_vfork:0x10001031,vm_stat:0x20001000,totalram_pages:0x20001004,
    rp2040_xip_blob_start:0x10002000,rp2040_xip_blob_end:0x10002058,rp2040_xip_blob_limit:0x10003000};
  let str=1,pos=0x3600+16;
  for(const [name,value] of Object.entries(defs)){
    u32(pos,str);u32(pos+4,value);u32(pos+8,4);elf[pos+12]=0x10;u16(pos+14,1);
    elf.write(name,0x3300+str);str+=name.length+1;pos+=16;
  }
  const strSec=0x3900+40,symSec=strSec+40;
  u32(strSec+4,3);u32(strSec+16,0x3300);u32(strSec+20,str);
  u32(symSec+4,2);u32(symSec+16,0x3600);u32(symSec+20,pos-0x3600);u32(symSec+24,1);u32(symSec+36,16);
  return {raw,elf};
}

test('UF2 block reorder still reconstructs exact RP2040 payload',()=>{
  const bytes=Buffer.alloc(512);for(let i=0;i<bytes.length;i++)bytes[i]=(17*i)%251;
  const encoded=pack(bytes),reordered=Buffer.concat([encoded.subarray(512),encoded.subarray(0,512)]);
  assert.deepEqual(decodeUF2(reordered),bytes);
});
test('rejects wrong family/address/magic, duplicate block and truncation',()=>{
  const good=pack(Buffer.alloc(512));
  for(const [offset,value] of [[0,0],[12,0x10100000],[28,0x1234],[508,0]]) {
    const bad=Buffer.from(good);bad.writeUInt32LE(value,offset);assert.throws(()=>decodeUF2(bad));
  }
  assert.throws(()=>decodeUF2(Buffer.concat([good.subarray(0,512),good.subarray(0,512)])),/duplicate/);
  assert.throws(()=>decodeUF2(good.subarray(0,700)),/size/);
});
test('validates exact LOAD identity, board handoff and immutable GOTPIC range',()=>{
  const {raw,elf}=fixture();
  const f=loadFirmware(pack(raw),elf,{uf2:true});
  assert.deepEqual(f.exact,raw);
  assert.equal(f.payload.entry,0x10002040);
  assert.equal(f.payload.got,1);
  assert.equal(f.payload.relocs,1);
  const bad=Buffer.from(raw);bad[0x1234]^=1;
  assert.throws(()=>loadFirmware(bad,elf),/do not match/);
  const badElf=Buffer.from(elf);badElf.writeUInt16LE(62,18);
  assert.throws(()=>parseKernelELF(badElf),/native ARM/);
});
test('rejects mismatched profile, malformed relocation and extra raw bytes',()=>{
  let f=fixture({badRelocation:true});assert.throws(()=>loadFirmware(f.raw,f.elf),/relocation/);
  f=fixture({badFDT:true});assert.throws(()=>loadFirmware(f.raw,f.elf),/PID1/);
  f=fixture();assert.throws(()=>loadFirmware(Buffer.concat([f.raw,Buffer.alloc(1)]),f.elf),/length/);
});

test('rejects corrupted observation symbols before the model can read unrelated addresses',()=>{
  // The existing fixture symbol ordering places vm_stat at index 5.
  const {elf}=fixture(); const bad=Buffer.from(elf);
  bad.writeUInt32LE(0x40000000,0x3600+5*16+4);
  assert.throws(()=>parseKernelELF(bad),/RAM symbol outside main SRAM/);
  const badCode=Buffer.from(elf);badCode.writeUInt32LE(0x20000401,0x3600+1*16+4);
  assert.throws(()=>parseKernelELF(badCode),/code symbol outside linked XIP LOAD/);
});

// SPDX-License-Identifier: GPL-2.0-only
// Strict UF2 and ELF32 readers; never execute host firmware or touch USB.
import crypto from 'node:crypto';

export const FLASH = 0x10000000, FLASH_LIMIT = 0x10200000;
export const SRAM = 0x20000000, RAM_LIMIT = 0x20040000;
export const KERNEL_ENTRY = 0x10001001;
export const sha256 = bytes => crypto.createHash('sha256').update(bytes).digest('hex');
const requireThat = (ok, why) => { if (!ok) throw new Error(why); };
const bounded = (start, length, limit) =>
  Number.isSafeInteger(start) && Number.isSafeInteger(length) &&
  start >= 0 && length >= 0 && start <= limit && length <= limit - start;

export function decodeUF2(bytes) {
  requireThat(bytes.length > 0 && bytes.length % 512 === 0, 'invalid UF2 size');
  const count = bytes.length / 512;
  requireThat(count <= (FLASH_LIMIT - FLASH) / 256, 'UF2 is too large for stock Pico W flash');
  const raw = Buffer.alloc(count * 256), seen = new Set();
  for (let i = 0; i < count; i++) {
    const b = bytes.subarray(i * 512, (i + 1) * 512);
    const [magic0, magic1, flags, addr, size, num, total, family] =
      Array.from({length: 8}, (_, n) => b.readUInt32LE(4 * n));
    requireThat(magic0 === 0x0a324655 && magic1 === 0x9e5d5157 &&
      b.readUInt32LE(508) === 0x0ab16f30, 'bad UF2 magic');
    requireThat(flags === 0x2000 && family === 0xe48bff56 && size === 256 &&
      total === count && num < count && addr === FLASH + num * 256 &&
      addr + size <= FLASH_LIMIT, 'unexpected RP2040 UF2 block');
    requireThat(!seen.has(num), 'duplicate UF2 block');
    seen.add(num);
    b.copy(raw, num * 256, 32, 288);
  }
  requireThat(seen.size === count, 'incomplete UF2');
  return raw;
}

export function parseKernelELF(elf) {
  requireThat(elf.length >= 52 && elf.subarray(0, 6).equals(Buffer.from([0x7f,69,76,70,1,1])),
    'expected ELF32 little-endian kernel');
  const u16 = n => elf.readUInt16LE(n), u32 = n => elf.readUInt32LE(n);
  requireThat(u16(16) === 2 && u16(18) === 40 && u32(20) === 1 &&
    u32(24) === KERNEL_ENTRY, 'expected linked native ARM Thumb XIP kernel');
  const phoff = u32(28), shoff = u32(32), phSize = u16(42), phNum = u16(44);
  const shSize = u16(46), shNum = u16(48);
  requireThat(phSize === 32 && phNum > 0 && bounded(phoff, phSize * phNum, elf.length), 'bad ELF program table');
  requireThat(shSize === 40 && shNum > 0 && bounded(shoff, shSize * shNum, elf.length), 'missing ELF section table');
  const loads = [];
  for (let n = 0; n < phNum; n++) {
    const p = phoff + n * phSize;
    if (u32(p) !== 1) continue; // PT_LOAD
    const [offset, vaddr, paddr, fileSize, memSize] = [4,8,12,16,20].map(k=>u32(p+k));
    requireThat(fileSize <= memSize && bounded(offset,fileSize,elf.length), 'invalid ELF LOAD payload');
    requireThat(
      (vaddr >= FLASH && bounded(vaddr-FLASH,memSize,FLASH_LIMIT-FLASH)) ||
      (vaddr >= SRAM && bounded(vaddr-SRAM,memSize,RAM_LIMIT-SRAM)),
      'kernel LOAD outside stock flash/main SRAM');
    if(fileSize) {
      requireThat(paddr >= (KERNEL_ENTRY & ~1) &&
        bounded(paddr-FLASH,fileSize,FLASH_LIMIT-FLASH), 'kernel LOAD file bytes outside flash');
      loads.push({offset, vaddr, paddr, fileSize, memSize});
    }
  }
  requireThat(loads.length > 0 && Math.min(...loads.map(x=>x.paddr)) === (KERNEL_ENTRY&~1),
    'missing expected flash-backed kernel LOADs');
  const rawSize = Math.max(...loads.map(x=>x.paddr-FLASH+x.fileSize));
  const syms = Object.create(null), funcs = new Map();
  const section = n => {
    requireThat(n < shNum, 'invalid ELF section reference');
    return shoff+n*shSize;
  };
  for(let n=0;n<shNum;n++) {
    const p=section(n);
    if(u32(p+4)!==2) continue; // SHT_SYMTAB
    const offset=u32(p+16), size=u32(p+20), link=u32(p+24), entsize=u32(p+36);
    requireThat(entsize===16 && size%entsize===0 && bounded(offset,size,elf.length), 'bad ELF symbol table');
    const str=section(link), strOff=u32(str+16), strSize=u32(str+20);
    requireThat(u32(str+4)===3 && bounded(strOff,strSize,elf.length), 'bad symbol string table');
    for(let pos=offset;pos<offset+size;pos+=16) {
      const nameIndex=u32(pos), value=u32(pos+4), type=elf[pos+12]&15, ndx=u16(pos+14);
      if(!nameIndex||!value||!ndx)continue;
      requireThat(nameIndex<strSize,'bad ELF symbol name offset');
      const start=strOff+nameIndex, end=elf.indexOf(0,start);
      requireThat(end>=start&&end<strOff+strSize,'unterminated ELF symbol');
      const name=elf.toString('utf8',start,end);
      if (name && !name.startsWith('$')) {
        syms[name]=value;
        if(type===2)funcs.set(value&~1,name);
      }
    }
  }
  for(const key of ['start_kernel','load_flat_binary','sys_execve','sys_vfork','vm_stat','totalram_pages',
    'rp2040_xip_blob_start','rp2040_xip_blob_end','rp2040_xip_blob_limit'])
    requireThat(Number.isInteger(syms[key]), 'missing required unstripped kernel symbol '+key);
  for(const key of ['vm_stat','totalram_pages'])
    requireThat(syms[key]%4===0 && bounded(syms[key]-SRAM,4,RAM_LIMIT-SRAM), 'kernel RAM symbol outside main SRAM: '+key);
  for(const key of ['start_kernel','load_flat_binary','sys_execve','sys_vfork']) {
    const addr=syms[key]&~1;
    requireThat(loads.some(load=>load.vaddr>=FLASH && load.vaddr<FLASH_LIMIT && addr>=load.vaddr && addr<load.vaddr+load.fileSize), 'kernel code symbol outside linked XIP LOAD: '+key);
  }
  return {loads,rawSize,syms,funcs};
}

export function loadFirmware(image, elf, {uf2=false}={}) {
  const kernel=parseKernelELF(elf);
  const raw=uf2 ? decodeUF2(image) : image;
  const slack=raw.length-kernel.rawSize;
  requireThat(uf2 ? slack>=0&&slack<256&&raw.subarray(kernel.rawSize).every(x=>x===0)
                  : slack===0, 'firmware length/padding does not match linked ELF');
  const exact=raw.subarray(0,kernel.rawSize);
  for(const ph of kernel.loads) {
    const start=ph.paddr-FLASH;
    requireThat(exact.subarray(start,start+ph.fileSize).equals(elf.subarray(ph.offset,ph.offset+ph.fileSize)),
      'firmware kernel bytes do not match provided ELF');
  }
  requireThat(exact.length>4096&&exact.length<=FLASH_LIMIT-FLASH,'invalid stock flash image size');
  const stack=exact.readUInt32LE(0x100), reset=exact.readUInt32LE(0x104);
  requireThat(stack===0x20042000&&reset>=FLASH+0x101&&reset<FLASH+4096&&(reset&1),
    'missing expected board handoff reset vectors');
  const fdtOff=exact.subarray(256,4096).indexOf(Buffer.from([0xd0,0x0d,0xfe,0xed]))+256;
  requireThat(fdtOff>=256&&fdtOff+40<=4096,'missing board FDT');
  const fdtSize=exact.readUInt32BE(fdtOff+4);
  requireThat(fdtSize>=40&&fdtOff+fdtSize<=4096,'invalid FDT length');
  requireThat(exact.subarray(fdtOff,fdtOff+fdtSize).includes(Buffer.from('rdinit=/bin/sh\0')),
    'expected direct PID1 BusyBox board profile');

  const {rp2040_xip_blob_start:base,rp2040_xip_blob_end:end,
    rp2040_xip_blob_limit:limit}=kernel.syms, off=base-FLASH;
  requireThat(base>=FLASH+4096&&base%4096===0&&limit%4096===0&&end>base+64&&end<=limit&&
    limit<=FLASH+exact.length, 'invalid page-aligned XIPFS ELF symbols');
  const blob=exact.subarray(off,end-FLASH);
  requireThat(blob.toString('ascii',0,4)==='bFLT'&&blob.readUInt32BE(4)===4,'XIPFS is not a revision-4 bFLT payload');
  const [entry,ds,de,be,stackSize,reloc,nReloc,flags]=[8,12,16,20,24,28,32,36].map(k=>blob.readUInt32BE(k));
  requireThat((entry&1)&&entry>=64&&entry<ds&&ds<=de&&de<=be&&flags===2&&
    stackSize>0&&be-ds+stackSize<=RAM_LIMIT-SRAM&&reloc===de&&bounded(reloc,nReloc*4,blob.length)&&reloc+nReloc*4===blob.length,
    'invalid direct XIP GOTPIC bFLT header');
  let got=0, sentinel=false;
  for(let k=ds;k+4<=de;k+=4) {
    const v=blob.readUInt32LE(k);
    if(v===0xffffffff){sentinel=true;break;}
    requireThat(v<=be-64,'out-of-range GOT entry');got++;
  }
  requireThat(sentinel,'missing GOTPIC sentinel');
  const targets=new Set();
  for(let n=0;n<nReloc;n++) {
    const target=blob.readUInt32BE(reloc+4*n);
    requireThat(target%4===0&&target>=ds-64+4*(got+1)&&target<=de-64-4&&
      !targets.has(target)&&blob.readUInt32LE(target+64)<=be-64,
      'invalid or duplicate RAM-only bFLT relocation');
    targets.add(target);
  }
  return {exact, stack, reset, fdtOff, ...kernel,
    payload:{base, end, limit, entry:(base+entry)&~1, textLo:base+64, textHi:base+ds,
      initialized:de-ds,bss:be-de,stackSize,got,relocs:nReloc,sha:sha256(blob)}};
}

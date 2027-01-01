#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Standalone RP2040 preboot UF2 writer; not a device flasher.
from pathlib import Path
import sys, struct, hashlib, binascii
FLASH=0x10000000
FLASH_LIMIT=0x10200000
RAM_LIMIT=0x20042000
def req(x,msg):
    if not x: raise ValueError(msg)
def rev(x,n):return int(f'{x:0{n}b}'[::-1],2)
def verify_boot2(x):
    req(len(x)>=512,'empty preboot image')
    checksum=rev(binascii.crc32(bytes(rev(b,8) for b in x[:252]),0) ^ 0xffffffff,32)
    req(checksum==struct.unpack_from('<I',x,252)[0],'boot2 CRC mismatch')
    sp,pc=struct.unpack_from('<II',x,256)
    req(sp==RAM_LIMIT and sp%8==0,'invalid initial stack')
    req(pc&1 and FLASH+0x100 <= (pc&~1) < FLASH+len(x),'invalid reset vector')
    print(f'RP2040 boot2 CRC={checksum:08x} MSP={sp:08x} Thumb PC={pc:08x}')
def pack(x):
    req(0<len(x)<=FLASH_LIMIT-FLASH,'flash image exceeds 2MiB')
    verify_boot2(x)
    size=256; n=(len(x)+size-1)//size
    blocks=[]
    for i in range(n):
        payload=x[i*size:(i+1)*size].ljust(size,b'\0')
        header=struct.pack('<8I',0x0a324655,0x9e5d5157,0x2000,FLASH+i*size,size,i,n,0xe48bff56)
        blocks.append((header+payload).ljust(508,b'\0')+struct.pack('<I',0x0ab16f30))
    y=b''.join(blocks)
    # Independently verify the generated blocks reproduce all image bytes.
    restored=bytearray()
    for i in range(n):
        b=y[i*512:(i+1)*512]
        req(struct.unpack_from('<8I',b)==(0x0a324655,0x9e5d5157,0x2000,FLASH+i*size,size,i,n,0xe48bff56),'UF2 header')
        req(struct.unpack_from('<I',b,508)[0]==0x0ab16f30,'UF2 end marker')
        restored.extend(b[32:32+size])
    req(restored[:len(x)]==x and not any(restored[len(x):]),'UF2 byte mismatch')
    return y
if __name__=='__main__':
    if len(sys.argv)!=3: raise SystemExit('usage: pack_uf2.py image.bin image.uf2')
    a,b=map(Path,sys.argv[1:])
    x=a.read_bytes();y=pack(x);b.write_bytes(y)
    print('Raw preboot',len(x),'bytes; UF2',len(y),'bytes; SHA256',hashlib.sha256(y).hexdigest())

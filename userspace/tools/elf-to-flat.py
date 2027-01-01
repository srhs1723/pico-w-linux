#!/usr/bin/env python3
"""Conservative ELF32 ARM ET_EXEC to split-text/data bFLT version 4.

Supports actual static PIC linked --emit-relocs, r10 GOT at RAM start.
Rejects text runtime relocations, unsupported relocation types, unexpected
alloc sections and split-segment relative relocations; does not guess.
"""
import argparse, hashlib, json, pathlib, struct
P=argparse.ArgumentParser()
P.add_argument("elf",type=pathlib.Path);P.add_argument("out",type=pathlib.Path)
P.add_argument("--stack",type=int,default=4096);P.add_argument("--max-ram",type=int,default=24576)
P.add_argument("--xip-base",type=lambda x:int(x,0),default=None,help="exact immutable blob flash address; permit verified text-to-text ABS32 prelinking")
P.add_argument("--allow-legacy-alignment-gap",action="store_true",help="verify earlier linker metadata gap against actual GOT/data section and relocation references")
a=P.parse_args()
b=a.elf.read_bytes()
def need(ok, why):
    if not ok: raise SystemExit("REJECT: "+why)
need(len(b)>=52 and b[:7]==b'\x7fELF\x01\x01\x01',"ELF32 little endian required")
e=struct.unpack_from('<16sHHIIIIIHHHHHH',b)
_,typ,mach,ver,entry,phoff,shoff,flags,ehsize,phent,phnum,shent,shnum,shstr=e
need(typ==2 and mach==40 and shent==40 and shnum>0 and shstr<shnum,"static ARM ET_EXEC section table")
need(shoff+shnum*40<=len(b),"section table bounds")
secs=[struct.unpack_from('<10I',b,shoff+i*40) for i in range(shnum)]
def raw(sec):
    _,ty,fl,ad,off,sz,*_=sec
    need(ty!=8 and off+sz<=len(b),"section contents bounds")
    return b[off:off+sz]
names=raw(secs[shstr])
def cstr(t,off):
    need(off<len(t),"string table offset")
    end=t.find(b'\0',off);need(end>=0,"unterminated name")
    return t[off:end].decode('utf8','replace')
sn=[cstr(names,s[0]) for s in secs]
symtabs={}
symbols={}
for i,s in enumerate(secs):
    if s[1]!=2: continue
    need(s[6]<shnum and s[9]==16 and s[5]%16==0,"symbol table layout")
    st=raw(secs[s[6]]);arr=[]
    for o in range(0,s[5],16):
        n,val,size,info,other,ndx=struct.unpack_from('<IIIBBH',raw(s),o)
        name=cstr(st,n);arr.append((name,val,size,info,ndx))
        if name and ndx: symbols[name]=(val,ndx)
    symtabs[i]=arr
def sym(n):
    need(n in symbols,"missing linker symbol "+n);return symbols[n][0]
ts=sym('__flat_text_start');dsmeta=sym('__flat_data_start');ds=dsmeta;ge=sym('__flat_got_end');de=sym('__flat_data_end');be=sym('__flat_bss_end')
if '_GLOBAL_OFFSET_TABLE_' in symbols and sym('_GLOBAL_OFFSET_TABLE_')!=ds:
    actual=sym('_GLOBAL_OFFSET_TABLE_')
    need(a.allow_legacy_alignment_gap and 0<actual-ds<16 and any(sn[i]=='.data' and q[3]==actual for i,q in enumerate(secs)),
         'GOT base is first data word')
    # No allocated bytes in the alignment hole; no relocation may use the
    # obsolete metadata symbol (checked below). Logical FLASH padding zeros.
    need(not any(q[2]&2 and q[5] and q[3]<actual and q[3]+q[5]>ds for q in secs),
         'legacy alignment gap contains allocated data')
    ds=actual
need(ts==0 and 4<=ds<de<=be<0x1000000 and ds%4==de%4==ge%4==0 and ds<=ge<de,"logical split image")
need(entry&1 and 4<=(entry&~1)<ds,"Thumb entry in XIP text")
need(a.stack>=512 and a.stack<=65536,"stack range")
if '_GLOBAL_OFFSET_TABLE_' in symbols: need(sym('_GLOBAL_OFFSET_TABLE_')==ds,"GOT base is first data word")
text=bytearray(ds);data=bytearray(de-ds);used=[]
for i,s in enumerate(secs):
    _,ty,fl,ad,off,sz,*_=s
    if not fl&2 or not sz:continue
    need(ad+sz<=be,"alloc section outside logical image: "+sn[i])
    if ty==8:
        need(ad>=de and ad+sz<=be,"unexpected NOBITS: "+sn[i]);continue
    if ad+sz<=ds:
        need(not fl&1,"writable XIP section "+sn[i])
        dst=text;pos=ad
    elif ad>=ds and ad+sz<=de:
        need(fl&1,"unexpected readonly RAM section "+sn[i])
        dst=data;pos=ad-ds
    else:raise SystemExit("REJECT: alloc section crosses image boundary: "+sn[i])
    need(not any(ad<end and ad+sz>start for start,end in used),"overlapping allocated sections")
    used.append((ad,ad+sz));dst[pos:pos+sz]=raw(s)
need(struct.unpack_from('<I',data,ge-ds)[0]==0xffffffff,"GOT sentinel")
if a.xip_base is not None:
    need(0x10000000<=a.xip_base<0x10200000 and a.xip_base%4096==0 and a.xip_base+64+de<=0x10200000,
         "fixed XIP blob outside stock flash")
got=[]
for o in range(0,ge-ds,4):
    val=struct.unpack_from('<I',data,o)[0]
    need(val==0 or val<=be,"nonlogical GOT pointer")
    got.append(val)
def seg(v):return 'text' if v<ds else 'data' if v<=be else None
# Reloc constants from ARM ELF ABI. Text relocations must already be
# invariant after splitting the logical image into two runtime bases.
abs_types={2,38,55} # ABS32, TARGET1 (GNU ARM default ABS32), ABS32_NOI
rel_types={3,42,56} # REL32, PREL31, REL32_NOI
got_types={26,97} # GOT_BREL, GOT_BREL12: index in GOT
gotoff_types={24,98}
pc_types={10,11,30,51,52,102,103} # PC-relative Thumb call/branch/literal
relocs=set(); counts={}; baked=[]
for i,s in enumerate(secs):
    _,ty,fl,ad,off,sz,link,info,align,entsz=s
    if ty not in (9,4):continue
    need(info<shnum and link in symtabs,"relocation section link")
    target=secs[info]
    if not target[2]&2:continue
    need(ty==9 and entsz==8 and sz%8==0,"only REL ARM allocated relocation sections supported")
    arr=symtabs[link]
    rawsec=raw(s)
    for off in range(0,sz,8):
        loc,rinfo=struct.unpack_from('<II',rawsec,off); rt=rinfo&255; si=rinfo>>8
        need(si<len(arr) and target[3]<=loc<target[3]+target[5],"relocation bounds")
        name,val,size,sinfo,ndx=arr[si]; place=seg(loc)
        need(ds==dsmeta or name!='__flat_data_start','legacy data start symbol used by relocation')
        counts[str(rt)]=counts.get(str(rt),0)+1
        if rt==0:continue
        if rt in (40,): continue # V4BX static instruction annotation
        if ndx==0:
            # Undefined weak truly resolves zero; a GOT weak reference is
            # valid only if its actual linked GOT slot is zero.
            need(sinfo>>4==2,"undefined nonweak symbol "+name)
            if rt==26:
                Buf, pos = (text,loc) if place=='text' else (data,loc-ds)
                need(pos+4<=len(Buf),"weak GOT offset bounds")
                goff=struct.unpack_from('<I',Buf,pos)[0]
                need(goff%4==0 and goff<ge-ds and struct.unpack_from('<I',data,goff)[0]==0,
                     "undefined weak GOT slot is nonzero "+name)
            elif rt==10 and place=='text':
                # GNU ARM ld resolved a guarded undefined weak call into
                # b.n next-instruction + nop. Exact static sequence only.
                need(loc+4<=ds and struct.unpack_from('<HH',text,loc)==(0xe000,0xbf00),
                     "unresolved weak call is not linker no-op "+name)
            else:
                Buf, pos = (text,loc) if place=='text' else (data,loc-ds)
                need(rt in abs_types and pos+4<=len(Buf) and struct.unpack_from('<I',Buf,pos)[0]==0,
                     "undefined weak nonzero relocation "+name)
            continue
        absolute=ndx==0xfff1
        if not absolute and ndx<shnum and secs[ndx][2]&2:
            dstseg='text' if secs[ndx][3]<ds else 'data'
        else:
            dstseg=seg(val) if not absolute else None
        if rt in got_types:continue
        if rt in gotoff_types:
            need((not absolute and dstseg=='data') or (absolute and ds<=val<=be),
                 "GOTOFF across text/data split: "+name)
            continue
        if rt in pc_types or rt in rel_types:
            need(not absolute and dstseg==place,"PC-relative split relocation "+str(rt)+":"+name)
            continue
        if rt in abs_types:
            if absolute:
                # Absolute numeric constants are unchanged; linker boundary
                # symbols are actual logical addresses and need placement.
                if name in ('__flat_text_start','_etext','etext','__exidx_start','__exidx_end'):
                    dstseg='text'; absolute=False
                elif name in ('__flat_data_start','__flat_data_end','__flat_bss_end','_edata','edata','__bss_start','_end','end'):
                    dstseg='data'; absolute=False
                else:continue
            if place=='text':
                need(a.xip_base is not None and dstseg=='text' and loc+4<=ds,
                     "absolute relocation would write immutable XIP text or reference RAM: "+name)
                ptr=struct.unpack_from('<I',text,loc)[0]
                need(0<ptr<=ds,"nonlogical fixed text pointer "+name)
                fixed=a.xip_base+64+ptr
                need(fixed<=0x10200000,"fixed pointer outside flash")
                struct.pack_into('<I',text,loc,fixed)
                baked.append((loc,ptr,fixed,name))
                continue
            need(place=='data' and loc>=ds and loc+4<=de,"bad RAM relocation: "+name)
            if loc<ge:continue # already handled by GOT walk
            need(loc>=ge+4,"relocation overwrites GOT sentinel")
            ptr=struct.unpack_from('<I',data,loc-ds)[0]
            need(ptr==0 or ptr<=be,"nonlogical RAM pointer "+name)
            if ptr:relocs.add(loc)
            continue
        raise SystemExit("REJECT: unsupported allocated relocation "+str(rt)+" "+sn[info]+" "+name)
rtab=b''.join(struct.pack('>I',r) for r in sorted(relocs))
# bFLT loader allocates max(bss+stack, relocation table) plus data,
# shared-lib pointer slot and argv scratch; conservative whole pages.
ram=((de-ds+max(be-de+a.stack+256,len(rtab))+4+4095)//4096)*4096
need(ram<=a.max_ram,"estimated RAM allocation %d exceeds budget %d"%(ram,a.max_ram))
hdr=struct.pack('>4s15I',b'bFLT',4,64+entry,64+ds,64+de,64+be,a.stack,64+de,len(relocs),2,0,0,0,0,0,0)
out=hdr+text+data+rtab
a.out.write_bytes(out)
rep={'bytes':len(out),'sha256':hashlib.sha256(out).hexdigest(),'text_bytes':ds,'data_bytes':de-ds,
     'bss_bytes':be-de,'stack_bytes':a.stack,'got_slots':len(got),'ram_relocations':len(relocs),
     'logical_entry':hex(entry),'legacy_alignment_gap':ds-dsmeta,'estimated_ram_bytes':ram,'relocation_types':counts,
     'fixed_xip_base':hex(a.xip_base) if a.xip_base is not None else None,'baked_text_relocations':len(baked),
     'baked_text_records':[{'logical_location':hex(x),'logical_pointer':hex(y),'flash_pointer':hex(z),'symbol':n} for x,y,z,n in baked],
     'abi':'ARM EABI Thumb-1 native NOMMU, bFLT GOTPIC, r10 data/GOT start; code XIP; no runtime text relocation'}
a.out.with_suffix(a.out.suffix+'.json').write_text(json.dumps(rep,indent=2)+'\n')
print(json.dumps(rep,indent=2))

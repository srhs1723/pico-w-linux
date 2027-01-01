#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Verify the pinned upstream source archive and export the exact changed source.
Developer tool; it writes only into an explicit, new target directory.
"""
from pathlib import Path,PurePosixPath
import argparse,difflib,hashlib,json,os,stat,subprocess,sys,tarfile
ARCHIVE_SHA='35017bb40b604e0b577fc2b87e727632b46608a2ba3a4f5858b9177f58f376b3'
PREFIX='linux-4.4.302'
PATCHES={
 1:'0001-armv6m-rp2040.patch',
 2:'0002-rp2040-clock-irq-usb-adc.patch',
 3:'0003-low-memory-nommu.patch',
 4:'0004-xipfs-busybox-root.patch',
}
def category(name):
 if name.startswith('arch/arm/mach-rp2040/') or name.startswith('drivers/'):
  return 2
 if name in ('fs/Kconfig','fs/Makefile','init/main.c') or name.startswith('fs/rp2040-xip'):
  return 4
 if name.startswith(('arch/arm/','include/asm-')):
  return 1
 return 3
def sha(b):return hashlib.sha256(b).hexdigest()
def file_sha(path):
 with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def assert_safe(name):
 p=PurePosixPath(name)
 if p.is_absolute() or '..' in p.parts:raise ValueError('unsafe archive name '+name)
 if not p.parts or p.parts[0]!=PREFIX:raise ValueError('unexpected archive top-level '+name)
 return str(PurePosixPath(*p.parts[1:]))
def browse_current(tree):
 out={}
 for root,dirs,files in os.walk(tree,followlinks=False):
  links=[d for d in dirs if (Path(root)/d).is_symlink()]
  for d in links:dirs.remove(d)
  for f in files+links:
   p=Path(root)/f;out[p.relative_to(tree).as_posix()]=p
 return out
def diff_bytes(before,after,name,is_new,new_path):
 if b'\0' in before or b'\0' in after:raise ValueError('binary source change '+name)
 # GNU diff emits the exact no-newline marker where necessary.
 r=subprocess.run(['diff','-U3','--label','/dev/null' if is_new else 'a/'+name,'--label','b/'+name,'-',str(new_path)],input=before,stdout=subprocess.PIPE)
 if r.returncode!=1:raise ValueError('diff could not produce change '+name)
 return r.stdout
def main():
 a=argparse.ArgumentParser(description=__doc__)
 a.add_argument('archive',type=Path);a.add_argument('source_tree',type=Path);a.add_argument('patch_directory',type=Path)
 o=a.parse_args();archive=o.archive.resolve();tree=o.source_tree.resolve();out=o.patch_directory.resolve()
 if file_sha(archive)!=ARCHIVE_SHA:raise ValueError('upstream archive SHA-256 mismatch')
 if any((out/n).exists() for n in PATCHES.values()) or (out/'source-delta.json').exists():raise ValueError('output already exists')
 current=browse_current(tree)
 print('Current source entries:',len(current),flush=True)
 changes=[];patches={i:[] for i in PATCHES};manifest=[];seen=set();modes=[];regular_count=0;symlink_count=0
 full=hashlib.sha256()
 def digest_entry(name,kind,digest):
  # Deliberately ignore mode/mtime: reconstruction from upstream tar preserves original upstream modes.
  data=(name+'\0'+kind+'\0'+digest+'\n').encode()
  manifest.append((name,kind,digest));return data
 with tarfile.open(archive,'r|xz') as ar:
  for m in ar:
   name=assert_safe(m.name)
   if m.isdir():continue
   if name in seen:raise ValueError('duplicate archive path '+name)
   seen.add(name)
   p=current.get(name)
   if p is None:raise ValueError('source deleted '+name)
   if m.issym():
    if not p.is_symlink() or os.readlink(p)!=m.linkname:raise ValueError('symlink delta '+name)
    digest_entry(name,'symlink',sha(os.fsencode(m.linkname)));symlink_count+=1;continue
   if not m.isreg():raise ValueError('unexpected tar member type '+name)
   if p.is_symlink() or not p.is_file():raise ValueError('source file type delta '+name)
   old=ar.extractfile(m).read()
   new=p.read_bytes()
   if len(old)!=m.size:raise ValueError('short archive data '+name)
   h=sha(new)
   digest_entry(name,'file',h)
   if new!=old:
    n=category(name);patches[n].append((name,diff_bytes(old,new,name,False,p)))
    changes.append(dict(path=name,change='modified',upstream_sha256=sha(old),ported_sha256=h,patch=PATCHES[n],bytes=len(new)))
   actual=stat.S_IMODE(p.stat().st_mode);expected=m.mode&0o777
   if actual!=expected:modes.append((name,oct(expected),oct(actual)))
   regular_count+=1
   if regular_count%5000==0:print('Compared',regular_count,'regular files;',len(changes),'differences',flush=True)
 for name in sorted(set(current)-seen):
  p=current[name]
  if p.is_symlink() or not p.is_file():raise ValueError('non-regular new source '+name)
  new=p.read_bytes()
  if not new:raise ValueError('empty new source '+name)
  h=sha(new)
  digest_entry(name,'file',h)
  n=category(name);patches[n].append((name,diff_bytes(b'',new,name,True,p)))
  changes.append(dict(path=name,change='added',ported_sha256=h,patch=PATCHES[n],bytes=len(new)))
  regular_count+=1
 for name,kind,digest in sorted(manifest):
  full.update((name+'\0'+kind+'\0'+digest+'\n').encode())
 for n,entries in patches.items():
  target=out/PATCHES[n]
  target.write_bytes(b''.join(data for _,data in sorted(entries)))
 index={'upstream_archive_sha256':ARCHIVE_SHA,'upstream_release':'4.4.302',
  'tree_content_sha256':full.hexdigest(),'tree_content_hash_definition':'sha256 of sorted path + NUL + kind(file|symlink) + NUL + content/target SHA256 + newline, UTF-8; no timestamps or modes',
  'regular_files':regular_count,'symlinks':symlink_count,'changes':sorted(changes,key=lambda z:z['path']),
  'patches':[{ 'file':p,'sha256':file_sha(out/p)} for p in PATCHES.values()],
  'mode_note':'Upstream archive modes preserved; the live checkout has some incidental owner-only write modes from atomic patch application. These do not affect contents or build.'}
 (out/'source-delta.json').write_text(json.dumps(index,indent=2)+'\n')
 (out/'series').write_text('\n'.join(PATCHES.values())+'\n')
 print('COMPLETE:',len(changes),'source changes,',regular_count,'regular files,',symlink_count,'symlinks,',len(modes),'incidental chmod differences; tree SHA256',full.hexdigest(),flush=True)
if __name__=='__main__':main()

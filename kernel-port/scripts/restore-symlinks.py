#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Create the upstream symlinks after regular files, accommodating userspace filesystems."""
from pathlib import Path,PurePosixPath
import argparse,json,os,stat
def main():
 a=argparse.ArgumentParser(description=__doc__)
 a.add_argument('extract_dir',type=Path);a.add_argument('manifest',type=Path)
 a.add_argument('--repair-zero-placeholders',action='store_true',help='only for failed GNU tar extraction in a new private scratch directory')
 args=a.parse_args()
 root=args.extract_dir.resolve()
 links=json.loads(args.manifest.read_text())
 for name,target in sorted(links.items()):
  rel=PurePosixPath(name);goal=PurePosixPath(target)
  if rel.is_absolute() or '..' in rel.parts or rel.parts[0]!='linux-4.4.302' or goal.is_absolute():raise ValueError('unsafe upstream symlink '+name)
  file=root/rel
  if not file.parent.resolve().is_relative_to(root/'linux-4.4.302'):raise ValueError('symlink parent escapes source tree')
  if not (file.parent/target).resolve().is_relative_to(root/'linux-4.4.302'):raise ValueError('link target escapes source tree')
  if file.is_symlink():
   if os.readlink(file)!=target:raise ValueError('unexpected existing link '+name)
   continue
  if file.exists():
   info=file.lstat()
   if not(args.repair_zero_placeholders and stat.S_ISREG(info.st_mode) and info.st_size==0 and stat.S_IMODE(info.st_mode)==0):
    raise ValueError('refusing to replace existing file '+name)
   file.unlink()
  os.symlink(target,file)
  if not file.is_symlink() or os.readlink(file)!=target:raise ValueError('symlink creation failed '+name)
 print('PASS restored',len(links),'exact upstream symlinks')
if __name__=='__main__':main()

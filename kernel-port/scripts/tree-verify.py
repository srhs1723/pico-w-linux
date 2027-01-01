#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Compute timestamp/mode-independent source-content identity for exact reconstruction."""
from pathlib import Path
import argparse,hashlib,json,os
def main():
 a=argparse.ArgumentParser(description=__doc__)
 a.add_argument('source',type=Path);a.add_argument('manifest',type=Path)
 o=a.parse_args()
 source=o.source.resolve()
 expected=json.loads(o.manifest.read_text());entries=[];regular=links=0
 for root,dirs,files in os.walk(source,followlinks=False):
  symlinks=[d for d in dirs if (Path(root)/d).is_symlink()]
  for d in symlinks:dirs.remove(d)
  for f in files+symlinks:
   p=Path(root)/f
   name=p.relative_to(source).as_posix()
   if p.is_symlink():
    kind='symlink';h=hashlib.sha256(os.fsencode(os.readlink(p))).hexdigest();links+=1
   elif p.is_file():
    kind='file'
    with p.open('rb') as fin:h=hashlib.file_digest(fin,'sha256').hexdigest()
    regular+=1
   else:raise ValueError('unexpected source type '+name)
   entries.append((name,kind,h))
 digest=hashlib.sha256()
 for name,kind,h in sorted(entries):digest.update((name+'\0'+kind+'\0'+h+'\n').encode())
 actual=digest.hexdigest()
 if (actual,regular,links)!=(expected['tree_content_sha256'],expected['regular_files'],expected['symlinks']):
  raise SystemExit(f'ERROR source tree mismatch: {actual}, {regular} regular files, {links} symlinks; expected {expected["tree_content_sha256"]}, {expected["regular_files"]}, {expected["symlinks"]}')
 print(f'PASS source tree {actual}, {regular} regular files, {links} symlinks')
if __name__=='__main__':main()

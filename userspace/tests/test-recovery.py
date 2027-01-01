#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Host-only recovery shell parser fixtures; does not boot or flash anything."""
import argparse
import pathlib
import random
import string
import subprocess

p = argparse.ArgumentParser()
p.add_argument('exe', type=pathlib.Path)
p.add_argument('fixture', type=pathlib.Path)
a = p.parse_args()
exe = a.exe.resolve()
fixture = a.fixture.resolve()
fixture.mkdir(parents=True, exist_ok=False)
(fixture/'sub').mkdir()
(fixture/'hello.txt').write_text('fixture content\n')
commands = ['help','echo ordinary',"""echo a "two words" '' d\\ e""",
    'pwd','ls','cat hello.txt','cd sub','pwd','cd ..','cat nonexistent',
    'unknown','echo "unclosed','echo '+('a'*250),'echo after-overflow',
    'uname','run /bin/echo child-ok','run /bin/false','/bin/echo direct-ok','exit']
def run(args=(), stdin=''):
    return subprocess.run([str(exe), *args], cwd=fixture, input=stdin.encode(),
                          capture_output=True, timeout=5)
q = run(stdin='\n'.join(commands)+'\n')
assert q.returncode == 0, q
o, e = q.stdout.decode(), q.stderr.decode()
for x in ['Planetesimals tiny Linux init shell',
          'help echo pwd cd ls cat uname mem run /path [args] sh exit',
          'pico# ordinary\n','pico# a two words  d e\n',str(fixture)+'\n',
          'hello.txt\n','sub\n','fixture content\n',str(fixture/'sub')+'\n',
          'pico# after-overflow\n','Linux ','child-ok\n','direct-ok\n']:
    assert x in o, (x,o,e)
for x in ['open failed','not found','parse error','line too long','run: child failed']:
    assert x in e, (x,o,e)
r = random.Random(2040)
cases = []
for _ in range(500):
    words = [''.join(r.choice(string.ascii_letters+'  ') for _ in range(r.randrange(10)))
             for _ in range(r.randrange(1,8))]
    cases.append(('echo '+' '.join("'"+w+"'" for w in words), ' '.join(words)+'\n'))
q = run(stdin='\n'.join(x[0] for x in cases)+'\nexit\n')
assert q.returncode == 0 and not q.stderr
assert q.stdout.decode() == 'Planetesimals tiny Linux init shell\n'+''.join(
    'pico# '+x[1] for x in cases)+'pico# '
q = run(('-c', 'echo alpha > test.out; echo beta >> test.out; cat test.out'))
assert q.returncode == 0 and q.stdout == b'alpha\nbeta\n'
assert (fixture/'test.out').read_bytes() == b'alpha\nbeta\n'
q = run(('-c', 'cat < test.out'))
assert q.returncode == 0 and q.stdout == b'alpha\nbeta\n'
print('PASS: 19 interactive cases, 500 quoted argument vectors, redirection and script mode (host-only).')

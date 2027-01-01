// SPDX-License-Identifier: GPL-2.0-only
// Independent test definitions for genuine commands sent through USB CDC.
// The test driver, native syscall observations and model remain separate.
const line = (text, lines) => lines.includes(text);
const match = (pattern, lines) => lines.some(text => pattern.test(text));
const has = (...texts) => lines => texts.every(text => line(text, lines));
const rx = pattern => lines => match(pattern, lines);
const check = (name, cmd, expected, options = {}) => ({
  name, cmd, check: typeof expected === 'function' ? expected : has(expected), ...options
});

const meminfo = lines => {
  const value = key => Number(lines.find(text => text.startsWith(key + ':'))?.match(/:\s+(\d+) kB$/)?.[1]);
  const total = value('MemTotal'), free = value('MemFree'), available = value('MemAvailable');
  return total > 0 && total <= 256 && free >= 0 && free <= total && available >= 0 && available <= total;
};
const adc = lines => ['adc0','adc1','adc2','temperature_raw'].every(key =>
  lines.some(text => {
    const m = text.match(new RegExp('^' + key + ' (\\d+)$'));
    return m && Number(m[1]) <= 4095;
  }));

const memory = check('Linux procfs memory','cat /proc/meminfo',meminfo,{memory:true});
const child = check('Native child Hush','/bin/sh -c "echo BB_CHILD_OK"','BB_CHILD_OK',{exec:true});
const pipe = check('Native pipe','echo BB_PIPE_OK | cat','BB_PIPE_OK',{pipe:true});
const substitution = check('Command substitution','R=$(echo BB_SUBST_OK); echo "$R"','BB_SUBST_OK',{pipe:true});
const core = [
  check('Hush expansion, loop, branching','X="hello world"; for N in one two; do echo "$N:$X"; done; if :; then echo BRANCH_OK; fi',has('one:hello world','two:hello world','BRANCH_OK')),
  check('Hush integer arithmetic, printf, test','N=$((6*7)); printf "%s\\n" "$N"; if [ "$N" = 42 ]; then echo TEST_OK; fi',has('42','TEST_OK')),
  check('Hush builtin true/false','if false; then echo BAD; else echo FALSE_OK; fi; if true; then echo TRUE_OK; fi',lines => has('FALSE_OK','TRUE_OK')(lines) && !line('BAD',lines)),
  check('Genuine Linux uname','uname -a',rx(/^Linux .*4\.4\.302.*armv6ml?\b/)),
  check('Directory listing','ls /',lines => ['bin','proc','tmp','xip'].every(text => lines.join(' ').split(/\s+/).includes(text))),
  check('Working directory','pwd','/'),
  check('Redirection and append','echo BB_FILE_A > /tmp/bbq; echo BB_FILE_B >> /tmp/bbq; cat /tmp/bbq',lines => lines.some((text,i) => text === 'BB_FILE_A' && lines[i+1] === 'BB_FILE_B')),
  memory,
  check('Modeled ADC','cat /proc/pico_adc',adc),
  check('Remove temporary file','rm /tmp/bbq; if [ ! -e /tmp/bbq ]; then echo REMOVED; fi','REMOVED'),
  check('BusyBox identity','/bin/busybox --help',rx(/^BusyBox v1\.36\.1\b/),{exec:true,statuses:[0,1]}),
  child
];
const guards = [
  check('PID1 exit guard','exit; echo PID1_EXIT_SURVIVED',lines => match(/PID 1 cannot exit/,lines) && line('PID1_EXIT_SURVIVED',lines)),
  check('PID1 exec guard','exec /bin/sh; echo PID1_EXEC_SURVIVED',lines => match(/PID 1 cannot be replaced/,lines) && line('PID1_EXEC_SURVIVED',lines))
];

export const V7_APPLETS = Object.freeze('[ [[ basename cat chmod cmp cp cut df dirname echo false free grep head hush ln ls mkdir mv printenv printf pwd readlink rm rmdir sh sleep sync tail tee test touch true uname uniq wc which'.split(' '));
const sortedApplets = [...V7_APPLETS].sort();
const exactApplets = lines => {
  const actual = lines.filter(text => text.length).sort();
  return actual.length === V7_APPLETS.length && actual.every((text,i) => text === sortedApplets[i]);
};
const plans = {
  core,
  full: [...core,pipe,substitution],
  shell: [
    check('Brace expansion','echo v{1,2,3}','v1 v2 v3'),
    check('Hush function','f() { echo FUNC:$1; }; f arg','FUNC:arg'),
    check('getopts','set -- -x value; OPTIND=1; getopts x: V; echo "$V:$OPTARG"','x:value'),
    check('LINENO','echo LINE:$LINENO',rx(/^LINE:[1-9][0-9]*$/)),
    check('ulimit','ulimit -n',rx(/^([1-9][0-9]*|unlimited)$/)),
    check('set -x','set -x; echo TRACE_OK; set +x','TRACE_OK'),
    check('times','times',rx(/[0-9]+m[0-9.]+s|[0-9.]+s/)),child
  ],
  files: [
    check('basename','basename /tmp/example.txt .txt','example'),
    check('dirname','dirname /tmp/example.txt','/tmp'),
    check('mv and data','echo ALPHA > /tmp/v7a; mv /tmp/v7a /tmp/v7b; cat /tmp/v7b; rm /tmp/v7b','ALPHA'),
    check('mkdir/rmdir','mkdir /tmp/v7d; rmdir /tmp/v7d; [ ! -e /tmp/v7d ] && echo RMDIR_OK','RMDIR_OK'),
    check('ln/readlink','ln -s /proc/version /tmp/v7l; readlink /tmp/v7l; rm /tmp/v7l','/proc/version'),
    check('chmod','touch /tmp/v7c; chmod 600 /tmp/v7c; ls -l /tmp/v7c; rm /tmp/v7c',rx(/^-rw-------.*v7c$/)),child
  ],
  compact: [
    check('cut','echo aa:bb > /tmp/v7t; cut -d: -f2 /tmp/v7t; rm /tmp/v7t','bb'),
    check('uniq','printf "a\\na\\nb\\n" > /tmp/v7t; uniq /tmp/v7t; rm /tmp/v7t',lines => lines.filter(text => text === 'a').length === 1 && line('b',lines)),
    check('tee','echo TEE_OK > /tmp/v7t; tee /tmp/v7u < /tmp/v7t; cat /tmp/v7u; rm /tmp/v7t /tmp/v7u',lines => lines.filter(text => text === 'TEE_OK').length === 2),
    check('cmp','echo same > /tmp/v7t; cp /tmp/v7t /tmp/v7u; cmp /tmp/v7t /tmp/v7u && echo CMP_OK; rm /tmp/v7t /tmp/v7u','CMP_OK'),
    // This only verifies df starts and prints its header, not mount-table data.
    check('df','df',lines => match(/Filesystem/,lines) && match(/Mounted on|Used/,lines)),
    check('printenv','export V7_TEST=ENV_OK; printenv V7_TEST','ENV_OK'),
    check('which','which /bin/sh','/bin/sh'),
    check('sync','sync && echo SYNC_OK','SYNC_OK'),child
  ],
  applets: [check('Actual BusyBox applet list','/bin/busybox --list',exactApplets,{exec:true,applets:true})],
  repeat: [...Array.from({length:10},(_,i) => check('Repeat file and child '+i,
    'echo REPEAT_'+i+' > /tmp/v7r; cat /tmp/v7r; rm /tmp/v7r; /bin/sh -c "echo CHILD_'+i+'"',
    has('REPEAT_'+i,'CHILD_'+i),{exec:true})),memory],
  deep: [
    check('Deep path setup','D=abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789; cd /tmp; for I in 1 2 3 4; do mkdir "$D"; cd "$D"; done; echo DEEP_OK','DEEP_OK'),
    check('Kernel getcwd long path','/bin/busybox pwd -P',lines => lines.some(text => text.startsWith('/tmp/') && text.length > 256 && text.split('/').filter(Boolean).length === 5),{exec:true}),
    check('Deep path cleanup','cd /tmp; rm -r "$D"; [ ! -e "$D" ] && echo CLEAN_OK','CLEAN_OK'),child
  ],
  // Deliberate stress, not included in the V7 supported suite aggregate.
  pipes: [
    check('Native printf/grep pipe','printf "a\\nb\\n" | grep "^b$"',lines => line('b',lines) && !line('a',lines),{pipe:true}),
    check('Native printf/wc pipe','printf "a\\nb\\n" | wc -l',rx(/^\s*2\s*$/),{pipe:true}),
    check('Native command substitution with applet','V=$(uname); echo "$V"','Linux',{pipe:true}),
    check('Native three-stage pipeline','echo BB_PIPE3_OK | cat | grep BB_PIPE3_OK','BB_PIPE3_OK',{pipe:true}),child
  ],
  'pipe-first': [pipe,memory,child],
  'subst-first': [substitution,memory,child]
};
export const V7_SUITES = Object.freeze(['core','full','shell','files','compact','applets','repeat','deep']);
export const SUITES = Object.freeze(Object.keys(plans));
export function makeCommandPlan(suite = 'core', only = '') {
  if (!Object.hasOwn(plans,suite)) throw Error('unknown test suite '+suite);
  const selected = only ? plans[suite].filter(test => test.name === only) : plans[suite];
  if (!selected.length) throw Error('no such test in suite: '+only);
  return [...selected,...guards];
}

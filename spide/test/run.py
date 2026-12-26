"""TaskMan for SpriNTtoMac on the simulated Atari of the spasm project, with a made-up U:\\KERN: run.py SPASM TASKMAN.PRG [test...]"""
import glob, os, shutil, subprocess, sys, tempfile, unittest

SPASM, PRG = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
NAME = os.path.basename(PRG)
WORK = tempfile.mkdtemp(prefix='gem')
EMU = os.path.join(WORK, 'emu68')


class App(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp(dir=WORK)
        os.mkdir(os.path.join(self.d, 'CLIPBRD'))
        shutil.copy(PRG, os.path.join(self.d, NAME))

    def put(self, n, s):
        p = os.path.join(self.d, n)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'wb') as f:
            f.write(s if isinstance(s, bytes) else s.replace('\n', '\r\n').encode('latin-1'))

    def get(self, n, how='latin-1'):
        with open(os.path.join(self.d, n), 'rb') as f:
            s = f.read()
        return s.decode(how).replace('\r\n', '\n') if how else s

    def there(self, n):
        return os.path.exists(os.path.join(self.d, n))

    def run_(self, script, *args, multi=True, limit=9000, **env):
        self.put('../s', script)
        e = dict(os.environ, EMU_LONG='1', **{k: str(v) for k, v in env.items()})
        if multi:
            e.update(EMU_MULTI='1', EMU_MINT='1')
        r = subprocess.run([EMU, '-max', str(limit), '-gem', '../s', NAME, *args], cwd=self.d, env=e, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
        out = r.stdout.decode('latin-1')
        for p in glob.glob(os.path.join(self.d, '*.ppm')):
            if os.environ.get('SHOTS'):
                shutil.copy(p, os.path.join(os.environ['SHOTS'], self._testMethodName + '-' + os.path.basename(p)))
            os.remove(p)
        self.assertEqual(r.returncode, 0, out)
        self.assertNotIn('left open', out)
        return out

    MODES = {}, {'EMU_MONO': 1}, {'EMU_FONT': '8x8'}, {'EMU_FONT': '10x20'}


OWN = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'tests')


class Tests(App):
    def go(self, script, **env):
        return self.run_(script, limit=90000, EMU_LOOSE=1, EMU_KB=14000, **env)

    def scripts(self, **texts):
        for n, t in texts.items():
            self.put('T\\'.replace('\\', '/') + n + '.REX', t)
        self.put('RXRUN.LST', ''.join('C:\\T\\%s.REX\n' % n for n in texts))

    def test_strex_itself(self):                # the tests of the interpreter, in this program, as it is compiled here
        names = []
        for f in glob.glob(os.path.join(OWN, '*.rex')) + glob.glob(os.path.join(OWN, '*.out')):
            n = os.path.basename(f).upper()
            if not n.startswith(('IPC', 'IO.', 'ERR_MEM')):         # they need a shell around them
                self.put('T/' + n, open(f, 'rb').read())
                names += [n[:-4]] if n.endswith('.OUT') else []
        self.put('RXRUN.LST', ''.join('C:\\T\\%s.REX\n' % n for n in sorted(names)))
        self.go('idle\nkey ^A\nidle\nexpect %d scripts: %d passed, 0 failed\nshot a.ppm\nkey ^Q\n' % (len(names), len(names)))

    def test_results(self):                     # RC, and red lines; those that failed again; the log
        self.scripts(GOOD="say 'fine'", BAD="say 'not ok 3'\nexit 10", ODD="say 'x'\nsay 1 +")
        self.put('T/GOOD.OUT', 'fine\nrc=0\n')
        self.go('idle\nkey ^A\nidle\nexpect 3 scripts: 1 passed, 2 failed\nkey ^F\nidle\nexpect 1 passed, 2 failed\nkey ^S\nkey Esc\ntype O.LOG\nkey Return\nkey ^Q\n')
        t = self.get('O.LOG'); self.assertIn('not ok 3', t); self.assertIn('Error', t); self.assertEqual(t.count('---- passed'), 1); self.assertEqual(t.count('---- failed'), 4)
        self.put('T/GOOD.OUT', 'great\n'); self.go('idle\nclicktext GOOD\nkey ^R\nidle\nexpect not "great"\nkey ^Q\n')

    def test_given(self):                       # on the command line
        self.scripts(A="say 'a'"); self.put('U/B.REX', "say 'b'\n")
        self.run_('idle\nexpect B.REX\nkey ^A\nidle\nexpect 2 scripts: 2 passed\nkey ^Q\n', 'C:\\U\\B.REX')

    def test_ask_and_progress(self):
        self.scripts(ASK="say 'Name?'\npull n\ndo i=1 to 3; call progress i,3,'step' i; call delay 5; end\nparse arg a\nsay 'Hi' n a\nif n='ANN' then exit 0; exit 7")
        for env in self.MODES:
            self.go('idle\nclicktext ASK.REX 2\nexpect The script asks\nexpect Name?\nshot b.ppm\ntype ann\nkey Return\nidle\nexpect Hi ANN\nexpect passed\nkey ^Q\n', **env)

    def test_stop(self):
        self.scripts(LONG='do forever; end')
        self.go('idle\nkey ^A\nduring clicktext Run\nduring expect runs\nduring key ^C\nidle\nexpect stopped\nkey ^Q\n')

    def test_other_program(self):               # a script's commands go to another program's port
        self.scripts(PORT="options results\naddress 'FRIEND.1' 'ADDRESS Ann'\nsay 'rc' rc result")
        self.put('PEER.TXT', 'ADDRESS Ann\t0\t1 High Street\n')
        out = self.go('idle\nkey ^A\nuntil rc 0 1 High Street\nidle\nkey ^Q\n', EMU_REXX=1, EMU_PEER='FRIEND'); self.assertIn('ASKED ADDRESS Ann', out)


if __name__ == '__main__':
    subprocess.run(['cc', '-O2', '-w', '-o', EMU, *glob.glob(SPASM + '/tests/emu/*.c'), '-lm'], check=True)
    names = [a if '.' in a else 'Tests.' + a for a in sys.argv[3:]]
    del sys.argv[1:]
    try:
        r = unittest.TextTestRunner(verbosity=1).run(unittest.defaultTestLoader.loadTestsFromNames(names or ['Tests'], sys.modules['__main__']))
    finally:
        shutil.rmtree(WORK, True)
    sys.exit(not r.wasSuccessful())

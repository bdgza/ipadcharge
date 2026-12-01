import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class NativeController(unittest.TestCase):
    def test_owned_cleanup_scope(self):
        with tempfile.TemporaryDirectory() as directory:
            exe=Path(directory)/'scope'
            subprocess.run(['xcrun','--sdk','macosx','clang','-Iinclude','-Icontroller',
                            '-DRUNDIR="."','tests/ownership.c','controller/shared.c',
                            'tests/controller_fixture.c','src/battery.c','-framework',
                            'CoreFoundation','-o',exe],cwd=ROOT,check=True)
            subprocess.run([exe],cwd=directory,check=True)

    def test_delayed_wakeups(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp)/'deadline'
            subprocess.run(['xcrun','--sdk','macosx','clang','tests/bench_deadline.c','-framework',
                            'CoreFoundation','-o',exe],cwd=ROOT,check=True)
            subprocess.run([exe],check=True,timeout=3)

    def test_supervised_cycle_and_errors(self):
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            flags = ['xcrun', '--sdk', 'macosx', 'clang', '-Iinclude', '-Icontroller',
                     '-DPREFDIR="."', '-DRUNDIR="."', '-DCONTROLLER_FIXTURE']
            def build(name, sources):
                subprocess.run(flags + sources + ['controller/shared.c', '-framework', 'CoreFoundation',
                               '-Wl,-export_dynamic', '-o', str(work/name)], cwd=ROOT, check=True)
            build('daemon',['controller/main.c','tests/controller_fixture.c','src/battery.c'])
            build('cli',['controller/cli.c'])
            def cli(*args, check=True):
                return subprocess.run([work/'cli',*args],cwd=work,check=check,text=True,capture_output=True)
            def sample(p, power=1, age=0, reported=None):
                tmp=work/'new'
                tmp.write_text(f'{p} {power} {age} {p if reported is None else reported}')
                tmp.replace(work/'sample')
            def wait(text):
                for _ in range(80):
                    if text in cli('status',check=False).stdout:
                        return
                    time.sleep(.05)
                self.fail(f'{text}: {cli("status",check=False).stdout}')
            self.assertIn('40%, upper 65%',cli('config').stdout)
            self.assertNotEqual(cli('low','80',check=False).returncode,0)
            cli('interval','1')
            sample(50)
            owner=subprocess.Popen([work/'daemon'],cwd=work)
            try:
                wait('disabled')
                self.assertNotEqual(subprocess.run([work/'daemon'],cwd=work,timeout=2).returncode,0)
                cli('enable');wait('Charging observation unavailable')
                sample(65);wait('held=1')
                sample(55);time.sleep(1.2);wait('held=1')
                sample(40);wait('held=0')
                sample(68);wait('held=1')
                sample(68,0);wait('disconnected')
                sample(55);wait('Charging observation unavailable')
                cli('high','55');wait('held=1')
                sample(55,age=80);wait('measurement rejected');self.assertTrue((work/'held').exists())
                for percent, reported in [(70,55),(-1,-1)]:
                    cli('disable');wait('disabled')
                    sample(percent,reported=reported);cli('enable');wait('measurement rejected')
                cli('restore');wait('disabled')
                sample(70);(work/'create-error').touch();cli('enable');wait('creation failed')
                (work/'create-error').unlink()
                (work/'held').touch()
                # Fresh enable cleans only this owner's leftover and then retries.
                cli('enable');wait('held=1')
                cli('disable');wait('disabled')
                cli('enable');wait('held=1')
                (work/'release-error').touch();cli('restore');wait('Release failed')
                (work/'release-error').unlink();wait('disabled');wait('held=0')
                cli('enable');wait('held=1')
            finally:
                owner.terminate();owner.wait(timeout=3)
            self.assertFalse((work/'held').exists())
            self.assertIn('upper 55%',cli('config').stdout)

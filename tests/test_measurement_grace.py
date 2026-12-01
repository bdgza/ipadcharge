import os
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class MeasurementRecovery(unittest.TestCase):
    def test_validation(self):
        with tempfile.TemporaryDirectory() as directory:
            exe=Path(directory)/'check'
            subprocess.run(['xcrun','--sdk','macosx','clang','-Iinclude','-Icontroller',
                            '-DRUNDIR="."','tests/measurement_grace.c','controller/shared.c',
                            'tests/controller_fixture.c','src/battery.c','-framework',
                            'CoreFoundation','-o',exe],cwd=ROOT,check=True)
            subprocess.run([exe],cwd=directory,check=True)

    def test_reject_retain_expire_and_recover(self):
        with tempfile.TemporaryDirectory() as directory:
            work=Path(directory)
            wrapper=work/'owner.c'
            wrapper.write_text('''
#define monotime test_clock
#include "main.c"
#undef monotime
double monotime(void);
double test_clock(void){return monotime()+(access("lost",F_OK)==0?601:0);}
''')
            subprocess.run(['xcrun','--sdk','macosx','clang','-Iinclude','-Icontroller',
                            '-DRUNDIR="."','-DPREFDIR="."','-DCONTROLLER_FIXTURE',
                            wrapper,'controller/shared.c','tests/controller_fixture.c',
                            'src/battery.c','-Wl,-export_dynamic','-framework','CoreFoundation',
                            '-o',work/'owner'],cwd=ROOT,check=True)
            def sample(text):
                (work/'new').write_text(text)
                (work/'new').replace(work/'sample')
            def wait(predicate):
                for _ in range(120):
                    if predicate(): return
                    time.sleep(.05)
                self.fail((work/'status').read_text())
            def status():
                return (work/'status').read_text()
            sample('70 1 0 70')
            owner=subprocess.Popen([work/'owner'],cwd=work)
            held=work/'held'
            try:
                wait(lambda:(work/'status').exists())
                token=status().split()[0]
                (work/'config').write_text('40 65 1 '+token)
                wait(held.exists)
                inode=held.stat().st_ino
                sample('10 1 0 70')  # Must not release on inconsistent low percentage.
                wait(lambda:'measurement rejected' in status())
                self.assertTrue(held.exists())
                self.assertEqual(inode,held.stat().st_ino)
                self.assertEqual(status().split()[2],'1')
                sample('70 1 0 70')
                wait(lambda:'Inhibition requested' in status())
                sample('-1 1 0 -1')
                wait(lambda:'measurement rejected' in status())
                (work/'lost').touch()
                wait(lambda:'Monitoring lost' in status())
                self.assertFalse(held.exists())
                self.assertEqual(status().split()[2],'1')
                sample('39 1 0 39')
                wait(lambda:'Charging observation unavailable' in status())
                self.assertFalse(held.exists())
                sample('70 1 0 39')  # Rejected high value must not create inhibition.
                wait(lambda:'measurement rejected' in status())
                self.assertFalse(held.exists())
                sample('70 1 0 70')
                wait(held.exists)
                self.assertEqual(status().split()[2],'1')
            finally:
                owner.terminate();owner.wait(timeout=3)
            self.assertFalse(held.exists())

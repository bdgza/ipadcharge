"""Exercise the GUI start request and daemon adoption without power assertions."""
import os
import subprocess
import tempfile
import unittest
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class DemandStart(unittest.TestCase):
    def test_fresh_single_use_request_and_cancel(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            src = work / 'check.c'
            src.write_text('''
#include "shared.h"
#include <assert.h>
int main(void) {
    Config c;
    assert(request_start()==0 && config_read(&c)==0 && c.session);
    assert(pending_start()==c.session && pending_start()==0);
    assert(request_start()==0 && config_edit("disable",0,0)==0);
    unsigned cancelled=pending_start();
    assert(cancelled && config_read(&c)==0 && c.session==0);
    FILE *f=fopen("wake","w");
    fprintf(f,"42 %ld %ld",boot_time(),(long)time(NULL)-60);fclose(f);
    assert(pending_start()==0);
    return 0;
}
''')
            subprocess.run(['xcrun','--sdk','macosx','clang','-Icontroller','-DPREFDIR="."',
                            src,'controller/shared.c','-o',work/'check'],cwd=ROOT,check=True)
            subprocess.run([work/'check'],cwd=work,check=True)


    def test_renewal_rechecks_sample_and_reacquires(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            wrapper = work / 'clock.c'
            wrapper.write_text('''
#define monotime simulated_time
#include "main.c"
#undef monotime
double monotime(void);
double simulated_time(void){
    return monotime()+(access("advance",F_OK)==0 ? 76 : 0)+(access("advance-again",F_OK)==0 ? 50 : 0);
}
''')
            args=['xcrun','--sdk','macosx','clang','-Iinclude','-Icontroller','-DRUNDIR="."',
                  '-DPREFDIR="."','-DCONTROLLER_FIXTURE',wrapper,'tests/controller_fixture.c',
                  'controller/shared.c','src/battery.c','-Wl,-export_dynamic','-framework',
                  'CoreFoundation','-o',work/'owner']
            subprocess.run(args,cwd=ROOT,check=True)
            (work/'sample').write_text('70 1 0 70')
            owner=subprocess.Popen([work/'owner'],cwd=work)
            def wait_for(predicate):
                for _ in range(160):
                    if predicate(): return
                    time.sleep(.05)
                self.fail('owner did not reach expected state')
            try:
                status=work/'status'
                wait_for(status.exists)
                token=status.read_text().split()[0]
                (work/'config').write_text('40 65 120 '+token)
                held=work/'held'
                wait_for(held.exists)
                (work/'empty-inventory').touch()
                with held.open() as original:
                    (work/'advance').touch()
                    wait_for(lambda: held.exists() and held.stat().st_ino!=os.fstat(original.fileno()).st_ino)
                wait_for(lambda: 'Inhibition requested' in status.read_text())
                (work/'empty-inventory').unlink()
                (work/'sample').write_text('39 1 0 39 -386')
                # Trigger immediate reevaluation after the renewed assertion.
                (work/'config').write_text('40 65 1 '+token)
                wait_for(lambda: not held.exists())
                wait_for(lambda: 'awaiting charge' in status.read_text())
                self.assertNotIn('Charging observed',status.read_text())
                # Advance monotonic time a second time to test delayed recovery warning.
                (work/'advance-again').touch()
                wait_for(lambda: 'Warning: no charge' in status.read_text())
                (work/'sample').write_text('39 1 0 39 777')
                wait_for(lambda: 'Charging observed' in status.read_text())
            finally:
                owner.terminate()
                owner.wait(timeout=4)
            self.assertFalse(held.exists())

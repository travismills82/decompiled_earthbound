#!/usr/bin/env python3
"""Destructive tests are restricted to a fresh disposable directory."""
import argparse
import fcntl
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('player',type=Path)
    p.add_argument('check',type=Path)
    p.add_argument('cartridge',type=Path)
    p.add_argument('nonempty',type=Path)
    args=p.parse_args()
    if not __debug__: raise SystemExit('Do not use -O for tests')
    exe=args.player.resolve()
    check=args.check.resolve()
    image=args.cartridge.read_bytes()[-3145728:]
    valid=args.nonempty.read_bytes()
    assert len(valid)==8192
    with tempfile.TemporaryDirectory(prefix='eb-save-check-') as d:
        tmp=Path(d)
        data=tmp/'save dir'
        battery=data/'EarthBound.srm'
        cache=data/'retail-v1.ebdata'
        file=tmp/'cartridge with spaces.sfc'
        def run(*options,ok=True):
            r=subprocess.run([exe,'--data-dir',data,'--import-only',*options], cwd=tmp,
                capture_output=True,timeout=8)
            assert (r.returncode==0 if ok else r.returncode==1),(r.args,r.returncode,r.stderr)
        def play(commands,ok=True):
            r=subprocess.run([check,data,'-'],input=commands,text=True,cwd=tmp,
                    capture_output=True,timeout=30)
            assert (r.returncode==0 if ok else r.returncode==6),(r.returncode,r.stderr)
            return r.stdout
        run(ok=False)
        file.write_bytes(bytes(range(256))*2+image)
        run(file)
        assert not battery.exists()
        pack=cache.read_bytes()
        assert sha256(pack).hexdigest()=='9adbd57a7d5c3a5c845d7387f45c37692d980b756df6b3c481c0e91d93285389'
        run('--export-save',tmp/'blank.srm')
        blank=battery.read_bytes()
        assert len(blank)==8192 and blank==(tmp/'blank.srm').read_bytes() and valid!=blank
        for bad in (b'',image[:256],image[:-1],image+b'.',image+bytes(513),
                    image[:137]+bytes([image[137]^1])+image[138:]):
            file.write_bytes(bad)
            run('--rom',file,ok=False)
            assert battery.read_bytes()==blank and cache.read_bytes()==pack
        cache.write_bytes(pack[:-1]+bytes([pack[-1]^4]))
        run(ok=False)
        assert battery.read_bytes()==blank
        file.write_bytes(image)
        run(file)
        assert cache.read_bytes()==pack
        with (data/'session.lock').open('rb') as lock:
            fcntl.flock(lock,fcntl.LOCK_EX)
            run(ok=False)
        print('PASS header support, wrong revision, oversize, damaged cache, re-import, session lock')
        candidate=tmp/'candidate.srm'
        export=tmp/'export.srm'
        candidate.write_bytes(valid)
        run('--import-save',candidate,'--export-save',export)
        assert export.read_bytes()==battery.read_bytes()==valid
        before=data/'before-import.srm'
        assert before.read_bytes()==blank
        run('--export-save',export,ok=False)
        for bad in (valid[:-1],valid+b'!',bytes(8192),valid[:1]+b'!'+valid[2:],
                    valid[:1300]+bytes([valid[1300]^4])+valid[1301:],valid[:-2]+bytes(2),
                    valid[:156]+bytes([valid[156]^128])+valid[157:]):
            candidate.write_bytes(bad)
            run('--import-save',candidate,ok=False)
            assert battery.read_bytes()==valid and before.read_bytes()==blank
        damaged=bytearray(valid)
        damaged[59]^=4
        battery.write_bytes(damaged)
        play('battery\n')
        assert (data/'before-repair.srm').read_bytes()==damaged
        assert battery.read_bytes()==valid
        print('PASS save export, overwrite refusal, backup, bad imports and single-copy repair')
        # Save two generations. Losing the most recent one must preserve the first.
        play('90 0\nquick\n90 0\nquick\n90 0\nsuspend\n90 0\nsuspend\n')
        for name,cmd in [('quick','load'),('suspend','resume')]:
            slots=sorted(data.glob(name+'.[01]'),key=lambda f:f.stat().st_mtime_ns)
            assert len(slots)==2
            slots[1].write_bytes(b'interrupted')
            play(cmd+'\n10 0\nbattery\n')
            slots[0].write_bytes(bytes(1024))
            play(cmd+'\n',ok=False)
            assert battery.read_bytes()==valid
        print('PASS quick and suspend fallback, rejection of two damaged generations')
        assert 'rejection PASS' in play('120 0\nselftest\n')
        assert (cache.stat().st_mode&0o077)==0 and (battery.stat().st_mode&0o077)==0
        print('PASS state round trip, perturbation, interrupted write, asset references and file modes')

if __name__=='__main__':
    main()

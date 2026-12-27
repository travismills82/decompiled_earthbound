#!/usr/bin/env python3
"""Check that the reconstructed native game reproduces the recorded input route."""
import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile
from route import story
from run_opening import opening
from scenes import scenes

ROOT=Path(__file__).resolve().parents[1]
TRACE='7c67854b3771e0153c6e4b49e35ca154a037488bc49ed5a1323a26584e5e4da8'
BATTERY='f8687c8b06906f7ed2f7df662a09dc0cf2c609cd1c278620385373c0cae88e3f'
CACHE='9adbd57a7d5c3a5c845d7387f45c37692d980b756df6b3c481c0e91d93285389'
OPENING_TRACE='58f65e87c7fe7e32bcf4cf8696f405149ad4d599d8f273f0ec6be6135ab4ed32'
SCENES_TRACE='9ae2b1b8f7eb099be15bd105fd8cc7d25a4134a516e43b14315422bedc44b84a'
NEW_GAME='d92ddf5a14e1dd9d9c686227546f5ddab0a83dc577033cc72cd47085f277e190'


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('check',type=Path)
    p.add_argument('cartridge',type=Path,nargs='?',default=ROOT/'EarthBound.smc')
    route=p.add_mutually_exclusive_group()
    route.add_argument('--opening',action='store_true')
    route.add_argument('--scenes',action='store_true')
    p.add_argument('--screens',action='store_true')
    a=p.parse_args()
    program=opening if a.opening else scenes if a.scenes else story
    target=ROOT/'build'/program.__name__
    target.parent.mkdir(exist_ok=True)
    test=Path(tempfile.mkdtemp(prefix='replay-',dir=target.parent))
    print('New test session',test,flush=True)
    commands=list(program(a.screens))
    script='\n'.join(commands)+'\n'
    (test/'start.play').write_text(script)
    with (test/'run.log').open('w') as stream:
        subprocess.run([a.check.resolve(),'data',a.cartridge.resolve()],cwd=test,input=script,
            text=True,check=True,stdout=stream,stderr=subprocess.STDOUT)
    lines=(test/'run.log').read_text().splitlines()
    trace=''.join(line+'\n' for line in lines if line.startswith(('frame=','location=','pcm=','All six')))
    digest=sha256(trace.encode()).hexdigest()
    print('Replay digest',digest)
    expected={story:TRACE,scenes:SCENES_TRACE,opening:OPENING_TRACE}[program]
    if digest!=expected:
        raise SystemExit('Frame, location, audio or save verification mismatch')
    cache=sha256((test/'data/retail-v1.ebdata').read_bytes()).hexdigest()
    sram=sha256((test/'data/EarthBound.srm').read_bytes()).hexdigest()
    if cache!=CACHE or sram!=(BATTERY if program==story else NEW_GAME):
        raise SystemExit('Unexpected resource or save data')
    if a.screens and a.scenes:
        for part in ('cast','credits'):
            if (test/(part+'-later.ppm')).read_bytes()!=(test/(part+'-reloaded.ppm')).read_bytes():
                raise SystemExit(f'Visual change after restoring {part}')
    print('PASS',commands.count('status'),'checkpoints and',len([c for c in commands if c.startswith('shot ')]),'screens')
    # Keep earlier evidence. No save directory is ever reused as a test input.
    if target.exists():
        prior=Path(tempfile.mkdtemp(prefix='prior-',dir=target.parent))
        target.rename(prior/target.name)
    test.rename(target)
    print('Results',target)

if __name__=='__main__':
    main()

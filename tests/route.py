#!/usr/bin/env python3
"""Normal gameplay from boot through the first in-game save and a Coil Snake fight."""
import argparse
from pathlib import Path
import re
import sys
from run_opening import PAD, opening

KEYS=dict(zip('udlrABXYLRst','UP DOWN LEFT RIGHT A B X Y L R SELECT START'.split()))


def sequence(text,screens=False):
    for row in text.splitlines():
        for part in row.partition('#')[0].split():
            if re.fullmatch('@[A-Za-z0-9_-]+',part):
                yield 'where'
                yield 'status'
                if screens: yield f'shot {part[1:]}.ppm'
                continue
            m=re.fullmatch(r'([udlrABXYLRst]*)(\d*)(?:x(\d+))?', part)
            if not m: raise ValueError(part)
            keys,n,count=m.groups()
            for _ in range(int(count or 1)):
                yield f"{int(n or 2)} {sum(PAD[KEYS[k]] for k in keys):x}"
                if not n: yield '4 0'


def story(screens=False):
    for command in opening(screens):
        if command=='quick': break
        yield command
    yield from sequence(Path(__file__).with_name('onett.txt').read_text(),screens)
    yield 'battery'
    yield 'quick'
    yield from sequence('A 60 @command',screens)
    yield 'suspend'
    yield 'load'
    yield from sequence('10 @restored',screens)
    yield 'resume'
    yield from sequence('10 @resumed',screens)
    yield 'reset'
    yield from sequence('300 t 194 A 200 @files A 54 A 140 @fromphone',screens)
    yield 'battery'


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--screens',action='store_true')
    p.add_argument('--story',action='store_true',help='use the recorded route instead of standard input')
    args=p.parse_args()
    stream=story(args.screens) if args.story else sequence(sys.stdin.read(),args.screens)
    print(*stream,sep='\n')

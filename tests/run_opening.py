#!/usr/bin/env python3
"""Feed real controller events to eb-check from power-on through the prologue."""
import argparse
from pathlib import Path

PAD = dict(zip("B Y SELECT START UP DOWN LEFT RIGHT A X L R".split(),(1<<i for i in range(15,3,-1))))


def opening(screens=False):
    def hold(n,buttons=""):
        yield f"{n} {sum(PAD[b] for b in buttons.split()):x}"
    def tap(button,count=1):
        for _ in range(count):
            yield from hold(2,button)
            yield from hold(4)
    def mark(name):
        yield "status"
        if screens: yield f"shot {name}.ppm"
    yield "battery"
    yield from hold(300)
    yield from tap('START')
    yield from hold(194)
    yield from mark('title')
    yield from tap('A')
    yield from hold(200)
    yield from mark('file')
    for delay in [60,30,30,60]:
        yield from tap('A')
        yield from hold(delay)
    for i in range(7):
        yield from tap('A')
        yield from hold(30)
        yield from tap('DOWN',5)
        yield from hold(6)
        yield from tap('A')
        yield from hold(30)
        yield from tap('RIGHT',2)
        yield from hold(6)
        if i==0: yield from mark('naming')
        yield from tap('A')
        yield from hold(120)
    yield from hold(200)
    yield from mark('names')
    yield from tap('A')
    for delay,name in [(900,'fall'),(1000,'hill'),(1200,'home'),(2400,'night'),(2800,'bedroom')]:
        yield from hold(delay)
        yield from mark(name)
    yield 'quick'
    yield 'battery'
    yield from hold(40,'DOWN')
    yield from hold(30,'LEFT')
    yield from hold(30)
    yield from mark('walk')
    yield from tap('A')
    yield from hold(60)
    yield from mark('menu')
    yield 'suspend'
    yield 'load'
    yield from hold(20)
    yield from mark('after-load')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--screens',action='store_true')
    print(*opening(p.parse_args().screens),sep='\n')

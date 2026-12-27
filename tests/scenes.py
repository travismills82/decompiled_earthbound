#!/usr/bin/env python3
"""Isolated map and ending-mode tests. These shortcuts are exclusive to eb-check."""
import argparse
from run_opening import opening

DESTINATIONS = {1:'onett', 2:'twoson', 3:'threed', 4:'saturn-valley', 5:'fourside',
                6:'winters', 7:'summers', 8:'scaraba', 9:'dalaam', 10:'deep-darkness',
                11:'tenda-village', 12:'underworld', 14:'dusty-dunes'}


def scenes(screens=False):
    def mark(name):
        yield 'where'
        yield 'status'
        if screens:
            yield f'shot {name}.ppm'
    for command in opening(False):
        yield command
        if command=='quick':
            break
    for index, name in DESTINATIONS.items():
        yield 'load'
        yield f'town {index}'
        yield '100 0'
        yield from mark(name)
    for mode in ('cast','credits'):
        yield 'load'
        yield mode
        yield '360 0'
        yield from mark(mode)
        yield 'suspend'
        yield '180 0'
        yield from mark(mode+'-later')
        yield 'resume'
        yield '180 0'
        yield from mark(mode+'-reloaded')
        yield 'finish-scene'
        yield 'status'
    yield 'battery'


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--screens',action='store_true')
    print(*scenes(parser.parse_args().screens),sep='\n')

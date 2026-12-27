#!/usr/bin/env python3
"""Drive Android's normal gamepad input stack on a disposable project AVD."""
from pathlib import Path
import argparse
import json
import subprocess as sp
import time
import sys

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('profile',choices=['bluetooth','usb'])
p.add_argument('--serial',choices=['emulator-5582','emulator-5580'],default='emulator-5582')
args=p.parse_args()
adb=['adb','-s',args.serial]
def shell(command):
    return sp.check_output([*adb,'shell',command],text=True,timeout=15).strip()

if shell('getprop ro.kernel.qemu')!='1': raise SystemExit('Requires the test emulator')
def check_focus():
    if 'org.earthbound.us/' not in shell('dumpsys window | grep mCurrentFocus='):
        raise RuntimeError('Launch EarthBound first')
check_focus()
bt=args.profile=='bluetooth'
name='EB test Xbox '+args.profile
lt=10 if bt else 2
rt=9 if bt else 5
analog=[0,1,2,5] if bt else [0,1,3,4]
buttons=dict(A=304,B=305,X=307,Y=308,LB=310,RB=311,View=314,Menu=315,LS=317,RS=318)
actions={key:(1,n,1) for key,n in buttons.items()}
actions.update(down=(3,17,1),up=(3,17,-1),right=(3,16,1),left=(3,16,-1),
               sx=(3,0,28000),sy=(3,1,28000),west=(3,0,-28000),north=(3,1,-28000),
               LT=(3,lt,980),RT=(3,rt,980),drift=(3,1,6000))
axes=analog+[lt,rt,16,17]
def info(a):
    lo,hi=(-32768,32767) if a in analog else (0,1023) if a in (lt,rt) else (-1,1)
    return dict(code=a,info=dict(value=0,minimum=lo,maximum=hi,fuzz=0,flat=0,resolution=0))

proc=sp.Popen(adb+['shell','-T','uinput','-'],stdin=sp.PIPE,text=True)
def send(kind,**params):
    proc.stdin.write(json.dumps(dict(id=1,command=kind,**params))+'\n')
    proc.stdin.flush()

def change(key,held):
    t,n,value=actions[key]
    send('updateTimeBase')
    send('inject',events=[t,n,value if held else 0,0,0,0])

try:
    send('register',name=name,bus=args.profile,vid=0x045e,pid=0x0b13 if bt else 0x0b12,
         configuration=[dict(type='UI_SET_EVBIT',data=[1,3]),
                        dict(type='UI_SET_KEYBIT',data=list(buttons.values())),
                        dict(type='UI_SET_ABSBIT',data=axes)],
         abs_info=[info(a) for a in axes])
    for i in range(20):
        time.sleep(.5)
        if proc.poll() is not None: raise RuntimeError('uinput exited')
        if name in shell('dumpsys input |grep "EB test Xbox" || true'): break
    else: raise RuntimeError('Did not receive the controller')
    print('Connected',name,'on',args.serial,flush=True)
    for line in sys.stdin:
        if line.strip()=='quit': break
        check_focus()
        for action in line.split():
            if action.startswith('+'): change(action[1:],True)
            elif action.startswith('-'): change(action[1:],False)
            elif action.isdecimal(): time.sleep(min(int(action),3000)/1000)
            else:
                change(action,True)
                time.sleep(.12)
                change(action,False)
                time.sleep(.18)
        print('Sent',line.strip(),flush=True)
finally:
    proc.stdin.close()
    proc.wait(timeout=10)
    print('Disconnected',name,flush=True)

#!/usr/bin/env python3
"""Exercise the real SDL player, desktop picker, and shortcuts on a private Xvfb."""
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import time


def run(binary, donor, tmp):
    exe, donor, tmp = map(lambda p: Path(p).resolve(), (binary, donor, tmp))
    tmp.mkdir(parents=True, exist_ok=True)
    if not os.environ.get('EB_ISOLATED_DISPLAY'):
        env = dict(os.environ, EB_ISOLATED_DISPLAY='yes', SDL_VIDEODRIVER='x11', SDL_RENDER_DRIVER='software',
                   SDL_AUDIODRIVER='dummy', GSK_RENDERER='cairo', GDK_BACKEND='x11', GTK_USE_PORTAL='0', GSETTINGS_BACKEND='memory',
                   HOME=str(tmp/'home'), XDG_RUNTIME_DIR=str(tmp/'runtime'), XDG_DATA_HOME=str(tmp/'local'))
        for key in ('WAYLAND_DISPLAY', 'SESSION_MANAGER', 'DBUS_SESSION_BUS_ADDRESS', 'XDG_CONFIG_HOME','XDG_CACHE_HOME'):
            env.pop(key,None)
        for key in ('HOME','XDG_RUNTIME_DIR'):
            Path(env[key]).mkdir(mode=0o700, exist_ok=True)
        env['DBUS_SESSION_BUS_ADDRESS']='unix:path=/nonexistent'
        return sp.call(['xvfb-run','-a','-s','-screen 0 1280x850x24 -nolisten tcp',
                        sys.executable, __file__, str(exe),str(donor),str(tmp)],env=env)
    from PIL import ImageGrab
    os.chdir(tmp)
    data=tmp/'data'
    def xd(*args):
        return sp.check_output(['xdotool',*map(str,args)],text=True,timeout=5).strip()
    def frame(name):
        time.sleep(.26)
        ImageGrab.grab(xdisplay=os.environ['DISPLAY']).save(tmp/(name+'.png'))
    def key(*args):
        for arg in args:
            xd('key','--delay','48',arg)
            time.sleep(.08)
    def wait_for(what, msg, timeout=6):
        begin=time.monotonic()
        while time.monotonic()-begin<timeout:
            r=what()
            if r: return r
            if game.poll() is not None: break
            time.sleep(.1)
        frame('error')
        raise RuntimeError(msg)
    def window(pattern):
        p=sp.run(['xdotool','search','--onlyvisible','--name',pattern],text=True,capture_output=True)
        return p.stdout.strip().splitlines()[0] if p.stdout.strip() else None
    def start(*args):
        nonlocal game
        game=sp.Popen([exe,'--data-dir',data,'--stats',*args])
        wid=wait_for(lambda: window('^EarthBound$'), 'no player window')
        xd('windowfocus',wid)
        time.sleep(.4)
        return wid
    game=None
    cart=tmp/'Test cartridge with spaces.smc'
    shutil.copyfile(donor,cart)
    try:
        if not (data/'retail-v1.ebdata').exists():
            wid=start()
            frame('welcome')
            key('Return')
            picker=wait_for(lambda: window('Choose your US EarthBound cartridge'), 'no desktop picker')
            xd('windowfocus',picker)
            time.sleep(.4)
            key('ctrl+l','Home','shift+End')
            xd('type','--delay','4',cart)
            key('shift+End','Delete')
            frame('picker')
            key('Return')
            time.sleep(.35)
            if window('Choose your US EarthBound cartridge'): key('Return')
            wait_for(lambda: (data/'EarthBound.srm').exists(), 'no SRAM')
            xd('windowfocus',wid)
        else:
            wid=start('--title')
        time.sleep(.55)
        # Modal picker focus events may have paused the game.
        key('F5')
        wait_for(lambda: any(data.glob('quick.*')), 'quick save failed')
        xd('keydown','Tab')
        time.sleep(1.95)
        key('Return')
        time.sleep(1.36)
        frame('intro')
        key('x')
        time.sleep(1.5)
        xd('keyup','Tab')
        time.sleep(5.3)
        frame('play')
        key('Escape')
        frame('pause')
        key('Down','Down','Down','x')
        frame('wide-setting')
        key('Escape','F11')
        frame('fullscreen')
        key('F11','m','F8')
        frame('reloaded')
        key('Escape','Up','x')
        assert game.wait(timeout=5)==0 and any(data.glob('suspend.*'))
        start('--resume','--wide')
        frame('resume')
        key('Escape')
        frame('pause-resume')
        xd('mousemove',640,610,'click',1)
        assert game.wait(timeout=5)==0
        before={f.name:f.read_bytes() for f in data.glob('suspend.*')}
        start()
        frame('choices')
        key('Escape')
        assert game.wait(timeout=4)==0
        assert before=={f.name:f.read_bytes() for f in data.glob('suspend.*')}
        start()
        key('Return')
        frame('continued')
        key('Escape','Up','x')
        assert game.wait(timeout=4)==0
        start()
        key('Down','x')
        frame('restarted')
        key('Escape','Up','x')
        assert game.wait(timeout=4)==0
        print('SDL first run, quick save/load, pause, fullscreen, view, suspend and resume PASS')
    finally:
        if game and game.poll() is None:
            game.kill()
            game.wait()
        cart.unlink(missing_ok=True)

if __name__=='__main__':
    raise SystemExit(run(*sys.argv[1:]))

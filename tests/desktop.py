#!/usr/bin/env python3
"""Exercise the real SDL player, desktop picker, and shortcuts on a private Xvfb."""
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tempfile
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
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
    import textures as tx
    os.chdir(tmp)
    data=tmp/'data'
    art=Path(tempfile.mkdtemp(prefix='Graphics test ',dir=tmp))
    capture=art/'intro.ebtiles'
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
    def choose_file(title, path):
        picker=wait_for(lambda: window(title), 'no desktop picker')
        xd('windowfocus',picker)
        time.sleep(.4)
        key('ctrl+l','Home','shift+End')
        xd('type','--delay','4',path)
        key('shift+End','Delete')
        frame('picker' if path==cart else 'pack-picker')
        key('Return')
        time.sleep(.35)
        if window(title): key('Return')
    def start(*args,log=None):
        nonlocal game
        game=sp.Popen([exe,'--data-dir',data,'--stats',*args],stderr=log)
        wid=wait_for(lambda: window('^EarthBound$'), 'no player window')
        xd('windowfocus',wid)
        time.sleep(.4)
        return wid
    game=None
    cart=tmp/'Test cartridge with spaces.smc'
    shutil.copyfile(donor,cart)
    try:
        if not (data/'retail-v1.ebdata').exists():
            wid=start('--dump-tiles',capture)
            frame('welcome')
            key('Return')
            choose_file('Choose your US EarthBound cartridge',cart)
            wait_for(lambda: (data/'EarthBound.srm').exists(), 'no SRAM')
            xd('windowfocus',wid)
        else:
            wid=start('--title','--dump-tiles',capture)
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
        key('Down','x','Down','x')
        frame('graphics')
        assert (data/'graphics.cfg').read_bytes()==b'\x01'
        key('z')
        key('Escape','F11')
        frame('fullscreen')
        key('F11','m','F8')
        frame('reloaded')
        key('Escape','Up','x')
        assert game.wait(timeout=5)==0 and any(data.glob('suspend.*'))
        start('--resume','--wide')
        frame('resume')
        key('F2')
        wait_for(lambda: (data/'graphics.cfg').read_bytes()==b'\x03','Postcard failed')
        frame('postcard')
        key('F2')
        wait_for(lambda: (data/'graphics.cfg').read_bytes()==b'\x00','Original failed')
        key('Escape')
        frame('pause-resume')
        xd('mousemove',640,610,'click',1)
        assert game.wait(timeout=5)==0
        before={f.name:f.read_bytes() for f in data.glob('suspend.*')}
        start()
        frame('choices')
        key('Down','Down','Return')
        frame('options')
        key('Return')
        frame('bindings')
        key('Return')
        frame('listening')
        key('k')
        controls=data/'controls.cfg'
        wait_for(lambda: controls.exists() and controls.read_bytes()[4:8]==b'k\0\0\0',
                 'keyboard mapping did not save')
        key('Escape','Escape')
        key('Escape')
        assert game.wait(timeout=4)==0
        assert before=={f.name:f.read_bytes() for f in data.glob('suspend.*')}
        start()
        key('Down','Down','Return','Return')
        frame('rebound')
        key('Up','Up','x')
        assert controls.read_bytes()[4:8]==b'x\0\0\0'
        key('Escape','Escape','Up','Up')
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

        # Use a second, disposable profile so an installed pack never affects
        # the original controls test, even when this script is run twice.
        scale,tiles=tx.read(capture)
        assert scale==0 and tiles
        pack=art/'test art.ebhd'
        tx.write(pack,4,{k:tx.nearest(k.source,4) for k in list(tiles)[:128]})
        data=art/'profile'
        installed=data/'textures.ebhd'
        pref=data/'graphics.cfg'
        log=art/'player.log'
        with log.open('w') as out:
            wid=start('--rom',cart,'--wide',log=out)
            key('Escape','Up','Up','x','Down','Down','Down','x')
            choose_file('Choose an EarthBound HD texture pack',pack)
            wait_for(lambda: pref.exists() and pref.read_bytes()==b'\x02','pack import failed')
            assert installed.read_bytes()==pack.read_bytes()
            xd('windowfocus',wid)
            frame('pack-installed')
            key('z','Escape')
            wait_for(lambda: 'Graphics: PACK 4X' in log.read_text(),'4X display failed')
            tx.write(installed,2,{k:tx.nearest(k.source,2) for k in list(tiles)[:128]},force=True)
            key('F3')
            wait_for(lambda: 'Graphics: PACK 2X' in log.read_text(),'2X reload failed')
            good=installed.read_bytes()
            installed.write_bytes(good[:-1])
            key('F3')
            wait_for(lambda: 'INVALID EARTHBOUND TEXTURE PACK' in log.read_text(),'bad pack accepted')
            for expected in (3,0,1,2):
                key('F2')
                wait_for(lambda: pref.read_bytes()==bytes([expected]),'mode switch failed')
            wait_for(lambda: log.read_text().count('Graphics: PACK 2X')==2,'lost previous pack')
            installed.write_bytes(good)
            key('Escape','Up','x')
            assert game.wait(timeout=5)==0
        with log.open('w') as out:
            start('--resume',log=out)
            wait_for(lambda: 'Graphics: PACK 2X' in log.read_text(),'startup pack failed')
            key('Escape','Up','x')
            assert game.wait(timeout=5)==0
        print('SDL capture, pack picker, live reload, invalid edit, cycling and persistence PASS')
    finally:
        if game and game.poll() is None:
            game.kill()
            game.wait()
        cart.unlink(missing_ok=True)

if __name__=='__main__':
    raise SystemExit(run(*sys.argv[1:]))

package org.earthbound.us;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Process;
import android.os.SystemClock;
import android.util.Log;
import java.util.Locale;

/** Only this looper accesses the native state, including during app lifecycle changes. */
final class GameRunner {
    static final String TAG="EarthBound";
    static final int ORIGINAL=0, SMOOTH=1, CUSTOM=2, POSTCARD=3;
    volatile int graphics,packScale,packCount;
    private static final int RATE=32040;
    private static final HandlerThread THREAD=new HandlerThread("EarthBound engine",Process.THREAD_PRIORITY_DISPLAY);
    static { THREAD.start(); }
    final Handler queue=new Handler(THREAD.getLooper());
    final GameActivity owner;
    final GameCanvas canvas;
    final short[] audio=new short[534*2];
    static final AudioAttributes ATTRS=new AudioAttributes.Builder()
        .setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build();
    private volatile boolean playing;
    volatile boolean muted;
    private long next, report;
    private int rendered, frames, soundFrames;
    private AudioTrack track;
    private boolean failedAudio;
    private final Runnable tick=this::tick;

    GameRunner(GameActivity owner, GameCanvas canvas) {
        this.owner=owner;
        this.canvas=canvas;
    }

    boolean setGraphics(int mode) {
        if (!NativeGame.graphics(mode)) return false;
        packCount=NativeGame.packCount();
        packScale=NativeGame.packScale();
        graphics=mode;
        return true;
    }

    private void setupSound() {
        if (track!=null || failedAudio) return;
        try {
            int min=AudioTrack.getMinBufferSize(RATE,AudioFormat.CHANNEL_OUT_STEREO,AudioFormat.ENCODING_PCM_16BIT);
            track=new AudioTrack.Builder().setAudioAttributes(ATTRS).setAudioFormat(new AudioFormat.Builder()
                .setSampleRate(RATE).setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO).build())
                .setTransferMode(AudioTrack.MODE_STREAM).setBufferSizeInBytes(Math.max(min,534*4*5)).build();
            if (track.getState()!=AudioTrack.STATE_INITIALIZED) throw new IllegalStateException();
        } catch (RuntimeException e) {
            releaseSound();
            failedAudio=true;
            owner.notice("Audio unavailable. Play will continue silently.");
        }
    }

    private void silence() {
        if (track!=null && track.getPlayState()==AudioTrack.PLAYSTATE_PLAYING) {
            track.pause();
            track.flush();
        }
    }

    private void releaseSound() {
        if (track!=null) { track.release();track=null; }
    }

    void start() {
        if (playing) return;
        playing=true;
        queue.post(()->{
            queue.removeCallbacks(tick);
            next=report=System.nanoTime();
            rendered=frames=soundFrames=0;
            failedAudio=false;
            tick();
        });
    }

    void stop(boolean suspend) {
        playing=false;
        queue.removeCallbacks(tick);
        queue.post(()->{
            silence();
            if (suspend && !NativeGame.snapshot(false,true))
                owner.notice("Couldn't suspend. Your regular and quick saves are unchanged.");
        });
    }

    void release() {
        playing=false;
        queue.removeCallbacks(tick);
        queue.post(this::releaseSound);
    }

    private void tick() {
        if (!playing) return;
        int speed=canvas.fastForward() ? 3:1;
        int result;
        try {
            result=canvas.render(graphics,packScale,audio,speed);
        } catch (OutOfMemoryError e) {
            if (graphics==ORIGINAL) throw e;
            setGraphics(ORIGINAL);
            owner.notice("Not enough display memory. Switched to Original.");
            result=canvas.render(ORIGINAL,0,audio,speed);
        }
        if (result<0) {
            playing=false;
            owner.runOnUiThread(()->owner.error("Unable to render this display."));
            return;
        }
        if (result>0) owner.notice("Save failed. Check your device storage.");
        canvas.postInvalidateOnAnimation();
        frames+=speed;
        if (speed==1 && !muted && playing) {
            setupSound();
            if (track!=null) {
                try {
                    if (track.getPlayState()!=AudioTrack.PLAYSTATE_PLAYING) track.play();
                    int written=track.write(audio,0,audio.length,AudioTrack.WRITE_BLOCKING);
                    if (written<0) throw new IllegalStateException();
                    soundFrames+=written/2;
                } catch (RuntimeException e) {
                    releaseSound();
                    failedAudio=true;
                    owner.notice("Audio output was disconnected.");
                }
            }
        } else silence();
        long now=System.nanoTime();
        if (++rendered==600) {
            Log.i(TAG,String.format(Locale.US,"%.2f fps, %d game frames, %d stereo samples",
                600e9/(now-report),frames,soundFrames));
            report=now;
            rendered=frames=soundFrames=0;
        }
        next+=16666667L;
        if (now-next>50000000L) next=now;
        if (playing) queue.postAtTime(tick,SystemClock.uptimeMillis()+Math.max(0L,(next-now+500000L)/1000000L));
    }
}

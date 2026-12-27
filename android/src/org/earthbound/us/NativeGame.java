package org.earthbound.us;

import android.graphics.Bitmap;

final class NativeGame {
    static { System.loadLibrary("earthbound_us"); }
    static native String open(String folder);
    static native String importGame(byte[] cartridge);
    static native boolean boot();
    static native boolean restart();
    static native int step(int buttons, Bitmap frame, short[] audio, int speed);
    static native boolean hasSnapshot(boolean automatic);
    static native boolean snapshot(boolean load, boolean automatic);
    static native byte[] exportSave(boolean backup);
    static native boolean installSave(byte[] sram);
    private NativeGame() {}
}

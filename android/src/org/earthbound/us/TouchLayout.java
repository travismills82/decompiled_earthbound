package org.earthbound.us;

import android.content.SharedPreferences;
import java.util.Arrays;

/** Draft positions are fractions of the viewport, independent of resolution.
 * Each orientation can be edited or reset without changing the other one. */
final class TouchLayout {
    static final int DPAD=0;
    private static final int COUNT=17; // D-pad, then the 16 possible one-bit controls
    private final float[] x=new float[COUNT], y=new float[COUNT];
    private final String prefix;
    private int size;

    TouchLayout(SharedPreferences prefs,String orientation) {
        prefix="touch."+orientation+".";
        size=Math.max(80,Math.min(120,prefs.getInt(prefix+"size",100)));
        for (int i=0;i<COUNT;i++) {
            x[i]=prefs.getFloat(prefix+"x"+i,-1);
            y[i]=prefs.getFloat(prefix+"y"+i,-1);
        }
    }
    void store(SharedPreferences.Editor edit) {
        edit.putInt(prefix+"size",size);
        for (int i=0;i<COUNT;i++) {
            if (x[i]>=0 && y[i]>=0) {
                edit.putFloat(prefix+"x"+i,x[i]);
                edit.putFloat(prefix+"y"+i,y[i]);
            } else {
                edit.remove(prefix+"x"+i);
                edit.remove(prefix+"y"+i);
            }
        }
    }
    void reset() {
        Arrays.fill(x,-1);
        Arrays.fill(y,-1);
        size=100;
    }
    int resize(int delta) {
        size=Math.max(80,Math.min(120,size+delta));
        return size;
    }
    float scale() { return size*.01f; }
    private static int index(int bit) { return bit==DPAD?0:1+Integer.numberOfTrailingZeros(bit); }
    void place(int bit,float nx,float ny) {
        x[index(bit)]=nx;
        y[index(bit)]=ny;
    }
    static float fit(float value,float span,float margin) {
        return Math.max(margin,Math.min(value,span-margin));
    }
    float left(int bit,float fallback,float width,float margin) {
        float nx=x[index(bit)];
        return fit(nx>=0 && nx<=1?nx*width:fallback,width,margin);
    }
    float top(int bit,float fallback,float height,float margin) {
        float ny=y[index(bit)];
        return fit(ny>=0 && ny<=1?ny*height:fallback,height,margin);
    }
}

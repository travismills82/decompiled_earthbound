package org.earthbound.us;

import java.util.Arrays;
import static org.earthbound.us.GameCanvas.*;
import static android.view.KeyEvent.*;

/** Game bindings only. Menus and system navigation always have fixed escape routes. */
final class ControlMap {
    // Raw gamepad bits use the low nibble for the four extra physical inputs.
    static final int RS=1, LS=2, LT=4, RT=8;
    static final int[] ACTION={A,B,X,Y,L,R,START,SELECT,UP,DOWN,LEFT,RIGHT,SPEED,PAUSE};
    static final String[] NAME={"A · Confirm","B · Cancel","X · Map","Y","L · Check","R · Bell",
        "Start","Select","Up","Down","Left","Right","3× speed","Pause"};
    static final int[] INPUT={A,B,X,Y,L,R,LT,RT,START,SELECT,LS,RS,UP,DOWN,LEFT,RIGHT};
    static final String[] BUTTON={"A","B","X","Y","LB","RB","LT","RT","Menu","View","Left click",
        "Right click","D-pad up","D-pad down","D-pad left","D-pad right"};
    private static final int[] LABELS={A,B,X,Y,L,R,START,SELECT,UP,DOWN,LEFT,RIGHT,RT,RS};
    private static final int[] POSITIONS={B,A,Y,X,L,R,START,SELECT,UP,DOWN,LEFT,RIGHT,RT,RS};
    private static final int[] DEFAULT_KEYS={KEYCODE_X,KEYCODE_Z,KEYCODE_S,KEYCODE_A,KEYCODE_Q,KEYCODE_W,
        KEYCODE_ENTER,KEYCODE_SHIFT_LEFT,KEYCODE_DPAD_UP,KEYCODE_DPAD_DOWN,KEYCODE_DPAD_LEFT,
        KEYCODE_DPAD_RIGHT,KEYCODE_TAB,KEYCODE_P};

    private int[] pad,keys;
    ControlMap(boolean positions,String buttons,String keyboard) {
        pad=decode(true,buttons,positions?POSITIONS:LABELS);
        keys=decode(false,keyboard,DEFAULT_KEYS);
    }

    private static int index(int[] list,int value) {
        for (int i=0;i<list.length;i++) if (list[i]==value) return i;
        return -1;
    }
    private static boolean valid(boolean gamepad,int value) {
        if (gamepad) return index(INPUT,value)>=0;
        // Avoid swallowing OS keys, media controls and player shortcuts.
        return (value>=KEYCODE_A && value<=KEYCODE_Z && value!=KEYCODE_M)
            || (value>=KEYCODE_0 && value<=KEYCODE_9)
            || (value>=KEYCODE_DPAD_UP && value<=KEYCODE_DPAD_CENTER)
            || (value>=KEYCODE_COMMA && value<=KEYCODE_SPACE)
            || (value>=KEYCODE_ENTER && value<=KEYCODE_PLUS)
            || (value>=KEYCODE_FORWARD_DEL && value<=KEYCODE_SCROLL_LOCK)
            || value==KEYCODE_INSERT || value==KEYCODE_MOVE_HOME || value==KEYCODE_MOVE_END
            || value==KEYCODE_PAGE_UP || value==KEYCODE_PAGE_DOWN
            || (value>=KEYCODE_F1 && value<=KEYCODE_F12)
            || (value>=KEYCODE_NUMPAD_0 && value<=KEYCODE_NUMPAD_RIGHT_PAREN);
    }
    private static int[] decode(boolean gamepad,String encoded,int[] preset) {
        if (encoded!=null && encoded.length()<128) {
            String[] fields=encoded.split(",",-1);
            if (fields.length==ACTION.length) {
                int[] result=new int[ACTION.length];
                try {
                    for (int i=0;i<result.length;i++) {
                        int value=Integer.parseInt(fields[i]);
                        if (!valid(gamepad,value) || index(result,value)>=0) return preset.clone();
                        result[i]=value;
                    }
                    return result;
                } catch (NumberFormatException ignored) {}
            }
        }
        return preset.clone();
    }

    String encode(boolean gamepad) {
        StringBuilder result=new StringBuilder();
        for (int n:gamepad?pad:keys) {
            if (result.length()>0) result.append(',');
            result.append(n);
        }
        return result.toString();
    }
    int get(boolean gamepad,int action) { return (gamepad?pad:keys)[action]; }
    boolean bind(boolean gamepad,int action,int value) {
        if (!valid(gamepad,value) || action<0 || action>=ACTION.length) return false;
        int[] list=gamepad?pad:keys;
        int other=index(list,value);
        if (other>=0) list[other]=list[action];
        list[action]=value;
        return true;
    }
    void reset(boolean gamepad,boolean positions) {
        if (gamepad) pad=(positions?POSITIONS:LABELS).clone();
        else keys=DEFAULT_KEYS.clone();
    }
    String layout() {
        return Arrays.equals(pad,LABELS)?"Xbox labels":Arrays.equals(pad,POSITIONS)?"SNES positions":"Custom";
    }

    String buttonName(int action) { return BUTTON[index(INPUT,pad[action])]; }
    int mapPad(int raw) {
        // The alternate left trigger follows LB until the player assigns it.
        if ((raw&LT)!=0 && index(pad,LT)<0) raw|=L;
        int result=0;
        for (int i=0;i<pad.length;i++) if ((raw&pad[i])!=0) result|=ACTION[i];
        return result;
    }
    private static int mapKey(int[] list,int code) {
        int i=index(list,code);
        if (i>=0) return ACTION[i];
        if ((code==KEYCODE_SPACE || code==KEYCODE_DPAD_CENTER) && list[0]==KEYCODE_X) return A;
        if (code==KEYCODE_NUMPAD_ENTER && list[6]==KEYCODE_ENTER) return START;
        if (code==KEYCODE_SHIFT_RIGHT && list[7]==KEYCODE_SHIFT_LEFT) return SELECT;
        return 0;
    }
    int key(int code) { return mapKey(keys,code); }
    static int menuKey(int code) { return mapKey(DEFAULT_KEYS,code); }
}

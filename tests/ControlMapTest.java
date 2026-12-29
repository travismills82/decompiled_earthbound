package org.earthbound.us;

import static android.view.KeyEvent.*;
import static org.earthbound.us.GameCanvas.*;
import static org.earthbound.us.ControlMap.*;

/** Plain JVM test. Only compile-time constants come from the Android SDK. */
public final class ControlMapTest {
    private static void require(boolean ok) {
        if (!ok) throw new AssertionError();
    }
    public static void main(String[] args) {
        ControlMap map=new ControlMap(false,null,null);
        require(map.mapPad(A|X|LT|RS|RT)==(A|X|L|PAUSE|SPEED));
        require(map.mapPad(LS)==0);
        require(map.key(KEYCODE_SPACE)==A && map.key(KEYCODE_DPAD_CENTER)==A);
        require(map.key(KEYCODE_SHIFT_RIGHT)==SELECT && map.key(KEYCODE_NUMPAD_ENTER)==START);
        require(map.key(KEYCODE_P)==PAUSE && map.key(KEYCODE_TAB)==SPEED);
        require(map.bind(true,0,B) && map.mapPad(A)==B && map.mapPad(B)==A);
        require(map.bind(true,4,LT) && map.mapPad(LT)==L && map.mapPad(L)==0);
        require(map.bind(true,12,LS) && map.mapPad(LS|RT)==SPEED);
        require(map.bind(true,13,RT) && map.mapPad(RT|B)==(PAUSE|A));
        require(map.bind(false,1,KEYCODE_X) && map.key(KEYCODE_X)==B && map.key(KEYCODE_Z)==A);
        require(map.key(KEYCODE_SPACE)==0 && map.bind(false,13,KEYCODE_SPACE));
        require(map.key(KEYCODE_SPACE)==PAUSE && menuKey(KEYCODE_SPACE)==A && menuKey(KEYCODE_Z)==B);
        for (int reserved:new int[]{KEYCODE_M,KEYCODE_ESCAPE,KEYCODE_BACK,KEYCODE_POWER,KEYCODE_UNKNOWN,
                KEYCODE_VOLUME_UP,KEYCODE_HOME,KEYCODE_MENU,KEYCODE_MEDIA_PLAY,KEYCODE_BUTTON_A}) {
            require(!map.bind(false,0,reserved));
        }
        require(!map.bind(true,0,A|X) && !map.bind(true,0,0) && !map.bind(false,14,KEYCODE_A));
        ControlMap restored=new ControlMap(true,map.encode(true),map.encode(false));
        require(restored.layout().equals("Custom"));
        require(restored.encode(true).equals(map.encode(true)) && restored.encode(false).equals(map.encode(false)));
        map.reset(true,true);
        require(map.layout().equals("SNES positions") && map.mapPad(B|X)==(A|Y) && map.key(KEYCODE_SPACE)==PAUSE);
        ControlMap legacy=new ControlMap(true,"1,2,3",",");
        require(legacy.encode(true).equals(map.encode(true)));
        String duplicate=map.encode(true).replaceFirst("^[0-9]+,",A+",");
        require(new ControlMap(false,duplicate,null).layout().equals("Xbox labels"));
        map.reset(false,false);
        require(map.key(KEYCODE_SPACE)==A);
        for (int i=0;i<ACTION.length;i++) for (int button:INPUT) {
            require(map.bind(true,i,button));
            require(map.mapPad(button)==ACTION[i]);
            for (int j=0;j<ACTION.length;j++) require(map.mapPad(map.get(true,j))==ACTION[j]);
        }
        System.out.println("PASS Android bindings, presets, all 224 pad assignments, swaps, aliases, persistence and recovery");
    }
}

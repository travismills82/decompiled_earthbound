package org.earthbound.us;

import android.hardware.input.InputManager;
import android.view.InputDevice;
import android.view.InputEvent;
import android.view.KeyEvent;
import android.view.MotionEvent;
import static org.earthbound.us.GameCanvas.*;
import static android.view.KeyEvent.*;

/** Standard Android gamepad events, including Xbox USB and Bluetooth profiles.
 * Only the main looper updates the physical pad. No polling or Bluetooth permission. */
final class Gamepad implements InputManager.InputDeviceListener {
    private final GameActivity owner;
    private final InputManager manager;
    private int device=-1;
    private int buttons, stick, hat, previous;
    private boolean lt,rt,ltKey,rtKey;
    boolean positions;
    String name;

    Gamepad(GameActivity owner,boolean positions) {
        this.owner=owner;
        this.positions=positions;
        manager=owner.getSystemService(InputManager.class);
    }

    void start() {
        manager.registerInputDeviceListener(this,null);
        refresh();
    }

    void stop() {
        manager.unregisterInputDeviceListener(this);
        reset();
    }

    boolean connected() { return device>=0; }

    private static boolean controller(InputDevice d) {
        return d!=null && !d.isVirtual() && (d.supportsSource(InputDevice.SOURCE_GAMEPAD) ||
            d.supportsSource(InputDevice.SOURCE_JOYSTICK));
    }

    private void refresh() {
        InputDevice chosen=null;
        for (int id:manager.getInputDeviceIds()) {
            InputDevice d=manager.getInputDevice(id);
            if (!controller(d)) continue;
            if (id==device) { chosen=d;break; }
            if (chosen==null || d.getVendorId()==0x045e) chosen=d;
        }
        int next=chosen==null?-1:chosen.getId();
        if (next==device) return;
        boolean disconnected=connected();
        reset();
        device=next;
        name=chosen==null?null:chosen.getName();
        owner.padChanged(disconnected);
    }
    @Override public void onInputDeviceAdded(int id) { refresh(); }
    @Override public void onInputDeviceRemoved(int id) { refresh(); }
    @Override public void onInputDeviceChanged(int id) { refresh(); }

    void reset() {
        buttons=stick=hat=previous=0;
        lt=rt=ltKey=rtKey=false;
    }

    private boolean source(InputEvent e) {
        return (connected() && e.getDeviceId()==device) || (!connected() &&
            (e.isFromSource(InputDevice.SOURCE_GAMEPAD) || e.isFromSource(InputDevice.SOURCE_JOYSTICK)));
    }

    private int standard(int code) {
        switch (code) {
            case KEYCODE_DPAD_UP: return UP;
            case KEYCODE_DPAD_DOWN: return DOWN;
            case KEYCODE_DPAD_LEFT: return LEFT;
            case KEYCODE_DPAD_RIGHT: return RIGHT;
            case KEYCODE_DPAD_CENTER: case KEYCODE_BUTTON_A: return A;
            case KEYCODE_BUTTON_B: return B;
            case KEYCODE_BUTTON_X: return X;
            case KEYCODE_BUTTON_Y: return Y;
            case KEYCODE_BUTTON_START: case KEYCODE_MENU: return START;
            case KEYCODE_BUTTON_SELECT: case KEYCODE_BACK: return SELECT;
            case KEYCODE_BUTTON_L1: return L;
            case KEYCODE_BUTTON_R1: return R;
            default: return 0;
        }
    }

    private static int swap(int bits) {
        int mapped=bits&~(A|B|X|Y);
        if ((bits&A)!=0) mapped|=B;
        if ((bits&B)!=0) mapped|=A;
        if ((bits&X)!=0) mapped|=Y;
        if ((bits&Y)!=0) mapped|=X;
        return mapped;
    }

    private void publish() {
        int dpad=hat|(buttons&(UP|DOWN|LEFT|RIGHT));
        // A deliberate D-pad press overrides drift or a different stick direction.
        int bits=buttons | (dpad!=0?hat:stick) | ((lt||ltKey)?L:0);
        // Count a direction only once if Android reports both a key and a hat axis.
        int edge=bits&~previous;
        previous=bits;
        owner.padInput(positions?swap(bits):bits,rt||rtKey,edge);
    }

    boolean key(KeyEvent e) {
        int code=e.getKeyCode();
        if (!source(e) && !(e.getDeviceId()<=0 && KeyEvent.isGamepadButton(code))) return false;
        if (e.getAction()!=ACTION_DOWN && e.getAction()!=ACTION_UP) return false;
        boolean down=e.getAction()==ACTION_DOWN;
        if (code==KEYCODE_BUTTON_THUMBR || code==KEYCODE_BUTTON_MODE) {
            if (down && e.getRepeatCount()==0) owner.padPause();
            return true;
        }
        if (code==KEYCODE_BUTTON_R2 || code==KEYCODE_BUTTON_L2) {
            if (code==KEYCODE_BUTTON_R2) rtKey=down;
            else ltKey=down;
            publish();
            return true;
        }
        int bit=standard(code);
        if (bit==0) return false;
        if (e.getRepeatCount()!=0) return true;
        if (down) buttons|=bit;
        else buttons&=~bit;
        publish();
        return true;
    }

    private static int axis(float value,int low,int high,int previous) {
        if (value< -((previous&low)!=0?.30f:.48f)) return low;
        if (value> ((previous&high)!=0?.30f:.48f)) return high;
        return 0;
    }

    boolean motion(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK) || !source(e)) return false;
        if (e.getActionMasked()!=MotionEvent.ACTION_MOVE) return false;
        hat=axis(e.getAxisValue(MotionEvent.AXIS_HAT_X),LEFT,RIGHT,hat)
            |axis(e.getAxisValue(MotionEvent.AXIS_HAT_Y),UP,DOWN,hat);
        stick=axis(e.getAxisValue(MotionEvent.AXIS_X),LEFT,RIGHT,stick)
            |axis(e.getAxisValue(MotionEvent.AXIS_Y),UP,DOWN,stick);
        // Older profiles expose the analog triggers as BRAKE and GAS.
        lt=Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER),e.getAxisValue(MotionEvent.AXIS_BRAKE))>(lt?.32f:.55f);
        rt=Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER),e.getAxisValue(MotionEvent.AXIS_GAS))>(rt?.32f:.55f);
        publish();
        return true;
    }
}

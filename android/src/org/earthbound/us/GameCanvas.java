package org.earthbound.us;

import android.graphics.*;
import android.view.*;
import java.util.ArrayList;
import java.util.Random;

/** The renderer shares a frame with the game thread. Input is sampled independently. */
final class GameCanvas extends View {
    static final int B=0x8000, Y=0x4000, SELECT=0x2000, START=0x1000,
        UP=0x800, DOWN=0x400, LEFT=0x200, RIGHT=0x100, A=0x80, X=0x40, L=0x20, R=0x10;
    static final int PAUSE=1, SPEED=2;
    static final int NIGHT=0xff0b1026, PANEL=0xff202946, INK=0xfffef4dc,
        MINT=0xff78ead1, GOLD=0xffffce65, ROSE=0xffff796c, LILAC=0xffbabee2;
    private static final Typeface LABEL=Typeface.create("sans-serif-medium",Typeface.NORMAL);
    private static final Typeface BOLD=Typeface.create("sans-serif",Typeface.BOLD);
    private final GameActivity owner;
    private final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pixels=new Paint();
    private final Rect crop=new Rect();
    private final RectF area=new RectF();
    private final RectF body=new RectF();
    private final Path symbol=new Path();
    private final ArrayList<Button> buttons=new ArrayList<>();
    private float unit, deckUnit, dx, dy, radius;
    private final android.content.SharedPreferences prefs;
    private TouchLayout vertical,horizontal,layout;
    private boolean editing;
    private int drag=-1;
    private float offsetX,offsetY;
    private boolean portrait, showDeck=true, wide;
    private int touch, keys, axes, pending, last;
    private Bitmap stars;
    private final Object frameLock=new Object();
    private Bitmap frame=Bitmap.createBitmap(352,224,Bitmap.Config.RGB_565);
    private volatile boolean shaderCapable=android.os.Build.VERSION.SDK_INT>=33;
    private boolean useShader;
    private SmoothShader smooth;
    volatile boolean turbo,triggerFast;
    boolean fastForward() { return turbo || triggerFast; }

    static final class Button {
        final int bit,color;
        final String text;
        float x,y;
        final float w,h;
        Button(int bit,String text,int color,float x,float y,float w,float h) {
            this.bit=bit; this.text=text; this.color=color; this.x=x; this.y=y; this.w=w; this.h=h;
        }
    }

    GameCanvas(GameActivity owner,android.content.SharedPreferences prefs) {
        super(owner);
        this.owner=owner;
        this.prefs=prefs;
        loadLayout();
        pixels.setFilterBitmap(false);
        setBackgroundColor(NIGHT);
        setFocusable(true);
        setContentDescription("EarthBound game. Pause at the top right or press Back.");
    }

    static Bitmap sky(int w, int h) {
        Bitmap bg=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(bg);
        Paint star=new Paint(Paint.ANTI_ALIAS_FLAG);
        star.setShader(new LinearGradient(0,0,0,h,0xff131a39,NIGHT,Shader.TileMode.CLAMP));
        c.drawRect(0,0,w,h,star);
        star.setShader(null);
        Random r=new Random(90195);
        float u=Math.min(w,h)/400f;
        for (int i=0;i<156;i++) {
            float x=r.nextFloat()*w,y=r.nextFloat()*h;
            star.setColor(i%7==1 ? 0xff7b88c3 : 0xff3d466b);
            c.drawCircle(x,y,(.25f+r.nextFloat()*.65f)*u,star);
            if (i%23==3) {
                star.setStrokeWidth(u);
                c.drawLine(x-2*u,y,x+2*u,y,star);
                c.drawLine(x,y-2*u,x,y+2*u,star);
            }
        }
        return bg;
    }

    private void loadLayout() {
        vertical=new TouchLayout(prefs,"portrait");
        horizontal=new TouchLayout(prefs,"landscape");
    }
    void edit() {
        editing=true;
        appearance(true,wide);
    }
    void finishEditing(boolean save) {
        if (save) {
            android.content.SharedPreferences.Editor edit=prefs.edit();
            vertical.store(edit);
            horizontal.store(edit);
            edit.apply();
        } else loadLayout();
        editing=false;
        drag=-1;
    }
    boolean editing() { return editing; }
    int resize(int delta) {
        if (layout==null) return 100;
        int size=layout.resize(delta);
        if (delta!=0) appearance(true,wide);
        return size;
    }
    void resetLayout() {
        if (layout!=null) layout.reset();
        appearance(true,wide);
    }
    void appearance(boolean show,boolean expand) {
        showDeck=editing || show;
        wide=expand;
        layoutDeck(getWidth(),getHeight());
        clear();
        invalidate();
    }

    @Override protected void onSizeChanged(int w,int h,int oldW,int oldH) {
        if (w<=0 || h<=0) return;
        stars=sky(w,h);
        layoutDeck(w,h);
        clear();
    }

    private void add(int bit,String name,int color,float x,float y,float w,float h) {
        float width=w*deckUnit,height=h*deckUnit;
        if (showDeck) {
            x=layout.left(bit,x,getWidth(),width/2+3*unit);
            y=layout.top(bit,y,getHeight(),height/2+6*unit);
        }
        buttons.add(new Button(bit,name,color,x,y,width,height));
    }

    private void layoutDeck(float w,float h) {
        if (w<=0 || h<=0) return;
        buttons.clear();
        portrait=h>w*1.04f;
        unit=portrait ? Math.min(w/398f,h/720f) : Math.min(w/930f,h/410f);
        drag=-1;
        layout=portrait?vertical:horizontal;
        deckUnit=showDeck?unit*layout.scale():unit;
        float aspect=wide ? 16f/9f : 4f/3f;
        float top=portrait ? 68*unit : 0;
        float avail=portrait && showDeck ? h-top-331*unit : h;
        // Reserve both thumb areas at wide aspect ratios. With a controller
        // the full display is available and no overlay covers the image.
        float width=!portrait && showDeck ? w-356*unit : w;
        float fw=Math.min(width,avail*aspect),fh=fw/aspect;
        float y=portrait && showDeck ? top+Math.max(0,(avail-fh)*.16f) : (h-fh)/2;
        area.set((w-fw)/2,y,(w+fw)/2,y+fh);
        float bar=portrait ? 35*unit:33*unit;
        float edge=portrait ? 37*unit:45*unit;
        if (!showDeck && area.top<58*unit) return;
        add(PAUSE,"",PANEL,w-edge,bar,42,42);
        add(SPEED,"",PANEL,edge,bar,42,42);
        if (!showDeck) return;
        float rest=h-area.bottom;
        float upper=portrait ? area.bottom+rest*.17f : h*.265f;
        dy=portrait ? area.bottom+rest*.514f : h*.586f;
        float bottom=portrait ? area.bottom+rest*.854f : h*.88f;
        dx=portrait ? w*.25f : 90*unit;
        radius=77*deckUnit;
        float face=w-Math.max(dx,86*deckUnit);
        dx=layout.left(TouchLayout.DPAD,dx,w,radius+4*unit);
        float defaultY=dy;
        dy=layout.top(TouchLayout.DPAD,dy,h,radius+6*unit);
        add(L,"L",PANEL,w-face,upper,110,38);
        add(R,"R",PANEL,face,upper,110,38);
        add(SELECT,"SELECT",PANEL,portrait?w/2-59*unit:w-face,bottom,91,37);
        add(START,"START",PANEL,portrait?w/2+59*unit:face,bottom,91,37);
        add(X,"X",MINT,face,defaultY-52*deckUnit,58,58);
        add(Y,"Y",0xffb4a7ef,face-51*deckUnit,defaultY,58,58);
        add(A,"A",ROSE,face+51*deckUnit,defaultY,62,62);
        add(B,"B",GOLD,face,defaultY+52*deckUnit,62,62);
    }

    private void rounded(Canvas c,float x,float y,float w,float h,float rad,int color) {
        p.setColor(color);
        body.set(x-w/2,y-h/2,x+w/2,y+h/2);
        c.drawRoundRect(body,rad,rad,p);
    }

    private void caption(Canvas c,String text,float x,float y,float size,int color,Typeface font) {
        p.setTypeface(font); p.setTextSize(size*unit); p.setTextAlign(Paint.Align.CENTER);
        p.setColor(color);
        c.drawText(text,x,y-(p.ascent()+p.descent())*.5f,p);
    }

    private void dpad(Canvas c) {
        float u=deckUnit;
        c.save(); c.translate(dx,dy);
        for (int i=0;i<2;i++) {
            float lift=i==0 ? 4*u : 0;
            int color=i==0 ? 0xff060a18 : 0xff34405e;
            rounded(c,0,lift,154*u,52*u,12*u,color);
            rounded(c,0,lift,52*u,154*u,12*u,color);
        }
        int bits=touch|keys|axes;
        for (int dir=0;dir<4;dir++) {
            int mask=dir==0 ? UP : dir==1 ? RIGHT : dir==2 ? DOWN : LEFT;
            boolean active=(bits&mask)!=0;
            if (active) rounded(c,0,-47*u,48*u,54*u,10*u,0xff516285);
            symbol.reset();
            symbol.moveTo(-10*u,-47*u);symbol.lineTo(0,-58*u);symbol.lineTo(10*u,-47*u);
            symbol.close();
            p.setColor(active?GOLD:LILAC);
            c.drawPath(symbol,p);
            c.rotate(90);
        }
        p.setColor(0xff222d49);
        c.drawCircle(0,0,13*u,p);
        c.restore();
    }

    private void drawKey(Canvas c,Button b) {
        boolean pressed=((keys|axes|touch)&b.bit)!=0 || (b.bit==SPEED && fastForward());
        float u=deckUnit, drop=(pressed?3:0)*u;
        int bg=pressed ? INK : b.color;
        rounded(c,b.x,b.y+4*u,b.w,b.h,b.h/2,0xff060a18);
        rounded(c,b.x,b.y+drop,b.w,b.h,b.h/2,bg);
        float cy=b.y+drop;
        if (b.bit==PAUSE) {
            for (int i=-1;i<2;i+=2) rounded(c,b.x+i*4*u,cy,4*u,15*u,u,pressed ? NIGHT:INK);
        } else if (b.bit==SPEED) {
            for (int i=0;i<2;i++) {
                float sx=b.x+(-8+i*9)*u;
                symbol.reset();symbol.moveTo(sx,cy-7*u);symbol.lineTo(sx+9*u,cy);
                symbol.lineTo(sx,cy+7*u);symbol.close();
                p.setColor(pressed ? NIGHT:MINT); c.drawPath(symbol,p);
            }
        } else {
            boolean face=b.w==b.h;
            caption(c,b.text,b.x,cy,(face ? 22 : b.text.length()==1 ? 16 : 12)*u/unit,
                face || pressed ? NIGHT : LILAC,face ? BOLD:LABEL);
        }
    }

    // Called by the engine thread. Keep one stable lock when changing resolution.
    int render(int mode,int packScale,short[] audio,int speed) {
        int buttons=poll();
        boolean gpu=mode==GameRunner.SMOOTH && shaderCapable;
        int s=mode==GameRunner.POSTCARD ? 8 : mode==GameRunner.CUSTOM ? packScale : mode==GameRunner.SMOOTH && !gpu ? 4:1;
        synchronized (frameLock) {
            if (frame.getWidth()!=352*s)
                frame=Bitmap.createBitmap(352*s,224*s,Bitmap.Config.RGB_565);
            useShader=gpu;
            return NativeGame.step(buttons,frame,audio,speed);
        }
    }

    private void gameImage(Canvas c) {
        if (useShader && shaderCapable) {
            if (c.isHardwareAccelerated()) {
                try {
                    if (smooth==null) {
                        smooth=new SmoothShader();
                        android.util.Log.i(GameRunner.TAG,"Smooth 4X · Android GPU shader");
                    }
                    smooth.draw(c,frame,area,wide);
                    return;
                } catch (RuntimeException ex) {
                    android.util.Log.w(GameRunner.TAG,"Using software Smooth 4X",ex);
                    smooth=null;
                }
            }
            shaderCapable=false;
        }
        int s=frame.getWidth()/352;
        crop.set((wide ? 0:48)*s,0,(wide ? 352:304)*s,224*s);
        c.drawBitmap(frame,crop,area,pixels);
    }

    @Override protected void onDraw(Canvas c) {
        if (stars==null) return;
        c.drawBitmap(stars,0,0,null);
        synchronized (frameLock) { gameImage(c); }
        if (editing) {
            p.setColor(0xaf0b1026);
            c.drawRect(area,p);
        }
        if (portrait && area.top>55*unit)
            caption(c,"E A R T H B O U N D",getWidth()/2f,35*unit,13,GOLD,BOLD);
        if (showDeck) dpad(c);
        for (Button b:buttons) drawKey(c,b);
    }

    private int hit(float x,float y) {
        float sx=x-dx,sy=y-dy;
        if (showDeck && Math.abs(sx)<radius*1.18f && Math.abs(sy)<radius*1.18f) {
            if (sx*sx+sy*sy<unit*unit*110) return 0;
            int dir=0;
            if (Math.abs(sx)>Math.abs(sy)*.42f) dir |= sx<0 ? LEFT:RIGHT;
            if (Math.abs(sy)>Math.abs(sx)*.42f) dir |= sy<0 ? UP:DOWN;
            return dir;
        }
        float best=Float.MAX_VALUE;
        int found=0;
        for (Button b:buttons) {
            float hx=(x-b.x)/(b.w*.5f+8*unit),hy=(y-b.y)/(b.h*.5f+8*unit);
            float dist=hx*hx+hy*hy;
            if (Math.abs(hx)>1 || Math.abs(hy)>1 || (b.w==b.h && dist>1.12f)) continue;
            if (dist<best) { best=dist; found=b.bit; }
        }
        return found;
    }

    private void reposition(MotionEvent e) {
        float x=e.getX(),y=e.getY();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                drag=-1;
                float best=Float.MAX_VALUE;
                for (Button b:buttons) {
                    float hx=(x-b.x)/(b.w/2+6*unit),hy=(y-b.y)/(b.h/2+6*unit);
                    float d=hx*hx+hy*hy;
                    if (Math.abs(hx)>1 || Math.abs(hy)>1 || d>=best) continue;
                    drag=b.bit;
                    offsetX=b.x-x;
                    offsetY=b.y-y;
                    best=d;
                }
                if (drag==-1 && Math.abs(x-dx)<radius && Math.abs(y-dy)<radius) {
                    drag=TouchLayout.DPAD;
                    offsetX=dx-x;
                    offsetY=dy-y;
                }
                break;
            case MotionEvent.ACTION_MOVE:
            case MotionEvent.ACTION_UP:
                if (drag<0) return;
                float w=getWidth(),h=getHeight();
                if (drag==TouchLayout.DPAD) {
                    dx=TouchLayout.fit(x+offsetX,w,radius+4*unit);
                    dy=TouchLayout.fit(y+offsetY,h,radius+6*unit);
                    layout.place(drag,dx/w,dy/h);
                } else {
                    for (Button b:buttons) if (b.bit==drag) {
                        b.x=TouchLayout.fit(x+offsetX,w,b.w/2+3*unit);
                        b.y=TouchLayout.fit(y+offsetY,h,b.h/2+6*unit);
                        layout.place(drag,b.x/w,b.y/h);
                    }
                }
                if (e.getActionMasked()==MotionEvent.ACTION_UP) drag=-1;
                invalidate();
                break;
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_CANCEL:
                drag=-1;
                break;
        }
    }

    @Override public boolean onTouchEvent(android.view.MotionEvent e) {
        if (editing) { reposition(e);return true; }
        int action=e.getActionMasked();
        if (action==MotionEvent.ACTION_CANCEL) { clear();return true; }
        if (action==MotionEvent.ACTION_DOWN || action==MotionEvent.ACTION_POINTER_DOWN) {
            int i=e.getActionIndex();
            int special=hit(e.getX(i),e.getY(i));
            if (!showDeck && special!=SPEED) { owner.pauseMenu(); return true; }
            if (special==PAUSE) { owner.pauseMenu();return true; }
            if (special==SPEED) { owner.fast(!turbo);return true; }
        }
        int mask=0;
        for (int i=0;i<e.getPointerCount();i++) {
            if ((action==MotionEvent.ACTION_UP || action==MotionEvent.ACTION_POINTER_UP) && i==e.getActionIndex()) continue;
            mask |= hit(e.getX(i),e.getY(i)) & ~3;
        }
        if ((mask&~touch)!=0 && owner.haptics)
            performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
        touch=mask;
        changed();
        return true;
    }

    void keyboard(int mask) {
        keys=mask;
        changed();
    }
    void pad(int mask,boolean fast) {
        if (mask!=axes || fast!=triggerFast) {
            triggerFast=fast;
            axes=mask;
            changed();
        }
    }
    private synchronized void changed() {
        int next=keys|axes|touch;
        pending|=next&~last;
        last=next;
        invalidate();
    }
    synchronized int poll() {
        int result=last|pending;
        pending=0;
        return result;
    }
    synchronized void clear() {
        keys=axes=touch=last=pending=0;
        triggerFast=false;
        invalidate();
    }
}

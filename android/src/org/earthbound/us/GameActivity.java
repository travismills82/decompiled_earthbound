package org.earthbound.us;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.*;
import android.content.pm.ActivityInfo;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.content.res.Configuration;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.Arrays;
import java.util.ArrayList;
import static org.earthbound.us.GameCanvas.*;

/** Permission-free local player. The document picker is the only external file access. */
public final class GameActivity extends Activity {
    private static final int CARTRIDGE=1, LOAD_SRAM=2, EXPORT_SRAM=3, EXPORT_PRIOR=4, LOAD_PACK=5;
    private static final int MAX_PACK_BYTES=32*1024*1024;
    private static final String[] GRAPHICS={"Original","Smooth 4X","Custom pack"};
    private boolean choosingGraphics;
    private static final int WRAP=ViewGroup.LayoutParams.WRAP_CONTENT, MATCH=ViewGroup.LayoutParams.MATCH_PARENT;
    private static final int[] ROTATIONS={ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED,
        ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE,ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT};
    private static final String[] ORIENTATION={"Auto","Landscape","Portrait"};
    private FrameLayout root;
    private SharedPreferences prefs;
    private GameCanvas canvas;
    private GameRunner runner;
    private Gamepad pad;
    private final ArrayList<android.widget.Button> menuButtons=new ArrayList<>();
    private int cursor=-1;
    private int deckMode;
    private static final String[] DECK={"Auto","On","Off"};
    private boolean showTouch() { return deckMode==1 || (deckMode==0 && !pad.connected()); }
    private AudioManager audio;
    private AudioFocusRequest focus;
    private boolean visible, active, ready, wide, pausedBySystem, destroyed;
    private int rotation;
    private Runnable resizeSheet,backAction;
    private boolean fromTitle,hasBackup;
    private boolean landscape() {
        return getResources().getConfiguration().orientation==Configuration.ORIENTATION_LANDSCAPE;
    }
    @Override public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        if (resizeSheet!=null && !active) root.post(()->{
            if (resizeSheet!=null && !active) resizeSheet.run();
        });
    }
    private Toast message;
    boolean haptics;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        prefs=getSharedPreferences("player",MODE_PRIVATE);
        deckMode=prefs.getInt("deck",prefs.getBoolean("touch",true)?0:2);
        pad=new Gamepad(this,prefs.getBoolean("positions",false));
        wide=prefs.getBoolean("wide",false);
        haptics=prefs.getBoolean("haptic",true);
        rotation=prefs.getInt("rotation",0);
        if (rotation!=0) setRequestedOrientation(ROTATIONS[rotation]);
        root=new FrameLayout(this);
        root.setBackgroundColor(NIGHT);
        canvas=new GameCanvas(this);
        canvas.appearance(showTouch(),wide);
        runner=new GameRunner(this,canvas);
        runner.muted=prefs.getBoolean("mute",false);
        audio=getSystemService(AudioManager.class);
        focus=new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
            .setAudioAttributes(GameRunner.ATTRS).setOnAudioFocusChangeListener(change->{
                if (change<0 && active && !runner.muted) pauseMenu();
            }).build();
        root.addView(canvas,new FrameLayout.LayoutParams(MATCH,MATCH));
        setContentView(root);
        if (Build.VERSION.SDK_INT>=33)
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(0,this::back);
        immersive();
        loading("Checking game data…");
        runner.queue.post(()->{
            String reason=NativeGame.open(getFilesDir().getAbsolutePath());
            if (reason==null) prepare();
            else ui(()->welcome(reason));
        });
    }

    private void immersive() {
        if (Build.VERSION.SDK_INT>=30) {
            WindowInsetsController insets=getWindow().getInsetsController();
            if (insets!=null) {
                insets.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                insets.hide(WindowInsets.Type.systemBars());
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(5894);
        }
    }
    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) immersive();
    }
    @Override protected void onStart() {
        super.onStart();
        pad.start();
    }
    @Override protected void onStop() {
        pad.stop();
        super.onStop();
    }
    @Override protected void onResume() {
        super.onResume(); visible=true;
        if (pausedBySystem && ready) { pausedBySystem=false; pauseMenu(); }
    }
    @Override protected void onPause() {
        visible=false;
        if (active) { pausedBySystem=true; freeze(true); }
        super.onPause();
    }
    @Override protected void onDestroy() {
        destroyed=true;
        runner.release();
        if (message!=null) message.cancel();
        super.onDestroy();
    }
    @Override public void onBackPressed() { back(); }
    private void back() {
        if (active) pauseMenu();
        else if (ready && backAction!=null) backAction.run();
        else finish();
    }

    private void ui(Runnable action) {
        runOnUiThread(()->{ if (!destroyed && !isFinishing()) action.run(); });
    }
    void notice(String text) {
        ui(()->{
            if (message!=null) message.cancel();
            message=Toast.makeText(this,text,Toast.LENGTH_SHORT);
            message.show();
        });
    }

    private int dp(int n) { return Math.round(getResources().getDisplayMetrics().density*n); }
    private void clearSheet() {
        menuButtons.clear();
        cursor=-1;
        if (root.getChildCount()>1) root.removeViews(1,root.getChildCount()-1);
    }
    private LinearLayout sheet(boolean dim) {
        clearSheet();
        resizeSheet=backAction=null;
        FrameLayout stage=new FrameLayout(this);
        stage.setClickable(true);
        if (dim) stage.setBackgroundColor(0xe3090e22);
        else {
            stage.setBackgroundColor(NIGHT);
            ImageView stars=new ImageView(this);
            stars.setImageBitmap(GameCanvas.sky(460,850));
            stars.setScaleType(ImageView.ScaleType.CENTER_CROP);
            stage.addView(stars,new FrameLayout.LayoutParams(MATCH,MATCH));
        }
        ScrollView scroll=new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setClipToPadding(false);
        scroll.setVerticalScrollBarEnabled(false);
        LinearLayout stack=new LinearLayout(this);
        stack.setOrientation(LinearLayout.VERTICAL);
        stack.setGravity(Gravity.CENTER);
        stack.setPadding(dp(26),dp(landscape()?8:18),dp(26),dp(landscape()?8:24));
        scroll.addView(stack,new FrameLayout.LayoutParams(MATCH,WRAP));
        FrameLayout.LayoutParams params=new FrameLayout.LayoutParams(MATCH,MATCH,Gravity.CENTER);
        int maxWidth=landscape() ? 550 : dim ? 406:420;
        params.width=Math.min(dp(maxWidth),getResources().getDisplayMetrics().widthPixels);
        stage.addView(scroll,params);
        root.addView(stage,new FrameLayout.LayoutParams(MATCH,MATCH));
        return stack;
    }
    private TextView text(LinearLayout box,String value,int size,int color,boolean strong) {
        TextView t=new TextView(this);
        t.setText(value);
        t.setTextSize(size);
        t.setGravity(Gravity.CENTER);
        t.setTextColor(color);
        t.setTypeface(Typeface.create(strong ? "sans-serif-black":"sans-serif",Typeface.NORMAL));
        t.setPadding(0,dp(5),0,dp(5));
        t.setLineSpacing(dp(2),1f);
        box.addView(t,new LinearLayout.LayoutParams(MATCH,WRAP));
        return t;
    }
    private void space(LinearLayout box,int height) {
        box.addView(new Space(this),new LinearLayout.LayoutParams(1,dp(height)));
    }
    private android.widget.Button button(LinearLayout box,String label,boolean main,Runnable action) {
        android.widget.Button b=new android.widget.Button(this);
        b.setAllCaps(false);
        b.setText(label);
        b.setTypeface(Typeface.create("sans-serif-medium",Typeface.NORMAL));
        b.setTextSize(16);
        b.setTextColor(main?NIGHT:INK);
        b.setMinHeight(dp(48));
        b.setMinimumHeight(dp(48));
        b.setPadding(dp(10),dp(9),dp(10),dp(9));
        GradientDrawable shape=new GradientDrawable();
        shape.setColor(main ? MINT:PANEL);
        shape.setCornerRadius(dp(15));
        b.setBackground(new android.graphics.drawable.RippleDrawable(
            android.content.res.ColorStateList.valueOf(0x44ffffff),shape,null));
        menuButtons.add(b);
        if (menuButtons.size()==1 && pad.connected()) {
            cursor=0;
            shape.setStroke(dp(3),GOLD);
        }
        b.setOnFocusChangeListener((v,f)->{
            if (f) cursor=menuButtons.indexOf(b);
            if (cursor<0) shape.setStroke(f?dp(3):0,GOLD);
            else highlight();
        });
        b.setOnClickListener(v->action.run());
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(MATCH,WRAP);
        lp.topMargin=dp(8);
        if (box.getOrientation()==LinearLayout.HORIZONTAL) {
            lp.width=0; lp.weight=1;
            lp.setMarginStart(dp(3));lp.setMarginEnd(dp(3));
        }
        box.addView(b,lp);
        return b;
    }
    private LinearLayout row(LinearLayout box) {
        LinearLayout line=new LinearLayout(this);
        line.setOrientation(LinearLayout.HORIZONTAL);
        box.addView(line,new LinearLayout.LayoutParams(MATCH,WRAP));
        return line;
    }
    private void logo(LinearLayout box) {
        ImageView icon=new ImageView(this);
        icon.setImageResource(org.earthbound.us.R.drawable.icon);
        GradientDrawable tile=new GradientDrawable();
        tile.setColor(NIGHT);
        tile.setCornerRadius(dp(28));
        icon.setBackground(tile);
        icon.setClipToOutline(true);
        if (!landscape()) {
            box.addView(icon,new LinearLayout.LayoutParams(dp(102),dp(102)));
            space(box,12);
        }
        text(box,"EarthBound",landscape()?32:43,GOLD,true).setLetterSpacing(-.04f);
        TextView badge=text(box,"US EDITION",12,MINT,true);
        badge.setLetterSpacing(.23f);
        space(box,landscape()?5:23);
    }
    private void welcome(String problem) {
        LinearLayout box=sheet(false);
        resizeSheet=()->welcome(problem);
        logo(box);
        text(box,"Play from your own cartridge",21,INK,true);
        text(box,"Choose your uncompressed US .smc or .sfc file. You only need to import it once.",16,LILAC,false);
        if (!problem.isEmpty()) text(box,problem,15,ROSE,false);
        space(box,10);
        button(box,"Choose cartridge",true,()->pick(CARTRIDGE));
        space(box,14);
        text(box,"Your game and saves stay on this device.",13,LILAC,false);
    }
    private void loading(String label) {
        LinearLayout box=sheet(false);
        logo(box);
        text(box,label,17,INK,false);
    }
    void error(String reason) {
        freeze(false);
        ready=false;
        LinearLayout box=sheet(false);
        text(box,"Unable to start",24,GOLD,true);
        text(box,reason,16,INK,false);
        button(box,"Close",true,this::finish);
    }
    private void prepare() {
        if (!NativeGame.boot()) {
            ui(()->error("Couldn't open the save file. Check storage and keep a copy of your existing saves."));
            return;
        }
        File pack=new File(getFilesDir(),"textures.ebhd");
        if (pack.isFile()) {
            String failure=NativeGame.loadPack(pack.getAbsolutePath(),false);
            if (failure!=null) notice(failure);
        }
        if (!runner.setGraphics(prefs.getInt("graphics",GameRunner.ORIGINAL))) {
            runner.setGraphics(GameRunner.ORIGINAL);
            notice("Texture pack unavailable. Using Original.");
        }
        boolean resume=NativeGame.hasSnapshot(true);
        boolean previous=NativeGame.exportSave(true)!=null;
        ui(()->{
            hasBackup=previous;
            ready=true;
            if (resume) continueMenu();
            else play();
        });
    }
    private void continueMenu() {
        LinearLayout box=sheet(false);
        resizeSheet=this::continueMenu;
        fromTitle=true;
        backAction=this::finish;
        logo(box);
        button(box,"Continue where you left off",true,()->snapshot(true,true));
        button(box,"Start at title screen",false,this::restart);
        button(box,"Manage saves",false,this::manage);
    }
    private void play() {
        if (!ready) return;
        if (!visible) { pausedBySystem=true;return; }
        clearSheet();
        resizeSheet=backAction=null;
        immersive();
        canvas.requestFocus();
        pad.reset();
        canvas.clear();
        active=true;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (!runner.muted && audio.requestAudioFocus(focus)!=AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
            runner.muted=true;
            notice("Sound is off while another app uses audio.");
        }
        runner.start();
    }
    private void freeze(boolean suspend) {
        active=false;
        pad.reset();
        canvas.clear();
        canvas.turbo=false;
        runner.stop(suspend);
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        audio.abandonAudioFocusRequest(focus);
    }
    void fast(boolean enabled) {
        canvas.turbo=enabled;
        canvas.invalidate();
        notice(enabled?"3× speed · sound paused":"Normal speed");
    }
    void pauseMenu() {
        if (!ready) return;
        choosingGraphics=false;
        if (active) freeze(true);
        LinearLayout box=sheet(true);
        resizeSheet=this::pauseMenu;
        fromTitle=false;
        backAction=this::play;
        text(box,"Paused",28,GOLD,true);
        button(box,"Resume",true,this::play);
        LinearLayout slots=row(box);
        button(slots,"Quick save",false,()->snapshot(false,false));
        button(slots,"Quick load",false,()->snapshot(true,false));
        LinearLayout display=row(box);
        button(display,wide?"View  ·  16∶9":"View  ·  4∶3",false,()->{
            wide=!wide; prefs.edit().putBoolean("wide",wide).apply();
            canvas.appearance(showTouch(),wide); pauseMenu();
        });
        button(display,runner.muted?"Sound  ·  Off":"Sound  ·  On",false,()->{
            runner.muted=!runner.muted;
            prefs.edit().putBoolean("mute",runner.muted).apply();
            pauseMenu();
        });
        button(box,"Graphics  ·  "+GRAPHICS[runner.graphics],false,this::graphics);
        LinearLayout options=landscape()?row(box):box;
        button(options,"Controls and rotation",false,this::settings);
        button(options,"Manage saves",false,this::manage);
        LinearLayout exits=landscape()?row(box):box;
        button(exits,"Return to title",false,()->confirm("Return to title?",
            "Unsaved progress in this session will be lost. Your battery saves and quick save stay intact.",
            "Return to title",this::restart));
        button(exits,"Suspend and close",false,()->runner.queue.post(()->{
            boolean ok=NativeGame.snapshot(false,true);
            if (ok) ui(this::finishAndRemoveTask);
            else notice("Couldn't suspend. Please make a regular save first.");
        }));
    }
    private void graphics() {
        choosingGraphics=true;
        LinearLayout box=sheet(true);
        resizeSheet=this::graphics;
        backAction=this::pauseMenu;
        text(box,"Graphics",26,GOLD,true);
        text(box,"Active  ·  "+GRAPHICS[runner.graphics],16,MINT,false);
        LinearLayout builtIn=row(box);
        button(builtIn,"Original",runner.graphics==GameRunner.ORIGINAL,()->changeGraphics(GameRunner.ORIGINAL));
        button(builtIn,"Smooth 4X",runner.graphics==GameRunner.SMOOTH,()->changeGraphics(GameRunner.SMOOTH));
        text(box,"Smooth 4X softens pixel edges and keeps the original colors.",14,LILAC,false);
        space(box,landscape()?1:8);
        if (runner.packCount>0) {
            button(box,"Custom pack  ·  "+runner.packScale+"×  ·  "+runner.packCount+" tiles",
                runner.graphics==GameRunner.CUSTOM,()->changeGraphics(GameRunner.CUSTOM));
        }
        button(box,"Import pack",false,()->pick(LOAD_PACK));
        text(box,"Choose a 2×, 4× or 8× EarthBound .ebhd file. Tiles outside the pack keep their original art.",14,LILAC,false);
        button(box,"Done",false,this::pauseMenu);
    }

    private void changeGraphics(int mode) {
        runner.queue.post(()->{
            if (runner.setGraphics(mode)) {
                prefs.edit().putInt("graphics",mode).apply();
                ui(()->{ if (choosingGraphics && !active) graphics(); });
            } else notice("Import a texture pack first.");
        });
    }

    // Copy through a bounded private file. Never allocate a large document on
    // the UI thread or replace installed artwork until validation succeeds.
    private String importPack(Uri uri) throws IOException {
        File temp=File.createTempFile("pack-",".part",getCacheDir());
        try {
            try (InputStream in=getContentResolver().openInputStream(uri);
                 OutputStream out=new FileOutputStream(temp)) {
                if (in==null) throw new IOException();
                byte[] block=new byte[32768];
                int total=0;
                for (;;) {
                    int n=in.read(block);
                    if (n<0) break;
                    if (n==0) throw new IOException();
                    if ((total+=n)>MAX_PACK_BYTES) return "Choose a pack no larger than 32 MiB.";
                    out.write(block,0,n);
                }
            }
            String error=NativeGame.loadPack(temp.getAbsolutePath(),true);
            if (error!=null) return error;
            if (!runner.setGraphics(GameRunner.CUSTOM)) return "Couldn't activate this pack.";
            prefs.edit().putInt("graphics",GameRunner.CUSTOM).apply();
            return null;
        } finally { temp.delete(); }
    }

    private void settings() {
        LinearLayout box=sheet(true);
        resizeSheet=this::settings;
        backAction=this::pauseMenu;
        text(box,"Controls",26,GOLD,true);
        LinearLayout toggles=landscape()?row(box):box;
        button(toggles,"Touch controls  ·  "+DECK[deckMode],false,()->{
            deckMode=(deckMode+1)%DECK.length;
            prefs.edit().putInt("deck",deckMode).apply();
            canvas.appearance(showTouch(),wide);
            settings();
        });
        button(toggles,"Touch feedback  ·  "+(haptics?"On":"Off"),false,()->{
            haptics=!haptics; prefs.edit().putBoolean("haptic",haptics).apply(); settings();
        });
        button(box,"Rotation  ·  "+ORIENTATION[rotation],false,()->{
            rotation=(rotation+1)%ROTATIONS.length;
            prefs.edit().putInt("rotation",rotation).apply();
            setRequestedOrientation(ROTATIONS[rotation]);
            settings();
        });
        button(box,pad.connected()?"Gamepad  ·  Connected":"Xbox and other gamepads",false,this::padSettings);
        space(box,landscape()?2:12);
        text(box,"A confirms. B goes back. L talks or checks. X opens the town map when available.",15,INK,false);
        text(box,"The double arrow toggles 3× speed. Press Back or tap the screen when controls are hidden.",15,LILAC,false);
        text(box,"Keyboard  ·  arrows, X, Z, S, A, Q, W and Enter.",14,LILAC,false);
        button(box,"Done",true,this::pauseMenu);
    }
    private void padSettings() {
        LinearLayout box=sheet(true);
        resizeSheet=this::padSettings;
        backAction=this::settings;
        text(box,"Xbox controller",26,GOLD,true);
        text(box,pad.connected()?pad.name:"Connect a gamepad using Bluetooth or USB.",16,MINT,false);
        button(box,pad.positions?"Layout  ·  SNES positions":"Layout  ·  Xbox labels",false,()->{
            pad.positions=!pad.positions;
            prefs.edit().putBoolean("positions",pad.positions).apply();
            padSettings();
        });
        text(box,pad.positions?"In game, B confirms, A cancels and X and Y swap.":"A confirms, B cancels, X opens the town map when available.",15,INK,false);
        text(box,"Move with the D-pad or left stick. LB or LT checks. RB rings the bicycle bell.",15,INK,false);
        text(box,"Menu starts. View selects. Click the right stick to pause. Hold RT for 3× speed.",15,INK,false);
        text(box,"The player menus always use A and B. Auto hides touch controls while connected.",14,LILAC,false);
        button(box,"Done",true,this::settings);
    }
    private void manage() {
        LinearLayout box=sheet(true);
        resizeSheet=this::manage;
        backAction=fromTitle?this::continueMenu:this::pauseMenu;
        text(box,"Save files",26,GOLD,true);
        text(box,"Call Dad in the game to save. All three files travel together in one 8 KiB .srm file.",16,INK,false);
        text(box,"Quick saves and suspend points are local to this app. Back up your .srm before uninstalling.",15,LILAC,false);
        LinearLayout exports=landscape() && hasBackup?row(box):box;
        button(exports,"Export battery save",false,()->exportBattery(false));
        if (hasBackup) button(exports,"Export previous save",false,()->exportBattery(true));
        button(box,"Import battery save",false,()->pick(LOAD_SRAM));
        button(box,"Load suspend point",false,()->snapshot(true,true));
        button(box,"Done",true,backAction);
    }
    private void exportBattery(boolean backup) {
        Intent i=new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream")
            .addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE,
                backup?"EarthBound-before-import.srm":"EarthBound.srm");
        try { startActivityForResult(i,backup?EXPORT_PRIOR:EXPORT_SRAM); }
        catch (ActivityNotFoundException e) { notice("No file picker is available."); }
    }
    private void confirm(String title,String detail,String yes,Runnable action) {
        new AlertDialog.Builder(this).setTitle(title).setMessage(detail)
            .setNegativeButton("Cancel",null).setPositiveButton(yes,(d,w)->action.run()).show();
    }
    private void restart() {
        runner.queue.post(()->{
            boolean ok=NativeGame.restart();
            if (ok) ui(this::play);
            else notice("Unable to reset the game.");
        });
    }
    private void snapshot(boolean load,boolean automatic) {
        runner.queue.post(()->{
            if (load && !NativeGame.hasSnapshot(automatic)) {
                notice(automatic?"No suspend point yet.":"No quick save yet.");
                return;
            }
            boolean ok=NativeGame.snapshot(load,automatic);
            if (ok) {
                notice(automatic?"Game resumed":load?"Quick save loaded":"Quick save created");
                ui(this::play);
            } else notice(load?"Couldn't restore this snapshot.":"Couldn't write the quick save.");
        });
    }

    private void pick(int request) {
        Intent i=new Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        try { startActivityForResult(i,request); }
        catch (ActivityNotFoundException e) { notice("No file picker is available."); }
    }
    private byte[] read(Uri uri,int max) throws IOException {
        try (InputStream in=getContentResolver().openInputStream(uri)) {
            if (in==null) throw new IOException();
            byte[] b=new byte[max+1];
            int count=0;
            while (count<b.length) {
                int n=in.read(b,count,b.length-count);
                if (n<0) break;
                if (n==0) throw new IOException();
                count+=n;
            }
            return Arrays.copyOf(b,count);
        }
    }
    @Override protected void onActivityResult(int request,int result,Intent data) {
        super.onActivityResult(request,result,data);
        if (result!=RESULT_OK || data==null || data.getData()==null) return;
        Uri uri=data.getData();
        if (request==CARTRIDGE) loading("Verifying and converting…");
        if (request==LOAD_PACK) {
            loading("Checking texture pack…");
            runner.queue.post(()->{
                try {
                    String error=importPack(uri);
                    notice(error==null ? "Loaded "+runner.packCount+" tiles at "+runner.packScale+"×":error);
                } catch (IOException | SecurityException ex) {
                    notice("Couldn't read the pack. Choose a local copy.");
                }
                ui(()->{ if (!active && ready) graphics(); });
            });
            return;
        }
        runner.queue.post(()->{
            try {
                if (request==CARTRIDGE) {
                    String reason=NativeGame.importGame(read(uri,3145728+512));
                    if (reason==null) prepare();
                    else ui(()->welcome(reason));
                } else if (request==EXPORT_SRAM || request==EXPORT_PRIOR) {
                    byte[] bytes=NativeGame.exportSave(request==EXPORT_PRIOR);
                    if (bytes==null) throw new IOException();
                    try (OutputStream out=getContentResolver().openOutputStream(uri,"wt")) {
                        if (out==null) throw new IOException();
                        out.write(bytes);
                    }
                    notice("Battery save exported");
                } else if (request==LOAD_SRAM) {
                    byte[] bytes=read(uri,8192);
                    if (bytes.length!=8192) { notice("Choose an 8 KiB US EarthBound .srm file.");return; }
                    ui(()->confirm("Replace all three saves?",
                        "After verification the current battery save will be backed up locally. The game will return to the title screen.",
                        "Import",()->runner.queue.post(()->{
                            if (NativeGame.installSave(bytes)) {
                                boolean previous=NativeGame.exportSave(true)!=null;
                                ui(()->{
                                    hasBackup=previous;
                                    notice("Battery save imported");
                                    restart();
                                });
                            } else notice("Save rejected. Check its version, checksums and free space.");
                        })));
                }
            } catch (IOException | SecurityException ex) {
                if (request==CARTRIDGE) ui(()->welcome("Unable to open that file. Choose a local copy."));
                else notice("Couldn't access the save file.");
            }
        });
    }
    void padChanged(boolean disconnected) {
        if (disconnected && active) pauseMenu();
        canvas.appearance(showTouch(),wide);
        if (resizeSheet!=null && !active) resizeSheet.run();
        if (visible) notice(pad.connected()?"Gamepad connected":"Gamepad disconnected");
    }

    void padPause() {
        if (active) pauseMenu();
        else if (ready && !fromTitle) play();
    }

    private void highlight() {
        for (int i=0;i<menuButtons.size();i++) {
            android.widget.Button b=menuButtons.get(i);
            android.graphics.drawable.RippleDrawable bg=(android.graphics.drawable.RippleDrawable)b.getBackground();
            ((GradientDrawable)bg.getDrawable(0)).setStroke(i==cursor?dp(3):0,GOLD);
        }
    }

    // In Android touch mode getFocusables can be empty. Keep a separate
    // controller cursor so A can always activate the first visible action.
    private void menuInput(int edge) {
        if ((edge&B)!=0) { back(); return; }
        if (menuButtons.isEmpty() || edge==0) return;
        if (cursor<0 || cursor>=menuButtons.size()) cursor=0;
        android.widget.Button selected=menuButtons.get(cursor);
        if ((edge&(A|START))!=0) {
            selected.performClick();
            return;
        }
        if ((edge&(UP|DOWN|LEFT|RIGHT))==0) return;
        boolean vertical=(edge&(UP|DOWN))!=0;
        int sign=(edge&(vertical?UP:LEFT))!=0?-1:1;
        int[] here=new int[2],there=new int[2];
        selected.getLocationInWindow(here);
        int best=Integer.MAX_VALUE;
        for (int i=0;i<menuButtons.size();i++) {
            android.widget.Button item=menuButtons.get(i);
            if (item==selected || !item.isEnabled()) continue;
            item.getLocationInWindow(there);
            int x=there[0]-here[0]+(item.getWidth()-selected.getWidth())/2;
            int y=there[1]-here[1]+(item.getHeight()-selected.getHeight())/2;
            int step=sign*(vertical?y:x), side=Math.abs(vertical?x:y);
            if (step<=0 || (!vertical && side>selected.getHeight()/2)) continue;
            int score=step*5+side;
            if (score<best) { cursor=i;best=score; }
        }
        android.widget.Button next=menuButtons.get(cursor);
        next.requestFocusFromTouch();
        highlight();
        next.requestRectangleOnScreen(new Rect(0,0,next.getWidth(),next.getHeight()),true);
    }

    void padInput(int bits,boolean fast,int edge) {
        if (!visible) return;
        if (active) canvas.pad(bits,fast);
        else menuInput(edge);
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (pad.motion(e)) return true;
        return super.dispatchGenericMotionEvent(e);
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (pad.key(e)) return true;
        int key=e.getKeyCode();
        boolean down=e.getAction()==KeyEvent.ACTION_DOWN;
        boolean hit=down && e.getRepeatCount()==0;
        if (ready && key==KeyEvent.KEYCODE_ESCAPE) {
            if (hit) back();
            return true;
        }
        int bit;
        switch (key) {
            case KeyEvent.KEYCODE_DPAD_UP: bit=UP; break;
            case KeyEvent.KEYCODE_DPAD_DOWN: bit=DOWN; break;
            case KeyEvent.KEYCODE_DPAD_LEFT: bit=LEFT; break;
            case KeyEvent.KEYCODE_DPAD_RIGHT: bit=RIGHT; break;
            case KeyEvent.KEYCODE_X: case KeyEvent.KEYCODE_SPACE:
            case KeyEvent.KEYCODE_DPAD_CENTER: bit=A; break;
            case KeyEvent.KEYCODE_Z: bit=B; break;
            case KeyEvent.KEYCODE_S: bit=X; break;
            case KeyEvent.KEYCODE_A: bit=Y; break;
            case KeyEvent.KEYCODE_Q: bit=L; break;
            case KeyEvent.KEYCODE_W: bit=R; break;
            case KeyEvent.KEYCODE_ENTER: bit=START; break;
            case KeyEvent.KEYCODE_SHIFT_LEFT: case KeyEvent.KEYCODE_SHIFT_RIGHT: bit=SELECT; break;
            case KeyEvent.KEYCODE_TAB:
                if (!active) return super.dispatchKeyEvent(e);
                if (hit) fast(!canvas.turbo);
                return true;
            case KeyEvent.KEYCODE_M:
                if (!active) return super.dispatchKeyEvent(e);
                if (hit) {
                    runner.muted=!runner.muted;
                    prefs.edit().putBoolean("mute",runner.muted).apply();
                    if (runner.muted) audio.abandonAudioFocusRequest(focus);
                    else if (audio.requestAudioFocus(focus)!=AudioManager.AUDIOFOCUS_REQUEST_GRANTED)
                        runner.muted=true;
                    notice(runner.muted?"Sound off":"Sound on");
                }
                return true;
            default: return super.dispatchKeyEvent(e);
        }
        // Some Android devices report the D-pad as a separate keyboard.
        // Keep those events on the same menu cursor even after a screen tap.
        if (active) canvas.key(bit,down);
        else if (hit && visible) menuInput(bit);
        return true;
    }
}

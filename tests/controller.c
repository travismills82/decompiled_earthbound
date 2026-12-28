/* Run the actual SDL event dispatch and input sampling with a virtual Xbox pad. */
#define main player_entry
#include "../native/linux.c"
#undef main

#if SDL_VERSION_ATLEAST(2,24,0)
#define VERIFY(x) do {if (!(x)) {fprintf(stderr,"Controller test failed at line %d: %s, %s\n",__LINE__,#x,SDL_GetError()); exit(1);}}while(0)

static SDL_Joystick *joy;
static unsigned picker_calls;

static char *cancel_picker(void) {
    picker_calls++;
    return strdup("");
}

static void check_import_screen(void) {
    picker_calls=0;
    SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
    int buttons[]={SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_B};
    for (unsigned i=0;i<SDL_arraysize(buttons);i++) {
        VERIFY(SDL_JoystickSetVirtualButton(joy,buttons[i],1)==0);
        SDL_JoystickUpdate();
        VERIFY(SDL_JoystickSetVirtualButton(joy,buttons[i],0)==0);
        SDL_JoystickUpdate();
    }
    // Quit bounds the test on an input regression. B should exit first.
    SDL_Event quit={.type=SDL_QUIT};
    VERIFY(SDL_PushEvent(&quit)==1);
    VERIFY(!import_screen(EB_NO_CACHE,cancel_picker));
    VERIFY(picker_calls==2 && SDL_HasEvent(SDL_QUIT));
    SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
}

static void pump(void) {
    SDL_JoystickUpdate();
    SDL_Event e;
    while (SDL_PollEvent(&e)) dispatch(e);
    controller();
}

static void button(int code,bool held) {
    VERIFY(SDL_JoystickSetVirtualButton(joy,code,held)==0);
    pump();
}

static void axis(int code,int value) {
    VERIFY(SDL_JoystickSetVirtualAxis(joy,code,value)==0);
    pump();
}

static void tap_button(int code) {
    button(code,true);
    button(code,false);
}

static void exercise(unsigned product,const char *name) {
    SDL_VirtualJoystickDesc v={.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION,
        .type=SDL_JOYSTICK_TYPE_GAMECONTROLLER,
        .vendor_id=0x045e,.product_id=product,.name=name,
        .naxes=SDL_CONTROLLER_AXIS_MAX,.nbuttons=SDL_CONTROLLER_BUTTON_DPAD_RIGHT+1,
        .axis_mask=(1u<<SDL_CONTROLLER_AXIS_MAX)-1,
        .button_mask=(1u<<(SDL_CONTROLLER_BUTTON_DPAD_RIGHT+1))-1};
    int which=SDL_JoystickAttachVirtualEx(&v);
    VERIFY(which>=0);
    joy=SDL_JoystickOpen(which);
    VERIFY(joy);
    pump();
    VERIFY(game.pad && SDL_GameControllerGetVendor(game.pad)==0x045e);
    VERIFY(SDL_GameControllerGetProduct(game.pad)==product);
    check_import_screen();
    game.positions=false;
    axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT,-32768);
    axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768);
    game.startup=true;
    pause_play(true);
    pump();
    tap_button(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    VERIFY(game.startup && game.paused && !game.done && game.selection==0);
    tap_button(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    VERIFY(game.selection==1);
    tap_button(SDL_CONTROLLER_BUTTON_A);
    VERIFY(!game.startup && !game.paused && !game.done && !game.padHeld);
    static const struct { int code,bit; } cases[]={
        {SDL_CONTROLLER_BUTTON_A,PAD_A}, {SDL_CONTROLLER_BUTTON_B,PAD_B},
        {SDL_CONTROLLER_BUTTON_X,PAD_X}, {SDL_CONTROLLER_BUTTON_Y,PAD_Y},
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER,PAD_L},{SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,PAD_R},
        {SDL_CONTROLLER_BUTTON_START,PAD_START},{SDL_CONTROLLER_BUTTON_BACK,PAD_SELECT},
        {SDL_CONTROLLER_BUTTON_DPAD_UP,PAD_UP},{SDL_CONTROLLER_BUTTON_DPAD_DOWN,PAD_DOWN},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT,PAD_LEFT},{SDL_CONTROLLER_BUTTON_DPAD_RIGHT,PAD_RIGHT}
    };
    for (size_t i=0;i<SDL_arraysize(cases);i++) {
        button(cases[i].code,true);
        VERIFY(game.padHeld==cases[i].bit);
        button(cases[i].code,false);
        VERIFY(!game.padHeld);
    }
    axis(SDL_CONTROLLER_AXIS_LEFTX,14000); VERIFY(!game.padHeld);
    axis(SDL_CONTROLLER_AXIS_LEFTX,23000); VERIFY(game.padHeld==PAD_RIGHT);
    axis(SDL_CONTROLLER_AXIS_LEFTX,12500); VERIFY(game.padHeld==PAD_RIGHT);
    axis(SDL_CONTROLLER_AXIS_LEFTY,-21000); VERIFY(game.padHeld==(PAD_UP|PAD_RIGHT));
    button(SDL_CONTROLLER_BUTTON_DPAD_LEFT,true); VERIFY(game.padHeld==PAD_LEFT);
    button(SDL_CONTROLLER_BUTTON_DPAD_LEFT,false);
    axis(SDL_CONTROLLER_AXIS_LEFTX,2700);
    axis(SDL_CONTROLLER_AXIS_LEFTY,0); VERIFY(!game.padHeld);
    axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT,30000); VERIFY(game.padHeld==PAD_L);
    axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT,-32768); VERIFY(!game.padHeld);
    axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT,30000); VERIFY(game.padFast);
    axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768); VERIFY(!game.padFast);
    tap_button(SDL_CONTROLLER_BUTTON_RIGHTSTICK); VERIFY(game.paused);
    for (int j=0;j<GRAPHICS;j++) tap_button(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap_button(SDL_CONTROLLER_BUTTON_A);
    VERIFY(game.graphicsMenu && game.selection==ART_ORIGINAL);
    tap_button(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap_button(SDL_CONTROLLER_BUTTON_A);
    VERIFY(game.graphicsMenu && eb_graphics==EB_SMOOTH);
    tap_button(SDL_CONTROLLER_BUTTON_DPAD_UP);
    tap_button(SDL_CONTROLLER_BUTTON_A);
    VERIFY(eb_graphics==EB_ORIGINAL);
    tap_button(SDL_CONTROLLER_BUTTON_B);
    VERIFY(!game.graphicsMenu && game.selection==GRAPHICS && game.paused);
    for (int j=0;j<GRAPHICS;j++) tap_button(SDL_CONTROLLER_BUTTON_DPAD_UP);
    tap_button(SDL_CONTROLLER_BUTTON_DPAD_UP); VERIFY(game.selection==EXIT_GAME);
    tap_button(SDL_CONTROLLER_BUTTON_DPAD_UP); VERIFY(game.selection==PAD_LAYOUT);
    tap_button(SDL_CONTROLLER_BUTTON_A); VERIFY(game.positions && game.paused);
    tap_button(SDL_CONTROLLER_BUTTON_B); VERIFY(!game.paused);
    button(SDL_CONTROLLER_BUTTON_A,true); VERIFY(game.padHeld==PAD_B);
    button(SDL_CONTROLLER_BUTTON_B,true); VERIFY(game.padHeld==(PAD_A|PAD_B));
    button(SDL_CONTROLLER_BUTTON_A,false);
    button(SDL_CONTROLLER_BUTTON_B,false);
    button(SDL_CONTROLLER_BUTTON_Y,true); VERIFY(game.padHeld==PAD_X);
    button(SDL_CONTROLLER_BUTTON_Y,false);
    button(SDL_CONTROLLER_BUTTON_X,true); VERIFY(game.padHeld==PAD_Y);
    button(SDL_CONTROLLER_BUTTON_X,false);
    button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER,true);
    SDL_JoystickClose(joy);
    VERIFY(SDL_JoystickDetachVirtual(which)==0);
    pump();
    VERIFY(game.paused && !game.padHeld && !game.padFast && !game.pad);
    printf("PASS %s (045e:%04x) picker, startup, buttons, analog, triggers, menus, disconnect\n",name,product);
}

int main(void) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER,"dummy",SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,"software",SDL_HINT_OVERRIDE);
    VERIFY(setup_video());
    if (SDL_NumJoysticks()) { fprintf(stderr,"Run in isolation with no physical controllers attached.\n");return 77; }
    exercise(0x0b13,"Xbox Wireless Controller");
    exercise(0x0b12,"Xbox Series X Controller");
    exercise(0x028e,"Xbox 360 Controller");
    SDL_DestroyTexture(game.texture);
    SDL_DestroyRenderer(game.renderer);
    SDL_DestroyWindow(game.window);
    SDL_Quit();
    return 0;
}
#else
int main(void) { puts("SDL 2.24 or newer required for the virtual pad test");return 77; }
#endif

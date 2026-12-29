#pragma once
/* SDL input settings are separate from portable saves. UI events always
 * use the default navigation, even when the gameplay map is customized. */
#include "player.h"
#include <SDL.h>
#include <string.h>

enum { FACE_A, FACE_B, FACE_X, FACE_Y, SHOULDER_L, SHOULDER_R, BTN_START, BTN_SELECT,
       MOVE_UP, MOVE_DOWN, MOVE_LEFT, MOVE_RIGHT, TURBO, PAUSE_KEY, ACTIONS };
enum { ACT_FAST=2, ACT_PAUSE=1, TRIGGER_L=30, TRIGGER_R=31 };
enum { LABELS, POSITIONS, PERSONAL };
typedef struct {
    uint32_t version;
    SDL_Keycode key[ACTIONS];
    int32_t pad[ACTIONS];
    uint32_t layout;
} Bindings;

static const unsigned actionBits[ACTIONS]={
    PAD_A,PAD_B,PAD_X,PAD_Y,PAD_L,PAD_R,PAD_START,PAD_SELECT,
    PAD_UP,PAD_DOWN,PAD_LEFT,PAD_RIGHT,ACT_FAST,ACT_PAUSE
};
static const char *const actionNames[ACTIONS]={
    "A  CONFIRM","B  CANCEL","X  MAP","Y","L  CHECK","R  BELL","START","SELECT",
    "UP","DOWN","LEFT","RIGHT","FAST 3X","PAUSE"
};
static const Bindings initialKeys={
    .version=1,
    .key={SDLK_x,SDLK_z,SDLK_s,SDLK_a,SDLK_q,SDLK_w,SDLK_RETURN,SDLK_LSHIFT,
          SDLK_UP,SDLK_DOWN,SDLK_LEFT,SDLK_RIGHT,SDLK_TAB,SDLK_p},
    .pad={SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_Y,
          SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
          SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_BACK,
          SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
          SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
          TRIGGER_R,SDL_CONTROLLER_BUTTON_RIGHTSTICK}
};
static Bindings bindings;
static const char *pad_name(int code) {
    switch (code) {
        case SDL_CONTROLLER_BUTTON_A:return "A";
        case SDL_CONTROLLER_BUTTON_B:return "B";
        case SDL_CONTROLLER_BUTTON_X:return "X";
        case SDL_CONTROLLER_BUTTON_Y:return "Y";
        case SDL_CONTROLLER_BUTTON_BACK:return "VIEW";
        case SDL_CONTROLLER_BUTTON_START:return "MENU";
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:return "L CLICK";
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK:return "R CLICK";
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:return "LB";
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:return "RB";
        case SDL_CONTROLLER_BUTTON_DPAD_UP:return "DPAD UP";
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:return "DPAD DOWN";
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:return "DPAD LEFT";
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:return "DPAD RIGHT";
        case TRIGGER_L:return "LT";
        case TRIGGER_R:return "RT";
        default:return NULL;
    }
}
static SDL_Keycode normal_key(SDL_Keycode code) {
    return code==SDLK_RSHIFT?SDLK_LSHIFT:code==SDLK_KP_ENTER?SDLK_RETURN:code;
}
static bool valid_keycode(SDL_Keycode k) {
    if (k==SDLK_ESCAPE || k==SDLK_m || k==SDLK_LGUI || k==SDLK_RGUI ||
        k==SDLK_UNKNOWN || k!=normal_key(k) || (k>=SDLK_F1 && k<=SDLK_F12)) return false;
    return SDL_GetScancodeFromKey(k)!=SDL_SCANCODE_UNKNOWN;
}
static const char *layout_title(void) {
    return bindings.layout==PERSONAL?"CUSTOM":bindings.layout==POSITIONS?"SNES":"XBOX";
}
static int physical(int row) {
    if (bindings.layout==PERSONAL) return bindings.pad[row];
    if (bindings.layout==POSITIONS && row<4) row^=1;
    return initialKeys.pad[row];
}
static bool bindings_valid(const Bindings *b) {
    if (b->version!=1 || b->layout>PERSONAL) return false;
    for (int i=0;i<ACTIONS;i++) {
        if (!valid_keycode(b->key[i]) || !pad_name(b->pad[i])) return false;
        for (int j=0;j<i;j++) if (b->key[i]==b->key[j] || b->pad[i]==b->pad[j]) return false;
    }
    return true;
}
static bool bind_input(int row,bool pad,int code) {
    if (row<0 || row>=ACTIONS) return false;
    if (pad) {
        if (!pad_name(code)) return false;
        if (bindings.layout!=PERSONAL) {
            for (int i=0;i<ACTIONS;i++) bindings.pad[i]=physical(i);
            bindings.layout=PERSONAL;
        }
    } else {
        code=normal_key(code);
        if (!valid_keycode(code)) return false;
    }
    int32_t *map=pad?bindings.pad:bindings.key;
    for (int i=0;i<ACTIONS;i++) if (map[i]==code) map[i]=map[row];
    map[row]=code;
    return true;
}
static unsigned mapped_key(SDL_Keycode code,bool menu) {
    const SDL_Keycode *map=menu?initialKeys.key:bindings.key;
    code=normal_key(code);
    for (int i=0;i<ACTIONS;i++) if (map[i]==code) return actionBits[i];
    return code==SDLK_SPACE && map[FACE_A]==SDLK_x ? PAD_A:0;
}
static unsigned mapped_pad(int code,bool menu) {
    for (int i=0;i<ACTIONS;i++)
        if ((menu?initialKeys.pad[i]:physical(i))==code) return actionBits[i];
    return code==TRIGGER_L && !menu && physical(SHOULDER_L)==SDL_CONTROLLER_BUTTON_LEFTSHOULDER?PAD_L:0;
}

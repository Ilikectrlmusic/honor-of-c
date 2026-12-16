#ifndef RIFT_UI_H
#define RIFT_UI_H
#include "game.h"
enum { HOME, DRAFT, MATCH, VERSUS, FINALE, REPORT, TRAINING, OPENING };
enum { NONE, GUIDE, PAUSED, SHOP, SCORE, LEAVE };
typedef struct {
    V point;
    float dt;
} PointerSample;
typedef struct {
    int screen, overlay, fromRole;
    float screenAge, overlayAge;
    PointerSample trail[10];
} MenuMotion;
typedef struct {
    int casts[3], score[2], gold;
    float cooldown[3], castPulse[3], readyPulse[3], scorePulse[2], goldPulse;
    float hp, trailHp, damageHold;
} HudMotion;
typedef struct {
    Game g;
    int screen, overlay, guideBack, selected, difficulty, muted, fullscreen, requestFull, quit, hoverUnit,
        view, held[256], guidePage, pending, panConsumed;
    float mx, my, clock, selectedAt, zoom, deathShade;
    MenuMotion menu;
    HudMotion hud;
    V cam, endFrom, practiceAim;
    int practiceQueued;
    float sceneTime, endZoom, hudBirthAge;
    int lineup[10]; /* display slots map to game hero ids, never reorder the simulation */
} App;
extern App app;
#define OPENING_DURATION 3.15f
void ui_reset(void);
void ui_start(uint32_t seed);
void ui_versus(uint32_t seed);
void ui_tick(float dt);
void ui_draw(void);
void ui_click(int right);
void ui_key(int key, int down);
void ui_wheel(int delta);
void ui_blur(void);
#endif

#include "ui.h"
#include "draw.h"
#include "audio.h"
#include "animation.h"
#include "domain.h"
#include "living.h"
#include "presentation.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
App app;
#define A app
#define G app.g
#define P (G.u[0])
#define INK 0x0b1b20
#define DEEP 0x071318
#define PAPER 0xf4efdc
#define GOLD 0xe7c98d
#define MUTED 0xa4bab4
#define JADE 0x69d9c3
#define RED 0xff9378
static const wchar_t *diffs[] = {L"入门", L"标准", L"精锐"};
static int hit(float x, float y, float w, float h) {
    return A.mx >= x && A.my >= y && A.mx < x + w && A.my < y + h;
}
static float smooth(float t) {
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}
/* Measure recent pointer dwell over each control. Leaving one card and
   entering the next ramps both smoothly without moving either hit box.
   No presentation time is advanced by a draw, even on device recreation. */
static void menu_tick(float dt) {
    MenuMotion *m = &A.menu;
    if (m->screen != A.screen || m->overlay != A.overlay) {
        memset(m->trail, 0, sizeof m->trail);
        if (m->screen != A.screen)
            m->screenAge = 0;
        m->overlayAge = 0;
        m->screen = A.screen;
        m->overlay = A.overlay;
    }
    m->screenAge += dt;
    m->overlayAge += dt;
    memmove(m->trail + 1, m->trail, sizeof m->trail - sizeof m->trail[0]);
    m->trail[0] = (PointerSample){vec(A.mx,A.my), dt};
}
static float hover(float x, float y, float w, float h) {
    float left = .15f, insideTime = 0;
    for (int i = 0; i < 10 && left > 0; i++) {
        PointerSample s = A.menu.trail[i];
        float span = fminf(left, s.dt);
        if (s.point.x >= x && s.point.y >= y && s.point.x < x+w && s.point.y < y+h)
            insideTime += span;
        left -= span;
    }
    return smooth(insideTime / .15f);
}
static void hud_reset(void) {
    float hp = P.maxhp > 0 ? clampf(P.hp / P.maxhp, 0, 1) : 1;
    A.hud = (HudMotion){.hp = hp, .trailHp = hp, .gold = P.gold};
    memcpy(A.hud.casts,G.castCount,sizeof G.castCount);
    memcpy(A.hud.cooldown,P.cd,sizeof P.cd);
    memcpy(A.hud.score,G.kills,sizeof G.kills);
}
static void hud_tick(float dt) {
    HudMotion *h = &A.hud;
    float hp = clampf(P.hp / P.maxhp, 0, 1);
    if (hp < h->hp && h->damageHold <= 0)
        h->damageHold = .14f;
    h->hp = hp;
    h->damageHold = fmaxf(0, h->damageHold - dt);
    h->trailHp = fmaxf(hp, h->trailHp - (h->damageHold > 0 ? 0 : dt * .70f));
    for (int i = 0; i < 3; i++) {
        h->castPulse[i] = G.castCount[i] != h->casts[i] ? 1 : fmaxf(0, h->castPulse[i] - dt/.28f);
        h->readyPulse[i] = h->cooldown[i] > 0 && P.cd[i] == 0 && alive(&P) ? 1
                            : fmaxf(0, h->readyPulse[i] - dt/.54f);
        if (P.cd[i] > 0)
            h->readyPulse[i] = 0;
        h->casts[i] = G.castCount[i];
        h->cooldown[i] = P.cd[i];
    }
    for (int i = 0; i < 2; i++) {
        h->scorePulse[i] = G.kills[i] != h->score[i] ? 1 : fmaxf(0, h->scorePulse[i] - dt/.73f);
        h->score[i] = G.kills[i];
    }
    h->goldPulse = P.gold > h->gold + 5 ? 1 : fmaxf(0, h->goldPulse - dt/.43f);
    h->gold = P.gold;
}
static void txt(const wchar_t *s, float x, float y, float w, float h, float size, uint32_t c, int face,
                int al) {
    label(s, x, y, w, h, size, c, 1, face, al);
}
static void fmt(float x, float y, float w, float h, float size, uint32_t c, int face, int al,
                const wchar_t *format, ...) {
    wchar_t b[200];
    va_list ap;
    va_start(ap, format);
    vswprintf(b, 200, format, ap);
    va_end(ap);
    txt(b, x, y, w, h, size, c, face, al);
}
static void diamond(float x, float y, float r, uint32_t c, float alpha) {
    float p[] = {x, y - r, x + r, y, x, y + r, x - r, y};
    poly(p, 4, c, alpha);
}
static void crest(float x, float y, float s, uint32_t c) {
    float p[] = {x - 17 * s, y + 12 * s, x,         y - 18 * s, x + 17 * s, y + 12 * s,
                 x + 5 * s,  y + 5 * s,  x - 1 * s, y - 5 * s,  x - 8 * s,  y + 7 * s};
    poly(p, 6, c, 1);
    float b[] = {x - 12 * s, y + 16 * s, x, y + 7 * s, x + 11 * s, y + 15 * s, x, y + 12 * s};
    poly(b, 4, c, .85f);
}
/* Brushed brass and lacquer share a fine inset rule and folded corners. */
static void corners(float x, float y, float w, float h, float size, uint32_t c, float alpha) {
    for (int i = 0; i < 4; i++) {
        float xx = x + (i%2 ? w : 0), yy = y + (i/2 ? h : 0);
        float u = i%2 ? -size : size, v = i/2 ? -size : size;
        float p[] = {xx,yy, xx+u,yy, xx+u*.26f,yy+v*.16f, xx+u*.16f,yy+v*.26f, xx,yy+v};
        poly(p, 5, c, alpha);
    }
}
static void gleam(float x, float y, float w, float h, float u, float strength) {
    if (u <= 0 || u >= 1) return;
    float xx = x - w*.34f + u*w*1.68f;
    cursor_clip(x, y, w, h);
    float p[] = {xx,y, xx+w*.2f,y, xx+w*.02f,y+h, xx-w*.18f,y+h};
    poly(p, 4, 0xfffbdd, strength);
    line(xx + w*.24f, y, xx + w*.06f, y+h, 0xfff7c7, strength*.75f, 2);
    clip_end();
}
static void button(float x, float y, float w, float h, const wchar_t *name, int primary) {
    float hot = hover(x, y, w, h), lift = 2 * hot;
    uint32_t ink = primary ? 0x302316 : PAPER;
    box(x, y+3, w, h, 0x040e12, .54f);
    y -= lift;
    if (primary) {
        glow(x+w*.5f, y+h*.6f, w*.74f, h*1.04f, 0xe6ab52, .17f+hot*.32f);
        gradient(x, y, w, h, 0xffeaba, 1, 0xc5904e, 1, 1);
        glow(x+w*.48f, y+h*.48f, w*.54f, h*.52f, 0xffdf97, .61f);
        box(x, y, w, h, 0xffefbc, hot*.47f);
        frame(x+.5f, y+.5f, w-1, h-1, 0xffe5a8, .99f, 1);
        frame(x+3.5f, y+3.5f, w-7, h-7, 0x8e622e, .59f, 1);
        corners(x+4, y+4, w-8, h-8, 8, 0x996633, .91f);
        gleam(x+1, y+1, w-2, h-2, hot, .44f);
    } else {
        gradient(x, y, w, h, 0x213e40, .98f, INK, .98f, 1);
        box(x, y, w, h, 0x3d7b70, hot*.43f);
        glow(x+w*.5f, y+h*.69f, w*.5f, h*.31f, JADE, hot*.27f);
        frame(x+.5f, y+.5f, w-1, h-1, GOLD, .57f+.43f*hot, 1);
        corners(x+1,y+1,w-2,h-2,8+7*hot,GOLD,.8f);
        float r = (w-4)*hot*.5f;
        line(x+w*.5f-r, y+h-1, x+w*.5f+r, y+h-1, 0xffe3a4, hot, 1.7f);
    }
    txt(name, x, y, w, h, primary && h >= 50 ? 18 : 16, ink, F_BOLD, 1);
}
static void chip(float x, float y, float w, const wchar_t *s, uint32_t c) {
    box(x, y, w, 23, INK, .87f);
    frame(x + .5f, y + .5f, w - 1, 22, c, .55f, 1);
    txt(s, x, y, w, 23, 11, c, F_BOLD, 1);
}
static void rule(float x, float y, float w) {
    line(x, y, x + w, y, GOLD, .32f, 1);
}
typedef struct { float x,y,w,h; } Area;
static int inside(Area a){return hit(a.x,a.y,a.w,a.h);}
static const Area homeChoose={69,439,213,52}, homeGuide={296,439,146,52};
static const Area guideDone = {902, 594, 148, 38};
static Area card_area(int i){return (Area){38+(i%5)*164,143+(i/5)*165,156,156};}
static Area difficulty_area(int i){return (Area){143+i*94,563,84,33};}
static const Area reportHome={350,514,155,50}, reportStats={520,514,200,50},
                  reportAgain={735,514,195,50}, statsBack={535,581,210,43};
static void area_button(Area a,const wchar_t *s,int primary){button(a.x,a.y,a.w,a.h,s,primary);}
static void mast(void) {
    crest(65,46,.78f,GOLD);
    txt(L"岚境",90,30,80,32,23,PAPER,F_SERIF,0);
    for (int i = 0; i < 2; i++) {
        float x = 1036 + i*101;
        float k = A.overlay == NONE ? hover(x,33,90,23) : 0;
        chip(x,33,90,i ? L"F11  ·  全屏" : A.muted ? L"M  ·  静音" : L"M  ·  声音",
             !i && A.muted ? MUTED : GOLD);
        box(x,33,90,23,GOLD,.18f*k);
        frame(x+.5f,33.5f,89,22,PAPER,k,1);
    }
}
static void home(void) {
    /* Fixed reconstructed scenery; only the transparent swordsman can deform. */
    float h = 1280.f * 1024 / 1536;
    cover(ART_LANDSCAPE, 0, 0, 1280, 720, .15f, 1);
    living_art(0, 0, -(h - 720) * .15f, 1280, h, A.clock, 1);
    gradient(0, 0, 795, 720, 0x071a1d, .88f, 0x081619, 0, 0);
    gradient(0, 556, 1280, 164, DEEP, 0, DEEP, .88f, 1);
    mast();
    txt(L"岚 境", 59, 203, 560, 143, 113, 0x0c191b, F_SERIF, 0);
    foil_label(L"岚 境", 57, 199, 560, 143, 113, 0xfff2d6, 0xe8c98d, 1, F_SERIF, 0);
    /* Small vermilion seal, using the same mountain mark as the mast. */
    box(354,232,33,42,0xb43e2b,.94f);
    frame(357,235,27,36,0xffdba0,.92f,1);
    crest(370.5f,253,.62f,0xffe5b7);
    line(70,345,335,345,GOLD,.63f,1);
    diamond(341,345,3.7f,GOLD,1);
    gradient(347,344,98,2,GOLD,.61f,GOLD,0,0);
    txt(L"五人结阵，三路争锋。", 68, 356, 500, 42, 28, PAPER, F_SERIF, 0);
    area_button(homeChoose, L"选择英雄     →", 1);
    area_button(homeGuide, L"战场指南", 0);
    rule(68, 637, 1143);
    glow(75,665,12,12,JADE,.35f);
    oval(75, 665, 4, 4, JADE, 1, 1, 1);
    txt(L"离线就绪", 88, 650, 102, 30, 13, PAPER, F_BOLD, 0);
    txt(L"5 V 5     /     单 人 战 役", 865, 650, 346, 30, 13, GOLD, F_UI, 2);
}
static void glyph(int type, float x, float y, float sz, uint32_t c) {
    float s = sz / 24;
    switch (type % 8) {
    case 0: {
        float p[] = {x - 9 * s, y + 7 * s, x + 9 * s, y - 11 * s, x + 6 * s, y - 2 * s, x - 5 * s, y + 8 * s};
        poly(p, 4, c, 1);
        line(x - 10 * s, y + 2 * s, x - 1 * s, y + 11 * s, c, 1, 2 * s);
        break;
    }
    case 1:
        oval(x, y, 9 * s, 9 * s, c, .9f, 0, 1.8f * s);
        diamond(x, y, 5 * s, c, 1);
        break;
    case 2:
        for (int j = -1; j <= 1; j++) {
            line(x + (j * 5 - 5) * s, y + 8 * s, x + (j * 5 + 4) * s, y - 7 * s, c, 1, 2 * s);
            diamond(x + (j * 5 + 4) * s, y - 7 * s, 2.2f * s, c, 1);
        }
        break;
    case 3:
        line(x - 9 * s, y + 9 * s, x + 8 * s, y - 8 * s, c, 1, 2 * s);
        line(x + 8 * s, y - 8 * s, x + 2 * s, y - 8 * s, c, 1, 2 * s);
        line(x + 8 * s, y - 8 * s, x + 8 * s, y - 2 * s, c, 1, 2 * s);
        break;
    case 4:
        for (int j = 0; j < 3; j++)
            line(x - 10 * s + j * 3 * s, y + (j - 1) * 5 * s, x + 5 * s + j * 2 * s, y + (j - 2) * 5 * s, c,
                 1, 2 * s);
        break;
    case 5:
        diamond(x, y, 10 * s, c, .7f);
        diamond(x, y, 5 * s, INK, 1);
        break;
    case 6: {
        float p[] = {x - 8 * s, y - 8 * s, x, y - 10 * s, x + 8 * s, y - 8 * s,
                     x + 7 * s, y + 3 * s, x, y + 11 * s, x - 7 * s, y + 3 * s};
        poly(p, 6, c, .9f);
        break;
    }
    case 7:
        oval(x, y, 9 * s, 9 * s, c, 1, 0, 2 * s);
        line(x, y - 6 * s, x, y + 5 * s, c, 1, 2 * s);
        line(x - 5 * s, y, x + 5 * s, y, c, 1, 2 * s);
        break;
    }
}
static void skillart(int role, int slot, float x, float y, float w, float h, float alpha) {
    if(role>=5){
        float sw=fminf(158,158*w/h),sh=fminf(158,158*h/w);
        art(ART_ROSTER_SKILLS,x,y,w,h,(role-5)*160+(160-sw)/2,slot*160+(160-sh)/2,sw,sh,alpha,0);
        return;
    }
    float sy = (float[]){0, 160, 310}[slot];
    float sh = slot == 0 ? 159 : slot == 1 ? 149 : 169;
    float sw = 156, ratio = w / h;
    if (sw / sh > ratio)
        sw = sh * ratio;
    else
        sh = sw / ratio;
    art(ART_SKILLS, x, y, w, h, 160 * role + (160 - sw) * .5f,
        sy + ((slot == 0   ? 159
               : slot == 1 ? 149
                           : 169) -
              sh) *
                 .5f,
        sw, sh, alpha, 0);
}
static void select_role(int role) {
    if (role != A.selected) {
        A.menu.fromRole = A.selected;
        A.selected = role;
        A.selectedAt = A.clock;
        audio_event(S_PICK0 + role);
    }
}
static void illustration(int role, float x, float y, float w, float height, float offset) {
    domain_draw(role, x, y, w, height, A.clock);
    float ph = role < 5 ? height*484/497 : w*664/400, pw = role < 5 ?
          ph * (float[]){634.f / 822, 634.f / 822, 638.f / 822, 759.f / 1024, 771.f / 1024}[role] : w;
    living_art(role < 5 ? role+1 : RIG_STORM+role-5, x + (w - pw) / 2 + offset,
               y + (role < 5 ? height-ph : 16), pw, ph, A.clock, 1);
}
static void showcase(int role) {
    const HeroDef *h = &heroes[role];
    float x = 869, y = 84, w = 370, height = 497;
    float age = A.clock - A.selectedAt, in = smooth(age/.26f);
    float slide = (1 - smooth(age/.34f)) * (role < A.menu.fromRole ? -1 : 1);
    uint32_t color = h->color;
    cursor_clip(x, y, w, height);
    int change = in < 1 && A.menu.fromRole != role;
    if (change) {
        illustration(A.menu.fromRole, x, y, w, height, -12 * in);
        opacity_begin(in);
    }
    illustration(role, x, y, w, height, 26*slide);
    if (change) opacity_end();
    if (age < .48f) {
        float k = smooth(age/.48f);
        glow(x+w*.5f, y+height*(1-k), w*.84f, 104, color, sinf(k*3.14159f)*.26f);
    }
    gradient(x, y + height - 113, w, 113, DEEP, 0, DEEP, .96f, 1);
    box(x + 19, y + height - 63, 24, 2, color, .95f);
    txt(h->name, x + 17, y + height - 57, 155, 48, 31, PAPER, F_SERIF, 0);
    txt(h->tag, x + 164, y + height - 48, w - 184, 33, 14, color, F_BOLD, 2);
    clip_end();
    frame(x + .5f, y + .5f, w - 1, height - 1, GOLD, .38f, 1);
    line(x, y + 24, x, y, GOLD, .90f, 2);
    line(x, y, x + 24, y, GOLD, .90f, 2);
    line(x + w - 24, y + height, x + w, y + height, GOLD, .87f, 2);
    line(x + w, y + height, x + w, y + height - 24, GOLD, .87f, 2);
}
static void draft(void) {
    cover(ART_TITLE, 0, 0, 1280, 720, .3f, .3f);
    box(0, 0, 1280, 720, DEEP, .77f);
    mast();
    txt(L"战前集结", 37, 71, 460, 60, 45, PAPER, F_SERIF, 0);
    const HeroDef *h = &heroes[A.selected];
    float age = A.clock - A.selectedAt;
    glow(1050, 554, 367, 186, h->color, .14f);
    glow(340, 501, 572, 156, h->color, .064f);
    gradient(245, 105, 405, 1, GOLD, .65f, GOLD, 0, 0);
    diamond(238, 105, 3.7f, GOLD, 1);
    showcase(A.selected);
    for (int i = 0; i < HERO_COUNT; i++) {
        Area r = card_area(i);
        float x = r.x, y = r.y, w = r.w, b = y + r.h;
        int selected = i == A.selected;
        float over = hover(x, y, w, r.h);
        float reveal = smooth((A.menu.screenAge - (i%5)*.027f - (i/5)*.04f)/.23f);
        float pulse = selected ? 1-smooth(age/.36f) : 0;
        float grow = (selected ? 2.6f : 0) + 4.6f * over + 5*pulse;
        uint32_t c = heroes[i].color;
        static const float focus[HERO_COUNT]={.35f,.39f,.30f,.23f,.38f,.08f,.08f,.08f,.08f,.08f};
        box(x, y+3, w, r.h, 0x010909, .66f);
        cursor_clip(x, y, w, r.h);
        portrait(i, x-grow, y-grow+10*(1-reveal), w+2*grow, r.h+2*grow,
                 focus[i], (selected ? 1 : .84f + .16f*over)*(.45f+.55f*reveal));
        gradient(x, b - 64, w, 64, DEEP, 0, DEEP, .98f, 1);
        gradient(x, b - 48, w, 48, c, 0, c, (selected ? .25f : .14f*over), 1);
        if (selected)
            gleam(x, y, w, r.h, age/.41f, .19f);
        clip_end();
        frame(x+.5f, y+.5f, w-1, r.h-1, 0x819590, .6f, 1);
        if (selected) {
            frame(x, y, w, r.h, GOLD, 1, 2.4f);
            frame(x+3, y+3, w-6, r.h-6, 0xffe9b4, .77f, 1);
            corners(x+3,y+3,w-6,r.h-6,15+10*pulse,0xffdf88,1);
            float tab[] = {x+4,y+4, x+66,y+4, x+55,y+26, x+4,y+26};
            poly(tab, 4, 0xf5d69b, 1);
            txt(L"已选择", x+5, y+4, 50, 21, 12, INK, F_BOLD, 1);
            diamond(x+w*.5f, b, 5, GOLD, 1);
            diamond(x+w*.5f, b, 2.3f, PAPER, 1);
        } else {
            if (over > 0) {
                frame(x, y, w, r.h, c, over, 1.8f);
                corners(x+1,y+1,w-2,r.h-2,16*over,PAPER,over);
            }
            gradient(x, y, w, 33, DEEP, .51f, DEEP, 0, 1);
            fmt(x + 7, y + 3, 35, 19, 12, PAPER, F_NUM, 0, L"%02d", i + 1);
        }
        txt(heroes[i].name, x + 9, b - 35 - over*2, w - 58, 31, 22, PAPER, F_SERIF, 0);
        txt(heroes[i].role, x + w - 50, b - 28 - over*2, 40, 23, 13, c, F_BOLD, 2);
    }
    const Area bio={39,471,801,30};
    const float bioSize=19;
    txt(h->bio,bio.x,bio.y,bio.w,bio.h,bioSize,PAPER,F_SERIF,0);
    /* Center between the visible Chinese text and the button edge, not
       between layout rectangles: the vertically centered bio has padding. */
    const float bioInkBottom=ceilf(bio.y+(bio.h+bioSize)*.5f);
    const float skillY=(bioInkBottom+difficulty_area(0).y-40)*.5f;
    for (int j = 0; j < 3; j++) {
        float x = 40 + j * 269;
        float over = hover(x,skillY-1,239,42);
        float entrance = 1 - smooth((age - j*.036f)/.24f);
        glow(x+20,skillY+20,51,35,h->color,.37f*over+.26f*entrance);
        skillart(A.selected, j, x, skillY, 40, 40, 1-.49f*entrance);
        frame(x, skillY, 40, 40, h->color, .75f, 1);
        corners(x,skillY,40,40,7,GOLD,.7f+over*.3f);
        if(j < 2) line(x+243,skillY+7,x+243,skillY+33,GOLD,.24f,1);
        wchar_t key[] = {L"QER"[j],0};
        txt(key, x+52, skillY, 19, 40, 18, GOLD, F_NUM, 0);
        label(h->skill[j], x+79+9*entrance, skillY, 158, 40, 16, PAPER, 1-.54f*entrance, F_BOLD, 0);
        line(x+79,skillY+34,x+79+103*over,skillY+34,h->color,over,1.3f);
        if (hit(x, skillY-1, 239, 42)){
            /* Share the difficulty row's unused right side, rather than
               squeezing the hover text between the spells and buttons. */
            float width=text_width(h->desc[j],13,F_UI);
            float size=13*fminf(1,410/fmaxf(width,1));
            txt(h->desc[j],429,563,418,33,size,GOLD,F_UI,0);
        }
    }
    txt(L"敌方强度", 40, 563, 100, 33, 15, MUTED, F_UI, 0);
    for (int i = 0; i < 3; i++) {
        Area r = difficulty_area(i);
        int active = A.difficulty == i;
        float k = hover(r.x,r.y,r.w,r.h);
        if (active) {
            gradient(r.x, r.y, r.w, r.h, 0xffe8ad,1,0xd3a969,1,1);
            diamond(r.x+12,r.y+16.5f,2.6f,0x825729,1);
            diamond(r.x+r.w-12,r.y+16.5f,2.6f,0x825729,1);
        } else {
            box(r.x, r.y, r.w, r.h, INK, 1);
            box(r.x, r.y, r.w, r.h, JADE, .17f*k);
        }
        frame(r.x+.5f, r.y+.5f, r.w-1, r.h-1, GOLD, .48f+.52f*k, 1);
        txt(diffs[i], r.x, r.y, r.w, r.h, 14, A.difficulty == i ? INK : PAPER, F_BOLD, 1);
    }
    rule(38, 605, 1201);
    button(62, 621, 133, 48, L"←  返回", 0);
    txt(L"1–9 / 0  选英雄     ·     Enter  出战", 222, 625, 506, 43, 14, MUTED, F_UI, 0);
    button(747, 621, 204, 48, L"练习   V", 0);
    button(977, 615, 243, 59, L"进入峡谷     →", 1);
}
static V world(V p) {
    return vec((p.x - A.cam.x) * A.zoom + 640, (p.y - A.cam.y) * A.zoom + 360);
}
static V mouseworld(void) {
    return vec((A.mx - 640) / A.zoom + A.cam.x, (A.my - 360) / A.zoom + A.cam.y);
}
static void camera(V target, float dt) {
    float hw = 640 / A.zoom, hh = 360 / A.zoom;
    target.x = clampf(target.x, hw, WW - hw);
    target.y = clampf(target.y, hh, WH - hh);
    A.cam = add(A.cam, mul(sub(target, A.cam), dt < 0 ? 1 : 1 - expf(-dt * 8)));
}
static float unitSize(const Unit *u) {
    return (float[]){88, 47, 48, 57, 115, 151, 88}[u->kind];
}
static int unitArt(const Unit *u) {
    return u->kind == HERO ? u->role : (int[]){0, 7, 8, 9, 5, 6, 10}[u->kind];
}
static int target_under(void) {
    int best = -1;
    float score = 1e8f;
    for (int i = 0; i < MAXU; i++) {
        Unit *u = &G.u[i];
        if (!alive(u) || u->team == 0 || (!visible(&G, 0, u->pos) && u->kind != TOWER && u->kind != CORE))
            continue;
        V p = world(u->pos);
        float s = unitSize(u) * A.zoom;
        float dx = A.mx - p.x, dy = A.my - (p.y - s * .43f);
        if (fabsf(dx) > s * .45f || fabsf(dy) > s * .55f)
            continue;
        float d = dx * dx + dy * dy + (u->kind == HERO ? 0 : 240);
        if (d < score) {
            best = i;
            score = d;
        }
    }
    return best;
}
static V coin_target(const Fx*f,V pos,float z) {
    Unit*u=&G.u[f->team];
    V end=alive(u)&&visible(&G,0,u->pos)&&dist(f->a,u->pos)<560?world(u->pos):pos;
    end.y-=28*z;return end;
}
static void world_fx(int layer) {
    float z = A.zoom;
    for (int i = 0; i < MAXFX; i++) {
        Fx *f = &G.fx[i];
        if (f->live && (f->kind == FX_ARRIVAL || f->kind == FX_COINS || f->kind == FX_EARTH)) {
            V point;
            if (!game_fx_position(&G, f, &point) || !visible(&G, 0, point))
                continue;
            V at = world(point);
            if (at.x < -360 || at.x > 1640 || at.y < -200 || at.y > 1030)
                continue;
            float t = 1 - f->life / f->total;
            if (f->kind == FX_ARRIVAL)
                paint_gate(at, z, t, f->size, layer, 0);
            if (f->kind == FX_EARTH && layer == 1)
                paint_stone_hit(at, z, t);
            if (f->kind == FX_COINS && layer == 1) {
                paint_coins(f, at, coin_target(f, at, z), z);
            }
            continue;
        }
        if (f->live && (f->kind == FX_ULT_CAST || f->kind == FX_ULT_IMPACT)) {
            int seeStart = visible(&G, 0, f->a),
                tankTell = f->n == 3 && f->kind == FX_ULT_CAST && visible(&G, 0, f->b);
            if (seeStart || tankTell) {
                V end = f->b;
                if (((f->n == 4 && f->kind == FX_ULT_IMPACT) || (f->n == 9 && f->kind == FX_ULT_CAST)) &&
                    !visible(&G, 0, end)) {
                    /* Never trace a dash or an ink stroke to a hidden caster. */
                    end = f->a;
                    for (int step = 1; step <= 12; step++) {
                        V probe = add(f->a, mul(sub(f->b, f->a), step / 12.f));
                        if (!visible(&G, 0, probe))
                            break;
                        end = probe;
                    }
                }
                V a = world(f->a), b = world(end);
                if (a.x > -500 && a.x < 1780 && a.y > -330 && a.y < 1110)
                    paint_ultimate(f, a, b, z, layer);
            }
            continue;
        }
        if (!f->live || f->kind==FX_NUMBER || !visible(&G, 0, f->a) || (layer == 0) != (f->kind == FX_ZONE || f->kind == FX_HEAL))
            continue;
        V a = world(f->a), b = world(f->b);
        float k = clampf(1 - f->life / f->total, 0, 1), alpha = 1 - k, s = f->size * z;
        uint32_t c = f->color;
        if (a.x < -300 || a.y < -300 || a.x > 1580 || a.y > 1020)
            continue;
        if (f->kind == FX_ZONE) {
            if (f->n == 1) {
                for (int j = 0; j < 15; j++) {
                    float q = fmodf(k * 1.5f + j * .137f, 1);
                    float xx = a.x + cosf(j * 2.4f) * s * .78f + (1 - q) * 50 * z,
                          yy = a.y + sinf(j * 2.4f) * s * .65f - (1 - q) * 95 * z;
                    line(xx + 7 * z, yy - 15 * z, xx, yy, c, .5f + .4f * q, 2 * z);
                }
            } else if (f->n == 2) {
                float xx = a.x + (1 - k) * 100 * z, yy = a.y - (1 - k) * 205 * z;
                line(xx + 26 * z, yy - 48 * z, xx, yy, c, .75f, 9 * z);
                diamond(xx, yy, (10 + 6 * k) * z, PAPER, .94f);
                oval(a.x, a.y, s * .3f * k, s * .2f * k, c, .23f, 1, 0);
            } else if (f->n == 3) {
                for (int j = 0; j < 5; j++) {
                    float t = j * 1.256637f + k, tt = t + 2.513274f;
                    line(a.x + cosf(t) * s * .8f, a.y + sinf(t) * s * .68f, a.x + cosf(tt) * s * .8f,
                         a.y + sinf(tt) * s * .68f, c, .55f, 1.7f * z);
                }
            }
            oval(a.x, a.y, s, s * .88f, c, .11f + .15f * k, 1, 0);
            oval(a.x, a.y, s, s * .88f, c, .8f, 0, 2);
            oval(a.x, a.y, s * (1 - k), s * .88f * (1 - k), c, .9f, 0, 2);
            for (int j = 0; j < 4; j++) {
                float a1 = j * 1.570796f;
                diamond(a.x + cosf(a1) * s, a.y + sinf(a1) * s * .88f, 4, c, .9f);
            }
        } else if (f->kind == FX_LINE) {
            line(a.x, a.y - 16 * z, b.x, b.y - 16 * z, c, alpha * .35f, s);
            line(a.x, a.y - 16 * z, b.x, b.y - 16 * z, PAPER, alpha, 2.3f * z);
        } else if (f->kind == FX_SLASH) {
            V dir = norm(sub(b, a));
            float angle = atan2f(dir.y, dir.x);
            V last = {0};
            for (int j = 0; j <= 8; j++) {
                float th = angle - .97f + j * .245f + k * .24f;
                V p = vec(a.x + cosf(th) * s, a.y - 14 * z + sinf(th) * s * .82f);
                if (j)
                    line(last.x, last.y, p.x, p.y, c, alpha, (j < 5 ? j + 1 : 10 - j) * z);
                last = p;
            }
        } else {
            float rr = s * (.12f + .88f * k);
            oval(a.x, a.y - 5, rr, rr * .7f, c, alpha, .0f, 3 * z);
            if (f->kind == FX_BURST) {
                for (int j = 0; j < 8; j++) {
                    float t = j * .785398f;
                    line(a.x + cosf(t) * rr * .52f, a.y - 10 + sinf(t) * rr * .65f, a.x + cosf(t) * rr,
                         a.y - 10 + sinf(t) * rr * .96f, c, alpha, 2 * z);
                }
            }
        }
    }
}
/* The world, including all five arrival columns, is already at full opacity.
   Use a separate presentation clock so neither input nor announcer timing waits. */
#define HUD_REVEAL_DELAY .12f
#define HUD_REVEAL_SPAN 1.0f
static float hud_alpha(void){
    if(A.screen!=MATCH)return 1;
    float t=clampf((A.hudBirthAge-HUD_REVEAL_DELAY)/HUD_REVEAL_SPAN,0,1);
    return t*t*(3-2*t);
}
static void battlefield(void) {
    float z = A.zoom;
    V org = world(vec(0, 0));
    if(A.screen==TRAINING)art(ART_DOJO,0,0,1280,720,0,0,1536,1024,1,0);
    else art(ART_MAP, org.x, org.y, WW * z, WH * z, 0, 0, 1464, 1074, 1, 0);
    box(0, 0, 1280, 720, 0x10282a, .10f);
    int ending = A.screen == FINALE || A.screen == REPORT;
    int cinematic = ending || A.screen == OPENING;
    if (ending) {
        int losing = 1 - G.winner;
        present_core_floor(world(G.u[16+7*losing].pos),z,losing,A.sceneTime);
    }
    if (!cinematic && !G.training) shroud(org.x, org.y, WW * z, WH * z, G.sight[0], GW, GH, G.sightFrame,1);
    if(A.screen==OPENING && A.sceneTime>2)
        shroud(org.x,org.y,WW*z,WH*z,G.sight[0],GW,GH,G.sightFrame,clampf((A.sceneTime-2)/.95f,0,1));
    int order[MAXU], n = 0;
    for (int i = 0; i < MAXU; i++) {
        Unit *u = &G.u[i];
        if (!u->used || (!cinematic && u->team != 0 && u->kind != CORE && u->kind != TOWER && !visible(&G, 0, u->pos)))
            continue;
        V p = world(u->pos);
        if (p.x < -150 || p.y < -50 || p.x > 1430 || p.y > 940)
            continue;
        if (!alive(u)) {
            if (u->kind == TOWER) {
                oval(p.x, p.y, 29 * z, 16 * z, 0x302d29, .72f, 1, 0);
                for (int k = 0; k < 5; k++)
                    diamond(p.x + cosf(k * 3.f) * 17 * z, p.y + sinf(k * 3.f) * 10 * z, 7 * z, 0x7f8070,
                            .98f);
            }
            continue;
        }
        if (u->kind == TOWER || u->kind == CORE) {
            int danger = alive(&P) && u->team == 1 && dist(P.pos, u->pos) < u->reach + 125;
            if (!cinematic && (danger || A.hoverUnit == i)) {
                uint32_t c = teamColor[u->team];
                int lockPlayer = u->target == 0 && u->targetSerial == P.serial;
                oval(p.x, p.y, u->reach * z, u->reach * z, c, .042f, 1, 0);
                oval(p.x, p.y, u->reach * z, u->reach * z, c, lockPlayer ? .93f : .48f, 0,
                     lockPlayer ? 2.8f : 1.3f);
                if (lockPlayer)
                    line(p.x, p.y - 46 * z, world(P.pos).x, world(P.pos).y - 20 * z, RED, .72f, 1.6f);
            }
        }
        int j = n;
        while (j > 0 && G.u[order[j - 1]].pos.y > u->pos.y) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
        n++;
    }
    if(!cinematic)world_fx(0);
    for(int j=0;j<n;j++) {
        Unit *u=&G.u[order[j]];
        if(!cinematic && u->kind==GOLEM && u->swingTarget>=0 && u->anim>0 && u->stun<=0)
            paint_stone_tell(u,world(u->pos),world(u->stoneAim),z);
    }
    for (int j = 0; j < n; j++) {
        int id = order[j];
        Unit *u = &G.u[id];
        V p = world(u->pos);
        float sz = unitSize(u) * z;
        uint32_t c = teamColor[u->team];
        int hero = u->kind == HERO, building = u->kind == CORE || u->kind == TOWER;
        oval(p.x, p.y, sz * .30f, sz * .11f, 0x14211c, .52f, 1, 0);
        if (!ending) {
            if (hero || building || A.hoverUnit == id || u->kind == GOLEM)
                oval(p.x, p.y, sz * .40f, sz * .157f, id == 0 ? GOLD : c, hero ? .98f : .76f, 0, id == 0 ? 3 : 2);
            else
                oval(p.x, p.y, sz * .31f, sz * .12f, c, .84f, 0, 1.7f);
        }
        if (id == 0 && !cinematic) {
            float q[] = {p.x - 4, p.y + sz * .23f, p.x, p.y + sz * .29f, p.x + 4, p.y + sz * .23f};
            poly(q, 3, GOLD, 1);
        }
        if (u->recall>0) paint_gate(p,z,1-u->recall/4,1,0,1);
        float opacity = 1;
        if (building && alive(&P) && P.pos.y <= u->pos.y && u->pos.y - P.pos.y < unitSize(u) * .8f &&
            fabsf(P.pos.x - u->pos.x) < unitSize(u) * .43f)
            opacity = .47f;
        if (building)
            sprite(u->team == 1 ? (u->kind == CORE ? 11 : 12 + unitArt(u)) : unitArt(u), p.x, p.y, sz,
                   opacity, 0);
        else
            motion_actor(u, p, sz, opacity);
        if (u->recall>0) paint_gate(p,z,1-u->recall/4,1,1,1);
        if (u->shield > 4 || u->grace > 0) {
            oval(p.x, p.y - sz * .42f, sz * .43f, sz * .49f, u->grace > 0 ? PAPER : GOLD, .58f, 0, 2);
        }

    }
    if (cinematic) return; /* End camera has no frozen missiles, HUD or tactical readouts. */
    for (int i = 0; i < MAXP; i++) {
        Shot *s = &G.shot[i];
        if (!s->live || s->kind == 3 || !visible(&G, 0, s->p))
            continue;
        V p = world(s->p);
        if (s->style == SHOT_FIREBLADE) {
            paint_flame_wave(s, p, z);
            continue;
        }
        float lift = 22;
        if (s->kind == 0) {
            const Unit *source = &G.u[s->owner], *end = &G.u[s->target];
            float travel = clampf(dist(s->start, s->p) / fmaxf(1, dist(s->start, end->pos)), 0, 1);
            float from = unitSize(source) * (source->kind == TOWER ? .76f : .49f);
            lift = from + (unitSize(end) * .35f - from) * travel;
        }
        p.y -= lift * z;
        if(s->kind!=0 && G.u[s->owner].kind==HERO && G.u[s->owner].role>=5){
            paint_roster_shot(G.u[s->owner].role,s,p,z);
            continue;
        }
        V v = norm(s->v);
        float sz = (s->kind == 0 ? s->radius : s->radius > 40 ? 16 : 8) * z;
        line(p.x - v.x * sz * 4, p.y - v.y * sz * 4, p.x, p.y, s->color, .57f, sz * 1.23f);
        oval(p.x, p.y, sz, sz, s->color, .93f, 1, 0);
        oval(p.x, p.y, sz * .42f, sz * .42f, PAPER, 1, 1, 0);
    }
    world_fx(1);
    /* Only the world is dimmed. Floating readouts, team pings, health bars
       and the screen HUD/minimap are painted AFTER the observer veil. */
    if (A.deathShade > 0)
        box(0, 0, 1280, 720, 0x0a1322, A.deathShade);
    float labelsAlpha=hud_alpha();
    if(labelsAlpha<=0)return;
    if(labelsAlpha<1)opacity_begin(labelsAlpha);
    if (G.rallyTime > 0) {
        V p = world(G.rally);
        float k = fmodf(G.time, 1);
        oval(p.x, p.y, (22 + 25 * k) * z, (12 + 14 * k) * z, GOLD, 1 - k, 0, 3);
        line(p.x, p.y, p.x, p.y - 53 * z, GOLD, .96f, 2);
        float flag[] = {p.x, p.y - 53 * z, p.x + 28 * z, p.y - 46 * z, p.x, p.y - 37 * z};
        poly(flag, 3, GOLD, 1);
    }
    if (G.markTime > 0) {
        V p = world(G.mark);
        float k = 1 - G.markTime / .8f;
        oval(p.x, p.y, (12 + 14 * k) * z, (7 + 7 * k) * z, GOLD, 1 - k * .7f, 0, 2);
        line(p.x - 6, p.y, p.x, p.y + 4, GOLD, 1, 2);
        line(p.x, p.y + 4, p.x + 7, p.y - 3, GOLD, 1, 2);
    }
    for (int j = 0; j < n; j++) {
        int id = order[j];
        Unit *u = &G.u[id];
        V p = world(u->pos);
        float sz = unitSize(u) * z;
        int hero = u->kind == HERO, building = u->kind == TOWER || u->kind == CORE;
        uint32_t c = teamColor[u->team];
        if (A.hoverUnit == id) {
            float q[] = {p.x - 6, p.y - sz - 23, p.x + 6, p.y - sz - 23, p.x, p.y - sz - 16};
            poly(q, 3, RED, 1);
        }
        if (u->stun > 0)
            txt(L"✦", p.x - 20, p.y - sz - 27, 40, 20, 17, GOLD, F_BOLD, 1);
        float bw = (hero               ? 54
                    : building         ? 76
                    : u->kind == GOLEM ? 45
                                       : 26) *
                   z,
              bh = (hero || building ? 5 : 3) * z, by = p.y - sz * .96f - 4;
        box(p.x - bw * .5f - 1, by - 1, bw + 2, bh + 2, DEEP, .97f);
        box(p.x - bw * .5f, by, bw * clampf(u->hp / u->maxhp, 0, 1), bh, id == 0 ? 0xb8ef86 : c, 1);
        if (hero) {
            if (id == 0 || A.hoverUnit == id || G.training) {
                txt(id == 0 ? L"你" : G.training ? L"陪练靶" : heroes[u->role].name, p.x - 49, by - 20, 98, 18, 12, PAPER, F_BOLD, 1);
            }
            box(p.x - bw * .5f - 14, by - 6, 14, 15, DEEP, .95f);
            fmt(p.x - bw * .5f - 14, by - 6, 14, 15, 10, id == 0 ? GOLD : c, F_NUM, 1, L"%d", u->level);
        }
        if (building && protected_building(&G, id)) {
            glyph(6, p.x - bw * .5f - 9, by + 2, 12, GOLD);
        }
    }
    for (int i = 0; i < MAXFX; i++) {
        Fx *f = &G.fx[i];
        if (!f->live || (f->kind != FX_NUMBER && (f->kind != FX_COINS || f->team != 0)) ||
            !visible(&G, 0, f->a))
            continue;
        V a = world(f->a);
        if (a.x < -120 || a.y < -100 || a.x > 1400 || a.y > 900)
            continue;
        if (f->kind == FX_COINS)
            paint_coin_amount(f, a, coin_target(f, a, z), z);
        else {
            float k = clampf(1 - f->life / f->total, 0, 1);
            float alpha = 1 - smooth((k-.62f)/.38f);
            float x = a.x + f->b.x, y = a.y - 30 - damage_rise(k) + f->b.y;
            float size = f->size + roundf(3 * (1 - smooth(k/.21f)));
            wchar_t number[16];
            swprintf(number,16,L"%d",f->n);
            label(number,x-50,y+2,102,30,size,0x111a1b,alpha,F_BOLD,1);
            label(number,x-51,y,102,30,size,f->color,alpha,F_BOLD,1);
        }
    }
    if(labelsAlpha<1)opacity_end();
}
enum { MAPX = 25, MAPY = 25, MAPW = 174, MAPH = 128 };
static void minimap(void) {
    float x = MAPX, y = MAPY, w = MAPW, h = MAPH;
    box(x - 5, y - 5, w + 10, h + 10, DEEP, .96f);
    cover(ART_MAP, x, y, w, h, .5f, 1);
    box(x, y, w, h, DEEP, .16f);
    shroud(x, y, w, h, G.sight[0], GW, GH, G.sightFrame,1);
    frame(x - 1, y - 1, w + 2, h + 2, GOLD, .65f, 1);
    corners(x-2,y-2,w+4,h+4,14,GOLD,.99f);
    for (int phase = 0; phase < 2; phase++)
        for (int i = phase ? 0 : 10; i < (phase ? 10 : MAXU); i++) {
            Unit *u = &G.u[i];
            if (!alive(u) || (u->team != 0 && u->kind != CORE && u->kind != TOWER && !visible(&G, 0, u->pos)))
                continue;
            float xx = x + u->pos.x / WW * w, yy = y + u->pos.y / WH * h;
            uint32_t c = teamColor[u->team];
            if (i < 10) {
                if (!i) {
                    float k=fmodf(G.time*.81f,1);
                    oval(xx,yy,5+6*k,5+6*k,GOLD,.8f*(1-k),0,1.4f);
                }
                oval(xx, yy, i == 0 ? 4.4f : 3.2f, i == 0 ? 4.4f : 3.2f, DEEP, 1, 1, 0);
                oval(xx, yy, i == 0 ? 3.5f : 2.6f, i == 0 ? 3.5f : 2.6f, i == 0 ? PAPER : c, 1, 1, 0);
            } else if (u->kind == TOWER || u->kind == CORE)
                diamond(xx, yy, u->kind == CORE ? 4 : 2.8f, c, 1);
            else
                box(xx - 1, yy - 1, 2, 2, c, .9f);
        }
    if (G.rallyTime > 0) {
        float xx = x + G.rally.x / WW * w, yy = y + G.rally.y / WH * h;
        diamond(xx, yy, 4, GOLD, 1);
        oval(xx, yy, 5 + fmodf(G.time, 1) * 5, 5 + fmodf(G.time, 1) * 5, GOLD, .78f, 0, 1);
    }
    frame(x + (A.cam.x - 640 / A.zoom) / WW * w, y + (A.cam.y - 360 / A.zoom) / WH * h,
          1280 / A.zoom / WW * w, 720 / A.zoom / WH * h, PAPER, .82f, 1);
    box(x - 5, 158, w + 10, 22, DEEP, .91f);
    txt(L"岚境峡谷   /   战术地图", x, 158, w, 21, 11, MUTED, F_UI, 1);
}
static void panel(float x, float y, float w, float h) {
    box(x, y+2, w, h, 0x040e14, .42f);
    box(x, y, w, h, DEEP, .94f);
    frame(x + .5f, y + .5f, w - 1, h - 1, GOLD, .46f, 1);
    if (w > 130) {
        gradient(x+1,y+1,w-2,h*.52f,0x2f5153,.33f,0x102527,0,1);
        corners(x+1,y+1,w-2,h-2,9,GOLD,.69f);
    }
}
/* Measured width + fixed side bearings, rather than a one-size-fits-all panel. */
static float pill(float y, const wchar_t *s, int size, int face, uint32_t c, float pad, float height) {
    float w = clampf(text_width(s, (float)size, face) + 2 * pad, 2 * pad + 4, 850), x = 640 - w * .5f;
    panel(x, y, w, height);
    txt(s, x + pad - 2, y, w - 2 * pad + 4, height, (float)size, c, face, 1);
    return w;
}
static void card_portrait(int kind, int role, int team, float slash, float x, float y, float s) {
    uint32_t c = teamColor[team];
    box(x - 3, y - 3, s + 6, s + 6, 0x0b161e, .99f);
    frame(x - 2, y - 2, s + 4, s + 4, c, .94f, 1.8f);
    if (kind == HERO)
        portrait(role, x, y, s, s, .20f, 1);
    else {
        box(x, y, s, s, 0x27332f, 1);
        int artId = kind == CORE     ? (team == 1 ? 11 : 6)
                    : kind == TOWER  ? (team == 1 ? 17 : 5)
                    : kind == GOLEM  ? 10
                    : kind == SIEGE  ? 9
                    : kind == RANGED ? 8
                                     : 7;
        sprite(artId, x + s * .5f, y + s, s, .97f, 0);
    }
    if (slash > 0) {
        box(x, y, s, s, 0x241820, .35f);
        /* A pressure-loaded diagonal brush: blunt dark heel, full belly,
           split dry-brush tip. Reveal left to right beyond BOTH frame edges. */
        cursor_clip(x-11,y-12,(s+24)*slash,s+26);
        float edge[]={x-10,y-10, x+2,y-6, x+s*.44f,y+s*.27f, x+s+12,y+s+12,
                      x+s-1,y+s+7, x+s*.31f,y+s*.50f, x-6,y+1};
        float ink[]={x-9,y-10, x-1,y-7, x+s*.42f,y+s*.28f, x+s*.77f,y+s*.68f,
                     x+s+12,y+s+10, x+s-1,y+s+4, x+s+5,y+s+10,
                     x+s*.38f,y+s*.50f, x-5,y};
        poly(edge,7,0x581723,.99f);
        poly(ink,9,0xe83340,1);
        /* Broken, slightly curved hairs rather than a straight specular
           highlight: the wet belly separates into three dry tips. */
        float ferrule[]={x-10,y-7,x-9,y-11,x-7,y-8,x-7,y-12,x-3,y-7,
                         x-4,y-11,x+6,y-3,x+11,y+6,x+4,y+7,x-6,y+1};
        poly(ferrule,10,0xd42b38,1);
        float bristle[]={x-6,y-8,x+4,y-2,x+s*.48f,y+s*.34f,x+s*.32f,y+s*.28f};
        poly(bristle,4,0xf85446,.95f);
        float dry[]={x+s*.52f,y+s*.59f,x+s*.72f,y+s*.74f,x+s+6,y+s+13,
                     x+s*.84f,y+s*.92f};
        poly(dry,4,0xcb2633,.96f);
        line(x+s*.76f,y+s*.66f,x+s+12,y+s+7,0xf04b49,.92f,.95f);
        line(x+s*.22f,y+s*.30f,x+s*.41f,y+s*.46f,0xa12b30,.83f,.7f);
        clip_end();
    }
}
static void battle_dispatch(void) {
    if (G.cardCount) {
        const KillCard *k = &G.cards[0];
        float age = G.time - G.cardStart, enter = 1 - clampf(age / .17f, 0, 1);
        float y = 81 - enter * enter * 10;
        uint32_t rim = k->first ? 0xffd48a : k->victimTeam ? 0x7edbd7 : 0xef988c;
        float pulse = 1-smooth(age/.47f);
        glow(640,y+27,241,44,rim,.5f*pulse);
        for (int side=-1;side<=1;side+=2) {
            float x = 640 + side*(116+93*(1-pulse));
            glow(x,y+28,69,6,rim,pulse);
            diamond(x,y+28,4,rim,pulse);
        }
        float shape[] = {462, y + 27, 485, y + 11, 554, y + 7,  570, y,      710, y,
                         726, y + 7,  795, y + 11, 818, y + 27, 796, y + 47, 717, y + 51,
                         703, y + 58, 577, y + 58, 563, y + 51, 484, y + 47};
        poly(shape, 14, 0x10212b, .96f);
        gradient(551, y + 2, 178, 43, k->victimTeam ? 0x286069 : 0x674246, .76f, 0x19252e, .08f, 1);
        line(469, y + 26, 501, y + 10, rim, .65f, 1.3f);
        line(779, y + 10, 811, y + 26, rim, .65f, 1.3f);
        line(560, y + 4, 720, y + 4, rim, .67f, 1);
        line(576, y + 55, 704, y + 55, rim, .53f, 1);
        diamond(494, y + 30, 4, rim, .85f);
        diamond(786, y + 30, 4, rim, .85f);
        card_portrait(k->sourceKind, k->sourceRole, k->sourceTeam, 0, 509 - 15 * enter * enter, y + 5, 46);
        card_portrait(HERO, k->victimRole, k->victimTeam, clampf((age - .05f) / .14f, 0, 1),
                      725 + 15 * enter * enter, y + 5, 46);
        const wchar_t *headline = k->first ? L"第一滴血" : L"击  败";
        if (k->voice >= VO_DOUBLE && k->voice <= VO_ENEMY_PENTA)
            headline = ((const wchar_t *[]){L"二连击破", L"三连决胜", L"四连超凡", L"五连绝世"})[(k->voice-VO_DOUBLE)%4];
        if (k->voice >= VO_SPREE && k->voice <= VO_ENEMY_LEGENDARY)
            headline = ((const wchar_t *[]){L"锋芒毕露", L"无坚不摧", L"无人可挡", L"横扫千军", L"天下无双"})[(k->voice-VO_SPREE)%5];
        if (k->voice == VO_SHUTDOWN) headline = L"终  结";
        if (k->voice == VO_EXECUTED) headline = L"被 击 败";
        /* Portraits already identify both heroes: one centered result, no captions. */
        txt(headline, 554, y + 3, 172, 52, 23, PAPER, F_SERIF, 1);
    }
    /* Signals use their own centered lane so a rally never replaces a kill. */
    int shown = 0;
    for (int i = 0; i < 4 && shown < 2; i++) {
        Feed *f = &G.feed[i];
        if (!f->msg[0] || G.time - f->time >= 3.5f)
            continue;
        float age = G.time - f->time;
        float appear = smooth(age/.16f)*smooth((3.5f-age)/.24f);
        float y = (G.cardCount ? 146 : 82) + shown * 35 + 9*(1-appear);
        float w = clampf(text_width(f->msg, 15, F_BOLD) + 70, 144, 630), x = 640 - w / 2;
        float plate[] = {x,     y + 15, x + 13,     y,      x + w - 13, y,
                         x + w, y + 15, x + w - 13, y + 30, x + 13,     y + 30};
        poly(plate, 6, DEEP, .92f*appear);
        line(x + 14, y + 1, x + w - 14, y + 1, f->color, .53f*appear, 1);
        diamond(x + 19, y + 15, 3.5f, f->color, .95f*appear);
        diamond(x + w - 19, y + 15, 3.5f, f->color, .95f*appear);
        label(f->msg, x + 28, y, w - 56, 30, 15, f->color, appear, F_BOLD, 1);
        shown++;
    }
}
static void score_strip(void) {
    float shape[] = {456,14, 824,14, 797,55, 714,58, 701,69, 579,69, 566,58, 483,55};
    poly(shape,8,DEEP,.94f);
    for (int k = 0; k < 2; k++) {
        float s = k ? 1 : -1, x = 640+s*115, pulse = A.hud.scorePulse[k];
        uint32_t c = k ? RED : JADE;
        float wing[] = {640+s*179,17, 640+s*70,17, 640+s*76,54, 640+s*155,51};
        poly(wing,4,k ? 0x762e30 : 0x0a6363,.5f);
        glow(x,35,53,24,c,.14f+.24f*pulse);
        line(640+s*184,14,640+s*157,55,c,.81f,1.6f);
        line(640+s*157,55,640+s*74,58,c,.68f,1);
        line(640+s*74,58,640+s*61,69,GOLD,.71f,1);
        diamond(640+s*71,37,3,c,.91f);
        fmt(x-39,16,78,39,28+roundf(pulse*4),c,F_NUM,1,L"%02d",G.kills[k]);
    }
    line(456,14,824,14,GOLD,.74f,1);
    line(579,69,701,69,GOLD,.68f,1);
    fmt(570, 17, 140, 28, 23, PAPER, F_NUM, 1, L"%02d:%02d", (int)G.time / 60, (int)G.time % 60);
    txt(L"峡 谷 对 决", 570, 44, 140, 19, 10, GOLD, F_UI, 1);
}

/* Sweep the remaining fraction clockwise from twelve. The dark sector is
   clipped to the icon so it never covers its key, title or neighboring slot. */
static void cooldown(Area r, float remaining, float span) {
    float frac = clampf(remaining/span,0,1), cx = r.x+r.w*.5f, cy = r.y+r.h*.5f;
    float fan[70] = {cx,cy};
    for (int i = 0; i <= 32; i++) {
        float a = 6.2831853f*(i/32.f-1)*frac;
        fan[2+i*2] = cx+sinf(a)*68;
        fan[3+i*2] = cy-cosf(a)*68;
    }
    cursor_clip(r.x,r.y,r.w,r.h);
    box(r.x,r.y,r.w,r.h,DEEP,.14f);
    poly(fan,34,0x020a12,.71f);
    line(cx,cy,fan[2],fan[3],0xfff1d4,.68f,1.3f);
    glow(cx,cy,34,19,DEEP,.84f);
    fmt(r.x,cy-18,r.w,38,24,PAPER,F_NUM,1,L"%.1f",remaining);
    clip_end();
    box(r.x,r.y+r.h-2,r.w*(1-frac),2,GOLD,1);
}
static void skill_tile(int i, Area r) {
    const HeroDef *h = &heroes[P.role];
    int recall = i == 3, aimed = A.pending == i;
    float cd = recall ? P.recall : P.cd[i];
    float cast = recall ? 0 : A.hud.castPulse[i], ready = recall ? 0 : A.hud.readyPulse[i];
    float hot = A.overlay == NONE ? hover(r.x,r.y,r.w,r.h) : 0;
    float lift = 3*hot + 3*aimed - 2*cast;
    float x = r.x, y = r.y-lift, w = r.w, height = r.h, cx = x+w*.5f;
    float shine = i==2 && cd<=0 && alive(&P) ? .57f+.29f*sinf(G.time*3) : 0;
    uint32_t c = recall ? JADE : i==2 ? GOLD : h->color;
    Area icon = {x+3,y+3,w-6,height-26};
    glow(cx,y+height*.4f,w*.78f,height*.84f,c, .36f*hot + .42f*shine + .65f*ready + .45f*cast);
    panel(x,y,w,height);
    if (recall) {
        glow(cx, y+32, 38, 29, JADE, .29f);
        oval(cx, y+32, 21, 21, JADE, .57f, 0, 1);
        glyph(7, cx, y+32, 36, JADE);
    } else {
        skillart(P.role, i, icon.x,icon.y,icon.w,icon.h,1);
    }
    if (cd > .04f)
        cooldown(icon,cd,recall ? 4 : h->cd[i]);
    if (ready > 0 || cast > 0) {
        box(icon.x,icon.y,icon.w,icon.h,0xfff4da,.43f*fmaxf(ready,cast));
        gleam(icon.x,icon.y,icon.w,icon.h,1-ready,.5f);
        float e = 3*(1-cast);
        frame(x-e,y-e,w+e*2,height+e*2,c,cast,1.8f);
    }
    float key[] = {x+2,y+2, x+24,y+2, x+24,y+18, x+13,y+23, x+2,y+18};
    poly(key,5,DEEP,.95f);
    wchar_t code[] = {L"QERB"[i],0};
    txt(code,x+2,y+1,22,20,14,cd > .04f ? MUTED : GOLD,F_NUM,1);
    txt(recall ? L"回城" : h->skill[i], x, y+height-24, w, 23, 14, aimed ? GOLD : PAPER, F_BOLD, 1);
    float emphasis = aimed ? 1 : fmaxf(hot,fmaxf(shine,ready));
    frame(x+.5f,y+.5f,w-1,height-1,aimed ? PAPER : c,.46f+.54f*emphasis,1+emphasis);
    corners(x+1,y+1,w-2,height-2,7+6*emphasis,c,.74f+emphasis*.25f);
    if (shine > 0 || aimed) {
        diamond(cx,y,5,INK,1);
        diamond(cx,y,3.5f,aimed ? PAPER : GOLD,1);
        glow(cx,y,18,6,0xfff4be,shine);
    }
}
static void hud(void) {
    Unit *u = &P;
    const HeroDef *h = &heroes[u->role];
    minimap();
    score_strip();
    panel(1032, 21, 152, 39);
    float money = A.hud.goldPulse;
    glow(1051,40,28+52*money,19,GOLD,.24f+.46f*money);
    box(1033,22,150,37,GOLD,.16f*hover(1032,21,152,39));
    diamond(1051, 40, 6+3*money, GOLD, 1);
    diamond(1051, 40, 2, 0x724625, 1);
    fmt(1065, 22, 106, 36, 16, GOLD, F_BOLD, 0, L"%d   商店 P", u->gold);
    panel(1193, 21, 59, 39);
    box(1194,22,57,37,JADE,.17f*hover(1193,21,59,39));
    box(1216,33,4,15,PAPER,.96f);
    box(1225,33,4,15,PAPER,.96f);
    battle_dispatch();
    /* Personal status and persistent controls. */
    gradient(0, 572, 1280, 148, DEEP, 0, DEEP, .84f, 1);
    panel(24, 616, 304, 81);
    portrait(u->role, 30, 622, 65, 69, .23f, 1);
    frame(30, 622, 65, 69, h->color, .83f, 1);
    fmt(106, 620, 204, 26, 17, PAPER, F_BOLD, 0, L"%ls   Lv.%d", h->name, u->level);
    box(106, 652, 199, 8, 0x334443, 1);
    float hp = clampf(u->hp / u->maxhp, 0, 1);
    box(106, 652, 199 * A.hud.trailHp, 8, 0xffbb65, .94f);
    box(106, 652, 199 * hp, 8, hp <= .24f ? RED : JADE, 1);
    box(106, 652, 199 * hp, 2, 0xd3ffdc, .62f);
    for (int i=1; i<10; i++)
        box(106+19.9f*i,652,1,8,DEEP,.49f);
    if (u->shield > 0)
        box(106,647,199*clampf(u->shield/u->maxhp,0,1),3,GOLD,1);
    box(106, 664, 199, 3, 0x334443, 1);
    box(106, 664, 199 * clampf((float)u->xp / xp_next(u), 0, 1), 3, GOLD, 1);
    fmt(106, 671, 204, 21, 12, MUTED, F_NUM, 0, L"HP  %d / %d     KDA  %d/%d/%d", (int)fmaxf(0, u->hp),
        (int)u->maxhp, u->kills, u->deaths, u->assists);
    for (int i = 0; i < 4; i++) {
        float x = 455 + i * 94;
        skill_tile(i,(Area){x,612,85,85});
        if (hit(x,612,85,85) && A.overlay == NONE)
            pill(564, i==3 ? L"引导 4 秒后返回泉水，受击或行动会中断。" : h->desc[i],14,F_UI,PAPER,17,34);
    }
    txt(L"SPACE  普攻     G  集结     TAB  战绩", 880, 633, 369, 26, 15, PAPER, F_UI, 2);
    txt(L"滚轮  缩放     F1  指南     ESC  暂停", 884, 664, 365, 24, 13, MUTED, F_UI, 2);
    if (G.noticeTime > 0 && u->recall <= 0)
        pill(523, G.notice, 15, F_BOLD, GOLD, 18, 33);
    if (!alive(u)) {
        wchar_t b[64];
        swprintf(b, 64, L"等待重生   %.1f s", fmaxf(0, u->respawn));
        pill(477, b, 18, F_BOLD, PAPER, 20, 38);
    } else if (u->recall > 0) {
        wchar_t b[64];
        swprintf(b, 64, L"正在回城   %.1f s", u->recall);
        float w = pill(523, b, 15, F_BOLD, 0x9ee9ff, 18, 34);
        box(640 - w / 2 + 4, 553, (w - 8) * (1 - u->recall / 4), 2, 0x75dcff, 1);
    }
    if (G.rallyCd > 0)
        fmt(964, 601, 285, 25, 13, GOLD, F_UI, 2, L"集结冷却  %.0f s", G.rallyCd);
    if (u->buff > 0)
        fmt(25, 580, 290, 28, 14, GOLD, F_BOLD, 0, L"山灵祝福   %.0f s", u->buff);
}
static void modal(float x, float y, float w, float h, const wchar_t *eyebrow, const wchar_t *title) {
    box(0, 0, 1280, 720, DEEP, .73f);
    panel(x, y, w, h);
    float reveal = A.menu.overlay == A.overlay ? smooth(A.menu.overlayAge/.25f) : 1;
    glow(x+w*.18f,y+49,w*.27f,82,JADE,.085f*reveal);
    gradient(x+2,y+1,w*.66f*reveal,2,GOLD,1,GOLD,0,0);
    corners(x+2,y+2,w-4,h-4,15+9*reveal,GOLD,.82f);
    txt(eyebrow, x + 31, y + 23, w - 64, 20, 12, GOLD, F_NUM, 0);
    txt(title, x + 29, y + 46, w - 58, 57, 36, PAPER, F_SERIF, 0);
}
static void training_start(int role) {
    select_role(role);
    audio_clear();
    invalidate_shroud();
    game_training(&G, role);
    hud_reset();
    A.practiceQueued = -1;
    A.screen = TRAINING;
    A.overlay = NONE;
    A.cam = vec(640, 360);
    A.zoom = 1;
    A.pending = A.hoverUnit = -1;
    A.deathShade = 0;
    A.panConsumed = 0;
    memset(A.held, 0, sizeof A.held);
}
static void training_exit(void) {
    A.screen = DRAFT;
    A.overlay = NONE;
    A.pending = A.hoverUnit = -1;
    memset(A.held, 0, sizeof A.held);
    audio_clear();
}
static const Area practiceReset = {968, 22, 119, 38}, practiceLeave = {1099, 22, 156, 38};
static Area trainingSlot(int i) {
    return (Area){471 + i * 116, 632, 106, 65};
}
static void training_hud(void) {
    const HeroDef *h = &heroes[P.role];
    gradient(0, 0, 1280, 105, DEEP, .87f, DEEP, 0, 1);
    gradient(0, 589, 1280, 131, DEEP, 0, DEEP, .94f, 1);
    txt(L"竹庭演武场", 28, 12, 255, 43, 28, PAPER, F_SERIF, 0);
    txt(L"自由练习   /   技能无冷却", 31, 53, 262, 21, 14, GOLD, F_BOLD, 0);
    button(practiceReset.x, practiceReset.y, practiceReset.w, practiceReset.h, L"重置   T", 0);
    button(practiceLeave.x, practiceLeave.y, practiceLeave.w, practiceLeave.h, L"返回选将   Esc", 0);
    panel(24, 633, 297, 62);
    txt(h->name, 38, 637, 100, 29, 21, PAPER, F_SERIF, 0);
    txt(L"1–9 / 0  切换英雄", 40, 669, 159, 19, 13, GOLD, F_BOLD, 0);
    txt(L"WASD  移动", 168, 640, 143, 22, 14, PAPER, F_UI, 0);
    txt(L"空格 / 右键  普攻", 168, 664, 144, 22, 14, PAPER, F_UI, 0);
    for (int i = 0; i < 3; i++) {
        Area r = trainingSlot(i);
        skill_tile(i,r);
        if(inside(r)){
            float tw=fminf(870,text_width(h->desc[i],15,F_UI)+32);
            panel(640-tw*.5f,591,tw,31);
            txt(h->desc[i],640-tw*.5f,591,tw,31,15,PAPER,F_UI,1);
        }
    }
    panel(943, 633, 312, 62);
    fmt(954, 637, 287, 26, 16, PAPER, F_BOLD, 1, L"累计伤害  %.0f     命中  %d", G.practiceDamage,
        G.practiceHits);
    fmt(954, 668, 287, 21, 13, GOLD, F_UI, 1, L"上次伤害  %.0f     /     靶子耗尽后回满", G.lastDamage);
}
static void guide(void) {
    modal(194, 66, 892, 586, L"F I E L D   M A N U A L", L"战场指南");
    const wchar_t *keys[] = {L"W A S D", L"鼠标右键", L"左键 / 空格", L"Q  E  R", L"B  /  P", L"Tab / Esc"};
    const wchar_t *act[] = {
        L"移动英雄；键盘移动优先于寻路指令。",        L"点击地面自动寻路；点击敌人追击并普攻。",
        L"左键下达攻击移动；按住空格主动索敌。",      L"朝鼠标指针瞬发技能；点击技能格可先瞄准。",
        L"回泉水补血 / 打开装备商店（商店内暂停）。", L"按住查看双方战绩 / 暂停或关闭当前面板。"};
    for (int i = 0; i < 6; i++) {
        float y = 186 + i * 39;
        box(226, y, 134, 30, 0x263a38, 1);
        txt(keys[i], 228, y, 130, 30, 14, GOLD, F_BOLD, 1);
        txt(act[i], 376, y, 675, 30, 15, PAPER, F_UI, 0);
    }
    rule(226, 431, 824);
    txt(L"推塔规则", 227, 443, 145, 28, 18, JADE, F_BOLD, 0);
    txt(L"跟随小兵进塔，依次拆掉同一路外塔、内塔，即可解除敌方水晶封印。", 227, 478, 822, 28, 15, PAPER, F_UI,
        0);
    txt(L"塔优先攻击小兵；在塔下攻击敌方英雄会引来塔火。击败山灵可获得金币和攻击祝福。", 227, 509, 825, 29,
        14, MUTED, F_UI, 0);
    txt(L"右键小地图可寻路  ·  G 朝指针集结队友  ·  滚轮缩放  ·  F11 全屏  ·  M 静音", 227, 549, 833, 28, 13,
        MUTED, F_UI, 0);
    button(guideDone.x, guideDone.y, guideDone.w, guideDone.h, L"明白了    ↵", 1);
}
static void shop(void) {
    Unit *u = &P;
    modal(206, 111, 868, 495, L"Q U A R T E R M A S T E R", L"行军商店");
    fmt(732, 157, 302, 37, 18, GOLD, F_BOLD, 2, L"持有金币   %d", u->gold);
    for (int i = 0; i < 3; i++) {
        float x = 239 + i * 268;
        int max = u->items[i] >= 4, cost = item_cost(u, i), can = !max && u->gold >= cost;
        panel(x, 239, 247, 223);
        uint32_t tone = i == 0 ? RED : i == 1 ? GOLD : JADE;
        float hot = hover(x,239,247,223);
        gradient(x+1,240,245,100,tone,.13f+.18f*hot,tone,0,1);
        frame(x+.5f,239.5f,246,222,tone,.9f*hot,1.5f);
        box(x,239,247,3,tone,.86f);
        glow(x+34,280,31,38,tone,.32f+.24f*hot);
        glyph((int[]){0, 6, 4}[i], x + 33, 280, 40, tone);
        for(int k=0;k<4;k++) {
            diamond(x+155+k*21,320,6,0x496362,1);
            diamond(x+155+k*21,320,4.5f, k<u->items[i] ? tone : INK, 1);
        }
        fmt(x + 60, 257, 171, 44, 25, PAPER, F_SERIF, 0, L"%ls", itemNames[i]);
        fmt(x + 16, 305, 218, 30, 14, MUTED, F_UI, 0, L"品阶   %d / 4", u->items[i]);
        txt(itemDesc[i], x + 15, 341, 220, 36, 13, PAPER, F_UI, 0);
        wchar_t b[48];
        if (max)
            swprintf(b, 48, L"已满阶");
        else
            swprintf(b, 48, L"%d   金币%s", cost, can ? L" · 购买" : L" · 不足");
        button(x + 15, 395, 217, 45, b, can);
    }
    txt(L"装备立即生效；每件可提升四阶。人机也会使用金币购装。", 239, 478, 780, 31, 15, MUTED, F_UI, 0);
    if (G.noticeTime > 0)
        txt(G.notice, 239, 514, 553, 32, 14, GOLD, F_UI, 0);
    button(855, 540, 183, 42, L"返回战场   P", 1);
}
static void pause_ui(void) {
    modal(419, 132, 442, 456, L"T A C T I C A L   P A U S E", L"战局已暂停");
    button(453, 260, 374, 48, L"继续战斗    Esc", 1);
    button(453, 324, 179, 44, L"战场指南   F1", 0);
    button(646, 324, 181, 44, A.muted ? L"打开声音   M" : L"关闭声音   M", 0);
    button(453, 384, 374, 44, L"重新选择英雄", 0);
    button(453, 444, 374, 44, L"返回主界面", 0);
    txt(L"暂停时所有单位和技能计时都会冻结。", 451, 524, 378, 32, 14, MUTED, F_UI, 1);
}
static void confirm_leave(void) {
    modal(407, 186, 466, 314, L"L E A V E   M A T C H", L"结束当前对局？");
    txt(L"本局进度不会保留。", 441, 302, 394, 35, 17, MUTED, F_UI, 0);
    button(442, 396, 178, 49, L"继续对局", 0);
    button(637, 396, 198, 49, L"确认离开", 1);
}
static void scoreboard(void) {
    modal(100, 68, 1080, 584, L"M A T C H   S T A T I S T I C S", L"对局战绩");
    fmt(709, 112, 435, 44, 16, MUTED, F_UI, 2, L"对局时间  %02d:%02d     /     第 %d 波兵线",
        (int)G.time / 60, (int)G.time % 60, G.waves);
    for (int t = 0; t < 2; t++) {
        float x = 132 + t * 523;
        uint32_t c = teamColor[t];
        fmt(x, 184, 494, 38, 21, c, F_BOLD, 0, L"%ls   %d 击败  ·  %d 推塔", t ? L"敌方" : L"我方",
            G.kills[t], G.towers[t]);
        gradient(x,231,491,2,c,.85f,c,.08f,0);
        txt(L"英雄 / 等级", x + 8, 238, 185, 22, 12, MUTED, F_UI, 0);
        txt(L"击败 / 阵亡 / 助攻", x + 190, 238, 153, 22, 12, MUTED, F_UI, 1);
        txt(L"补刀", x + 390, 238, 84, 22, 12, MUTED, F_UI, 2);
        for (int i = 0; i < 5; i++) {
            int id = t * 5 + i;
            Unit *u = &G.u[id];
            float y = 270 + i * 58;
            float hot = hover(x,y,490,51);
            box(x, y, 490, 51, id == 0 ? 0x224641 : 0x15292c, .95f);
            gradient(x,y,490,51,c,.035f+.11f*hot,c,.02f,0);
            box(x,y,2,51,id == 0 ? GOLD : c,id == 0 ? 1 : .47f+hot*.44f);
            portrait(u->role, x + 4, y + 4, 43, 43, .24f, alive(u) ? 1 : .4f);
            fmt(x + 57, y + 2, 165, 27, 15, PAPER, F_BOLD, 0, L"%ls  %ls", heroes[u->role].name,
                id ? L"" : L"· 你");
            fmt(x + 57, y + 27, 160, 20, 12, MUTED, F_UI, 0, L"Lv.%d   %ls", u->level, id ? L"AI" : L"玩家");
            fmt(x + 185, y + 2, 161, 47, 18, PAPER, F_NUM, 1, L"%d  /  %d  /  %d", u->kills, u->deaths,
                u->assists);
            fmt(x + 390, y + 2, 84, 47, 18, c, F_NUM, 2, L"%d", u->cs);
        }
    }
    if(A.screen==REPORT) area_button(statsBack,L"←  返回个人战绩",0);
    else txt(L"松开 Tab 返回战场", 123, 592, 1033, 30, 14, GOLD, F_UI, 1);
}
static void result(void) {
    int won = G.winner == 0;
    uint32_t accent = won ? GOLD : RED;
    float age = A.menu.screen == REPORT ? A.menu.screenAge : 1;
    float arrive = smooth(age/.33f);
    box(0,0,1280,720,DEEP,.66f);
    panel(226,91,828,521);
    gradient(227,92,826,330,won ? 0x204f59 : 0x522631,.57f,DEEP,0,1);
    corners(227,92,826,519,30,GOLD,.85f);
    cursor_clip(250,115,274,354);
    illustration(P.role,250,115,274,354,-22*(1-arrive));
    gradient(250,344,274,125,DEEP,0,DEEP,.98f,1);
    clip_end();
    frame(250,115,274,354,GOLD,.66f,1);
    corners(251,116,272,352,17,GOLD,.87f);
    txt(heroes[P.role].name,270,402,140,51,32,PAPER,F_SERIF,0);
    fmt(367,413,136,35,16,GOLD,F_BOLD,2,L"%ls  Lv.%d",heroes[P.role].role,P.level);
    glow(662,181,213,93,accent,.13f);
    txt(won ? L"胜 利" : L"战 败",560,121,234,86,62,accent,F_SERIF,0);
    txt(won ? L"敌方水晶已破" : L"我方水晶失守",743,138,261,31,20,PAPER,F_SERIF,2);
    fmt(718,174,286,26,14,MUTED,F_UI,2,L"%ls难度   ·   用时  %02d:%02d",
        diffs[A.difficulty], (int)G.time/60, (int)G.time%60);
    rule(567,222,438);
    txt(L"个人战绩",566,235,230,31,17,GOLD,F_BOLD,0);
    const wchar_t *names[] = {L"击败",L"阵亡",L"助攻",L"补刀"};
    int stats[] = {P.kills,P.deaths,P.assists,P.cs};
    for (int i=0;i<4;i++) {
        float x=563+112*i, k=smooth((age-.06f*i)/.27f);
        if (i) line(x-1,281,x-1,336,GOLD,.24f,1);
        fmt(x,269+9*(1-k),110,51,35,PAPER,F_NUM,1,L"%d",stats[i]);
        txt(names[i],x,318,110,26,14,MUTED,F_UI,1);
    }
    int total=G.kills[0]+G.kills[1];
    float share=total ? (float)G.kills[0]/total : .5f;
    fmt(567,366,216,33,17,JADE,F_BOLD,0,L"我方   %d",G.kills[0]);
    fmt(790,366,215,33,17,RED,F_BOLD,2,L"%d   敌方",G.kills[1]);
    txt(L"击败",701,366,170,33,14,PAPER,F_UI,1);
    box(567,404,438,5,0x2c4448,1);
    box(567,404,438*share*arrive,5,JADE,1);
    box(1005-438*(1-share)*arrive,404,438*(1-share)*arrive,5,RED,1);
    diamond(567+438*share,406,5,PAPER,arrive);
    fmt(567,418,216,32,14,MUTED,F_UI,0,L"推塔   %d / 6",G.towers[0]);
    fmt(789,418,216,32,14,MUTED,F_UI,2,L"推塔   %d / 6",G.towers[1]);
    rule(250,487,780);
    area_button(reportHome,L"返回主界面",0);
    area_button(reportStats,L"查看全局战绩",0);
    area_button(reportAgain,L"再来一局 · 重新选将",1);
}
/* Mouse-click casting has an explicit aiming phase; keyboard casting is immediate. */
static void aim_overlay(void) {
    int r = P.role, i = A.pending;
    V pos = world(P.pos), m = mouseworld(), dir = norm(sub(m, P.pos));
    float z = A.zoom;
    float range = 0, radius = 0;
    if (r == 0) {
        range = i == 0 ? 156 : i == 2 ? 440 : 0;
        radius = i == 1 ? 160 : 0;
    }
    if (r == 1) {
        range = i == 0 ? 548 : i == 1 ? 130 : 475;
        radius = i == 2 ? 153 : 0;
    }
    if (r == 2) {
        range = i == 0 ? 479 : 475;
        radius = i == 1 ? 112 : i == 2 ? 170 : 0;
    }
    if (r == 3) {
        range = i == 2 ? 232 : 0;
        radius = i == 0 ? 143 : i == 1 ? 242 : 162;
    }
    if (r == 4) {
        range = i == 0 ? 198 : i == 1 ? 547 : 295;
        radius = i == 2 ? 128 : 0;
    }
    if(r>=5){
        range=i==0?480:i==2||r==9?470:r==8?156:0;
        radius=i==1?(float[]){0,245,138,0,99}[r-5]:0;
    }
    if(i==1 && r==1) range=WIND_ARROW_RANGE;
    if(i==1 && r==3) radius=AEGIS_RADIUS;
    if(i==1 && r==5) radius=ARC_REACH;
    if(i==1 && r==6){range=TIDE_ECHO_RANGE;radius=TIDE_ECHO_RADIUS;}
    V target = world(add(P.pos, mul(dir, fminf(range, dist(m, P.pos)))));
    uint32_t c = heroes[r].color;
    if(i==1 && (r==3||r==6))
        oval(pos.x,pos.y,(r==3?242:245)*z,(r==3?242:245)*z,JADE,.55f,0,1.5f);
    if(i==1 && r==1){
        V end=world(add(P.pos,mul(dir,130)));
        oval(end.x,end.y,13*z,8*z,c,.85f,0,2*z);
    }
    if (range > 0)
        oval(pos.x, pos.y, range * z, range * z, c, .37f, 0, 1);
    if(r>=5 && i==2){
        V centers[5];float rad;int n=hero_seals(r,P.pos,m,P.face,centers,&rad);
        for(int j=0;j<n;j++){
            V v=world(centers[j]);
            oval(v.x,v.y,rad*z,rad*z,c,.06f,1,0);
            oval(v.x,v.y,rad*z,rad*z,c,.77f,0,1.5f);
        }
    }
    if (radius > 0) {
        oval(target.x, target.y, radius * z, radius * z, c, .14f, 1, 0);
        oval(target.x, target.y, radius * z, radius * z, c, .85f, 0, 2);
    }
    line(pos.x, pos.y, target.x, target.y, c, .9f, 2);
    diamond(target.x, target.y, 5, PAPER, .95f);
}
void ui_draw(void) {
    draw_begin();
    if (A.screen == HOME)
        home();
    else if (A.screen == DRAFT)
        draft();
    else if (A.screen == VERSUS)
        present_versus(&G,A.lineup,A.sceneTime);
    else if(A.screen==OPENING){
        battlefield();
        float fade=clampf(1-A.sceneTime/.32f,0,1);
        if(fade>0)box(0,0,1280,720,DEEP,fade);
    } else if(A.screen==TRAINING){
        battlefield();if(A.pending>=0)aim_overlay();training_hud();
    } else if (A.screen == FINALE || A.screen == REPORT) {
        battlefield();
        int losing = 1-G.winner;
        present_core(world(G.u[16+7*losing].pos), A.zoom, losing, A.sceneTime);
        if(A.screen==REPORT){if(A.overlay!=SCORE)result();}
        else present_ending(!G.winner,A.sceneTime);
    } else {
        battlefield();
        if (A.pending >= 0)
            aim_overlay();
        float alpha=hud_alpha();
        if(alpha>0){
            if(alpha<1)opacity_begin(alpha);
            hud();
            if(alpha<1)opacity_end();
        }
    }
    if (A.overlay != NONE) {
        /* Fade the whole dialog, including its scrim. Tab comes up faster than
           a menu. Never nest the shared Direct2D layer inside the HUD fade. */
        float t = A.menu.overlay == A.overlay ? A.menu.overlayAge : 1;
        float alpha = .32f + .68f * smooth(t/(A.overlay == SCORE ? .10f : .16f));
        if (alpha < 1) opacity_begin(alpha);
        switch (A.overlay) {
        case GUIDE: guide(); break;
        case SHOP: shop(); break;
        case PAUSED: pause_ui(); break;
        case LEAVE: confirm_leave(); break;
        case SCORE: scoreboard(); break;
        }
        if (alpha < 1) opacity_end();
    }
}
void ui_reset(void) {
    memset(&A, 0, sizeof A);
    A.screen = HOME;
    A.selected = 0;
    A.difficulty = 1;
    A.zoom = .95f;
    A.hoverUnit = A.pending = -1;
}
static void prepare_session(uint32_t seed,int staged) {
    A.hudBirthAge=HUD_REVEAL_DELAY+HUD_REVEAL_SPAN;
    A.deathShade = 0;
    A.panConsumed = 0;
    A.sceneTime = 0;
    audio_clear();
    invalidate_shroud();
    if(staged)game_prepare_match(&G,A.selected,A.difficulty,seed);
    else game_init(&G, A.selected, A.difficulty, seed);
    hud_reset();
    A.screen = MATCH;
    A.overlay = NONE;
    A.hoverUnit = A.pending = -1;
    A.zoom = .95f;
    memset(A.held, 0, sizeof A.held);
    camera(P.pos, -1);
    audio_event(S_UI);
}
void ui_start(uint32_t seed){prepare_session(seed,0);}
/* Build the roster ONCE before dealing. A private PRNG shuffles display
   order without ever disturbing hero ids, lane AI or simulation randomness. */
void ui_versus(uint32_t seed) {
    prepare_session(seed,1);
    A.screen = VERSUS;
    uint32_t state = seed ^ 0xb7943ad5u;
    for (int i = 0; i < 10; i++)
        A.lineup[i] = i;
    for (int team = 0; team < 2; team++) {
        int first = team ? 5 : 1, last = team ? 9 : 4;
        for (int j = last; j > first; j--) {
            state = state * 1664525u + 1013904223u;
            int k = first + (int)(((uint64_t)state * (j - first + 1)) >> 32);
            int v = A.lineup[j];
            A.lineup[j] = A.lineup[k];
            A.lineup[k] = v;
        }
    }
}
static void enter_finale(void) {
    int loser = 1 - G.winner;
    V core = G.u[16 + loser * 7].pos;
    A.screen = FINALE;
    A.overlay = NONE;
    A.sceneTime = 0;
    A.hoverUnit = A.pending = -1;
    A.deathShade = 0;
    memset(A.held, 0, sizeof A.held);
    G.soundN = 0;
    audio_clear();
    A.zoom = 1.38f;
    camera(add(core, vec(loser ? -95 : 95, -66)), -1);
    A.endFrom = A.cam;
    A.endZoom = A.zoom;
}
static void finale_tick(float dt) {
    float old = A.sceneTime;
    A.sceneTime += dt;
    float k = clampf(A.sceneTime / .94f, 0, 1);
    k = k * k * (3 - 2 * k);
    int loser = 1 - G.winner;
    V core = G.u[16 + loser * 7].pos;
    A.zoom = A.endZoom + (2.40f - A.endZoom) * k;
    V target = add(A.endFrom, mul(sub(add(core, vec(0, -46)), A.endFrom), k));
    float b = A.sceneTime - CORE_BREAK;
    if (b >= 0) {
        /* Pull back with the pressure wave, then settle on the socket. */
        float u = clampf(b/.68f, 0, 1);
        A.zoom -= .18f*sinf(3.14159f*u) + .08f*u;
    }
    if (b >= 0 && b < .42f)
        target = add(target, mul(vec(sinf(b * 81), cosf(b * 69)), (1 - b / .42f) * 3.8f));
    camera(target, -1);
    if (old < CORE_BREAK && A.sceneTime >= CORE_BREAK)
        audio_event(S_FRACTURE);
    if (old < CREST_AT && A.sceneTime >= CREST_AT) {
        audio_event(G.winner == 0 ? S_WIN : S_LOSE);
        audio_event(G.winner == 0 ? VO_VICTORY : VO_DEFEAT);
    }
}
static void mute_toggle(void) {
    A.muted = !A.muted;
    audio_mute(A.muted);
}
static void showguide(void) {
    A.guideBack = A.overlay;
    A.overlay = GUIDE;
}
static void cast(int s) {
    /* Buffer one aimed input in practice so a tap in the recovery frames of
       the previous skill is not lost. Never cancel its release/contact frame. */
    if(G.training && P.anim>0 && P.pose>=POSE_SKILL){
        A.practiceQueued=s;A.practiceAim=mouseworld();A.pending=-1;return;
    }
    if (!game_cast(&G, 0, s, mouseworld()) && alive(&P)) {
        if (P.stun > 0)
            game_notice(&G, L"受到控制，暂时无法施法");
        else if (P.pose == POSE_ULT && P.anim > 0)
            game_notice(&G, L"正在完成大招动作");
        else
            game_notice(&G, L"技能尚在冷却");
    }
    A.pending = -1;
}
void ui_click(int right) {
    if (A.mx < 0 || A.my < 0 || A.mx >= 1280 || A.my >= 720)
        return;
    if (A.screen == MATCH && G.winner>=0) enter_finale();
    if (A.screen == VERSUS || A.screen==OPENING) return;
    if (A.screen == FINALE) {
        if(!right && A.sceneTime>=CONTINUE_AT) A.screen=REPORT;
        return;
    }
    if(A.screen==REPORT){
        if(right) return;
        if(A.overlay==SCORE){
            if(inside(statsBack)){A.overlay=NONE;audio_event(S_UI);}
        }else if(inside(reportStats)){A.overlay=SCORE;audio_event(S_UI);}
        else if(inside(reportHome)){A.screen=HOME;audio_clear();}
        else if(inside(reportAgain)){A.screen=DRAFT;audio_clear();}
        return;
    }
    if(A.screen==TRAINING){
        if(!right && inside(practiceLeave)){training_exit();return;}
        if(!right && inside(practiceReset)){training_start(A.selected);return;}
        for(int i=0;i<3;i++)if(inside(trainingSlot(i))){if(!right)A.pending=i;return;}
        if(A.pending>=0){if(right)A.pending=-1;else cast(A.pending);return;}
        if(A.my<80 || A.my>625)return;
        game_order(&G,mouseworld(),target_under(),!right);return;
    }
    if (A.overlay == GUIDE) {
        if (!right && inside(guideDone))
            A.overlay = A.guideBack;
        return;
    }
    if (A.overlay == SHOP) {
        if (right)
            return;
        if (hit(855, 540, 183, 42)) {
            A.overlay = NONE;
            return;
        }
        for (int i = 0; i < 3; i++)
            if (hit(254 + i * 268, 395, 217, 45)) {
                if (game_buy(&G, 0, i))
                    game_notice(&G, L"购买成功 · 装备属性已生效");
                else
                    game_notice(&G, P.items[i] >= 4 ? L"此装备已达满阶" : L"金币不足");
            }
        return;
    }
    if (A.overlay == PAUSED) {
        if (right)
            return;
        if (hit(453, 260, 374, 48))
            A.overlay = NONE;
        else if (hit(453, 324, 179, 44))
            showguide();
        else if (hit(646, 324, 181, 44))
            mute_toggle();
        else if (hit(453, 384, 374, 44) || hit(453, 444, 374, 44)) {
            A.view = A.my < 440 ? DRAFT : HOME;
            A.overlay = LEAVE;
        }
        return;
    }
    if (A.overlay == LEAVE) {
        if (!right && hit(442, 396, 178, 49))
            A.overlay = NONE;
        else if (!right && hit(637, 396, 198, 49)) {
            A.overlay = NONE;
            A.screen = A.view;
            audio_clear();
        }
        return;
    }
    if (A.overlay != NONE)
        return;
    if ((A.screen==HOME || A.screen==DRAFT) && !right) {
        if (hit(1036, 33, 90, 23)) {
            mute_toggle();
            return;
        }
        if (hit(1137, 33, 90, 23)) {
            A.requestFull = 1;
            return;
        }
    }
    if (A.screen == HOME) {
        if (right)
            return;
        if (inside(homeChoose)) {
            A.screen = DRAFT;
            audio_event(S_UI);
        } else if (inside(homeGuide))
            showguide();
        return;
    }
    if (A.screen == DRAFT) {
        if (right)
            return;
        for (int i = 0; i < HERO_COUNT; i++)
            if (inside(card_area(i))) {
                select_role(i);
                return;
            }
        for (int i = 0; i < 3; i++)
            if (inside(difficulty_area(i))) {
                A.difficulty = i;
                audio_event(S_UI);
                return;
            }
        if (hit(62, 621, 133, 48))
            A.screen = HOME;
        else if (hit(747, 621, 204, 48))
            training_start(A.selected);
        else if (hit(977, 615, 243, 59))
            ui_versus(GetTickCount());
        return;
    }
    if (A.pending >= 0) {
        if (right)
            A.pending = -1;
        else
            cast(A.pending);
        return;
    }
    if(hud_alpha()<.075f){ /* Invisible panels are not live hit targets. */
        game_order(&G,mouseworld(),target_under(),!right);return;
    }
    if (!right && hit(1032, 21, 152, 39)) {
        A.overlay = SHOP;
        return;
    }
    if (!right && hit(1193, 21, 59, 39)) {
        A.overlay = PAUSED;
        return;
    }
    for (int i = 0; i < 4; i++)
        if (hit(455 + i * 94, 612, 85, 85)) {
            if (!right && alive(&P)) {
                if (i == 3)
                    game_recall(&G);
                else if (P.cd[i] <= 0) {
                    A.pending = i;
                    game_notice(&G, L"选择施法位置 · 左键释放 / 右键取消");
                } else
                    game_notice(&G, L"技能尚在冷却");
            }
            return;
        }
    if (hit(MAPX, MAPY, MAPW, MAPH)) {
        V p = vec((A.mx - MAPX) / MAPW * WW, (A.my - MAPY) / MAPH * WH);
        if (alive(&P))
            game_order(&G, p, -1, !right);
        else
            camera(p, -1);
        return;
    }
    if (hit(24, 616, 304, 81) || hit(477, 15, 326, 54) || hit(20, 158, 184, 22))
        return;
    game_order(&G, mouseworld(), target_under(), !right);
}
static int move_bit(int k){return k=='W'?1:k=='A'?2:k=='S'?4:k=='D'?8:0;}
void ui_key(int k, int down) {
    if (k < 0 || k > 255)
        return;
    if (!down)
        A.panConsumed &= ~move_bit(k);
    int was = A.held[k];
    A.held[k] = down;
    if (!down) {
        if (k == VK_TAB && A.screen==MATCH && A.overlay == SCORE)
            A.overlay = NONE;
        return;
    }
    if (was)
        return;
    if (k == VK_F11) {
        A.requestFull = 1;
        return;
    }
    if (k == 'M') {
        mute_toggle();
        return;
    }
    if (A.screen == MATCH && G.winner>=0) enter_finale();
    if(A.screen==VERSUS || A.screen==OPENING) return;
    if(A.screen==FINALE){
        if((k==VK_RETURN || k==VK_SPACE) && A.sceneTime>=CONTINUE_AT) A.screen=REPORT;
        return;
    }
    if(A.screen==REPORT){
        if(A.overlay==SCORE){
            if(k==VK_ESCAPE || k==VK_RETURN || k==VK_TAB) A.overlay=NONE;
            return;
        }
        if(k==VK_TAB){A.overlay=SCORE;return;}
        if(k==VK_RETURN) A.screen=DRAFT;
        if(k==VK_ESCAPE) A.screen=HOME;
        if(A.screen!=REPORT)audio_clear();
        return;
    }
    if(A.screen==TRAINING){
        if(k==VK_ESCAPE){if(A.pending>=0)A.pending=-1;else training_exit();}
        else if(k=='T')training_start(A.selected);
        else if(k>='0' && k<='9' && (k-'0'+9)%10!=A.selected)training_start((k-'0'+9)%10);
        else if(k=='Q'||k=='E'||k=='R')cast(k=='Q'?0:k=='E'?1:2);
        return;
    }
    if (A.overlay == GUIDE) {
        if (k == VK_F1 || k == VK_ESCAPE || k == VK_RETURN)
            A.overlay = A.guideBack;
        return;
    }
    if (A.overlay == LEAVE) {
        if (k == VK_ESCAPE)
            A.overlay = PAUSED;
        return;
    }
    if (A.overlay == PAUSED) {
        if (k == VK_ESCAPE)
            A.overlay = NONE;
        else if (k == VK_F1)
            showguide();
        return;
    }
    if (A.overlay == SHOP) {
        if (k == 'P' || k == VK_ESCAPE)
            A.overlay = NONE;
        return;
    }
    if (A.overlay != NONE)
        return;
    if (k == VK_F1) {
        showguide();
        return;
    }
    if (A.screen == HOME) {
        if (k == VK_RETURN) {
            A.screen = DRAFT;
            audio_event(S_UI);
        }
        return;
    }
    if (A.screen == DRAFT) {
        if (k >= '0' && k <= '9')
            select_role((k-'0'+9)%10);
        else if (k == 'V')
            training_start(A.selected);
        else if (k == VK_LEFT)
            select_role((A.selected+HERO_COUNT-1)%HERO_COUNT);
        else if (k == VK_RIGHT)
            select_role((A.selected+1)%HERO_COUNT);
        else if (k == VK_UP || k == VK_DOWN)
            select_role((A.selected+5)%HERO_COUNT);
        else if (k == VK_RETURN)
            ui_versus(GetTickCount());
        else if (k == VK_ESCAPE)
            A.screen = HOME;
        return;
    }
    if (G.winner >= 0) {
        if (k == VK_RETURN)
            A.screen = DRAFT;
        else if (k == VK_ESCAPE)
            A.screen = HOME;
        if(A.screen!=MATCH) audio_clear();
        return;
    }
    if (k == VK_ESCAPE) {
        if (A.pending >= 0)
            A.pending = -1;
        else
            A.overlay = PAUSED;
    } else if (k == VK_TAB)
        A.overlay = SCORE;
    else if (k == 'P')
        A.overlay = SHOP;
    else if (k == 'B')
        game_recall(&G);
    else if (k == 'G')
        game_rally(&G, hit(MAPX, MAPY, MAPW, MAPH) ? vec((A.mx - MAPX) / MAPW * WW, (A.my - MAPY) / MAPH * WH)
                                                   : mouseworld());
    else if (k == 'Q' || k == 'E' || k == 'R')
        cast(k == 'Q' ? 0 : k == 'E' ? 1 : 2);
}
void ui_wheel(int d) {
    if (A.screen == MATCH && A.overlay == NONE) {
        A.zoom = clampf(A.zoom + d / 120.f * .09f, .68f, 1.35f);
        camera(alive(&P) ? P.pos : A.cam, -1);
    }
}
void ui_blur(void) {
    A.practiceQueued = -1;
    A.panConsumed = 0;
    memset(A.held, 0, sizeof A.held);
    A.pending = -1;
    if (A.screen == MATCH && G.winner < 0 && (A.overlay == NONE || A.overlay == SCORE))
        A.overlay = PAUSED;
}
void ui_tick(float dt) {
    A.clock += dt;
    menu_tick(dt);
    if (A.screen == VERSUS) {
        float old = A.sceneTime;
        A.sceneTime += dt;
        if (old < .38f && A.sceneTime >= .38f)
            audio_event(S_VS);
        if (A.sceneTime >= VS_DURATION) {
            A.screen = OPENING;
            A.sceneTime = 0;
            A.zoom = fminf(1280.f / WW, 720.f / WH);
            A.cam = vec(WW * .5f, WH * .5f);
            audio_event(VO_WELCOME);
            memset(A.held, 0, sizeof A.held);
        }
        return;
    }
    if (A.screen == FINALE) {
        finale_tick(dt);
        return;
    }
    if (A.screen == OPENING) {
        A.sceneTime += dt;
        float k = clampf((A.sceneTime - .40f) / (OPENING_DURATION - .58f), 0, 1);
        k = k * k * k * (k * (6 * k - 15) + 10);
        float wide = fminf(1280.f / WW, 720.f / WH);
        A.zoom = wide * powf(.95f / wide, k);
        float hw = fminf(640 / A.zoom, WW * .5f), hh = fminf(360 / A.zoom, WH * .5f);
        V center = vec(WW * .5f, WH * .5f), core = G.u[16].pos;
        V aim = add(center, mul(sub(core, center), k));
        A.cam = vec(clampf(aim.x, hw, WW - hw), clampf(aim.y, hh, WH - hh));
        if (A.sceneTime >= OPENING_DURATION) {
            game_deploy(&G);
            A.screen = MATCH;
            A.hudBirthAge=0;
            A.zoom = .95f;
            camera(P.pos, -1);
            A.sceneTime = 0;
            memset(A.held, 0, sizeof A.held);
        }
        return;
    }
    if ((A.screen != MATCH && A.screen != TRAINING) || A.overlay != NONE)
        return;
    if(A.screen==MATCH)
        A.hudBirthAge=fminf(HUD_REVEAL_DELAY+HUD_REVEAL_SPAN,A.hudBirthAge+dt);
    if (G.winner >= 0) {
        enter_finale();
        return;
    }
    int wasAlive = alive(&P), serial = P.serial;
    int w = A.held['W'] && !(A.panConsumed & 1), a = A.held['A'] && !(A.panConsumed & 2),
        s = A.held['S'] && !(A.panConsumed & 4), d = A.held['D'] && !(A.panConsumed & 8);
    Input in = {(float)(d - a), (float)(s - w), A.held[VK_SPACE]};
    V old = P.pos;
    if (G.training && (P.anim <= 0 || P.pose < POSE_SKILL) && A.pending < 0) {
        if (A.practiceQueued >= 0) {
            game_cast(&G, 0, A.practiceQueued, A.practiceAim);
            A.practiceQueued = -1;
        } else
            for (int i = 2; i >= 0; i--)
                if (A.held[(int)"QER"[i]]) {
                    cast(i);
                    break;
                }
    }
    game_step(&G, dt, wasAlive ? in : (Input){0});
    hud_tick(dt);
    if (G.winner >= 0) {
        enter_finale();
        return;
    }
    if (!alive(&P)) {
        A.pending = -1;
        A.deathShade = fminf(.41f, A.deathShade + dt * 1.85f);
        V dir = G.winner < 0 ? norm(vec(in.x, in.y)) : vec(0, 0);
        camera(add(A.cam, mul(dir, dt * 820.f / A.zoom)), -1);
    } else {
        A.deathShade = 0;
        if (!wasAlive) {
            /* A spectating key held across respawn must not walk the new hero. */
            A.panConsumed =
                (A.held['W'] ? 1 : 0) | (A.held['A'] ? 2 : 0) | (A.held['S'] ? 4 : 0) | (A.held['D'] ? 8 : 0);
        }
        if (!G.training)
            camera(P.pos, !wasAlive || serial != P.serial || dist(old, P.pos) > 350 ? -1 : dt);
    }
    A.hoverUnit = target_under();
    for (int i = 0; i < G.soundN; i++)
        audio_event(G.sound[i]);
    G.soundN = 0;
}

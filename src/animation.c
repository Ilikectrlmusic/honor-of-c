#include "animation.h"
#include "draw.h"
#include "motion_data.h"
#include "roster_motion.h"
#include <math.h>

#define PI 3.14159265f
#define TAU (2 * PI)
static float sat(float x) {
    return clampf(x, 0, 1);
}
static float ease(float t) {
    t = sat(t);
    return t * t * (3 - 2 * t);
}
static float fade(float t, float from) {
    return 1 - ease((t - from) / (1 - from));
}
static float seed(int i) {
    unsigned n = (unsigned)i * 747796405u + 2891336453u;
    n = ((n >> ((n >> 28) + 4)) ^ n) * 277803737u;
    return ((n >> 22) ^ n) / 4294967296.f;
}

static int sheet_for(int m){return m<9?ART_MOTION0+m/3:ART_MOTION3+(m-9)/3;}
static int height_for(int m){return m<9?motionHeight[m]:extraHeight[m-9];}
static int pivot_for(int m,int frame){return m<9?motionPivot[m][frame]:extraPivot[m-9][frame];}
void motion_frame(int model, int team, int row, int column, int facing, V feet, float height, float opacity) {
    int index = row * 6 + column;
    float scale = height * .94f / height_for(model);
    int pivot = pivot_for(model,index), flip = facing < 0;
    float x = feet.x - (flip ? 160 - pivot : pivot) * scale, y = feet.y - 157 * scale;
    int fr = (model % 3) * 6 + ((team == 1 && model != 8) ? 3 : 0) + row;
    art(sheet_for(model), x, y, 160 * scale, 160 * scale, 160.f * column, 160.f * fr, 160, 160,
        opacity, flip);
}
void motion_actor(const Unit *u, V feet, float h, float alpha) {
    int model = u->kind == HERO     ? (u->role<5?u->role:u->role+4)
                : u->kind == MELEE  ? 5
                : u->kind == RANGED ? 6
                : u->kind == SIEGE  ? 7
                                    : 8;
    int r = 1, f = 0, dir = u->dir;
    if (u->anim > 0 && u->actionTime > 0) {
        float t = sat(1 - u->anim / u->actionTime);
        r = u->pose == POSE_ULT ? 2 : 1;
        /* Sword, shield, spear and fist make contact on frame 3; bow releases on 4. */
        f = t < .15f ? 0 : t < .31f ? 1 : t < .50f ? 2 : t < .66f ? 3 : t < .84f ? 4 : 5;
        if (r == 2 && model == 1)
            f = t < .10f ? 0 : t < .21f ? 1 : t < .31f ? 2 : t < .41f ? 3 : t < .71f ? 4 : 5;
        if (model == 8) { /* lift, hold the stone aloft, commit at contact, recover */
            float sec = u->actionTime - u->anim;
            f = sec < .14f            ? 0
                : sec < .28f          ? 1
                : sec < STONE_CONTACT ? 2
                : sec < .84f          ? 3
                : sec < .95f          ? 4
                                      : 5;
        }
        dir = u->poseDir;
        if (r == 2 && model == 3 && t < .5f)
            feet.y -= sinf(2 * PI * t) * h * .18f;
    } else if (u->moving > 0) {
        r = 0;
        f = (int)(u->stride * 6) % 6;
    }
    if (u->kind == HERO && u->pose == POSE_ATTACK && u->anim > 0 && u->moving > 0) {
        /* Keep the authored upper-body swing (including the weapon and its
           contact frame). Flex the same painting below the knees instead of
           cutting in legs from a differently poised sprite. */
        float scale = h*.94f/height_for(model);
        int pivot = pivot_for(model,r*6+f), flip = dir < 0;
        float x = feet.x-(flip?160-pivot:pivot)*scale, y=feet.y-157*scale;
        float sx=160.f*f, sy=160.f*((model%3)*6+(u->team==1?3:0)+r);
        float knee=157.f-height_for(model)*.32f;
        float gait=sinf(TAU*u->stride);
        int atlas=sheet_for(model);
        art(atlas,x,y,160*scale,knee*scale,sx,sy,160,knee,alpha,flip);
        for(int j=0;j<8;j++){
            float a=knee+(160-knee)*j/8, b=knee+(160-knee)*(j+1)/8;
            float bend=gait*(j+.5f)*(j+.5f)/64.f;
            float width=(160+16*bend)*scale, drift=dir*3*bend*scale;
            art(atlas,x+(160*scale-width)*.5f+drift,y+a*scale,width,(b-a)*scale,
                sx,sy+a,160,b-a,alpha,flip);
        }
    } else motion_frame(model, u->team, r, f, dir, feet, h, alpha);
}
/* Starburst and directional particles use stable seeds; never touch the simulation RNG. */
static void glint(V p, float size, uint32_t c, float a) {
    float q[] = {p.x,
                 p.y - size,
                 p.x + size * .19f,
                 p.y - size * .2f,
                 p.x + size * .7f,
                 p.y,
                 p.x + size * .17f,
                 p.y + size * .15f,
                 p.x,
                 p.y + size,
                 p.x - size * .17f,
                 p.y + size * .15f,
                 p.x - size * .7f,
                 p.y,
                 p.x - size * .19f,
                 p.y - size * .18f};
    poly(q, 8, c, a);
}
static void scatter(V p, float radius, float t, int count, uint32_t c, float z) {
    for (int i = 0; i < count; i++) {
        float ang = TAU * seed(i + 5), v = radius * (.35f + .65f * seed(i + 19)),
              d = (1 - (1 - t) * (1 - t)) * v;
        float x = p.x + cosf(ang) * d, y = p.y + sinf(ang) * d * .76f - 19 * z * sinf(PI * t);
        line(x - cosf(ang) * 9 * z * (1 - t), y - sinf(ang) * 6 * z * (1 - t), x, y, c, (1 - t) * .9f,
             1.8f * z);
    }
}
static void rune(V a, float r, uint32_t c, float alpha) {
    oval(a.x, a.y, r, r, c, alpha * .065f, 1, 0);
    oval(a.x, a.y, r, r, c, alpha * .80f, 0, 1.6f);
    for (int j = 0; j < 4; j++) {
        float ang = j * PI * .5f;
        line(a.x + cosf(ang) * (r - 8), a.y + sinf(ang) * (r - 8), a.x + cosf(ang) * (r + 3),
             a.y + sinf(ang) * (r + 3), c, alpha, 2);
    }
}
static void arrows(V a, float r, float z, float t, int embedded) {
    for (int i = 0; i < 16; i++) {
        float ang = i * 2.399963f, rad = r * .90f * sqrtf((i + .5f) / 16.f);
        V target = add(a, vec(cosf(ang) * rad, sinf(ang) * rad));
        if (!embedded) {
            float k = sat((t - .58f - seed(i + 61) * .13f) / .29f);
            if (k <= 0)
                continue;
            float y = (1 - k) * 132 * z, x = (1 - k) * 48 * z;
            effect_stamp(1, target.x + x + 5 * z, target.y - y - 17 * z, 49 * z, 49 * z, .34f,
                         .52f + .42f * k);
            if (k > .96f)
                oval(target.x, target.y, 6 * z, 2.5f * z, 0xa1f1ae, .7f, 0, 1);
        } else {
            effect_stamp(1, target.x + 4 * z, target.y - 13 * z, 35 * z, 35 * z, .34f, .87f * fade(t, .19f));
        }
    }
}
void paint_flame_wave(const Shot *s, V p, float z) {
    float angle = atan2f(s->v.y, s->v.x), k = sat(1 - s->life / .62f), alpha = fade(k, .90f);
    V dir = norm(s->v);
    for (int j = 2; j > 0; j--) {
        float trail = j * 22 * z;
        effect_stamp(0, p.x - dir.x * trail, p.y - 19 * z - dir.y * trail, 132 * z, 148 * z, angle,
                     .13f * alpha);
    }
    effect_stamp(0, p.x, p.y - 19 * z, (120 + 18 * sinf(k * PI)) * z, 153 * z, angle, alpha);
    for (int j = 0; j < 7; j++) {
        float w = fmodf(k * 2.3f + seed(j + 16), 1), side = (seed(j + 40) - .5f) * 85 * z;
        V spark = {p.x - dir.x * w * 110 * z - dir.y * side,
                   p.y - 18 * z - dir.y * w * 110 * z + dir.x * side};
        oval(spark.x, spark.y, (2.6f - 1.6f * w) * z, (2.6f - 1.6f * w) * z, 0xffc276, (1 - w) * alpha, 1, 0);
    }
}
/* Draw in the projectile's own basis, so even a vertical shot keeps its
   arrowhead, crest or brush nib pointed along the real swept collision. */
void paint_roster_shot(int role,const Shot *s,V p,float z) {
    V d=mul(norm(s->v),z), n=vec(-d.y,d.x);
    float flight=dist(s->start,s->p);
    uint32_t c=s->color;
    if(role==5){
        V last=add(p,mul(d,9));
        for(int j=0;j<6;j++){
            V tip=add(sub(p,mul(d,j*7.f)),mul(n,sinf(j*3.5f+flight*.07f)*3.5f));
            line(last.x,last.y,tip.x,tip.y,c,.76f,5*z);
            line(last.x,last.y,tip.x,tip.y,0xeceaff,.97f,1.5f*z);last=tip;
        }
    } else if(role==6){
        for(int j=0;j<2;j++){
            V last=p;
            for(int k=0;k<=12;k++){
                float a=(k-6)*.19f;
                V pt=add(p,add(mul(d,cosf(a)*12-11*j),mul(n,sinf(a)*(23-j*4))));
                if(k)line(last.x,last.y,pt.x,pt.y,j?c:0xc8fff3,.86f,(j?1.6f:3)*z);
                last=pt;
            }
        }
    } else if(role==7){
        glow(p.x,p.y,17*z,15*z,0xff8b38,.84f);
        oval(p.x,p.y,8*z,8*z,0x92411b,1,1,0);
        oval(p.x,p.y,7*z,7*z,0xffca7a,.98f,0,2*z);
        for(int k=0;k<6;k++){
            V v=add(sub(p,mul(d,8+5*k)),mul(n,sinf(k*2+flight*.07f)*4));
            oval(v.x,v.y,(3-k*.32f)*z,(3-k*.32f)*z,0xffa942,1-k*.12f,1,0);
        }
    } else if(role==8){
        V tail=sub(p,mul(d,25)), l=add(sub(p,mul(d,9)),mul(n,4)),r=sub(sub(p,mul(d,9)),mul(n,4));
        line(tail.x,tail.y,p.x,p.y,c,.88f,2*z);
        float q[]={p.x,p.y,l.x,l.y,r.x,r.y};poly(q,3,0xe5faff,1);
    } else {
        V last=add(p,mul(d,6));
        for(int k=0;k<12;k++){
            V tip=add(sub(p,mul(d,2.8f*k)),mul(n,sinf(flight*.045f+k*.58f)*k*.55f));
            float width=(1+6*sinf((k+1)*PI/13))*z;
            line(last.x,last.y,tip.x,tip.y,0xc9d9ca,.85f,width+2*z);
            line(last.x,last.y,tip.x,tip.y,0x233536,1,width);last=tip;
        }
    }
}
static V orbit(V p, float a, float r, float aspect) {
    return vec(p.x + cosf(a) * r, p.y + sinf(a) * r * aspect);
}

/* Keep the outside edge of a warning exactly on the simulation circle. The
   spinning accents live inside it, not on the ellipse used for shadows. */
static void seal_floor(const Fx *f, V p, float r, float z, float t, int cast) {
    uint32_t c = f->color;
    int multi = f->n == 6 || f->n == 7 || f->n == 9;
    if (cast) {
        rune(p, r, teamColor[f->team], (multi ? .44f : .68f) + .22f * t);
        float angle = f->seal.index * 1.7f + t * 2.4f;
        float rad = r * (.5f + .46f * ease(t));
        oval(p.x, p.y, rad, rad, c, .22f + .25f * t, 0, z);
        for (int k = 0; k < 3; k++) {
            float a = angle + k * TAU / 3;
            V last = orbit(p, a, rad, 1);
            glint(last, (3 + 2 * t) * z, 0xffedd0, .9f);
            for (int j = 1; j <= 7; j++) {
                V pt = orbit(p, a - j * .094f, rad, 1);
                line(last.x, last.y, pt.x, pt.y, c, (8 - j) * .13f, (3.3f - j * .34f) * z);
                last = pt;
            }
        }
    } else {
        float wave = 1 - (1 - t) * (1 - t), rad = r * (.32f + .68f * wave);
        glow(p.x, p.y, r, r * .82f, c, (multi ? .39f : .62f) * (1 - t));
        oval(p.x, p.y, rad, rad * .89f, c, fade(t, .08f) * .74f, 0, z * (4 - 3 * t));
    }
}

static void storm(V p, float r, float z, float t, int cast, int front) {
    float light = cast ? .22f + .62f * t : fade(t, .12f);
    if (!front) {
        /* Crackling spokes close in on the contact point, then crawl out. */
        for (int i = 0; i < 7; i++) {
            float a = i * TAU / 7 + .37f;
            V last = orbit(p, a, r * (cast ? 1 - .92f * t : .05f), .91f);
            for (int j = 1; j <= 7; j++) {
                int key = 17 * i + j + (int)(t * 10) * 117;
                float u = j / 7.f, reach = cast ? 1 - t * (.92f - u * .84f) : .06f + u * (.65f + .28f * t);
                V next = orbit(p, a + (seed(key) - .5f) * .33f, r * reach, .91f);
                line(last.x, last.y, next.x, next.y, 0x6630df, light * .56f, 5 * z);
                line(last.x, last.y, next.x, next.y, 0xf4e4ff, light, (1.8f - .7f * u) * z);
                last = next;
            }
        }
        return;
    }
    float h = r * 2.56f;
    if (cast) {
        float strike = ease((t - .67f) / .33f);
        glow(p.x, p.y, r * .53f, r * .31f, 0x9d6aff, light);
        if (strike > 0)
            element_stamp(E_BOLT, p.x, p.y - h * (1.23f - .86f * strike),
                          r * (1.2f + .38f * strike), h, 0, strike);
        return;
    }
    float bolt = .94f * fade(t, .18f);
    glow(p.x, p.y - h * .31f, r * .6f, h * .76f, 0x8d50ff, .84f * light);
    element_stamp(E_BOLT, p.x, p.y - h * .37f, r * (1.8f - .45f * t), h, 0, bolt);
    /* One displaced after-strike, not repeated full-frame flashes. */
    float echo = sat((t - .18f) / .45f);
    if (echo > 0 && echo < 1)
        element_stamp(E_BOLT, p.x + h * .066f, p.y - h * .31f, -r * 1.31f, h * .87f,
                      .20f, sinf(PI * echo) * .83f);
    glow(p.x, p.y, r, 26 * z, 0xe8d5ff, light);
    scatter(p, r, t, 19, 0xf4e8ff, z);
}

/* Three independently timed wavefronts, each advancing along the actual aim.
   The foamy crest stays behind the target; the spray passes in front. */
static void tide(const Fx *f, V p, float r, float z, float t, int cast, int front) {
    V d = f->seal.direction, side = vec(-d.y, d.x);
    float s = d.x < 0 ? -1 : 1, phase = f->seal.index;
    float rise = cast ? ease(1 - f->life / .32f) : 1, fall = cast ? 0 : ease(t * 1.35f);
    float a = rise * (1 - fall);
    if (a <= 0)
        return;
    V foot = add(p, mul(d, r * ((rise - 1) * .58f + fall * .70f)));
    if (!front) {
        float h = r * (.55f + .82f * rise + .14f * phase) * (1 - .65f * fall);
        glow(foot.x, foot.y - h * .22f, r, h * .84f, 0x14eacb, .48f * a);
        element_stamp(E_WAVE, foot.x - s * r * .13f, foot.y - h * .28f,
                      s * r * (1.38f + rise * .42f), h, s * d.y * .38f, a);
        return;
    }
    for (int j = 0; j < 2; j++) {
        V last = foot;
        for (int i = 0; i <= 22; i++) {
            float u = i / 11.f - 1;
            V v = add(foot, add(mul(side, u * r * .89f), mul(d, (.29f - u * u * .39f - .12f * j) * r)));
            v.y -= (.04f + .06f * sinf(6 * u + 2 * phase + fall * 4)) * r;
            if (i)
                line(last.x, last.y, v.x, v.y, j ? 0x67efeb : 0xe3fff5, (1 - u * u) * a, (3 - j) * z);
            last = v;
        }
    }
    for (int i = 0; i < 13; i++) {
        float u = seed(i + 61) * 2 - 1, k = cast ? rise * .38f : .38f + .62f * t;
        V q = add(foot, add(mul(side, u * r * .91f), mul(d, r * k * seed(i + 47))));
        q.y -= sinf(k * PI) * r * (.25f + seed(i + 4) * .58f);
        oval(q.x, q.y, z * 1.8f, z * 2.7f, 0xd2fffa, a, 1, 0);
        if (i % 5 == 0)
            glint(q, 5 * z, 0xffedad, a);
    }
}

static void furnace(const Fx *f, V p, float r, float z, float t, int cast, int front) {
    float phase = f->seal.index * TAU / 3, light = cast ? .34f + .56f * t : fade(t, .25f);
    if (!front) {
        /* Eight groups of short, broken gold strokes make the furnace dial. */
        float angle = phase + (cast ? t : 1 + t * .43f);
        for (int i = 0; i < 8; i++) {
            float a = angle + i * TAU / 8;
            for (int j = 0; j < 3; j++) {
                float rad = r * (.68f + .05f * j);
                V l = orbit(p, a - .115f, rad, .78f), m = orbit(p, a, rad, .78f),
                  h = orbit(p, a + .115f, rad, .78f);
                if (i & (1 << j)) {
                    line(l.x, l.y, m.x * .67f + l.x * .33f, m.y * .67f + l.y * .33f, 0xffc057, light, 2*z);
                    line(h.x, h.y, m.x * .67f + h.x * .33f, m.y * .67f + h.y * .33f, 0xffc057, light, 2*z);
                } else line(l.x, l.y, h.x, h.y, 0xffdc82, light, 2*z);
            }
        }
        if (!cast) {
            float w = r * (1.21f + .71f * ease(t * 3.6f));
            glow(p.x, p.y, w * .64f, w * .45f, 0xff5e13, light);
            element_stamp(E_LOTUS, p.x, p.y - w * .21f, w, w * (.89f - .36f * t),
                          (phase - 2) * .10f, light);
        }
    } else if (cast) {
        /* The three elixirs hang together briefly, then plunge in sequence. */
        float fall = ease(1 - f->life / .32f), size = (33 + t * 32) * z, a = ease(t * 5);
        V ball = orbit(p, phase + 1.7f * t, (1 - fall) * r * .55f, .49f);
        ball.y -= (1 - fall) * r * 1.56f;
        glow(ball.x, ball.y, size, size, 0xff7b1f, a * .85f);
        for (int j = 0; j < 7; j++) {
            float u = fmodf(seed(j + 10) + 2 * t, 1);
            glint(vec(ball.x + sinf(phase + 5 * u + j) * size * .27f, ball.y - size * u),
                  (1 - u) * 4 * z, 0xffdd7d, a);
        }
        element_stamp(E_ELIXIR, ball.x, ball.y, size, size, phase + t * 3.7f, a);
    } else {
        glow(p.x, p.y, r * .7f, 12 * z, 0xffec95, light);
        for (int i = 0; i < 13; i++) {
            float h = r * (.44f + .74f * seed(i + 61)) * sinf(PI * t);
            V v = orbit(p, i * 2.4f + phase + t * .8f, r * (.12f + .78f * t), .56f);
            v.y -= h;
            line(v.x, v.y, v.x + 3 * z, v.y + 10 * z * (1 - t), 0xff8d23, light, 2.5f * z);
            glint(v, (2 + 3 * seed(i)) * z, 0xffeb92, light);
        }
    }
}

static void frost(V p, float r, float z, float t, int cast, int front) {
    float light = cast ? .52f + .40f * t : fade(t, .32f), bloom = cast ? ease(t) : 1;
    if (!front) {
        float rad = r * (.18f + .71f * bloom);
        glow(p.x, p.y, r, r, 0x369bff, light * .57f);
        for (int i = 0; i < 6; i++) {
            float a = i * TAU / 6 + .52f + .57f * (bloom - 1);
            V tip = orbit(p, a, rad, .87f), joint = orbit(p, a, rad * .53f, .87f);
            line(p.x, p.y, tip.x, tip.y, 0x92dcff, light * .47f, 5 * z);
            line(p.x, p.y, tip.x, tip.y, 0xf5fdff, light, 1.3f * z);
            for (int k = -1; k <= 1; k += 2) {
                V v = orbit(p, a + k * .25f, rad * .72f, .87f);
                line(joint.x, joint.y, v.x, v.y, 0xc8f4ff, light, 2.4f * z);
            }
            glint(tip, (3 + 4 * bloom) * z, 0xefffff, light);
        }
        if (!cast) {
            float rise = ease(.27f + t * 6);
            float h = r * rise * (1.41f - .34f * t);
            element_stamp(E_FROST, p.x, p.y - h * .37f, r * (1.0f + .63f * rise), h, 0, light * rise);
        }
        return;
    }
    if (!cast) {
        for (int k = -1; k <= 1; k += 2) {
            float rise = ease((t - (k + 1) * .023f) * 4.6f);
            float h = r * rise * (.78f - .20f * t);
            element_stamp(E_FROST, p.x + k * r * .56f, p.y + .3f * r - h * .34f, k * r * (.39f+.5f*rise),
                          h, k * .45f, light * rise);
        }
        scatter(p, r, t, 14, 0xb2eeff, z);
    }
    for (int j = 0; j < 17; j++) {
        float u = cast ? (1 - t) : t, a = j * 2.4f + u * .69f;
        V tip = orbit(p, a, r * (.36f + .67f * u) * (.57f + .55f * seed(j)), .78f);
        tip.y -= r * (.56f + seed(j + 83) * .64f) * (cast ? 1 - t : sinf(PI * t));
        glint(tip, (3 + seed(j + 44) * 4.3f) * z, 0xf0ffff, light);
    }
}

/* Only the segment about to hit carries the head. Each stamp hands it off to
   its successor at the real hit point; the last one curls up and evaporates. */
static void ink_path(const Fx *f, V p, V prev, float r, float z, float t, int cast, int front) {
    int index = f->seal.index;
    V d = f->seal.direction;
    float light = cast ? .32f + t * .6f : fade(t, .17f);
    if (!front) {
        V last = prev;
        if (cast) {
            float w = (1 + 6 * t * t) * z;
            for (int i = 1; i <= 12; i++) {
                float u = i / 12.f;
                V q = add(prev, mul(sub(p, prev), u));
                q = add(q, mul(vec(-d.y, d.x), 6 * z * sinf(PI * u)));
                line(last.x, last.y, q.x, q.y, 0xe7f5cf, light * .7f, w + 2 * z);
                line(last.x, last.y, q.x, q.y, 0x12252a, light, w);
                last = q;
            }
        }
        /* Press down the brush, then break the stroke into ink droplets. */
        float stroke[48*2];
        for (int j = 0; j <= 23; j++) {
            float u = j / 23.f, a = u * 5.3f + index * 1.4f + (cast ? t : 1 + t * .72f);
            float rad = r * (.60f + .19f * u) * (cast ? 1 - .26f * t : .74f + .5f * t);
            float w = z * (.4f + (cast ? 3.7f : 10) * sinf(PI * u) * (.7f + .4f * seed(j)));
            V inner = orbit(p, a, rad - w, .75f), outer = orbit(p, a, rad + w, .75f);
            if (j) line(last.x, last.y, outer.x, outer.y, 0xe6edcd, light * .88f, 2 * z);
            stroke[j*2] = inner.x; stroke[j*2+1] = inner.y;
            stroke[94-j*2] = outer.x; stroke[95-j*2] = outer.y;
            last = outer;
        }
        poly(stroke, 48, 0x10212a, light);
        if (!cast) {
            for (int j = 0; j < 11; j++) {
                V v = orbit(p, j * 2.4f + index, r * (.34f + .85f * ease(t * 2)) * seed(j + 12), .87f);
                float b = z * (2 + 4 * seed(j + 33)) * (1 - t);
                oval(v.x, v.y, b, b * .75f, 0x142329, light, 1, 0);
            }
        }
        return;
    }
    float span = index ? INK_INTERVAL : f->total;
    if ((cast && f->life > span) || (!cast && index != 4))
        return;
    float u = cast ? sat(1 - f->life / span) : t, phase = cast ? index + u : 5 + u;
    float appear = index ? 1 : ease(u * 1.6f);
    V head = cast ? add(prev, mul(sub(p, prev), u)) : add(p, mul(d, r * .31f * ease(t * 3)));
    head.y -= z * (32 + 9 * sinf(phase * 2) + (cast ? 0 : 94 * ease(t)));
    float flip = d.x < 0 ? -1 : 1;
    float a = atan2f(d.y * flip, d.x * flip) + flip * (.105f * sinf(phase * 2) - (cast ? 0 : t * .9f));
    float w = z * (94 + 154 * appear), h = w * (.66f + .075f * cosf(phase * 3));
    V center = add(head, vec(-flip * w * .39f * cosf(a) - h * .18f * sinf(a),
                              -flip * w * .39f * sinf(a) + h * .18f * cosf(a)));
    float opacity = cast ? appear : fade(t, .09f);
    glow(center.x, center.y, w * .62f, h * .69f, 0xd1efdc, .66f * opacity);
    element_stamp(E_DRAGON, center.x, center.y, w * flip, h, a, opacity);
    glint(head, 5 * z, 0xffcd64, opacity);
}

void paint_ultimate(const Fx *f, V a, V b, float z, int front) {
    float t = sat(1 - f->life / f->total), r = f->size * z;
    int cast = f->kind == FX_ULT_CAST;
    uint32_t col = f->color, team = teamColor[f->team];
    if (f->n >= 5) {
        if (!front)
            seal_floor(f, a, r, z, t, cast);
        switch (f->n) {
        case 5: storm(a, r, z, t, cast, front); break;
        case 6: tide(f, a, r, z, t, cast, front); break;
        case 7: furnace(f, a, r, z, t, cast, front); break;
        case 8: frost(a, r, z, t, cast, front); break;
        case 9: ink_path(f, a, b, r, z, t, cast, front); break;
        }
    } else if (f->n == 0) { // Vermilion: overhead draw, then a travelling fire crescent.
        float ang = atan2f(b.y - a.y, b.x - a.x);
        if (cast && front) {
            V hand = {a.x + cosf(ang) * 19 * z, a.y - 54 * z + sinf(ang) * 15 * z};
            glint(hand, (4 + 15 * t) * z, 0xffdc86, .35f + .64f * t);
        } else if (!cast && !front) {
            effect_stamp(5, a.x, a.y, r * (1.2f + t), r * (.76f + .4f * t), ang, fade(t, .21f) * .86f);
        } else if (!cast && front)
            scatter(a, r, t, 13, 0xffbc66, z);
    } else if (f->n == 1) { // Jade: skyward release, feather seal and staggered arrow shafts.
        if (!front) {
            if (cast)
                rune(a, r, team, .82f);
            effect_stamp(6, a.x, a.y, r * 2, r * 1.7f, 0, cast ? .53f + .34f * t : fade(t, .12f) * .8f);
            if (!cast)
                oval(a.x, a.y, r * (.52f + .52f * t), r * (.52f + .52f * t), col, (1 - t) * .75f, 0, 2 * z);
        } else {
            arrows(a, r, z, t, !cast);
            if (!cast)
                scatter(a, r, t, 12, 0xc3fcab, z);
        }
    } else if (f->n == 2) { // Lunar: fixed orbital seal, one falling comet, then a broken star.
        if (!front) {
            if (cast)
                rune(a, r, team, .77f);
            effect_stamp(7, a.x, a.y, r * (1.85f + .12f * t), r * (1.85f + .12f * t), .25f * t,
                         cast ? .45f + .43f * t : fade(t, .16f) * .8f);
        } else if (cast) {
            float fall = t * t;
            float x = a.x + (1 - fall) * 128 * z, y = a.y - (1 - fall) * 232 * z;
            /* The luminous head is at the lower-left of the texture, not its centre. */
            float w = (62 + 95 * t) * z;
            effect_stamp(2, x + w * .26f, y - w * .24f, w, w, 0, .38f + .62f * t);
        } else {
            glint(a, r * .69f * (1 - t), 0xf5dcff, fade(t, .12f) * .85f);
            oval(a.x, a.y, r * (.16f + .88f * ease(t)), r * (.16f + .88f * ease(t)), 0xd8aaff, (1 - t) * .9f,
                 0, (5 - 3 * t) * z);
            scatter(a, r, t, 22, 0xe4b5ff, z);
        }
    } else if (f->n == 3) { // Mountain: shield lift, grounded cracks and a rising wall of stone.
        if (cast && !front) {
            rune(b, r, team, .31f + .45f * t);
            effect_stamp(8, b.x, b.y, r * (1 + t * .5f), r * (1 + t * .5f), 0, t * .46f);
        } else if (!cast && !front) {
            effect_stamp(8, a.x, a.y, r * (1.53f + .48f * ease(t * 3)), r * (1.43f + .47f * ease(t * 3)), 0,
                         fade(t, .48f));
            oval(a.x, a.y, r * (.20f + .80f * ease(t * 2)), r * (.20f + .80f * ease(t * 2)), 0xecc87c,
                 fade(t, .12f) * .75f, 0, 2 * z);
        } else if (!cast && front) {
            for (int j = 0; j < 7; j++) {
                float ang = j * TAU / 7 + .2f, part = sat((t - (j % 3) * .035f) / .24f);
                float h = (55 + 35 * seed(j + 99)) * z * ease(part);
                V v = {a.x + cosf(ang) * r * .67f, a.y + sinf(ang) * r * .67f};
                effect_stamp(3, v.x, v.y - h * .39f, 88 * z, h, cosf(ang) * .22f, fade(t, .41f));
            }
            scatter(a, r, t, 13, 0xffcc7c, z);
        }
    } else { // Night: silhouettes left along the actual dash, then a crossing double-cut.
        if (cast && !front) {
            effect_stamp(9, a.x, a.y, 90 * z, 48 * z, 0, .39f + .37f * t);
        } else if (!cast && !front) {
            effect_stamp(9, a.x, a.y, r * 1.48f, r * .83f, 0, fade(t, .27f) * .76f);
            for (int j = 0; j < 3; j++) {
                V ghost = add(b, mul(sub(a, b), j * .28f + .08f));
                motion_frame(4, f->team, 2, 1 + j, a.x >= b.x ? 1 : -1, ghost, 83 * z,
                             (.16f + .07f * j) * fade(t, .12f));
            }
        } else if (!cast && front) {
            float grow = .70f + .39f * ease(t * 3);
            effect_stamp(4, a.x, a.y - 28 * z, r * 1.7f * grow, r * 1.5f * grow, -.11f, fade(t, .29f));
            scatter(a, r * .88f, t, 12, 0x94edff, z);
        }
    }
}
/* A layered fountain arrival: a grounded, rotating seal beneath the feet,
   shafts of light behind the body and a small spiral of motes in front. */
void paint_gate(V a, float z, float t, float scale, int front, int channel) {
    t = sat(t);
    float gain = channel ? (.38f + .55f * t) : (.32f + .68f * ease(t / .13f)) * fade(t, .46f);
    if (gain < .005f)
        return;
    float r = (channel ? 30 + 12 * t : 36 + 12 * ease(t * 3)) * z * scale;
    float h = (channel ? 90 + 141 * t : 211 + 54 * (1 - ease(t * 2.8f))) * z * scale;
    float phase = channel ? t * TAU * 2 : t * TAU * .67f;
    if (!front) {
        oval(a.x, a.y, r * 1.29f, r * .53f, 0x2b7dda, gain * .20f, 1, 0);
        oval(a.x, a.y, r, r * .41f, 0x8cefff, gain * .88f, 0, 2.2f * z);
        oval(a.x, a.y, r * .84f, r * .34f, 0x6db9ff, gain * .71f, 0, 1.2f * z);
        for (int i = 0; i < 12; i++) {
            float q = phase + i * TAU / 12, c = cosf(q), s = sinf(q);
            line(a.x + c * r * .88f, a.y + s * r * .36f, a.x + c * r * 1.08f, a.y + s * r * .44f, 0xd4ffff,
                 gain * .9f, 1.4f * z);
        }
        /* Cobalt outer veil, cyan shaft, and white core. Split the top
           and bottom fades: the bright section is above the body, too. */
        for (int j = 0; j < 4; j++) {
            float w = r * (.79f - .155f * j), shoulder = .69f * h;
            uint32_t hue = j < 2 ? 0x338cff : 0x81efff;
            float strength = (.13f + j * .048f) * gain;
            gradient(a.x - w, a.y - h, 2 * w, h - shoulder, hue, 0, hue, strength, 1);
            gradient(a.x - w, a.y - shoulder, 2 * w, shoulder, hue, strength, 0x52cfff, strength * .88f, 1);
        }
        for (int j = 0; j < 7; j++) {
            float dx = r * (j - 3) * .236f, v = (.78f + .22f * seed(j + 88)) * h;
            float base = a.y + r * .12f * cosf(j * 1.3f);
            float w = (j == 3 ? 2.7f : 1.15f) * z * scale;
            gradient(a.x + dx - w, base - v, 2 * w, v * .29f, 0x98efff, 0, 0xaffaff, gain * .77f, 1);
            gradient(a.x + dx - w, base - v * .71f, 2 * w, v * .71f, 0xaffaff, gain * .77f, 0xcbffff,
                     gain * .36f, 1);
        }
        if (!channel) {
            float arrival = ease(t / .44f), head = a.y - h * (1 - arrival);
            glint(vec(a.x, head), (8 + 6 * (1 - arrival)) * z * scale, 0xecffff, gain * (1 - arrival));
            line(a.x - 13 * z * scale, head, a.x + 13 * z * scale, head, 0xb2faff, gain * (1 - arrival),
                 1.2f * z);
        }
        if (!channel) {
            float pulse = ease(t * 2.7f);
            oval(a.x, a.y, (.3f + 1.18f * pulse) * r, (.3f + 1.18f * pulse) * r * .42f, 0xaaeaff,
                 gain * (1 - pulse), 0, 3 * z);
        }
    } else {
        for (int j = 0; j < 11; j++) {
            float k = fmodf((channel ? t * 2.7f : t * 1.2f) + seed(j + 42), 1);
            float th = phase + k * 3.8f + j * 2.4f;
            float x = a.x + cosf(th) * r * (.55f + .23f * k), y = a.y - h * k + sinf(th) * 8 * z;
            float a1 = sinf(PI * k) * gain;
            line(x, y - 6 * z, x, y + 3 * z, 0xa4e5ff, a1 * .88f, 1.15f * z);
            if (j % 3 == 0)
                glint(vec(x, y), 3.8f * z, 0xe4ffff, a1);
        }
    }
}
void paint_stone_tell(const Unit *u, V feet, V a, float z) {
    float elapsed = STONE_CONTACT - u->releaseIn;
    float k = sat(elapsed / STONE_CONTACT), r = STONE_RADIUS * z;
    int locked = elapsed >= STONE_TRACK;
    uint32_t c = locked ? 0xff815c : 0xffce72;
    oval(a.x, a.y, r, r, c, locked ? .18f : .105f, 1, 0);
    oval(a.x, a.y, r, r, 0x392c2b, .76f, 0, 4 * z);
    oval(a.x, a.y, r, r, c, .96f, 0, 1.8f * z);
    float inner = r * (1 - k);
    oval(a.x, a.y, inner, inner, 0xffdec1, .86f, 0, 1.65f * z);
    for (int i = 0; i < 4; i++) {
        float q = (i + .5f) * PI * .5f, dx = cosf(q), dy = sinf(q);
        line(a.x + dx * (r - 6 * z), a.y + dy * (r - 6 * z), a.x + dx * (r + 4 * z), a.y + dy * (r + 4 * z),
             c, .96f, 2.2f * z);
    }
    V d = norm(sub(a, feet));
    line(feet.x, feet.y, a.x - d.x * r, a.y - d.y * r, c, .58f, 1.5f * z);
    glint(a, (locked ? 7 : 4) * z, 0xffe4a6, .96f);
}
void paint_stone_hit(V a, float z, float t) {
    t = sat(t);
    float r = STONE_RADIUS * z, s = r * (.42f + .72f * ease(t * 2.3f));
    effect_stamp(8, a.x, a.y, 2 * s, 1.62f * s, 0, fade(t, .45f) * .96f);
    oval(a.x, a.y, s, s * .76f, 0xffcb7b, 1 - t, 0, (3.4f - 2 * t) * z);
    for (int j = 0; j < 8; j++) {
        float q = TAU * j / 8 + .25f, d = r * (.4f + .73f * t);
        V p = {a.x + cosf(q) * d, a.y + sinf(q) * d * .73f - sinf(t * PI) * (10 + 10 * seed(j + 3)) * z};
        float h = (3 + 3 * seed(j + 7)) * z * (1 - t);
        float pts[] = {p.x - h,        p.y,           p.x,           p.y - h * 1.5f,
                       p.x + h * 1.1f, p.y - h * .4f, p.x + h * .4f, p.y + h};
        poly(pts, 4, 0xe4b07e, 1 - t);
    }
}
void paint_coins(const Fx *f, V a, V target, float z) {
    float t = sat(1 - f->life / f->total), scale = f->size * z;
    int count = f->n < 10 ? 3 : f->n >= 100 ? 9 : 6;
    for (int i = 0; i < count; i++) {
        float k = sat((t - i * .012f) / (.99f - i * .012f));
        float q = TAU * (i * .618034f + seed(f->n) * .23f);
        V arc = vec(cosf(q) * (23 + 14 * seed(i + 13)) * scale, sinf(q) * 19 * scale);
        V start = add(a, vec(0, -10 * z));
        float spread = ease(k / .41f);
        V point = add(start, mul(arc, spread));
        point.y -= (14 + 26 * seed(i + 67)) * scale * sinf(PI * sat(k / .52f));
        float take = ease((k - .48f) / .52f);
        point = add(point, mul(sub(target, point), take));
        point.y -= sinf(PI * take) * 29 * scale;
        float alpha = (.36f + .64f * ease(k / .08f)) * fade(k, .90f);
        float ry = (4.6f + seed(i + 21) * 1.25f) * scale;
        float rx = ry * (.26f + .74f * fabsf(cosf((k * 2.1f + seed(i + 8)) * TAU)));
        if (take > .03f && take < .95f) {
            V d = norm(sub(target, point));
            line(point.x - d.x * 9 * scale, point.y - d.y * 9 * scale, point.x, point.y, 0xffbf45,
                 alpha * .55f, 1.7f * scale);
        }
        oval(point.x + .7f * scale, point.y + 1.1f * scale, rx + scale, ry + scale, 0x804512, alpha, 1, 0);
        oval(point.x, point.y, rx, ry, 0xffcb4f, alpha, 1, 0);
        oval(point.x, point.y, rx * .73f, ry * .75f, 0xffee98, alpha, 0, .85f * scale);
        box(point.x - rx * .24f, point.y - ry * .23f, rx * .48f, ry * .46f, 0xa6601f, alpha);
        if (i % 3 == 0)
            glint(vec(point.x - rx * .50f, point.y - ry * .62f), 3.2f * scale, 0xfff8c8, alpha);
    }
}
void paint_coin_amount(const Fx *f, V a, V target, float z) {
    float t = sat(1 - f->life / f->total), scale = f->size * z;
    wchar_t b[20];
    swprintf(b, 20, L"+%d", f->n);
    float y = a.y - (36 + 22 * ease(t)) * z, alpha = fade(t, .74f);
    a.x += (target.x > a.x ? -38 : 38) * scale;
    label(b, a.x - 51, y + 1, 102, 24, 18, 0x4a3018, alpha, F_BOLD, 1);
    label(b, a.x - 52, y, 102, 24, 18, 0xffdf71, alpha, F_BOLD, 1);
}

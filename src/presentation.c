/* Match bookends: all positions below are in the same 1280x720 virtual viewport as the HUD. */
#include "presentation.h"
#include "draw.h"
#include <math.h>
#define TAU 6.283185307f
#define GOLD 0xf2cd87
#define PAPER 0xfff2d7
static float sat(float v) {
    return fminf(1, fmaxf(0, v));
}
static float ease(float v) {
    v = sat(v);
    return v * v * (3 - 2 * v);
}
static float hash(int i) {
    unsigned n = (unsigned)(i + 71) * 747796405u + 2891336453u;
    n = ((n >> ((n >> 28) + 4)) ^ n) * 277803737u;
    return ((n >> 22) ^ n) / 4294967296.f;
}
static void star(float x, float y, float r, unsigned c, float a) {
    float p[] = {x, y - r * 1.4f, x + r * .21f, y - r * .20f, x + r, y, x + r * .2f, y + r * .2f,
                 x, y + r * 1.4f, x - r * .2f,  y + r * .2f,  x - r, y, x - r * .2f, y - r * .2f};
    poly(p, 8, c, a);
}
static void corners(float x, float y, float w, float h, unsigned color, float a) {
    for (int j = 0; j < 4; j++) {
        float dx = j % 2 ? -1 : 1, dy = j / 2 ? -1 : 1, px = x + (dx < 0 ? w : 0), py = y + (dy < 0 ? h : 0);
        float pts[] = {px,          py,          px + dx * 18, py, px + dx * 8,
                       py + 2 * dy, px + dx * 2, py + 8 * dy,  px, py + 18 * dy};
        poly(pts, 5, color, a);
    }
}
static V along(float u, float x, float y, float w, float h) {
    float d = fmodf(u + 4 * (w + h), 2 * (w + h));
    if (d < w)
        return vec(x + d, y);
    if ((d -= w) < h)
        return vec(x + w, y + d);
    if ((d -= h) < w)
        return vec(x + w - d, y + h);
    return vec(x, y + h - (d - w));
}
static void liquid_gold(float x, float y, float w, float h, float t) {
    for (int k = 0; k < 2; k++) {
        float head = t * 245 + (w + h) * k;
        for (int j = 0; j < 32; j++) {
            float a = 1 - j / 32.f;
            V p = along(head - j * 2.5f, x, y, w, h), q = along(head - (j + 1) * 2.5f, x, y, w, h);
            line(p.x, p.y, q.x, q.y, 0xffa030, a * .28f, 7);
            line(p.x, p.y, q.x, q.y, 0xffe797, a, 1.2f + 2 * a);
        }
        V p = along(head, x, y, w, h);
        star(p.x, p.y, 5, 0xfff7d3, 1);
    }
}
static void card(const Unit *u, int id, int col, int team, float t) {
    float e = ease((t - col * .075f - team * .15f) / .62f),
          x = 151 + col * 197 + (team ? 1 : -1) * (1 - e) * 68;
    float y = (team ? 422 : 59) + (team ? 1 : -1) * (1 - e) * 122, w = 190, h = 222;
    unsigned accent = id == 0 ? GOLD : team ? 0xd3908a : 0x80d2dc;
    if (!e)
        return;
    box(x - 3, y + 4, w + 6, h + 2, 0x020b12, e * .72f);
    box(x, y, w, h, 0x182731, e);
    portrait(u->role, x + 2, y + 2, w - 4, h - 4, .21f, e);
    gradient(x + 2, y + 2, w - 4, 46, 0x09111c, .50f * e, 0x09111c, 0, 1);
    gradient(x + 2, y + h - 102, w - 4, 100, 0x07121d, 0, team ? 0x291824 : 0x081e29, .99f * e, 1);
    frame(x + .5f, y + .5f, w - 1, h - 1, accent, id == 0 ? 1 : e * .67f, id == 0 ? 2.6f : 1.2f);
    frame(x + 4, y + 4, w - 8, h - 8, accent, e * .32f, 1);
    corners(x + 2, y + 2, w - 4, h - 4, accent, e);
    if (!id) {
        float tag[] = {x + 7, y + 7, x + 61, y + 7, x + 54, y + 29, x + 7, y + 29};
        poly(tag, 4, 0xf1d59b, e);
        label(L"玩家", x + 9, y + 7, 43, 21, 13, 0x332317, e, F_BOLD, 1);
        liquid_gold(x, y, w, h, t);
    }
    label(heroes[u->role].name, x + 14, y + h - 55, w - 28, 35, 27, PAPER, e, F_SERIF, 0);
    label(heroes[u->role].role, x + 16, y + h - 24, w - 30, 17, 12, accent, e, F_UI, 0);
    for (int j = 0; j < 3; j++)
        line(x + w - 22 - j * 5, y + h - 15, x + w - 18 - j * 5, y + h - 21, accent, e * (.8f - j * .18f),
             1.4f);
}
void present_versus(const Game *g, const int slots[10], float t) {
    cover(ART_LANDSCAPE, 0, 0, 1280, 720, .22f, 1);
    box(0, 0, 1280, 720, 0x091827, .87f);
    glow(310, 99, 830, 290, 0x29677e, .60f);
    glow(970, 643, 840, 280, 0x813748, .57f);
    for (int j = 0; j < 45; j++) {
        float k = fmodf(hash(j) * 2 + t * .06f, 1), x = hash(j + 77) * 1320 - 20 + k * 15, y = (1 - k) * 720;
        star(x, y, 1 + hash(j + 134) * 1.2f, j % 3 ? 0x84b8cd : GOLD, .7f * sinf(k * 3.14159f));
    }
    label(L"我 方 阵 容", 151, 13, 250, 35, 20, 0xb4edf2, 1, F_SERIF, 0);
    label(L"苍 澜  /  ALLIES", 871, 17, 258, 28, 13, 0xa6d3d9, 1, F_BOLD, 2);
    label(L"敌 方 阵 容", 151, 655, 258, 35, 20, 0xf3c2b4, 1, F_SERIF, 0);
    label(L"赤 霄  /  RIVALS", 871, 657, 258, 30, 13, 0xdbb3a8, 1, F_BOLD, 2);
    for (int i = 0; i < 10; i++)
        card(&g->u[slots[i]], slots[i], i % 5, i / 5, t);
    float a = ease((t - .34f) / .52f);
    for (int i = 0; i < 2; i++) {
        float side = i ? 1 : -1;
        float dx = 640 + side * 86, edge = dx + side * 407 * a;
        line(dx, 351, edge, 351, GOLD, .64f * a, 1);
        line(dx + side * 11, 355, edge - side * 55, 355, i ? 0xc88376 : 0x74bbce, .5f * a, 1);
        star(dx, 351, 4, GOLD, a);
    }
    float size = 100 + 4 * floorf((1 - a) * 10);
    label(L"VS", 512, 278, 256, 133, size, 0x000b13, a, F_NUM, 1);
    label(L"VS", 510, 274, 256, 133, size, 0xf6d491, a, F_NUM, 1);
    label(L"峡   谷   对   决", 486, 375, 308, 27, 14, 0xf2d7a8, a, F_SERIF, 1);
    box(0, 715, 1280 * sat(t / VS_DURATION), 2, GOLD, .74f);
    box(0, 0, 1280, 720, 0x071321, ease((t - VS_DURATION + .31f) / .31f));
}
static void shard(float x, float y, float r, float angle, unsigned light, unsigned dark, float alpha) {
    float dx = cosf(angle) * r, dy = sinf(angle) * r, nx = -dy * .34f, ny = dx * .34f;
    float p[] = {x - dx, y - dy, x + nx, y + ny, x + dx, y + dy, x - nx * .8f, y - ny * .8f};
    poly(p, 4, dark, alpha);
    float f[] = {x - dx, y - dy, x + nx, y + ny, x + dx * .77f, y + dy * .77f};
    poly(f, 3, light, alpha);
    line(x - dx, y - dy, x + nx, y + ny, 0xfff4da, alpha * .85f, 1);
}
/* Shared cut lines in the original 256px tower sprite. The bright seams
   drawn before impact become the edges of real, independently tumbling art. */
typedef struct {
    int count;
    float points[16];
    float dx, dy, lift, flight, spin;
} Facet;
static const Facet crystal[] = {
    {4, {128,2, 149,43, 131,37, 114,47},                        -158,  31, 90, 1.13f,  4.8f},
    {5, {114,47, 131,37, 123,64, 106,79, 93,65},                  -91, -54, 76,  .94f, -6.1f},
    {6, {131,37, 149,43, 162,65, 145,65, 126,88, 123,64},        162, -26, 95, 1.06f,  5.7f},
    {4, {123,64, 126,88, 116,97, 106,79},                       -113,  47, 94,  .87f, -3.4f},
    {5, {162,65, 154,102, 142,97, 126,88, 145,65},               108,  36, 76, 1.19f,  3.2f},
    {6, {93,65, 106,79, 116,97, 106,116, 97,107, 92,88},        -177, -12, 64,  .89f,  7.1f},
    {6, {106,116, 116,97, 126,88, 132,105, 129,121, 119,132},    -74,  38, 59,  .76f, -3.7f},
    {7, {126,88, 142,97, 154,102, 151,116, 137,128, 129,121, 132,105},
                                                                    87, -43, 65,  .95f,  5.5f},
    {5, {84,77, 101,99, 93,106, 82,112, 76,98},                -128,  -8, 41,  .68f, -4.4f},
    {6, {82,112, 93,106, 101,99, 106,116, 97,130, 83,124},       -57, -38, 42,  .82f,  4.5f},
    {5, {171,78, 181,99, 177,111, 166,101, 155,98},              193,  18, 51,  .79f, -6.9f},
    {6, {155,98, 166,101, 177,111, 173,122, 160,129, 151,116},    66,  52, 47,  .92f,  3.4f}
};
static void charge_core(int id, float x, float y, float s, float t, float q, unsigned c, unsigned light) {
    float cx = x, cy = y + 88*s;
    /* The branches run from the heart to the tip and both side spires. */
    static const float seams[][12] = {
        {126,88, 123,64, 131,37, 114,47, 106,43, 106,43},
        {126,88, 116,97, 106,79, 123,64, 123,64, 123,64},
        {126,88, 142,97, 154,102, 166,101, 177,111, 177,111},
        {126,88, 145,65, 158,65, 158,65, 158,65, 158,65},
        {126,88, 132,105, 129,121, 119,132, 119,132, 119,132},
        {116,97, 106,116, 100,101, 93,106, 82,112, 82,112},
        {123,64, 131,37, 149,43, 149,43, 149,43, 149,43}
    };
    float pulse = q * (.85f + .15f * sinf(t * 20));
    glow(x, cy, 192*s, 204*s, c, pulse * .83f);
    glow(x, y + 211*s, 156*s, 62*s, c, .22f + .62f * pulse);
    for (int i = 0; i < 16; i++) {
        float a = i * 2.39996f + .38f * t, length = (65 + hash(i) * 188) * s * q;
        ray(cx, cy, a, length, s*(5 + 14*hash(i+19)), light, pulse * (.18f + .34f * hash(i + 37)));
    }
    sprite(id, x, y + 256*s*.966f, 256*s, 1, 0);
    if (q <= 0)
        return;
    for (int i = 0; i < 7; i++) {
        const float *path = seams[i];
        for (int j = 0; j < 5; j++, path += 2) {
            float u = sat(q * 7.6f - i * .48f - j);
            if (!u) break;
            float ax = x + (path[0] - 128)*s, ay = y + path[1]*s;
            float bx = ax + (path[2]-path[0])*s*u, by = ay + (path[3]-path[1])*s*u;
            line(ax, ay, bx, by, 0x321a34, q * .79f, 3.9f*s);
            line(ax, ay, bx, by, 0xfff5c7, .62f + pulse * .38f, (.6f + pulse * 1.4f)*s);
        }
    }
    for (int i = 0; i < 33; i++) {
        float k = fmodf(t * .94f + hash(i + 13), 1), ang = i * 2.39996f + k * 1.21f;
        float r = (1 - k) * (115 + hash(i + 5) * 119) * s;
        float xx = cx + cosf(ang) * r, yy = cy + sinf(ang) * r * .77f;
        star(xx, yy, (1.7f + hash(i + 17)*2.4f) * s, i%3 ? light : GOLD, q * sinf(k*3.14159f));
    }
    glow(x, cy, 54*s, 78*s, light, .72f*pulse);
    glow(x, cy, 189*s, 9*s, 0xffefcd, q*q);
    star(x, cy, 19*s*pulse, 0xfffee9, pulse);
}

static void ruin(int id, V foot, float z, float b, unsigned c, unsigned light) {
    /* Split the socket on two jagged fault lines instead of three rectangular
       strips. It buckles under the blast and hits the ground once. */
    static const float left[] = {2,98, 76,98, 83,124, 97,130, 106,116, 96,160, 106,174, 84,202, 93,220, 83,254, 2,254};
    static const float middle[] = {106,116, 119,132, 129,121, 137,128, 151,116, 159,151, 142,177, 165,204, 159,222,
                                    174,254, 83,254, 93,220, 84,202, 106,174, 96,160};
    static const float right[] = {151,116, 160,129, 173,122, 180,98, 254,98, 254,254, 174,254, 159,222, 165,204,
                                  142,177, 159,151};
    float x = foot.x, y = foot.y, u = ease(b/.46f), s = 151*z/256;
    float hit = sinf(sat((b - .46f)/.22f)*3.14159f);
    float sink = (11*u - 3*hit) * z;
    glow(x, y, 158*z, 59*z, 0x0f1018, .91f);
    unit_piece(id, left, 11, 128, 247, x-6*z*u, y+sink*.64f, s, -.21f*u);
    unit_piece(id, right, 11, 128, 247, x+6*z*u, y+sink*.64f, s, .24f*u);
    unit_piece(id, middle, 15, 128, 247, x, y+sink, s, -.05f*u);
    glow(x, y-(69-10*u)*z, 65*z, 28*z, 0x1b1022, u*.84f);
    glow(x, y-(69-10*u)*z, 47*z, 19*z, c, .2f + .65f*(1-u));
    for (int j = 0; j < 9; j++) {
        float xx = x + (j-4)*5*z, yy = y - (69-11*u+hash(j)*4)*z;
        shard(xx, yy, (3+5*hash(j+18))*z, 1.1f+hash(j+27), light, c, .9f);
    }
}

/* A facet keeps its original texels. Ballistic flight, spin and a small
   landing bounce use absolute scene time, so skipping frames is harmless. */
static void fly_facets(int id, V foot, float z, float b, int back, unsigned light) {
    float s = 151*z/256;
    for (int i = 0; i < (int)(sizeof crystal / sizeof *crystal); i++) {
        const Facet *f = &crystal[i];
        if ((f->dy < 0) != back) continue;
        float px = 0, py = 0;
        for (int j = 0; j < f->count; j++) {
            px += f->points[2*j]; py += f->points[2*j+1];
        }
        px /= f->count; py /= f->count;
        float u = sat(b/f->flight), v = sat((b-f->flight)/.18f), bounce = 4*v*(1-v);
        float start = foot.y+(py-247)*s, floor = foot.y+f->dy*z;
        float x = foot.x + (px-128)*s + f->dx*z*(u*(1.6f-.6f*u) + .049f*v);
        float y = start + (floor-start)*u - (4*f->lift*u*(1-u) + bounce*11)*z;
        float spin = f->spin*(u + .072f*v), ratio = s*(1-.42f*ease(u));
        oval(x, floor+4*z, 12*z, 4*z, 0x14131d, .42f*u, 1, 0);
        if (u < .85f) {
            float fade = 1 - u/.85f;
            line(x, y, x - f->dx*.125f*z*fade, y + (f->lift*(1-2*u)-24)*z*.38f*fade,
                 light, .56f*fade, 3.6f*z);
            glow(x, y, 26*z, 23*z, light, .68f*fade);
        }
        unit_piece(id, f->points, f->count, px, py, x, y, ratio, spin);
        if (v > 0 && v < 1)
            star(x, floor, 6*z*bounce, 0xffefd1, bounce);
    }
}

static void rupture(V foot, float z, float b, unsigned mid, unsigned bright, unsigned dark) {
    float x = foot.x, y = foot.y - 94*z;
    float blast = 1 - ease(b / .52f), plume = 1 - ease(b / 1.17f);
    if (blast > 0) {
        for (int i = 0; i < 30; i++) {
            float a = i * 2.39996f, co = cosf(a), si = sinf(a);
            float len = (85 + 225*hash(33+i))*z*(1 + b), w = (1 + hash(i)*5)*z;
            ray(x, y, a, len, w*2.7f, i%3 ? bright : 0xffdf92, .79f*blast*blast);
            line(x+co*len*.29f, y+si*len*.29f, x+co*len*.7f, y+si*len*.7f,
                 0xfff5d8, .52f*blast*blast, z);
        }
        glow(x, y, 141*z, 135*z, bright, .96f*blast);
        glow(x, y, 260*z, 13*z, 0xfff8da, blast);
        star(x, y, 56*z*blast, 0xffffeb, blast);
    }
    /* Translucent dust rolls out along the floor; the central column thins
       and lifts. No fullscreen white rectangle on the contact frame. */
    if (plume > 0) {
        float r = (24 + 172*(1 - (1-b)*(1-b)))*z;
        for (int i = 0; i < 13; i++) {
            float a = i*TAU/13, size = r*(.26f+.21f*hash(i+52));
            glow(x + cosf(a)*r, foot.y + sinf(a)*r*.28f - b*23*z, size, size*.57f,
                 i%3 ? 0xe4c49a : 0x5f4940, .52f*plume);
        }
        float w = (9+55*plume)*z;
        glow(x, y-62*z, w*1.35f, 208*z, mid, .77f*plume);
        glow(x, y-36*z, w*.42f, 164*z, 0xfffae6, .91f*plume);
    }
    for (int i = 0; i < 36; i++) {
        float a = i * 2.39996f, u = sat(b / (.57f+.64f*hash(i+91)));
        float dx = cosf(a)*(73 + 154*hash(i+39)), dy = sinf(a)*(44 + 56*hash(i+67));
        float xx = x + dx*z*u*(1.69f-.69f*u), ground = foot.y + dy*z;
        float yy = y + (ground-y)*u - (36+114*hash(i+18))*z*4*u*(1-u);
        float alpha = i%3 ? 1 - ease((u-.6f)/.4f) : 1;
        if (alpha > 0)
            shard(xx, yy, (2.2f+5*hash(i+31))*z*(1-.36f*u), a + u*(i%2 ? 6 : -5), bright, dark, alpha);
    }
    if (b < 1.8f) {
        for (int i = 0; i < 61; i++) {
            float u = sat(b / (.64f+hash(i+47)*1.16f)), a = i*2.39996f;
            if (u == 1) continue;
            float r = (29 + 176*hash(i+50))*z*(1-(1-u)*(1-u));
            float xx = x+cosf(a)*r, yy = y+sinf(a)*r*.75f-46*z*u;
            line(xx, yy, xx-cosf(a)*14*z*(1-u), yy-sinf(a)*14*z*(1-u), bright, 1-u, 1.1f*z);
            star(xx, yy, (1.1f+hash(i+10)*1.54f)*z, 0xffedbe, 1-u);
        }
    }
}

/* Ground debris and the pressure front belong below surviving units. */
void present_core_floor(V feet, float z, int team, float t) {
    float b = t - CORE_BREAK;
    if (b < 0) return;
    float spread = ease(b/.37f);
    effect_stamp(8, feet.x, feet.y, (120+214*spread)*z, (61+112*spread)*z, 0, .91f);
    glow(feet.x, feet.y, 170*z, 83*z, 0x16111c, .74f*spread);
    for (int i = 0; i < 2; i++) {
        float u = sat((b-i*.12f)/.83f), r = (22 + 216*u*(2-u))*z;
        if (u <= 0 || u >= 1) continue;
        unsigned c = team ? 0xff8467 : 0x72deff;
        for (int j = 0; j < 21; j++) {
            float angle = j*TAU/21 + .23f*i;
            float x = feet.x+cosf(angle)*r, y = feet.y-8*z+sinf(angle)*r*.33f;
            glow(x, y, r*.22f, r*.085f, c, (1-u)*(.65f+.3f*hash(j)));
        }
        oval(feet.x, feet.y-8*z, r, r*.33f, i ? c : 0xfff1d7, 1-u, 0, (3-2*u)*z);
    }
}
void present_core(V feet, float z, int team, float t) {
    unsigned bright = team ? 0xff967e : 0x86ebff, mid = team ? 0xf34454 : 0x50aeff,
             dark = team ? 0x8b2339 : 0x275ba0;
    float b = t - CORE_BREAK, q = ease((t-.41f)/(CORE_BREAK-.41f));
    float dim = .14f + .37f*q - .19f*ease(b/.82f);
    int id = team ? 11 : 6;
    box(0, 0, 1280, 720, 0x0a1120, dim);
    gradient(0, 0, 1280, 181, 0x061021, .69f*q, 0x061021, 0, 1);
    gradient(0, 482, 1280, 238, 0x061021, 0, 0x061021, .72f*q, 1);
    if (b < 0) {
        float shake = q*q*2.4f*z, s = 151*z/256;
        charge_core(id, feet.x + shake*sinf(t*87), feet.y - 247.296f*s + shake*.56f*cosf(t*67),
                    s, t, q, mid, bright);
        return;
    }
    fly_facets(id, feet, z, b, 1, bright);
    ruin(id, feet, z, b, mid, bright);
    fly_facets(id, feet, z, b, 0, bright);
    rupture(feet, z, b, mid, bright, dark);
}
static void gilt_text(const wchar_t *s, float cy, float scale, int won, float a) {
    float size = 4 * roundf(98 * scale / 4), h = 124 * scale, y = cy - h / 2;
    label(s, 324, y + 4 * scale, 632, h, size, won ? 0x62431f : 0x55202a, a, F_BOLD, 1);
    foil_label(s, 322, y, 636, h, size, won ? 0xfff7ce : 0xffe9df, won ? 0xf5c454 : 0xde959d,
               a, F_BOLD, 1);
}
void present_ending(int won, float t) {
    float age = t - CREST_AT;
    if (age < 0)
        return;
    float f = ease(age / .44f), cx = 640, cy = 349,
          sc = (won ? 1.f : .92f) * (.84f + .16f * f + .033f * sinf(sat(age / .52f) * 3.14159f));
    unsigned c = won ? 0x68c9ff : 0xec5263;
    box(0, 0, 1280, 720, 0x071022, .52f * f);
    gradient(0, 0, 1280, 280, won ? 0x143452 : 0x521e2a, .55f * f, 0x10121b, 0, 1);
    gradient(0, 466, 1280, 254, 0x09151e, 0, won ? 0x0c2b53 : 0x501f2b, .62f * f, 1);
    glow(cx, cy + 45, 610 * sc, 177 * sc, c, (.41f + .09f * cosf(age * 2)) * f);
    glow(cx, cy + (won ? 148 : 86) * sc, won ? 160 : 427, won ? 150 : 63, won ? 0x3298ff : 0xff3546,
         .62f * f);
    for (int i = 0; i < 18; i++) {
        float side = i % 2 ? -1 : 1, extent = side * (565 + 110 * hash(i + 5)), yoff = -109 + 215 * hash(i);
        float flare[] = {cx,          cy + 24,      cx + extent, cy + yoff - 4 - 7 * hash(i + 3),
                         cx + extent, cy + yoff + 3};
        poly(flare, 3, c, (.045f + .038f * hash(i + 9)) * f);
    }
    for (int i = 0; i < 42; i++) {
        float u = fmodf(hash(i) + age * (.13f + hash(i + 45) * .09f), 1);
        float xx = cx + (i % 2 ? -1 : 1) * (142 + u * (299 + hash(i + 1) * 200)),
              yy = cy + (hash(i + 21) - .5f) * 225 - u * u * 77;
        star(xx, yy, (1.2f + hash(i + 51) * 2.4f), i % 3 ? c : 0xffdb95, f * sinf(u * 3.14159f));
    }
    float unfold = ease(age / .41f);
    float w = 1130 * sc * (.61f + .39f * unfold), h = (won ? 417 : 393) * sc;
    art(ART_CRESTS, cx - w / 2, cy - h / 2, w, h, 0, won ? 0 : 512, 1536, 512, f, 0);
    float sweep = sat((age-.18f)/.59f);
    if (sweep > 0 && sweep < 1) {
        for (int j = -1; j <= 1; j += 2) {
            float x = cx+j*w*(.09f+.36f*sweep), y = cy+sc*(37 - 129*sweep*sweep);
            glow(x, y, 94, 45, c, .66f*sinf(3.14159f*sweep));
            star(x, y, 11*sinf(3.14159f*sweep), 0xfff3bd, .88f);
        }
    }
    gilt_text(won ? L"胜利" : L"失败", cy + 6 * sc, sc, won, ease((age-.09f)/.32f));
    label(won ? L"V I C T O R Y" : L"D E F E A T", 415, cy + 59 * sc, 450, 28 * sc, 19,
          won ? 0xffe6a6 : 0xffcfc4, f, F_NUM, 1);
    if (t >= CONTINUE_AT) {
        float a = (.84f + .14f * sinf(age * 2)) * ease((t - CONTINUE_AT) / .22f);
        label(L"点击屏幕继续", 399, 643, 482, 40, 23, PAPER, a, F_BOLD, 1);
    }
}

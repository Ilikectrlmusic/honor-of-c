/* "云起列阵 / Banners at Dawn": 24 bars in 6/8, streamed from a score.
   Keep only active instruments and a two-second stereo reflection history. */
#include "score.h"
#include "audio.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define TAB 8192
#define BEAT (60.0 / 69.0)
#define BAR (BEAT * 2)
#define SR AUDIO_RATE
#define DELAY (SR * 2)
#define FRAMES ((int)(SR * BAR * 24 + .5))
/* Same fixed gain as the authored version; no render of the entire song
   to measure a peak at startup, and no dynamic changes to the music level. */
#define SCORE_GAIN 32294.5886176
enum { SILK, BOW, XIAO, HORN, BASS, DRUM, RIM, BELL };
typedef struct { float l, r; } Stereo;
typedef struct {
    int inst, start, end, order;
    double length, tail, step, amp, l, r, salt;
    uint32_t seed;
} Note;
typedef struct {
    const Note *note;
    int age;
    double ph, ph2, ph3, noise, breath, prev;
    uint32_t rng;
} Instrument;
static Note events[320];
static Instrument voices[32];
static Stereo history[DELAY];
static int serial, playing, position, write_at, next;
static float table[TAB + 1];
static int lag[13];
static double reflection[13];
static uint32_t rng;

static float random1(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return (*state >> 8) / 8388608.f - 1;
}
/* Reproduce each instrument's original noise seed without running through
   any intervening audio samples when setting up the score. */
static uint32_t advance(uint32_t seed, unsigned frames) {
    uint32_t a = 1664525u, b = 1013904223u;
    for (; frames; frames >>= 1) {
        if (frames & 1)
            seed = a * seed + b;
        b *= a + 1;
        a *= a;
    }
    return seed;
}
static double unit(double t) {
    return t < 0 ? 0 : t > 1 ? 1 : t;
}
static double osc(double phase) {
    double p = (phase - (int)phase) * TAB;
    if (p < 0) p += TAB;
    if (p >= TAB) return table[0];
    int i = (int)p;
    return table[i] + (table[i + 1] - table[i]) * (p - i);
}
static void note(int inst, double start, double len, int midi, double amp, double pan) {
    double tail = inst == SILK ? 2.0 : inst == BELL ? 2.8 : inst == DRUM ? 1.0 : inst == RIM ? .25 : .36;
    double salt = random1(&rng);
    int end = (int)((len + tail) * SR);
    if (serial >= (int)(sizeof events / sizeof *events))
        abort(); /* A larger score must also raise this bounded event capacity. */
    events[serial] = (Note){inst, (int)(start * SR), end, serial, len, tail,
        440 * pow(2, (midi - 69) / 12.) / SR, amp, sqrt(.5 - .5 * pan), sqrt(.5 + .5 * pan), salt, rng};
    serial++;
    rng = advance(rng, (unsigned)end);
}
static int earlier(const void *a, const void *b) {
    const Note *n = a, *m = b;
    return n->start != m->start ? n->start - m->start : n->order - m->order;
}
static void play(Instrument *v, Stereo *out) {
    const Note *n = v->note;
    int inst = n->inst;
    double t = (double)v->age++ / SR, x, env, spread = 0;
    double rel = t <= n->length ? 1 : exp(-5 * (t - n->length) / n->tail);
    double slow = osc(t * (4.8 + .38 * n->salt) + n->salt * .12);
    double noise = v->noise += (random1(&v->rng) - v->noise) * .17;
    double breath = v->breath += (noise - v->breath) * .075;
    double vibr = 1;
    if (inst == XIAO)
        vibr = 1 - .025 * exp(-t * 29) + .0035 * slow * unit((t - .12) / .35);
    if (inst == BOW)
        vibr = 1 + .0024 * slow + .0007 * osc(t * .7);
    double ph = v->ph += n->step * vibr;
    if (inst == SILK) {
        double touch = exp(-t * 12), decay = exp(-t * 1.55), bright = exp(-t * 3.3);
        x = (osc(ph) + .52 * osc(2.001 * ph) * bright + .27 * osc(3.004 * ph) * bright -
             .19 * osc(4.009 * ph) * bright + .15 * osc(6.017 * ph) * touch +
             .12 * osc(7.022 * ph) * touch) * decay;
        x += noise * .83 * exp(-t * 53);
        env = unit(t / .006) * rel;
    } else if (inst == XIAO) {
        env = unit(t / .105) * rel * (.92 + .08 * slow) * (.91 + .09 * osc(t * .77));
        x = (osc(ph) + .19 * osc(2 * ph + .11) + .24 * osc(3 * ph) + .06 * osc(5 * ph)) * .82 +
            (noise - breath) * (.25 + .53 * exp(-t * 13));
    } else if (inst == BOW || inst == BASS || inst == HORN) {
        double ph2 = v->ph2 += n->step * 1.0024, ph3 = v->ph3 += n->step * .9972;
        double attack = inst == BOW ? .55 : inst == HORN ? .42 : .16;
        env = unit(t / attack);
        env = env * env * (3 - 2 * env) * rel;
        double col = inst == BOW ? .45 : inst == HORN ? .61 : .28;
        x = .5 * (osc(ph) + col * osc(2 * ph) + .19 * osc(3 * ph) + .11 * osc(4 * ph) + .061 * osc(5 * ph));
        x += .26 * (osc(ph2) + col * osc(2 * ph2) + .18 * osc(3 * ph2));
        x += .24 * (osc(ph3) + col * osc(2 * ph3) + .16 * osc(3 * ph3));
        if (inst == BOW) {
            x += .04 * (noise - breath);
            spread = .26 * (osc(ph2) - osc(ph3));
        }
        env *= .9 + .1 * osc(t * .46 + .2 * n->salt);
    } else if (inst == DRUM || inst == RIM) {
        double root = n->step * SR * (inst == DRUM ? 1 : 2.4);
        double a = root * t + root * .038 * (1 - exp(-t * 27));
        x = osc(a) * exp(-t * (inst == DRUM ? 3.9 : 19)) + .34 * osc(a * 1.53) * exp(-t * 9) +
            .21 * osc(a * 2.42) * exp(-t * 15) + noise * .80 * exp(-t * 31);
        env = unit(t / .003) * rel;
    } else {
        x = (osc(ph) + .46 * osc(ph * 2.72) * exp(-t * 1.6) + .21 * osc(ph * 4.14) * exp(-t * 2.8)) *
            exp(-t * 1.9);
        env = unit(t / .011) * rel;
    }
    v->prev += .83 * (x * env * n->amp - v->prev);
    spread *= n->amp * env * .3;
    out->l += (float)(v->prev * n->l + spread);
    out->r += (float)(v->prev * n->r - spread);
}
/* Lead score in eighth-note units (bar, onset, duration, pitch). The rests
   are written into the phrases rather than filled with an endless ostinato. */
static const int melody[][4] = {
    {0, 2, 2, 69},  {0, 4, 2, 72},  {1, 0, 4, 74},  {1, 5, 1, 72},  {2, 0, 4, 69},  {3, 1, 3, 67},
    {4, 0, 3, 65},  {4, 4, 1, 67},  {4, 5, 1, 69},  {5, 0, 3, 72},  {5, 3, 2, 69},  {6, 0, 4, 67},
    {6, 5, 1, 65},  {7, 0, 4, 62},  {7, 5, 1, 65},  {8, 0, 2, 67},  {8, 2, 1, 69},  {8, 3, 3, 74},
    {9, 0, 3, 77},  {9, 4, 2, 74},  {10, 0, 3, 72}, {10, 3, 2, 69}, {11, 0, 5, 67}, {12, 0, 3, 74},
    {12, 4, 2, 77}, {13, 0, 4, 79}, {13, 4, 2, 77}, {14, 0, 4, 74}, {14, 5, 1, 72}, {15, 0, 4, 69},
    {15, 4, 1, 72}, {15, 5, 1, 74}, {16, 0, 3, 77}, {16, 3, 2, 81}, {17, 0, 4, 79}, {17, 4, 2, 77},
    {18, 0, 2, 74}, {18, 3, 2, 72}, {19, 0, 5, 74}, {20, 0, 3, 69}, {20, 4, 2, 72}, {21, 0, 4, 74},
    {21, 5, 1, 69}, {22, 0, 3, 67}, {22, 3, 2, 65}, {23, 0, 5, 62}};
static const int chords[][4] = {{38, 53, 57, 62}, {34, 53, 58, 62}, {41, 53, 57, 60}, {36, 55, 60, 64},
                                {38, 53, 57, 62}, {41, 53, 57, 60}, {36, 52, 55, 60}, {34, 53, 58, 62},
                                {43, 55, 58, 62}, {34, 53, 58, 62}, {41, 53, 57, 60}, {36, 55, 60, 62},
                                {38, 53, 57, 62}, {36, 55, 60, 64}, {34, 53, 58, 62}, {41, 53, 57, 60},
                                {34, 53, 58, 62}, {36, 55, 60, 64}, {43, 55, 58, 62}, {38, 53, 57, 62},
                                {41, 53, 57, 60}, {34, 53, 58, 62}, {36, 55, 60, 64}, {38, 53, 57, 62}};

void score_reset(void) {
    serial = playing = position = write_at = next = 0;
    memset(history, 0, sizeof history);
    rng = 37033;
    for (int i = 0; i <= TAB; i++)
        table[i] = (float)sin(6.28318530717958 * i / TAB);
    static const double taps[] = {.033, .058, .089, .144, .212, .303, .424, .559, .701, .883, 1.11, 1.37, 1.65};
    for (int i = 0; i < 13; i++) {
        lag[i] = (int)(SR * taps[i]);
        reflection[i] = .13 * exp(-taps[i] * 2.25) * (i % 3 == 0 ? -1 : 1);
    }
    double eighth = BEAT / 3;
    for (int b = 0; b < 24; b++) {
        double at = b * BAR, lift = b >= 12 && b < 20 ? 1 : b < 4 ? .45 : .72;
        const int *ch = chords[b];
        note(BASS, at, BAR * .92, ch[0], .20 * lift, -.04);
        for (int i = 1; i < 4; i++)
            note(BOW, at + .022 * i, BAR + .07, ch[i], (.10 + (i == 1) * .02) * lift, (i - 2) * .47);
        if (b >= 12 && b < 20)
            note(HORN, at + .063, BAR * .79, ch[3] - 12, .14, .21);
        static const int arps[][6] = {
            {0, -1, 2, 1, -1, 3}, {1, -1, 3, -1, 2, -1}, {0, 2, -1, 3, -1, 2}, {0, -1, -1, 2, 3, -1}};
        for (int i = 0; i < 6; i++) {
            int ix = arps[b % 4][i];
            if (ix < 0)
                continue;
            note(SILK, at + eighth * i + .009 * (i % 2), .64, ch[ix] + (ix == 0 ? 12 : 0), i == 0 ? .26 : .18,
                 -.4);
        }
        if (b >= 4 && b < 22) {
            note(DRUM, at, .3, 33, .26 * lift, -.12);
            if (b % 2 == 1 || lift == 1)
                note(DRUM, at + 3 * eighth, .29, 38, .20 * lift, .18);
            if (lift == 1 || b % 4 == 3)
                note(RIM, at + 5 * eighth, .14, 48, .11, .48);
        }
        if (b % 8 == 0 || b == 19)
            note(BELL, at + .025, 1.25, ch[3] + 12, .10, .55);
    }
    for (unsigned j = 0; j < sizeof melody / sizeof melody[0]; j++) {
        const int *m = melody[j];
        double t = m[0] * BAR + m[1] * eighth + .022;
        note(XIAO, t, m[2] * eighth * .88, m[3], .27, .12);
        if (m[0] >= 12 && m[0] < 20)
            note(BOW, t + .038, m[2] * eighth * .90, m[3] - 12, .11, -.28);
    }

    qsort(events, serial, sizeof *events, earlier);
}

void score_sample(float *left, float *right) {
    while (next < serial && events[next].start == position) {
        const Note *n = &events[next++];
        if (playing >= (int)(sizeof voices / sizeof *voices))
            abort(); /* Keep enough instrument slots for overlapping note tails. */
        voices[playing++] = (Instrument){.note=n,.ph=.017,.ph2=.13,.ph3=.56,.rng=n->seed};
    }
    Stereo dry = {0, 0};
    for (int i = 0; i < playing;) {
        play(&voices[i], &dry);
        if (voices[i].age == voices[i].note->end)
            voices[i] = voices[--playing];
        else
            i++;
    }
    double l = dry.l, r = dry.r;
    for (int j = 0; j < 13; j++) {
        int k = write_at - lag[j], z = k - 131;
        Stereo a = history[k < 0 ? k + DELAY : k], b = history[z < 0 ? z + DELAY : z];
        l += reflection[j] * (j % 2 ? a.r : a.l);
        r += reflection[j] * (j % 2 ? b.l : b.r);
    }
    history[write_at] = dry;
    if (++write_at == DELAY)
        write_at = 0;
    /* The next bar 1 shares sounding notes and reflections with bar 24. */
    if (++position == FRAMES)
        position = next = 0;
    *left = (float)(SCORE_GAIN * l);
    *right = (float)(SCORE_GAIN * r);
}
int score_position(void) { return position; }
int score_length(void) { return FRAMES; }

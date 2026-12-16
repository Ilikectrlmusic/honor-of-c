#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <sapi.h>
#include <math.h>
#include <process.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "voice.h"
#include "audio.h"
#include "game.h"

enum { EN, ZH, LINES = SOUND_COUNT - VO_COUNTDOWN, MAX_FRAMES = AUDIO_RATE * 6 };
static const struct {
    const wchar_t *text;
    int language, rate, pitch;
} script[LINES] = {
#define VOICE(id, key, lang, speed, tone, words) [id - VO_COUNTDOWN] = {words, lang, speed, tone},
#include "voice_lines.h"
#undef VOICE
};
_Static_assert(LINES == 0
#define VOICE(id, key, lang, speed, tone, words) + 1
#include "voice_lines.h"
#undef VOICE
               , "Every announcement needs a script.");

typedef struct {
    int frames;
    short pcm[];
} Take;
static PVOID volatile takes[LINES];
static HANDLE worker;
static volatile LONG halt;
static struct {
    const unsigned char *data;
    unsigned samples;
} backup[LINES];
static short scratch[MAX_FRAMES];

static uint32_t le32(const unsigned char *b) {
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}
/* A narrowly scoped backup for systems without the matching local voice or
   while it is still warming up. RVB1 is mono IMA ADPCM at half AUDIO_RATE. */
int voice_init(void) {
    HRSRC r = FindResourceW(NULL, MAKEINTRESOURCEW(300), RT_RCDATA);
    const unsigned char *b = r ? LockResource(LoadResource(NULL, r)) : NULL;
    unsigned len = r ? SizeofResource(NULL, r) : 0, off = 8 + LINES * 4;
    memset(backup, 0, sizeof backup);
    if (!b || len < off || memcmp(b, "RVB1", 4) || le32(b + 4) != LINES)
        return 0;
    for (int i = 0; i < LINES; i++) {
        unsigned n = le32(b + 8 + 4*i);
        if (n < AUDIO_RATE / 4 || n > MAX_FRAMES / 2 || (n + 1) / 2 > len - off)
            return 0;
        off += (n + 1) / 2;
    }
    if (off != len)
        return 0;
    off = 8 + LINES * 4;
    for (int i = 0; i < LINES; i++) {
        unsigned n = le32(b + 8 + 4*i);
        backup[i].data = b + off;
        backup[i].samples = n;
        off += (n + 1) / 2;
    }
    return 1;
}
static Take *live_at(int i) {
    return InterlockedCompareExchangePointer(&takes[i], NULL, NULL);
}
Speech voice_line(int event) {
    if (event < VO_COUNTDOWN || event >= SOUND_COUNT)
        return (Speech){0};
    int i = event - VO_COUNTDOWN;
    Take *live = live_at(i);
    if (live)
        return (Speech){live->pcm, live->frames};
    static const short step[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,
        73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,
        598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,
        3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,
        15289,16818,18500,20350,22385,24623,27086,29794,32767};
    static const int change[] = {-1,-1,-1,-1,2,4,6,8};
    const unsigned char *src = backup[i].data;
    unsigned n = backup[i].samples;
    if (!n)
        return (Speech){0};
    int val = 0, index = 0, prev = 0;
    for (unsigned j = 0; j < n; j++) {
        int code = (src[j / 2] >> ((j & 1) * 4)) & 15, s = step[index];
        int diff = (s >> 3) + ((code & 4) ? s : 0) + ((code & 2) ? s >> 1 : 0) + ((code & 1) ? s >> 2 : 0);
        val += (code & 8) ? -diff : diff;
        val = val < -32768 ? -32768 : val > 32767 ? 32767 : val;
        index += change[code & 7];
        index = index < 0 ? 0 : index > 88 ? 88 : index;
        scratch[2*j] = (short)val;
        if (j)
            scratch[2*j - 1] = (short)((val + prev) / 2);
        prev = val;
    }
    scratch[2*n - 1] = 0;
    return (Speech){scratch, (int)(n * 2)};
}

static Take *master(const short *raw, int frames) {
    int first = 0, last = frames - 1;
    while (first < frames && abs(raw[first]) <= 110) first++;
    while (last > first && abs(raw[last]) <= 110) last--;
    if (last - first < 400)
        return NULL;
    first = first >= 275 ? first - 275 : 0;
    if (last + 430 < frames)
        frames = last + 430;
    raw += first;
    frames -= first;
    int peak = 1;
    for (int j = 0; j < frames; j++)
        if (abs(raw[j]) > peak) peak = abs(raw[j]);
    int count = frames + 4900;
    if (count > MAX_FRAMES)
        return NULL;
    Take *t = malloc(sizeof *t + count * sizeof(short));
    if (!t)
        return NULL;
    t->frames = count;
    double low = 0, gain = 18500.0 / peak;
    static const int delay[] = {677,1468,2613,4081};
    static const double reflections[] = {.095,.075,.043,.025};
    for (int j = 0; j < count; j++) {
        double x = j < frames ? raw[j] : 0;
        low += .15 * (x - low);
        double y = (x + .12 * (x - low)) * gain;
        for (int k = 0; k < 4; k++) {
            int a = j - delay[k];
            if (a >= 0 && a < frames)
                y += reflections[k] * gain * raw[a];
        }
        t->pcm[j] = (short)lround(24400 * tanh(y / 21500));
    }
    return t;
}
static int stopping(void) { return InterlockedCompareExchange(&halt, 0, 0) != 0; }

/* Each voice writes to a 16-bit mono COM stream backed by RAM, never the
   default speaker or a temporary WAV. Finish on the worker before publishing. */
static Take *speak(ISpVoice *v, int i) {
    static const GUID wave = {0xc31adbae,0x527f,0x4ff5,{0xa2,0x30,0xf6,0x2b,0xb6,0x1f,0xf7,0x0c}};
    const WAVEFORMATEX fmt = {WAVE_FORMAT_PCM, 1, AUDIO_RATE, AUDIO_RATE * 2, 2, 16, 0};
    ISpStream *stream = NULL;
    IStream *mem = NULL;
    Take *take = NULL;
    HRESULT hr = CreateStreamOnHGlobal(NULL, TRUE, &mem);
    if (SUCCEEDED(hr))
        hr = CoCreateInstance(&CLSID_SpStream, NULL, CLSCTX_INPROC_SERVER, &IID_ISpStream, (void **)&stream);
    if (SUCCEEDED(hr))
        hr = ISpStream_SetBaseStream(stream, mem, &wave, &fmt);
    if (SUCCEEDED(hr))
        hr = ISpVoice_SetOutput(v, (IUnknown *)stream, FALSE);
    if (SUCCEEDED(hr)) {
        wchar_t xml[256];
        swprintf(xml, 256, L"<pitch absmiddle=\"%d\">%ls</pitch>", script[i].pitch, script[i].text);
        ISpVoice_SetRate(v, script[i].rate);
        hr = ISpVoice_Speak(v, xml, SPF_IS_XML | SPF_ASYNC, NULL);
        if (SUCCEEDED(hr)) {
            unsigned waits = 0;
            do {
                hr = ISpVoice_WaitUntilDone(v, 40);
            } while (hr == S_FALSE && !stopping() && ++waits < 125);
            if (hr == S_OK) {
                STATSTG stat;
                HGLOBAL h;
                if (SUCCEEDED(IStream_Stat(mem, &stat, STATFLAG_NONAME)) && stat.cbSize.QuadPart % 2 == 0 &&
                    stat.cbSize.QuadPart > 0 && stat.cbSize.QuadPart <= MAX_FRAMES * 2 &&
                    SUCCEEDED(GetHGlobalFromStream(mem, &h))) {
                    const short *p = GlobalLock(h);
                    if (p) {
                        take = master(p, (int)(stat.cbSize.QuadPart / 2));
                        GlobalUnlock(h);
                    }
                }
            } else {
                ISpVoice_Speak(v, NULL, SPF_ASYNC | SPF_PURGEBEFORESPEAK, NULL);
            }
        }
    }
    if (stream) ISpStream_Release(stream);
    if (mem) IStream_Release(mem);
    return take;
}
static ISpVoice *open_local(ISpObjectTokenCategory *category, int language) {
    IEnumSpObjectTokens *list = NULL;
    ISpObjectToken *token = NULL;
    ISpVoice *voice = NULL;
    const wchar_t *required = language == ZH ? L"Language=804;Vendor=Microsoft" : L"Language=409;Vendor=Microsoft";
    if (SUCCEEDED(ISpObjectTokenCategory_EnumTokens(category, required, NULL, &list))) {
        if (IEnumSpObjectTokens_Next(list, 1, &token, NULL) == S_OK) {
            if (SUCCEEDED(CoCreateInstance(&CLSID_SpVoice, NULL, CLSCTX_INPROC_SERVER, &IID_ISpVoice,
                                           (void **)&voice)) && FAILED(ISpVoice_SetVoice(voice, token))) {
                ISpVoice_Release(voice);
                voice = NULL;
            }
            ISpObjectToken_Release(token);
        }
        IEnumSpObjectTokens_Release(list);
    }
    return voice;
}
static unsigned __stdcall warm(void *ignored) {
    (void)ignored;
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)))
        return 0;
    ISpObjectTokenCategory *category = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_SpObjectTokenCategory, NULL, CLSCTX_INPROC_SERVER,
                                   &IID_ISpObjectTokenCategory, (void **)&category))) {
        if (SUCCEEDED(ISpObjectTokenCategory_SetId(category, SPCAT_VOICES, FALSE))) {
            ISpVoice *v[2] = {open_local(category, EN), open_local(category, ZH)};
            /* Welcome first. The remaining lines are synthesized serially,
               on a low-priority thread, while the player uses the menu. */
            for (int j = -1; j < LINES && !stopping(); j++) {
                int i = j < 0 ? VO_WELCOME - VO_COUNTDOWN : j;
                if (j == VO_WELCOME - VO_COUNTDOWN || !script[i].text)
                    continue;
                int lang = script[i].language;
                if (!v[lang])
                    continue;
                Take *take = speak(v[lang], i);
                if (take)
                    InterlockedExchangePointer(&takes[i], take);
            }
            for (int i = 0; i < 2; i++)
                if (v[i]) ISpVoice_Release(v[i]);
        }
        ISpObjectTokenCategory_Release(category);
    }
    CoUninitialize();
    return 0;
}
void voice_start(void) {
    if (worker)
        return;
    InterlockedExchange(&halt, 0);
    worker = (HANDLE)_beginthreadex(NULL, 0, warm, NULL, 0, NULL);
    if (worker)
        SetThreadPriority(worker, THREAD_PRIORITY_BELOW_NORMAL);
}
void voice_stop(void) {
    if (!worker)
        return;
    InterlockedExchange(&halt, 1);
    /* A broken system engine must not hold the app open at exit. The OS
       reclaims its process-owned state if it has not responded in time. */
    if (WaitForSingleObject(worker, 300) != WAIT_OBJECT_0)
        return;
    CloseHandle(worker);
    worker = NULL;
    for (int i = 0; i < LINES; i++)
        free(InterlockedExchangePointer(&takes[i], NULL));
}

#ifdef RIFT_CAPTURE
int voice_wait(unsigned ms) { return worker && WaitForSingleObject(worker, ms) == WAIT_OBJECT_0; }
int voice_live_count(void) {
    int n = 0;
    for (int i = 0; i < LINES; i++)
        n += live_at(i) != NULL;
    return n;
}
#endif
